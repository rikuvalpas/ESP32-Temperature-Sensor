#include "Services.h"
#include "NetworkConfig.h"
#include "SystemLog.h"
#include "TimeZones.h"

#include <Adafruit_SHT4x.h>
#include <BLEDevice.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_mac.h>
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
bool networkReady = false;
bool sensorReady = false;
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
  if (advertising) {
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
  if (beacon->setAdvertisementData(data)) advertising = beacon->start();
  if (!advertising && !advertisingFailed) {
    logSystemEvent(LogLevel::Error, "BLE advertisement update failed");
  } else if (advertising && advertisingFailed) {
    logSystemEvent(LogLevel::Info, "BLE advertisement recovered");
  }
  advertisingFailed = !advertising;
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

void setBleEnabled(bool enabled) {
  advertisingEnabled = enabled;
  updateAdvertisement();
}

void beginServices() {
  BLEDevice::init(deviceName);
  beacon = BLEDevice::getAdvertising();
  if (beacon) {
    beacon->setScanResponse(false);
    beacon->setAdvertisementType(BLE_GAP_CONN_MODE_NON);
    beacon->setMinInterval(800);  // 500 ms, in 0.625 ms units.
    beacon->setMaxInterval(960);
  } else logSystemEvent(LogLevel::Error, "BLE advertising initialization failed");

  if (!networkReady) return;
  if (!startNetwork()) {
    networkStatus = "Wi-Fi setup failed";
    Serial.println(networkStatus);
    logSystemEvent(LogLevel::Error, "Wi-Fi setup failed");
    networkReady = false;
    return;
  }
  networkStatus = "Wi-Fi connecting";
  server.on("/", HTTP_GET, sendReading);
  server.on("/reading", HTTP_GET, sendReading);
  server.begin();
}

void serviceConnections() {
  if (!networkReady) return;
  static bool wasConnected = false;
  static bool connectionWarning = false;
  static bool clockSynced = false;
  static bool ntpWarning = false;
  static uint32_t connectedAt = 0;
  static uint32_t lastRetry = millis();
  const bool connected = WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress();
  if (connected) {
    if (!wasConnected) {
      connectionWarning = false;
      connectedAt = millis();
      logSystemEvent(LogLevel::Info, "Wi-Fi connected using %s", network.ip == IPAddress() ? "DHCP" : "static IPv4");
      Serial.print("HTTP address: ");
      Serial.println(WiFi.localIP());
      configTzTime(displayTimezoneRule ? displayTimezoneRule : network.timezone.c_str(),
                   network.ntp.c_str(), network.ntpFallback.c_str());
    }
    if (!clockSynced && time(nullptr) >= 1704067200) {
      clockSynced = true;
      logSystemEvent(LogLevel::Info, "UTC clock synchronized");
    } else if (!clockSynced && !ntpWarning && millis() - connectedAt >= 120000) {
      ntpWarning = true;
      logSystemEvent(LogLevel::Warning, "NTP has not synchronized after two minutes online");
    }
    server.handleClient();
  } else if (millis() - lastRetry >= 30000) {
    lastRetry = millis();
    if (!connectionWarning && !wasConnected) {
      connectionWarning = true;
      logSystemEvent(LogLevel::Warning, "Wi-Fi unavailable; retrying connection");
    }
    WiFi.reconnect();
  }
  if (!connected && wasConnected) {
    connectionWarning = true;
    logSystemEvent(LogLevel::Warning, "Wi-Fi disconnected");
  }
  networkStatus = connected ? "Wi-Fi connected" : "Wi-Fi connecting";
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
