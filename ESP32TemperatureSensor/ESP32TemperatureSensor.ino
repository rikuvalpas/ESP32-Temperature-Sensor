#include "Board.h"
#include "NetworkConfig.h"
#include "Services.h"
#include "Ui.h"

#include <Preferences.h>
#include <WiFi.h>
#include <esp32-hal-cpu.h>
#include <time.h>

namespace {
constexpr uint32_t DimAfterMs = 15000;
constexpr uint32_t SampleEveryMs = 5000;
constexpr uint32_t CpuFrequencyMhz = 80;
constexpr int MinimumBrightness = 10;
constexpr const char *Version = "1.1.1";

Preferences preferences;
bool preferencesReady = false;
bool displayReady = false;
bool autoDim = true;
bool landscape = false;
bool bleEnabled = true;
bool dimmed = false;
bool wakeTouch = false;
bool touched = false;
bool savePending = false;
bool rebuild = false;
int brightness = 75;
uint32_t lastTouch = 0;
uint32_t lastSample = 0;
uint32_t lastRefresh = 0;
uint32_t changedAt = 0;
Page currentPage = Page::Temperature;
Page requestedPage = Page::Temperature;

void touchRead(lv_indev_t *, lv_indev_data_t *data) {
  lv_point_t point;
  touched = readTouch(point);
  if (!touched) wakeTouch = false;
  if (touched) {
    lastTouch = millis();
    if (dimmed) {
      dimmed = false;
      setBacklight(brightness);
      wakeTouch = true;
    }
  }
  if (touched && !wakeTouch) {
    data->point = point;
    data->state = LV_INDEV_STATE_PRESSED;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

const char *authLabel() {
  switch (network.auth) {
    case WifiAuth::Peap: return "PEAP";
    case WifiAuth::Ttls: return "EAP-TTLS";
    case WifiAuth::Tls: return "EAP-TLS";
    default: return "Personal / open";
  }
}

String monitorText(bool online) {
  String summary = String("Link: ") + (online ? "Connected" : networkStatus) + "\nProfile: " + configSource;
  if (configNotice[0]) summary += String("\n") + configNotice;
  if (network.ssid.isEmpty()) return summary;
  summary += "\nSSID: " + network.ssid;
  summary += String("\nAuth: ") + authLabel();
  const bool dhcp = network.ip == IPAddress();
  summary += dhcp ? "\nMode: DHCP" : "\nMode: Static IPv4";
  if (!online && dhcp) return summary;
  if (!online) summary += "\nConfigured values";
  summary += "\nIP: " + (online ? WiFi.localIP() : network.ip).toString();
  summary += "\nMask: " + (online ? WiFi.subnetMask() : network.subnet).toString();
  summary += "\nGateway: " + (online ? WiFi.gatewayIP() : network.gateway).toString();
  summary += "\nDNS 1: " + (online ? WiFi.dnsIP(0) : network.dns1).toString();
  const IPAddress secondaryDns = online ? WiFi.dnsIP(1) : network.dns2;
  if (secondaryDns != IPAddress()) summary += "\nDNS 2: " + secondaryDns.toString();
  if (online) summary += "\nSignal: " + String(WiFi.RSSI()) + " dBm";
  return summary;
}

void handleAction(Action action, int newValue) {
  switch (action) {
    case Action::Navigate:
      requestedPage = static_cast<Page>(newValue);
      rebuild = true;
      return;
    case Action::Dim:
      autoDim = newValue;
      break;
    case Action::Brightness:
      brightness = newValue;
      setBacklight(brightness);
      break;
    case Action::Landscape:
      landscape = newValue;
      rebuild = true;
      wakeTouch = touched;
      break;
    case Action::Ble:
      setBleEnabled(bleEnabled = newValue);
      break;
  }
  changedAt = millis();
  savePending = preferencesReady;
}

void updateUi(bool full) {
  UiState state;
  const IPAddress ip = WiFi.localIP();
  state.online = WiFi.status() == WL_CONNECTED && ip != IPAddress();
  const String indicator = state.online ? String(LV_SYMBOL_WIFI " ") + ip.toString() : String(networkStatus);
  state.indicator = indicator.c_str();
  state.device = deviceName.c_str();
  state.dim = autoDim;
  state.landscape = landscape;
  state.brightness = brightness;
  state.ble = bleEnabled;

  char value[32], date[16];
  if (currentPage == Page::Temperature || currentPage == Page::Humidity) {
    const bool temperature = currentPage == Page::Temperature;
    if (reading.valid) {
      snprintf(value, sizeof(value), "%.1f", temperature ? reading.temperature : reading.humidity);
      state.value = value;
      state.detail = temperature ? "Degrees Celsius" : "Relative humidity (%)";
    } else {
      state.value = "--";
      state.detail = "Sensor unavailable";
    }
  } else if (currentPage == Page::Clock) {
    const time_t now = time(nullptr);
    struct tm local;
    if (now >= 1704067200 && localtime_r(&now, &local)) {
      strftime(value, sizeof(value), "%H:%M:%S", &local);
      strftime(date, sizeof(date), "%Y-%m-%d", &local);
      state.value = value;
      state.detail = date;
    } else {
      state.value = "--:--:--";
      state.detail = "Waiting for NTP";
    }
  }
  const String summary = currentPage == Page::Network ? monitorText(state.online) : String();
  state.network = summary.c_str();
  if (full) buildUi(currentPage, state, handleAction);
  else refreshUi(state);
}
}

void setup() {
  // Set the clock before initializing peripherals or either radio.
  const bool clockReady = getCpuFrequencyMhz() == CpuFrequencyMhz ||
                          setCpuFrequencyMhz(CpuFrequencyMhz);
  Serial.begin(115200);
  Serial.printf("ESP32 Temperature Sensor %s\n", Version);
  if (!clockReady) Serial.println("Could not select 80 MHz CPU clock");
  Serial.printf("CPU clock: %lu MHz\n", static_cast<unsigned long>(getCpuFrequencyMhz()));
  beginBoardBus();
  loadNetworkSettings();
  beginTouch();
  preferencesReady = preferences.begin("display", false);
  if (preferencesReady) {
    brightness = constrain(int(preferences.getUChar("brightness", 75)), MinimumBrightness, 100);
    autoDim = preferences.getBool("auto-dim", true);
    landscape = preferences.getBool("landscape", false);
    bleEnabled = preferences.getBool("ble", true);
  }
  displayReady = beginDisplay(touchRead);
  if (displayReady) {
    setDisplayLandscape(landscape);
    updateUi(true);
    setBacklight(brightness);
  } else {
    Serial.println("LCD initialization failed");
  }
  setBleEnabled(bleEnabled);
  beginServices();
  sampleSensor();
  lastSample = lastTouch = millis();
}

void loop() {
  if (displayReady) {
    lv_timer_handler();
    if (rebuild) {
      rebuild = false;
      currentPage = requestedPage;
      setDisplayLandscape(landscape);
      updateUi(true);
    }
  }
  const uint32_t now = millis();
  if (displayReady && autoDim && !dimmed && now - lastTouch >= DimAfterMs) {
    dimmed = true;
    setBacklight(brightness, true);
  }
  if (savePending && now - changedAt >= 1000 && now - lastTouch >= 250) {
    preferences.putUChar("brightness", brightness);
    preferences.putBool("auto-dim", autoDim);
    preferences.putBool("landscape", landscape);
    preferences.putBool("ble", bleEnabled);
    savePending = false;
  }
  if (now - lastSample >= SampleEveryMs) {
    lastSample = now;
    sampleSensor();
  }
  serviceConnections();
  if (displayReady && now - lastRefresh >= 250) {
    lastRefresh = now;
    updateUi(false);
  }
  delay(5);
}
