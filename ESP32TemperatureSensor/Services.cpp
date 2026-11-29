#include "Services.h"
#include "NetworkConfig.h"

#include <Adafruit_SHT4x.h>
#include <BLEDevice.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <time.h>

Reading reading;
String deviceName;
const char *networkStatus = "Wi-Fi not configured";

namespace {
bool networkReady = false;
bool sensorReady = false;
bool advertising = false;
bool advertisingEnabled = true;
String deviceId;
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
      Serial.println("BLE advertisement stop failed");
      return;
    }
    advertising = false;
  }
  if (!advertisingEnabled || !reading.valid) return;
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
  }

  if (!networkReady) return;
  if (!startNetwork()) {
    networkStatus = "Wi-Fi setup failed";
    Serial.println(networkStatus);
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
  static uint32_t lastRetry = millis();
  const bool connected = WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress();
  if (connected) {
    if (!wasConnected) {
      Serial.print("HTTP address: ");
      Serial.println(WiFi.localIP());
      configTzTime(network.timezone.c_str(), network.ntp.c_str());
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
