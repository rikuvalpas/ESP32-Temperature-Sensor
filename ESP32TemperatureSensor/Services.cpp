#include "Services.h"
#include "Board.h"

#include <Adafruit_SHT4x.h>
#include <BLEDevice.h>
#include <SD.h>
#include <SPI.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <time.h>

Reading reading;
String deviceName;
const char *networkStatus = "Wi-Fi not configured";

namespace {
String ssid, password;
String timeZoneRule = "UTC0";
String ntpServer = "pool.ntp.org";
IPAddress ip, subnet, gateway, dns1, dns2;
bool networkReady = false;
bool sensorReady = false;
bool advertising = false;
String deviceId;
Adafruit_SHT4x sensor;
BLEAdvertising *beacon = nullptr;
WebServer server(80);

bool parseIPv4(IPAddress &address, const String &value) {
  return address.fromString(value) && address.type() == IPv4;
}

bool parseNetwork(File &file) {
  String address, mask, router, primaryDns, secondaryDns;
  while (file.available()) {
    String line = file.readStringUntil('\n');
    line.trim();
    if (!line.length() || line.startsWith("#")) continue;
    int separator = line.indexOf('=');
    if (separator < 1) return false;
    String key = line.substring(0, separator);
    String value = line.substring(separator + 1);
    key.trim();
    value.trim();
    if (key == "ssid") ssid = value;
    else if (key == "password") password = value;
    else if (key == "device_name") {
      if (value.length() > 15) return false;
      for (char c : value) {
        if (c < 32 || c > 126) return false;
      }
      if (value.length()) deviceName = value;
    } else if (key == "ip") address = value;
    else if (key == "subnet") mask = value;
    else if (key == "gateway") router = value;
    else if (key == "dns1") primaryDns = value;
    else if (key == "dns2") secondaryDns = value;
    else if (key == "timezone" && value.length()) timeZoneRule = value;
    else if (key == "ntp_server" && value.length()) ntpServer = value;
    else return false;
  }

  if (ssid.isEmpty() || ssid.length() > 32 || password.length() > 64) return false;
  if (address == "dhcp" || address.isEmpty()) {
    return mask.isEmpty() && router.isEmpty() && primaryDns.isEmpty() && secondaryDns.isEmpty();
  }
  if (!parseIPv4(ip, address) || !parseIPv4(subnet, mask) ||
      !parseIPv4(gateway, router) || !parseIPv4(dns1, primaryDns) ||
      (!secondaryDns.isEmpty() && !parseIPv4(dns2, secondaryDns))) return false;

  uint32_t maskBits = 0;
  for (int octet = 0; octet < 4; ++octet) maskBits = (maskBits << 8) | subnet[octet];
  const uint32_t hostBits = ~maskBits;
  const uint32_t host = (uint32_t(ip[0]) << 24 | uint32_t(ip[1]) << 16 |
                         uint32_t(ip[2]) << 8 | ip[3]) & hostBits;
  if (maskBits == 0 || (hostBits & (hostBits + 1)) != 0 || host == 0 || host == hostBits ||
      gateway == IPAddress() || dns1 == IPAddress()) return false;
  for (int octet = 0; octet < 4; ++octet) {
    if ((ip[octet] & subnet[octet]) != (gateway[octet] & subnet[octet])) return false;
  }
  return true;
}

void sendReading() {
  server.sendHeader("Cache-Control", "no-store");
  if (!reading.valid) {
    server.send(503, "text/plain; charset=utf-8", "error=sensor_unavailable\n");
    return;
  }
  char utc[25] = "unsynced";
  time_t seconds = time(nullptr);
  if (seconds >= 1704067200) {
    struct tm clock;
    gmtime_r(&seconds, &clock);
    strftime(utc, sizeof(utc), "%Y-%m-%dT%H:%M:%SZ", &clock);
  }
  String body = "device_name=" + deviceName + "\ndevice_id=" + deviceId;
  body += "\ntemperature_c=" + String(reading.temperature, 2);
  body += "\nhumidity_pct=" + String(reading.humidity, 2);
  body += "\ntime_utc=" + String(utc) + "\n";
  server.send(200, "text/plain; charset=utf-8", body);
}

void updateAdvertisement() {
  if (!beacon) return;
  if (advertising) {
    beacon->stop();
    advertising = false;
  }
  if (!reading.valid) return;
  const uint16_t temp = static_cast<uint16_t>(lroundf(reading.temperature * 100));
  const uint16_t rh = lroundf(reading.humidity * 100);
  const uint8_t payload[] = {0x40, 0x02, uint8_t(temp), uint8_t(temp >> 8),
                                  0x03, uint8_t(rh), uint8_t(rh >> 8)};
  BLEAdvertisementData data;
  data.setFlags(0x06);
  data.setServiceData(BLEUUID(uint16_t(0xfcd2)),
                      String(reinterpret_cast<const char *>(payload), sizeof(payload)));
  data.setName(deviceName);
  if (beacon->setAdvertisementData(data)) advertising = beacon->start();
  if (!advertising) Serial.println("BLE advertisement update failed");
}
}

void loadNetworkSettings() {
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_BT);
  char id[13];
  snprintf(id, sizeof(id), "%02X%02X%02X%02X%02X%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  deviceId = id;
  deviceName = "SHT45-" + deviceId.substring(6);

  if (SD.begin(SdCs, SPI, 4000000)) {
    File file = SD.open("/network.txt");
    if (!file || file.isDirectory()) networkStatus = "Missing network.txt";
    else if (file.size() > 4096 || !parseNetwork(file)) networkStatus = "Invalid network.txt";
    else networkReady = true;
    file.close();
    SD.end();
  } else {
    networkStatus = "microSD unavailable";
  }
  if (!networkReady) {
    deviceName = "SHT45-" + deviceId.substring(6);
    Serial.println(networkStatus);
  }
}

void beginServices() {
  BLEDevice::init(deviceName);
  beacon = BLEDevice::getAdvertising();
  if (beacon) {
    beacon->setScanResponse(false);
    beacon->setAdvertisementType(BLE_GAP_CONN_MODE_NON);
    beacon->setMinInterval(800);  // 500 ms, in 0.625 ms units.
    beacon->setMaxInterval(960);
  }

  if (!networkReady) return;
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (ip != IPAddress() && !WiFi.config(ip, gateway, subnet, dns1, dns2)) {
    networkStatus = "Static IP failed";
    networkReady = false;
    return;
  }
  networkStatus = "Wi-Fi connecting";
  WiFi.begin(ssid.c_str(), password.c_str());
  server.on("/", HTTP_GET, sendReading);
  server.on("/reading", HTTP_GET, sendReading);
  server.begin();
}

void serviceConnections() {
  if (!networkReady) return;
  static bool wasConnected = false;
  static uint32_t lastRetry = millis();
  const bool connected = WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress();
  if (connected) {
    if (!wasConnected) {
      Serial.print("HTTP address: ");
      Serial.println(WiFi.localIP());
      configTzTime(timeZoneRule.c_str(), ntpServer.c_str());
    }
    server.handleClient();
  } else if (millis() - lastRetry >= 30000) {
    lastRetry = millis();
    WiFi.reconnect();
  }
  networkStatus = connected ? "Wi-Fi connected" : "Wi-Fi connecting";
  wasConnected = connected;
}

void sampleSensor() {
  if (!sensorReady) {
    sensorReady = sensor.begin(&Wire);
    if (sensorReady) {
      sensor.setPrecision(SHT4X_HIGH_PRECISION);
      sensor.setHeater(SHT4X_NO_HEATER);
    }
  }
  sensors_event_t humidity, temperature;
  reading.valid = sensorReady && sensor.getEvent(&humidity, &temperature) &&
                  isfinite(humidity.relative_humidity) && isfinite(temperature.temperature);
  if (reading.valid) {
    reading.temperature = temperature.temperature;
    reading.humidity = constrain(humidity.relative_humidity, 0.0f, 100.0f);
  } else {
    sensorReady = false;
  }
  updateAdvertisement();
}
