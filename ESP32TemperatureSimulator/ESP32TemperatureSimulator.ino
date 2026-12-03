#include <Arduino_GFX_Library.h>
#include <BLEDevice.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WebServer.h>
#include <WiFi.h>
#include <atomic>
#include <esp_mac.h>
#include <esp_random.h>
#include <esp_wifi.h>
#include <network_provisioning/manager.h>
#include <network_provisioning/scheme_ble.h>
#include <time.h>

namespace {
constexpr int SdCs = 4, SpiMiso = 5, SpiMosi = 6, SpiClock = 7;
constexpr int Boot = 9, LcdCs = 14, LcdDc = 15, LcdReset = 21, Backlight = 22;
constexpr uint32_t SampleInterval = 5000;
constexpr uint32_t SetupTimeout = 180000;
constexpr time_t EarliestSyncedTime = 1704067200;
constexpr char TimeZone[] = "UTC0";

Arduino_HWSPI lcdBus(LcdDc, LcdCs, SpiClock, SpiMosi, SpiMiso);
Arduino_ST7789 lcd(&lcdBus, LcdReset, 0, true, 172, 320, 34, 0, 34, 0);
WebServer server(80);
BLEAdvertising *beacon = nullptr;
bool advertising = false;
bool lcdReady = false;
bool hasNetwork = false;
String deviceName;
char deviceId[13];
float temperature = 21.0f;
float humidity = 45.0f;
time_t sampledAt = 0;
uint64_t simulatedMs = 0;

struct Credentials {
  char ssid[33];
  char password[65];
};

enum class SetupState { Waiting, Failed, Connected };
std::atomic<SetupState> setupState{SetupState::Waiting};
std::atomic<bool> setupEnded{false};
bool provisioning = false;
char setupName[16], setupCode[9];
const char *setupMessage = "Use the iPhone app";
uint32_t setupStarted, resultAt;
bool setupFinished = false, setupSaved = false;

bool readCard(Credentials &credentials) {
  if (!SD.begin(SdCs, SPI, 4000000)) return false;

  File file = SD.open("/network.txt");
  String ssid, password;
  bool dhcp = true;
  if (file && !file.isDirectory() && file.size() <= 1024) {
    while (file.available()) {
      String line = file.readStringUntil('\n');
      if (line.endsWith("\r")) line.remove(line.length() - 1);
      const int separator = line.indexOf('=');
      if (separator < 1 || line.startsWith("#")) continue;
      String key = line.substring(0, separator);
      key.trim();
      const String value = line.substring(separator + 1);
      if (key == "ssid") ssid = value;
      if (key == "password") password = value;
      if (key == "ip") dhcp = value == "dhcp";
    }
  }
  file.close();
  SD.end();

  if (!dhcp || ssid.isEmpty() || ssid.length() > 32 || password.length() > 64) {
    Serial.println("No usable DHCP profile on microSD");
    return false;
  }
  ssid.toCharArray(credentials.ssid, sizeof(credentials.ssid));
  password.toCharArray(credentials.password, sizeof(credentials.password));
  return true;
}

bool loadSaved(Credentials &credentials) {
  Preferences store;
  return store.begin("sim-network", true) &&
         store.getBytes("credentials", &credentials, sizeof(credentials)) == sizeof(credentials) &&
         credentials.ssid[0] && credentials.ssid[32] == '\0' && credentials.password[64] == '\0';
}

bool saveConnectedNetwork() {
  wifi_config_t config{};
  if (esp_wifi_get_config(WIFI_IF_STA, &config) != ESP_OK) return false;
  Credentials credentials{};
  memcpy(credentials.ssid, config.sta.ssid, sizeof(config.sta.ssid));
  memcpy(credentials.password, config.sta.password, sizeof(config.sta.password));
  Preferences store;
  return credentials.ssid[0] && store.begin("sim-network", false) &&
         store.putBytes("credentials", &credentials, sizeof(credentials)) == sizeof(credentials);
}

void onProvisioning(void *, esp_event_base_t, int32_t id, void *) {
  if (id == NETWORK_PROV_WIFI_CRED_FAIL) setupState = SetupState::Failed;
  if (id == NETWORK_PROV_WIFI_CRED_SUCCESS) setupState = SetupState::Connected;
  if (id == NETWORK_PROV_END) setupEnded = true;
}

void finishSetup(const char *message) {
  setupMessage = message;
  Serial.println(message);
  setupFinished = true;
  resultAt = millis();
}

void startProvisioning() {
  provisioning = true;
  snprintf(setupName, sizeof(setupName), "PROV_%.6s", deviceId + 6);
  snprintf(setupCode, sizeof(setupCode), "%08lx", static_cast<unsigned long>(esp_random()));

  WiFi.persistent(false);
  const network_prov_mgr_config_t manager{
    .scheme = network_prov_scheme_ble,
    .scheme_event_handler = NETWORK_PROV_EVENT_HANDLER_NONE,
    .app_event_handler = NETWORK_PROV_EVENT_HANDLER_NONE
  };
  if (!WiFi.STA.begin(false) || esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK ||
      !WiFi.STA.config() || network_prov_mgr_init(manager) != ESP_OK ||
      esp_event_handler_register(NETWORK_PROV_EVENT, ESP_EVENT_ANY_ID, onProvisioning, nullptr) != ESP_OK ||
      network_prov_mgr_start_provisioning(NETWORK_PROV_SECURITY_1, setupCode, setupName, nullptr) != ESP_OK) {
    finishSetup("Setup start failed");
    return;
  }
  setupStarted = millis();
  Serial.printf("Provisioning device %s, proof of possession %s\n", setupName, setupCode);
}

bool online() {
  return WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress();
}

void updateProvisioning(uint32_t now) {
  if (setupFinished) {
    // Allow the phone to receive its final result before restarting into beacon mode.
    if (now - resultAt >= 5000 && (!setupSaved || setupEnded || now - resultAt >= 15000)) {
      ESP.restart();
    }
    return;
  }
  if (setupState == SetupState::Connected && online()) {
    setupSaved = saveConnectedNetwork();
    finishSetup(setupSaved ? "Wi-Fi saved" : "Wi-Fi save failed");
  } else if (setupState == SetupState::Failed) {
    finishSetup("Wi-Fi join failed");
  } else if (now - setupStarted >= SetupTimeout) {
    finishSetup("Setup timed out");
  }
}

void updateAdvertisement() {
  if (!beacon) return;
  if (advertising && !beacon->stop()) return;

  const uint16_t temp = lroundf(temperature * 100);
  const uint16_t rh = lroundf(humidity * 100);
  const uint8_t payload[] = {0x40, 0x02, uint8_t(temp), uint8_t(temp >> 8),
                                   0x03, uint8_t(rh), uint8_t(rh >> 8)};
  BLEAdvertisementData data;
  data.setFlags(0x06);
  data.setServiceData(BLEUUID(uint16_t(0xfcd2)),
                      String(reinterpret_cast<const char *>(payload), sizeof(payload)));
  data.setName(deviceName);
  advertising = beacon->setAdvertisementData(data) && beacon->start();
}

void sendReading() {
  char utc[25] = "unsynced";
  if (sampledAt >= EarliestSyncedTime) {
    struct tm clock;
    gmtime_r(&sampledAt, &clock);
    strftime(utc, sizeof(utc), "%Y-%m-%dT%H:%M:%SZ", &clock);
  }
  String body = "device_name=" + deviceName + "\ndevice_id=" + String(deviceId);
  body += "\ntemperature_c=" + String(temperature, 2);
  body += "\nhumidity_pct=" + String(humidity, 2);
  body += "\ntime_utc=" + String(utc) + "\n";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain; charset=utf-8", body);
}

void drawLine(int y, int size, uint16_t color, const String &text) {
  lcd.setTextColor(color, RGB565_BLACK);
  lcd.setTextSize(size);
  lcd.setCursor(8, y);
  lcd.print(text);
  const int end = 8 + text.length() * 6 * size;
  if (end < lcd.width()) lcd.fillRect(end, y, lcd.width() - end, 8 * size, RGB565_BLACK);
}

void drawDisplay() {
  if (!lcdReady) return;
  if (provisioning) {
    drawLine(20, 2, RGB565_CYAN, "Wi-Fi setup");
    drawLine(60, 1, RGB565_WHITE, "ESP BLE Provisioning");
    drawLine(86, 2, RGB565_WHITE, setupName);
    drawLine(132, 1, RGB565_CYAN, "Proof of possession");
    drawLine(152, 2, RGB565_WHITE, setupCode);
    drawLine(210, 1, RGB565_WHITE, setupMessage);
    if (setupFinished) drawLine(230, 1, RGB565_WHITE, "Restarting shortly");
    return;
  }

  drawLine(18, 2, RGB565_CYAN, "Simulator");
  drawLine(66, 1, RGB565_CYAN, "TEMPERATURE (C)");
  drawLine(84, 3, RGB565_WHITE, String(temperature, 2));
  drawLine(132, 1, RGB565_CYAN, "HUMIDITY (% RH)");
  drawLine(150, 3, RGB565_WHITE, String(humidity, 2));
  drawLine(198, 1, RGB565_CYAN, "TIME (UTC)");
  char clockText[9] = "--:--:--";
  const time_t now = time(nullptr);
  struct tm clock;
  if (now >= EarliestSyncedTime && localtime_r(&now, &clock)) {
    strftime(clockText, sizeof(clockText), "%H:%M:%S", &clock);
  }
  drawLine(216, 2, RGB565_WHITE, clockText);
  drawLine(254, 1, RGB565_CYAN, "IPV4 ADDRESS");
  const String address = online() ? WiFi.localIP().toString() :
                         String(hasNetwork ? "Connecting to Wi-Fi" : "Wi-Fi unconfigured");
  drawLine(274, 1, RGB565_WHITE, address);
}

void startSimulator() {
  Credentials credentials{};
  const bool fromCard = readCard(credentials);
  hasNetwork = fromCard || loadSaved(credentials);
  if (hasNetwork) {
    Serial.println(fromCard ? "Using microSD Wi-Fi profile" : "Using iPhone-provisioned Wi-Fi profile");
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(credentials.ssid, credentials.password);
    server.on("/", HTTP_GET, sendReading);
    server.on("/reading", HTTP_GET, sendReading);
    server.begin();
  }

  BLEDevice::init(deviceName);
  beacon = BLEDevice::getAdvertising();
  if (beacon) {
    beacon->setScanResponse(false);
    beacon->setAdvertisementType(BLE_GAP_CONN_MODE_NON);
    beacon->setMinInterval(800);
    beacon->setMaxInterval(960);
    updateAdvertisement();
  }
}
}

void setup() {
  Serial.begin(115200);
  pinMode(Boot, INPUT_PULLUP);
  pinMode(SdCs, OUTPUT);
  digitalWrite(SdCs, HIGH);
  pinMode(Backlight, OUTPUT);
  digitalWrite(Backlight, LOW);

  uint8_t mac[6]{};
  esp_read_mac(mac, ESP_MAC_BT);
  snprintf(deviceId, sizeof(deviceId), "%02X%02X%02X%02X%02X%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  deviceName = String("Sim-") + (deviceId + 6);

  SPI.begin(SpiClock, SpiMiso, SpiMosi);
  lcdReady = lcd.begin(40000000);
  if (lcdReady) {
    lcd.fillScreen(RGB565_BLACK);
    drawLine(20, 2, RGB565_CYAN, "Simulator");
    drawLine(58, 1, RGB565_WHITE, "Press BOOT for Wi-Fi setup");
    analogWrite(Backlight, 128);
  }
  Serial.println("Press BOOT now for Wi-Fi setup");
  const uint32_t started = millis();
  while (millis() - started < 3000) {
    if (digitalRead(Boot) == LOW) {
      delay(25);
      if (digitalRead(Boot) == LOW) {
        startProvisioning();
        break;
      }
    }
    delay(5);
  }

  if (lcdReady) lcd.fillScreen(RGB565_BLACK);
  if (!provisioning) startSimulator();
  drawDisplay();
}

void loop() {
  const uint32_t now = millis();
  static uint32_t lastSample = now, lastDraw = now, lastRetry = now;
  static bool wasOnline = false;

  if (provisioning) {
    updateProvisioning(now);
  } else {
    const bool connected = online();
    if (connected && !wasOnline) {
      configTzTime(TimeZone, "pool.ntp.org");
      Serial.print("HTTP IPv4 address ");
      Serial.println(WiFi.localIP());
    }
    if (connected) {
      server.handleClient();
      lastRetry = now;
    } else if (hasNetwork && now - lastRetry >= 30000) {
      lastRetry = now;
      WiFi.reconnect();
    }
    wasOnline = connected;

    if (now - lastSample >= SampleInterval) {
      simulatedMs += now - lastSample;
      lastSample = now;
      // Use independent, smooth cycles around the two nominal readings.
      temperature = 21.0 + 2.1 * sin(TWO_PI * (simulatedMs % 720000) / 720000.0);
      humidity = 45.0 + 4.5 * sin(TWO_PI * (simulatedMs % 1020000) / 1020000.0);
      sampledAt = time(nullptr);
      updateAdvertisement();
    }
  }

  if (now - lastDraw >= 1000) {
    lastDraw = now;
    drawDisplay();
  }
  delay(5);
}
