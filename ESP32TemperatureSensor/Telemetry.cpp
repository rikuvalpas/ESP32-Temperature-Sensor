#include "Telemetry.h"
#include "Board.h"
#include "Services.h"
#include "SystemLog.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <atomic>
#include <esp_random.h>
#include <mbedtls/x509_crt.h>
#include <time.h>
#include <utility>

namespace {
constexpr unsigned MaxProfile = 3968;
constexpr unsigned MaxConfig = 1024;
constexpr unsigned QueueDepth = 12;
constexpr uint32_t MaxRetryMs = 300000;

struct Profile {
  String endpoint, token, ca;
  unsigned minutes = 15;
  bool enabled = false;
};

struct Payload {
  float temperature;
  float humidity;
  time_t measured;
  char id[37];
};

enum class UploadState : uint8_t { Off, Waiting, Sending, Ok, Unavailable, Rejected, Failed, WorkerError };
Profile profile;
const char *source = "None";
const char *notice = "";
QueueHandle_t pending = nullptr;
std::atomic<UploadState> uploadState{UploadState::Off};
std::atomic<uint32_t> lastSuccess{0};
std::atomic<unsigned> dropped{0};
unsigned reportedDropped = 0;
bool sampled = false;
uint32_t lastSample = 0;

bool readFile(const String &path, String &out, unsigned limit) {
  File file = SD.open(path);
  size_t size = file.size();
  if (!file || file.isDirectory() || !size || size > limit || !out.reserve(size)) return false;
  char chunk[128];
  while (out.length() < size) {
    const size_t count = file.read(reinterpret_cast<uint8_t *>(chunk), sizeof(chunk));
    if (!count || memchr(chunk, 0, count) || memchr(chunk, 0x1e, count) ||
        !out.concat(chunk, count)) return false;
  }
  return out.length() == size;
}

bool parse(const String &text, Profile &out, String &caFile) {
  String enabled;
  for (size_t start = 0; start < text.length();) {
    int newline = text.indexOf('\n', start);
    size_t end = newline < 0 ? text.length() : size_t(newline);
    String line = text.substring(start, end);
    start = end + 1;
    line.trim();
    if (line.isEmpty() || line.startsWith("#")) continue;
    const int split = line.indexOf('=');
    if (split < 1) return false;
    String key = line.substring(0, split), value = line.substring(split + 1);
    key.trim();
    value.trim();
    if (key == "enabled") enabled = value;
    else if (key == "endpoint") out.endpoint = value;
    else if (key == "token") out.token = value;
    else if (key == "ca_file") caFile = value;
    else if (key == "interval_minutes") {
      if (value.isEmpty() || value.length() > 4) return false;
      for (char c : value) if (c < '0' || c > '9') return false;
      const long minutes = value.toInt();
      if (minutes < 1 || minutes > 1440) return false;
      out.minutes = minutes;
    } else return false;
  }
  if (enabled == "false") {
    out = Profile{};
    caFile = "";
    return true;
  }
  if (enabled != "true" || !out.endpoint.startsWith("https://") ||
      out.endpoint.length() > 255 || out.token.length() != 64 ||
      caFile.isEmpty() || caFile.length() > 64 || caFile == "." || caFile == "..") return false;

  for (char c : out.token) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  for (char c : caFile) if (!isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_' && c != '.') return false;
  for (char c : out.endpoint) {
    if (c <= 32 || c >= 127 || c == '@' || c == '\\' || c == '#' || c == '?') return false;
  }
  const int slash = out.endpoint.indexOf('/', 8);
  if (slash < 9) return false;
  String authority = out.endpoint.substring(8, slash);
  int colon = authority.indexOf(':');
  if (colon >= 0) {
    String port = authority.substring(colon + 1);
    if (port.isEmpty() || port.length() > 5) return false;
    for (char c : port) if (c < '0' || c > '9') return false;
    if (port.toInt() < 1 || port.toInt() > 65535) return false;
    authority = authority.substring(0, colon);
  }
  if (authority.isEmpty()) return false;
  for (char c : authority) if (!isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '.') return false;
  out.enabled = true;
  return true;
}

bool validCa(const Profile &candidate) {
  if (!candidate.enabled) return true;
  if (!candidate.ca.startsWith("-----BEGIN CERTIFICATE-----")) return false;
  mbedtls_x509_crt cert;
  mbedtls_x509_crt_init(&cert);
  const bool valid = mbedtls_x509_crt_parse(&cert, reinterpret_cast<const uint8_t *>(candidate.ca.c_str()),
                                          candidate.ca.length() + 1) == 0;
  mbedtls_x509_crt_free(&cert);
  return valid;
}

bool validClock(time_t now) { return now >= 1704067200; }

bool sendPayload(const Payload &payload, int &response) {
  char timestamp[25], body[208];
  struct tm utc;
  if (!gmtime_r(&payload.measured, &utc) ||
      !strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%SZ", &utc)) return false;
  int length = snprintf(body, sizeof(body),
                        "{\"device_id\":\"%s\",\"reading_id\":\"%s\",\"measured_at_utc\":\"%s\","
                        "\"temperature_c\":%.2f,\"humidity_pct\":%.2f}",
                        deviceId.c_str(), payload.id, timestamp, payload.temperature, payload.humidity);
  if (length <= 0 || size_t(length) >= sizeof(body)) return false;

  NetworkClientSecure tls;
  tls.setCACert(profile.ca.c_str());
  tls.setHandshakeTimeout(8);
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(5000);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(tls, profile.endpoint)) return false;
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", "Bearer " + profile.token);
  response = http.POST(reinterpret_cast<uint8_t *>(body), length);
  http.end();
  return response >= 200 && response < 300;
}

void uploadTask(void *) {
  Payload payload;
  uint32_t backoff = 5000;
  while (true) {
    if (xQueuePeek(pending, &payload, pdMS_TO_TICKS(1000)) != pdTRUE) continue;
    if (!wifiServicesEnabled() || WiFi.status() != WL_CONNECTED || !validClock(time(nullptr))) {
      uploadState = UploadState::Unavailable;
      vTaskDelay(pdMS_TO_TICKS(2000));
      continue;
    }
    uploadState = UploadState::Sending;
    int response = 0;
    if (sendPayload(payload, response)) {
      xQueueReceive(pending, &payload, 0);
      lastSuccess = static_cast<uint32_t>(time(nullptr));
      uploadState = UploadState::Ok;
      backoff = 5000;
    } else {
      if (response == 400 || response == 413 || response == 422) {
        xQueueReceive(pending, &payload, 0);
        ++dropped;
      }
      uploadState = response >= 300 && response < 500 && response != 408 && response != 429 ?
                    UploadState::Rejected : UploadState::Failed;
      vTaskDelay(pdMS_TO_TICKS(uploadState.load() == UploadState::Rejected ? MaxRetryMs : backoff));
      backoff = min(backoff * 2, MaxRetryMs);
    }
  }
}

const char *stateName(UploadState state) {
  switch (state) {
    case UploadState::Waiting: return "Waiting for reading";
    case UploadState::Sending: return "Sending";
    case UploadState::Ok: return "Upload OK";
    case UploadState::Unavailable: return "Waiting for Wi-Fi or UTC";
    case UploadState::Rejected: return "Server rejected upload";
    case UploadState::Failed: return "Upload failed; retrying";
    case UploadState::WorkerError: return "Upload task failed";
    default: return "Upload off";
  }
}
}

void loadTelemetryProfile() {
  Preferences storage;
  bool storageOk = storage.begin("telemetry", false);
  // One NVS value keeps the settings and CA in the same atomic update.
  String saved = storageOk ? storage.getString("profile") : String();
  String text, caFile;
  Profile candidate;
  if (SD.begin(SdCs, SPI, 4000000)) {
    if (SD.exists("/telemetry.txt")) {
      bool valid = readFile("/telemetry.txt", text, MaxConfig) && parse(text, candidate, caFile) &&
                   (!candidate.enabled || readFile("/" + caFile, candidate.ca, MaxProfile)) &&
                   text.length() + candidate.ca.length() + 1 < MaxProfile && validCa(candidate);
      if (valid) {
        if (!candidate.enabled) text = "enabled=false\n";
        String combined;
        valid = combined.reserve(text.length() + candidate.ca.length() + 1) &&
                combined.concat(text) && combined.concat('\x1e') && combined.concat(candidate.ca);
        if (valid) {
          if (combined != saved && (!storageOk || !storage.putString("profile", combined))) {
            notice = "Profile not saved";
            logSystemEvent(LogLevel::Error, "Telemetry profile could not be saved");
          } else if (combined != saved) {
            logSystemEvent(LogLevel::Info, "Telemetry profile updated");
          }
          profile = std::move(candidate);
          source = "microSD";
          SD.end();
          return;
        }
      }
      notice = "Invalid telemetry.txt or CA";
      logSystemEvent(LogLevel::Warning, "Telemetry card profile rejected");
    }
    SD.end();
  }
  const int divider = saved.indexOf('\x1e');
  if (divider > 0 && saved.length() < MaxProfile) {
    Profile cached;
    if (parse(saved.substring(0, divider), cached, caFile)) {
      cached.ca = saved.substring(divider + 1);
      if (validCa(cached)) {
        profile = std::move(cached);
        source = "Onboard";
      }
    }
  }
}

void beginTelemetry() {
  if (!profile.enabled) return;
  pending = xQueueCreate(QueueDepth, sizeof(Payload));
  if (!pending || xTaskCreate(uploadTask, "telemetry", 12288, nullptr, 1, nullptr) != pdPASS) {
    if (pending) vQueueDelete(pending);
    pending = nullptr;
    uploadState = UploadState::WorkerError;
    logSystemEvent(LogLevel::Error, "Telemetry task could not start");
    return;
  }
  uploadState = UploadState::Waiting;
}

void serviceTelemetry(uint32_t now, const Reading &reading) {
  if (!pending || !wifiServicesEnabled()) return;

  static bool failed = false;
  const UploadState state = uploadState.load();
  if (!failed && (state == UploadState::Rejected || state == UploadState::Failed)) {
    failed = true;
    logSystemEvent(LogLevel::Warning, "Telemetry upload failed; retrying");
  } else if (failed && state == UploadState::Ok) {
    failed = false;
    logSystemEvent(LogLevel::Info, "Telemetry upload recovered");
  }
  const time_t measured = reading.measuredAt;
  if (!reading.valid || !validClock(measured) ||
      (sampled && now - lastSample < profile.minutes * 60000u)) return;
  sampled = true;
  lastSample = now;
  Payload payload{reading.temperature, reading.humidity, measured, {}};
  uint8_t uuid[16];
  esp_fill_random(uuid, sizeof(uuid));
  uuid[6] = (uuid[6] & 0x0f) | 0x40;
  uuid[8] = (uuid[8] & 0x3f) | 0x80;
  snprintf(payload.id, sizeof(payload.id),
           "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
           uuid[0], uuid[1], uuid[2], uuid[3], uuid[4], uuid[5], uuid[6], uuid[7],
           uuid[8], uuid[9], uuid[10], uuid[11], uuid[12], uuid[13], uuid[14], uuid[15]);
  if (xQueueSend(pending, &payload, 0) != pdTRUE) {
    ++dropped;
    if (!reportedDropped) logSystemEvent(LogLevel::Warning, "Telemetry queue full; new readings dropped");
    reportedDropped = 1;
  } else if (reportedDropped) {
    logSystemEvent(LogLevel::Info, "Telemetry queue accepts new readings again");
    reportedDropped = 0;
  }
}

void telemetryStatus(char *buffer, unsigned size) {
  char last[25] = "None";
  const time_t seconds = lastSuccess.load();
  struct tm utc;
  if (seconds && gmtime_r(&seconds, &utc)) strftime(last, sizeof(last), "%Y-%m-%dT%H:%M:%SZ", &utc);
  UploadState state = uploadState.load();
  if (pending && state == UploadState::Waiting &&
      (WiFi.status() != WL_CONNECTED || !validClock(time(nullptr)))) state = UploadState::Unavailable;
  snprintf(buffer, size, "%s\nProfile: %s\n%s%sInterval: %u min\nLast success UTC:\n%s\nPending: %u  Dropped: %u",
           wifiServicesEnabled() || !profile.enabled ? stateName(state) : "Paused (Wi-Fi off)", source, notice, notice[0] ? "\n" : "", profile.minutes, last,
           pending ? unsigned(uxQueueMessagesWaiting(pending)) : 0, dropped.load());
}
