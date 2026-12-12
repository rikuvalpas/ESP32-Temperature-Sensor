#include "Services.h"
#include "NetworkConfig.h"
#include "SystemLog.h"
#include "TimeZones.h"

#include <Adafruit_SHT4x.h>
#include <BLEDevice.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <esp_attr.h>
#include <esp_sntp.h>
#include <esp_wifi.h>
#include <atomic>
#include <time.h>

Reading reading;
namespace {
const char *displayTimezoneRule = nullptr;
}

bool setDisplayTimezone(int selection) {
  if (selection < 0 || selection >= TimeZoneCount) return false;
  const char *rule = TimeZones[selection].rule;
  if (setenv("TZ", rule ? rule : network.timezone.c_str(), 1) != 0) return false;
  tzset();
  displayTimezoneRule = rule;
  return true;
}
String deviceName;
String deviceId;
const char *networkStatus = "Wi-Fi not configured";

namespace {
constexpr uint32_t StartupSyncTimeoutMs = 30000;

enum class WifiSession { Off, StartupSync, Normal };
std::atomic<WifiSession> wifiSession{WifiSession::Off};
bool networkReady = false;
bool shutdownPending = false;
bool stationStopped = false;
bool wasConnected = false;
bool connectionWarning = false;
bool ntpWarning = false;
bool clockSynced = false;
bool ntpStarted = false;
uint32_t connectedAt = 0;
uint32_t lastRetry = 0;
uint32_t sessionStarted = 0;
std::atomic<bool> ntpReceived{false};
const char *syncStatus = "Skipped";

bool sensorReady = false;
constexpr uint32_t BleActiveMarker = 0x53485442;  // "SHTB"
RTC_NOINIT_ATTR uint32_t previousBleMarker;
bool bleInitializationAttempted = false;
bool advertising = false;
bool advertisingEnabled = true;
bool advertisingFailed = false;
Adafruit_SHT4x sensor;
BLEAdvertising *beacon = nullptr;
WebServer server(80);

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
  if (advertising && (!advertisingEnabled || !reading.valid)) {
    if (!beacon->stop()) {
      if (!advertisingFailed) logSystemEvent(LogLevel::Error, "BLE advertisement stop failed");
      advertisingFailed = true;
      return;
    }
    advertising = false;
  }
  if (!advertisingEnabled || !reading.valid) {
    advertisingFailed = false;
    return;
  }
  const uint16_t temp = static_cast<uint16_t>(lroundf(reading.temperature * 100));
  const uint16_t rh = lroundf(reading.humidity * 100);
  const uint8_t payload[] = {0x40, 0x02, uint8_t(temp), uint8_t(temp >> 8),
                                  0x03, uint8_t(rh), uint8_t(rh >> 8)};
  BLEAdvertisementData data;
  data.setFlags(0x06);
  data.setServiceData(BLEUUID(uint16_t(0xfcd2)),
                      String(reinterpret_cast<const char *>(payload), sizeof(payload)));
  data.setName(deviceName);
  // Legacy advertising data can be refreshed while advertising is active.
  // Avoid cycling the controller for each sensor sample.
  bool updated = beacon->setAdvertisementData(data);
  if (updated && !advertising) {
    Serial.println("Starting BTHome advertisements");
    advertising = beacon->start();
    updated = advertising;
  }
  if (!updated && !advertisingFailed) {
    logSystemEvent(LogLevel::Error, "BLE advertisement update failed");
  } else if (updated && advertisingFailed) {
    logSystemEvent(LogLevel::Info, "BLE advertisement recovered");
  }
  advertisingFailed = !updated;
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

  networkReady = loadNetworkConfig();
  if (network.name.length()) deviceName = network.name;
  if (configNotice[0]) Serial.println(configNotice);
  if (!networkReady) networkStatus = "Wi-Fi not configured";
}

bool pauseBleAfterPanic(bool panicReset) {
  const bool pause = panicReset && previousBleMarker == BleActiveMarker;
  previousBleMarker = 0;
  return pause;
}

void setBleEnabled(bool enabled) {
  advertisingEnabled = enabled;
  updateAdvertisement();
}

namespace {
void stopWifi() {
  if (wifiSession.exchange(WifiSession::Off) == WifiSession::Normal) server.stop();
  if (ntpStarted && esp_sntp_enabled()) esp_sntp_stop();
  ntpStarted = false;
  WiFi.setAutoReconnect(false);
  // Arduino WIFI_OFF also deinitializes the Wi-Fi driver. Keep it allocated
  // so the ESP32-C6 can stop the station while BLE uses the shared radio.
  if (!stationStopped && WiFi.getMode() != WIFI_OFF) {
    const esp_err_t result = esp_wifi_stop();
    if (result != ESP_OK) {
      networkStatus = "Wi-Fi stop failed";
      if (!shutdownPending) {
        logSystemEvent(LogLevel::Error, "Could not stop Wi-Fi: %s", esp_err_to_name(result));
      }
      shutdownPending = true;
      lastRetry = millis();
      return;
    }
    stationStopped = true;
  }
  shutdownPending = false;
  networkStatus = "Wi-Fi off";
}

void startWifi(WifiSession session) {
  if (!networkReady) {
    stopWifi();
    if (!shutdownPending && session == WifiSession::Normal) networkStatus = "Wi-Fi not configured";
    if (session == WifiSession::StartupSync) syncStatus = "No Wi-Fi profile";
    return;
  }
  if (shutdownPending || wifiSession != WifiSession::Off) {
    stopWifi();
    if (shutdownPending) return;
  }
  sessionStarted = millis();
  if (stationStopped) {
    const esp_err_t result = esp_wifi_start();
    if (result != ESP_OK) {
      networkStatus = "Wi-Fi start failed";
      logSystemEvent(LogLevel::Error, "Could not restart Wi-Fi: %s", esp_err_to_name(result));
      return;
    }
    stationStopped = false;
  }
  if (!startNetwork()) {
    stopWifi();
    if (!shutdownPending) networkStatus = "Wi-Fi setup failed";
    if (session == WifiSession::StartupSync) syncStatus = "Wi-Fi setup failed";
    logSystemEvent(LogLevel::Error, "Wi-Fi setup failed");
    return;
  }
  wifiSession = session;
  wasConnected = connectionWarning = ntpWarning = clockSynced = false;
  ntpReceived = false;
  lastRetry = millis();
  networkStatus = session == WifiSession::StartupSync ? "Startup time sync" : "Wi-Fi connecting";
  if (session == WifiSession::Normal) server.begin();
  else syncStatus = "In progress";
}
}

bool wifiServicesEnabled() {
  return wifiSession == WifiSession::Normal;
}

bool startupSyncInProgress() {
  return wifiSession == WifiSession::StartupSync;
}

const char *startupSyncStatus() {
  return syncStatus;
}

void setWifiEnabled(bool enabled) {
  if (startupSyncInProgress()) syncStatus = "Cancelled";
  if (enabled) startWifi(WifiSession::Normal);
  else stopWifi();
}

namespace {
void beginBleBroadcast() {
  previousBleMarker = BleActiveMarker;
  Serial.println("Starting BLE broadcast controller");
  BLEDevice::init(deviceName);
  beacon = BLEDevice::getAdvertising();
  if (beacon) {
    beacon->setScanResponse(false);
    beacon->setAdvertisementType(BLE_GAP_CONN_MODE_NON);
    beacon->setMinInterval(800);  // 500 ms, in 0.625 ms units.
    beacon->setMaxInterval(960);
  } else logSystemEvent(LogLevel::Error, "BLE advertising initialization failed");
  updateAdvertisement();
}
}

void beginServices(bool wifiEnabled, bool syncAtBoot) {
  server.on("/", HTTP_GET, sendReading);
  server.on("/reading", HTTP_GET, sendReading);
  esp_sntp_set_time_sync_notification_cb([](struct timeval *) { ntpReceived = true; });
  if (wifiEnabled) startWifi(WifiSession::Normal);
  else if (syncAtBoot) startWifi(WifiSession::StartupSync);
  else stopWifi();
}

void serviceConnections() {
  if (advertisingEnabled && !bleInitializationAttempted && !startupSyncInProgress() && !shutdownPending) {
    bleInitializationAttempted = true;
    beginBleBroadcast();
  }
  const uint32_t now = millis();
  if (wifiSession == WifiSession::Off) {
    if (shutdownPending && now - lastRetry >= 5000) stopWifi();
    return;
  }
  const bool startup = wifiSession == WifiSession::StartupSync;
  const bool synced = ntpReceived && time(nullptr) >= 1704067200;
  if (startup && (synced || now - sessionStarted >= StartupSyncTimeoutMs)) {
    syncStatus = synced ? "Synchronized" : "Timed out";
    logSystemEvent(synced ? LogLevel::Info : LogLevel::Warning,
                   "Startup time sync %s", synced ? "completed" : "timed out");
    stopWifi();
    return;
  }
  const bool connected = WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress();
  if (connected) {
    if (!wasConnected) {
      connectionWarning = false;
      connectedAt = now;
      logSystemEvent(LogLevel::Info, "Wi-Fi connected using %s", network.ip == IPAddress() ? "DHCP" : "static IPv4");
      if (!startup) {
        Serial.print("HTTP address: ");
        Serial.println(WiFi.localIP());
      }
      configTzTime(displayTimezoneRule ? displayTimezoneRule : network.timezone.c_str(),
                   network.ntp.c_str(), network.ntpFallback.c_str());
      ntpStarted = true;
    }
    if (!startup) {
      if (!clockSynced && synced) {
        clockSynced = true;
        logSystemEvent(LogLevel::Info, "UTC clock synchronized");
      } else if (!clockSynced && !ntpWarning && now - connectedAt >= 120000) {
        ntpWarning = true;
        logSystemEvent(LogLevel::Warning, "NTP has not synchronized after two minutes online");
      }
      server.handleClient();
    }
  } else if (!startup && now - lastRetry >= 30000) {
    lastRetry = now;
    if (!connectionWarning && !wasConnected) {
      connectionWarning = true;
      logSystemEvent(LogLevel::Warning, "Wi-Fi unavailable; retrying connection");
    }
    WiFi.reconnect();
  }
  if (!startup && !connected && wasConnected) {
    connectionWarning = true;
    logSystemEvent(LogLevel::Warning, "Wi-Fi disconnected");
  }
  if (!startup) networkStatus = connected ? "Wi-Fi connected" : "Wi-Fi connecting";
  wasConnected = connected;
}

void sampleSensor() {
  static bool sampled = false;
  const bool wasValid = reading.valid;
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
    reading.measuredAt = time(nullptr);
  } else {
    sensorReady = false;
  }
  if ((!sampled && !reading.valid) || (sampled && reading.valid != wasValid)) {
    logSystemEvent(reading.valid ? LogLevel::Info : LogLevel::Warning,
                   "SHT45 %s", reading.valid ? "reading available" : "reading unavailable");
  }
  sampled = true;
  updateAdvertisement();
}
