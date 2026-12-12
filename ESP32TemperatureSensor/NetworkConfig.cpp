#include "NetworkConfig.h"
#include "Board.h"
#include "SystemLog.h"

#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <esp_eap_client.h>
#include <esp_random.h>
#include <esp_wifi.h>
#include <algorithm>
#include <utility>
#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>
#include <vector>

NetworkConfig network;
const char *configSource = "None";
const char *configNotice = "";

namespace {
constexpr size_t MaxText = 4096;
constexpr size_t MaxProfile = 7168;
using Blob = std::vector<uint8_t>;

bool ipv4(IPAddress &address, const String &text) {
  return address.fromString(text) && address.type() == IPv4;
}

bool parse(NetworkConfig &out, const String &text) {
  String address, mask, router, dns1, dns2, mode, phase2;
  for (size_t start = 0; start < text.length();) {
    int newline = text.indexOf('\n', start);
    size_t end = newline < 0 ? text.length() : size_t(newline);
    String line = text.substring(start, end);
    start = end + 1;
    line.trim();
    if (line.isEmpty() || line.startsWith("#")) continue;
    const int equals = line.indexOf('=');
    if (equals < 1) return false;
    String field = line.substring(0, equals), value = line.substring(equals + 1);
    field.trim();
    value.trim();
    if (field == "ssid") out.ssid = value;
    else if (field == "password") out.password = value;
    else if (field == "device_name") out.name = value;
    else if (field == "ip") address = value;
    else if (field == "subnet") mask = value;
    else if (field == "gateway") router = value;
    else if (field == "dns1") dns1 = value;
    else if (field == "dns2") dns2 = value;
    else if (field == "timezone" && value.length()) out.timezone = value;
    else if (field == "ntp_server" && value.length()) out.ntp = value;
    else if (field == "ntp_fallback_server" && value.length()) out.ntpFallback = value;
    else if (field == "wifi_auth") mode = value;
    else if (field == "eap_identity") out.identity = value;
    else if (field == "eap_username") out.username = value;
    else if (field == "eap_server_name") out.domain = value;
    else if (field == "eap_ca_file") out.caFile = value;
    else if (field == "eap_cert_file") out.certFile = value;
    else if (field == "eap_key_file") out.keyFile = value;
    else if (field == "eap_phase2") phase2 = value;
    else return false;
  }

  if (out.ssid.isEmpty() || out.ssid.length() > 32 || out.password.length() > 64 ||
      out.name.length() > 15 || out.identity.length() > 64 || out.username.length() > 64 ||
      out.domain.length() > 255) return false;
  for (char c : out.name) if (c < 32 || c > 126) return false;

  if (mode == "peap") out.auth = WifiAuth::Peap;
  else if (mode == "ttls") out.auth = WifiAuth::Ttls;
  else if (mode == "tls") out.auth = WifiAuth::Tls;
  else if (mode.length() && mode != "personal") return false;

  if (out.auth != WifiAuth::Personal) {
    if (out.caFile.isEmpty() || out.domain.isEmpty()) return false;
    for (char c : out.domain) if (!isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '.') return false;
    if (out.identity.isEmpty()) out.identity = out.username;
    if (out.identity.isEmpty()) return false;
    if (out.auth == WifiAuth::Tls) {
      if (out.certFile.isEmpty() || out.keyFile.isEmpty() || out.username.length() || out.password.length()) return false;
    } else if (out.username.isEmpty() || out.password.isEmpty() || out.certFile.length() || out.keyFile.length()) {
      return false;
    }
  } else if (out.identity.length() || out.username.length() || out.domain.length() ||
             out.caFile.length() || out.certFile.length() || out.keyFile.length()) {
    return false;
  }
  if (phase2.length()) {
    if (out.auth != WifiAuth::Ttls) return false;
    if (phase2 == "mschapv2") out.phase2 = ESP_EAP_TTLS_PHASE2_MSCHAPV2;
    else if (phase2 == "pap") out.phase2 = ESP_EAP_TTLS_PHASE2_PAP;
    else if (phase2 == "mschap") out.phase2 = ESP_EAP_TTLS_PHASE2_MSCHAP;
    else if (phase2 == "chap") out.phase2 = ESP_EAP_TTLS_PHASE2_CHAP;
    else return false;
  }

  if (address.isEmpty() || address == "dhcp") {
    return mask.isEmpty() && router.isEmpty() && dns1.isEmpty() && dns2.isEmpty();
  }
  if (!ipv4(out.ip, address) || !ipv4(out.subnet, mask) || !ipv4(out.gateway, router) ||
      !ipv4(out.dns1, dns1) || (dns2.length() && !ipv4(out.dns2, dns2))) return false;

  uint32_t maskBits = 0, addressBits = 0, gatewayBits = 0;
  for (int i = 0; i < 4; ++i) {
    maskBits = (maskBits << 8) | out.subnet[i];
    addressBits = (addressBits << 8) | out.ip[i];
    gatewayBits = (gatewayBits << 8) | out.gateway[i];
  }
  const uint32_t hostMask = ~maskBits;
  const uint32_t host = addressBits & hostMask;
  return maskBits && !(hostMask & (hostMask + 1)) && host && host != hostMask &&
         gatewayBits && out.dns1 != IPAddress() &&
         (addressBits & maskBits) == (gatewayBits & maskBits);
}

const uint8_t *bytes(const String &value) {
  return reinterpret_cast<const uint8_t *>(value.c_str());
}

bool validCredentials(const NetworkConfig &profile) {
  if (profile.auth == WifiAuth::Personal) return true;
  mbedtls_x509_crt ca;
  mbedtls_x509_crt_init(&ca);
  const bool validCa = profile.ca.startsWith("-----BEGIN CERTIFICATE-----") &&
                       mbedtls_x509_crt_parse(&ca, bytes(profile.ca), profile.ca.length() + 1) == 0;
  mbedtls_x509_crt_free(&ca);
  if (!validCa || profile.auth != WifiAuth::Tls) return validCa;

  mbedtls_x509_crt client;
  mbedtls_pk_context key;
  mbedtls_x509_crt_init(&client);
  mbedtls_pk_init(&key);
  auto random = [](void *, unsigned char *out, size_t length) -> int {
    esp_fill_random(out, length);
    return 0;
  };
  const bool valid = profile.cert.startsWith("-----BEGIN CERTIFICATE-----") &&
                     profile.key.startsWith("-----BEGIN ") &&
                     mbedtls_x509_crt_parse(&client, bytes(profile.cert), profile.cert.length() + 1) == 0 &&
                     mbedtls_pk_parse_key(&key, bytes(profile.key), profile.key.length() + 1,
                                          nullptr, 0, random, nullptr) == 0 &&
                     mbedtls_pk_check_pair(&client.pk, &key, random, nullptr) == 0;
  mbedtls_pk_free(&key);
  mbedtls_x509_crt_free(&client);
  return valid;
}

bool readFile(const String &path, String &contents, size_t limit) {
  File file = SD.open(path);
  const size_t size = file.size();
  if (!file || file.isDirectory() || !size || size > limit || !contents.reserve(size)) return false;
  uint8_t chunk[128];
  while (contents.length() < size) {
    const size_t count = file.read(chunk, sizeof(chunk));
    if (!count || memchr(chunk, 0, count) ||
        !contents.concat(reinterpret_cast<const char *>(chunk), count)) return false;
  }
  return contents.length() == size;
}

bool readPem(const String &name, String &contents) {
  if (name.isEmpty()) return true;
  if (name.length() > 64 || name == "." || name == "..") return false;
  for (char c : name) if (!isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-' && c != '.') return false;
  return readFile("/" + name, contents, MaxProfile);
}

Blob packFields(uint8_t version, std::initializer_list<const String *> fields) {
  Blob blob = {version};
  for (const String *value : fields) {
    if (value->length()) blob.insert(blob.end(), bytes(*value), bytes(*value) + value->length());
    blob.push_back(0);
  }
  return blob;
}

Blob pack(const String &text, const NetworkConfig &profile) {
  return packFields(1, {&text, &profile.ca, &profile.cert, &profile.key});
}

bool unpackFields(const Blob &blob, std::initializer_list<String *> fields) {
  auto pos = blob.begin() + 1;
  for (String *value : fields) {
    *value = "";
    const auto end = std::find(pos, blob.end(), 0);
    if (end == blob.end()) return false;
    const size_t length = end - pos;
    if (length && !value->concat(reinterpret_cast<const char *>(&*pos), length)) return false;
    pos = end + 1;
  }
  return pos == blob.end();
}

bool unpack(const Blob &blob, NetworkConfig &profile) {
  if (blob.empty()) return false;
  if (blob.front() == 2 || blob.front() == 3) {
    const bool decoded = blob.front() == 2
        ? unpackFields(blob, {&profile.ssid, &profile.password, &profile.name, &profile.timezone, &profile.ntp})
        : unpackFields(blob, {&profile.ssid, &profile.password, &profile.name, &profile.timezone, &profile.ntp,
                              &profile.ntpFallback});
    return decoded &&
           profile.ssid.length() && profile.ssid.length() <= 32 && profile.password.length() <= 64 &&
           profile.name.length() <= 15 && !profile.timezone.isEmpty() &&
           !profile.ntp.isEmpty() && !profile.ntpFallback.isEmpty();
  }
  if (blob.front() != 1) return false;
  String text;
  return unpackFields(blob, {&text, &profile.ca, &profile.cert, &profile.key}) &&
         text.length() <= MaxText && parse(profile, text) && validCredentials(profile);
}

bool enableEnterprise(const NetworkConfig &p) {
  const auto method = p.auth == WifiAuth::Peap ? ESP_EAP_TYPE_PEAP :
                      p.auth == WifiAuth::Ttls ? ESP_EAP_TYPE_TTLS : ESP_EAP_TYPE_TLS;
  if (esp_eap_client_set_eap_methods(method) != ESP_OK ||
      esp_eap_client_set_identity(bytes(p.identity), p.identity.length()) != ESP_OK ||
      esp_eap_client_set_ca_cert(bytes(p.ca), p.ca.length() + 1) != ESP_OK ||
      esp_eap_client_set_domain_name(p.domain.c_str()) != ESP_OK ||
      // There is no battery-backed clock for certificate dates before Wi-Fi/NTP.
      esp_eap_client_set_disable_time_check(true) != ESP_OK) return false;

  if (p.auth == WifiAuth::Tls) {
    if (esp_eap_client_set_certificate_and_key(bytes(p.cert), p.cert.length() + 1,
                                               bytes(p.key), p.key.length() + 1, nullptr, 0) != ESP_OK) return false;
  } else {
    if (esp_eap_client_set_username(bytes(p.username), p.username.length()) != ESP_OK ||
        esp_eap_client_set_password(bytes(p.password), p.password.length()) != ESP_OK) return false;
    if (p.auth == WifiAuth::Ttls &&
        esp_eap_client_set_ttls_phase2_method(static_cast<esp_eap_ttls_phase2_types>(p.phase2)) != ESP_OK) return false;
  }
  return esp_wifi_sta_enterprise_enable() == ESP_OK;
}
}

bool loadNetworkConfig() {
  Preferences storage;
  const bool available = storage.begin("network", false);
  if (!available) logSystemEvent(LogLevel::Error, "Network profile storage unavailable");
  Blob saved;
  if (available) {
    size_t size = storage.getBytesLength("profile");
    if (size && size <= MaxProfile) {
      saved.resize(size);
      if (storage.getBytes("profile", saved.data(), size) != size) {
        saved.clear();
        logSystemEvent(LogLevel::Error, "Onboard network profile read failed");
      }
    }
  }

  configNotice = "";
  if (SD.begin(SdCs, SPI, 4000000)) {
    NetworkConfig card;
    String text;
    configNotice = SD.exists("/network.txt") ? "Invalid network.txt" : "Missing network.txt";
    bool valid = readFile("/network.txt", text, MaxText) && parse(card, text) &&
                 readPem(card.caFile, card.ca) && readPem(card.certFile, card.cert) &&
                 readPem(card.keyFile, card.key) && validCredentials(card);
    SD.end();
    if (valid) {
      Blob incoming = pack(text, card);
      if (incoming.size() <= MaxProfile) {
        network = std::move(card);
        configSource = "microSD";
        configNotice = "";
        if (incoming != saved) {
          if (!available || storage.putBytes("profile", incoming.data(), incoming.size()) != incoming.size()) {
            configNotice = "Profile not saved";
            logSystemEvent(LogLevel::Error, "Changed microSD network profile applied but could not be saved");
          } else {
            logSystemEvent(LogLevel::Info, "New or changed microSD network profile saved onboard");
          }
        } else {
          logSystemEvent(LogLevel::Info, "Unchanged microSD network profile applied");
        }
        return true;
      }
      configNotice = "Profile too large";
    }
  }
  if (!saved.empty() && unpack(saved, network)) {
    configSource = "Onboard";
    if (configNotice[0]) logSystemEvent(LogLevel::Warning, "%s", configNotice);
    logSystemEvent(LogLevel::Info, "Onboard network profile applied");
    return true;
  }
  if (!saved.empty()) logSystemEvent(LogLevel::Error, "Onboard network profile invalid");
  if (!configNotice[0]) configNotice = "No saved profile";
  logSystemEvent(LogLevel::Warning, "Network configuration unavailable: %s", configNotice);
  network = NetworkConfig{};
  return false;
}

bool saveBluetoothNetwork(const String &ssid, const String &password) {
  if (ssid.isEmpty() || ssid.length() > 32 || password.length() > 64) return false;
  const Blob profile = packFields(3, {&ssid, &password, &network.name, &network.timezone,
                                      &network.ntp, &network.ntpFallback});
  Preferences storage;
  return profile.size() <= MaxProfile && storage.begin("network", false) &&
         storage.putBytes("profile", profile.data(), profile.size()) == profile.size();
}

bool startNetwork() {
  WiFi.persistent(false);
  if (!WiFi.STA.begin(false)) return false;
  WiFi.setAutoReconnect(true);
  if (network.ip != IPAddress() &&
      !WiFi.config(network.ip, network.gateway, network.subnet, network.dns1, network.dns2)) return false;
  if (network.auth == WifiAuth::Personal) {
    return WiFi.STA.connect(network.ssid, network.password);
  }
  if (!WiFi.STA.connect(network.ssid.c_str(), nullptr, 0, nullptr, false)) return false;
  wifi_config_t station{};
  if (esp_wifi_get_config(WIFI_IF_STA, &station) != ESP_OK) return false;
  station.sta.threshold.authmode = WIFI_AUTH_WPA2_ENTERPRISE;
  station.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
  return esp_wifi_set_config(WIFI_IF_STA, &station) == ESP_OK &&
         enableEnterprise(network) && esp_wifi_connect() == ESP_OK;
}
