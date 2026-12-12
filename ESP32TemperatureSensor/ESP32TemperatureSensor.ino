#include "Board.h"
#include "BluetoothSetup.h"
#include "DataLog.h"
#include "FactoryReset.h"
#include "NetworkConfig.h"
#include "Services.h"
#include "SystemLog.h"
#include "Telemetry.h"
#include "TimeZones.h"
#include "Ui.h"

#include <Preferences.h>
#include <WiFi.h>
#include <esp32-hal-cpu.h>
#include <esp_system.h>
#include <time.h>

namespace {
constexpr uint32_t DimAfterMs = 15000;
constexpr uint32_t SampleEveryMs = 5000;
constexpr uint32_t CpuFrequencyMhz = 80;
constexpr int MinimumBrightness = 10;
constexpr const char *Version = "1.6.0";

Preferences preferences;
bool preferencesReady = false;
int timezoneSelection = 0;
const char *timezoneStatus = "Choose the display time zone";
bool displayReady = false;
bool provisioning = false;
bool restartForSetup = false;
bool restartForReset = false;
const char *resetStatus = "Erase onboard settings\nand data?\nFirmware and microSD stay.";
bool autoDim = true;
bool landscape = false;
bool bleEnabled = true;
bool blePausedAfterPanic = false;
bool wifiEnabled = true;
bool syncAtBoot = false;
bool wifiChangePending = false;
bool telemetryStarted = false;
bool loggingEnabled = false;
int logMinutes = DefaultLogMinutes;
bool dimmed = false;
bool wakePending = false;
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
      wakePending = true;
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
  summary += String("\nStartup sync: ") + startupSyncStatus();
  summary += "\nCPU: " + String(getCpuFrequencyMhz()) + " MHz";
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
      if (blePausedAfterPanic) rebuild = true;
      blePausedAfterPanic = false;
      setBleEnabled(bleEnabled = newValue);
      break;
    case Action::Wifi:
      wifiEnabled = newValue;
      wifiChangePending = true;
      if (!preferencesReady || !preferences.putBool("wifi-enabled", wifiEnabled)) {
        logSystemEvent(LogLevel::Warning, "Could not save Wi-Fi setting");
      }
      return;
    case Action::StartupSync:
      syncAtBoot = newValue;
      if (!preferencesReady || !preferences.putBool("sync-at-boot", syncAtBoot)) {
        logSystemEvent(LogLevel::Warning, "Could not save startup time sync setting");
      }
      return;
    case Action::Logging:
      loggingEnabled = newValue;
      configureDataLog(loggingEnabled, logMinutes);
      break;
    case Action::LogInterval:
      logMinutes = newValue;
      configureDataLog(loggingEnabled, logMinutes);
      break;
    case Action::StartBluetooth:
      restartForSetup = requestBluetoothSetup();
      return;
    case Action::CancelBluetooth:
      cancelBluetoothSetup();
      return;
    case Action::FactoryReset:
      restartForReset = requestFactoryReset();
      if (!restartForReset) {
        resetStatus = "Could not schedule erase";
        logSystemEvent(LogLevel::Error, "Factory reset request could not be saved");
      }
      return;
    case Action::Timezone:
      if (!setDisplayTimezone(newValue)) {
        timezoneStatus = "Could not apply time zone";
        rebuild = true;
        return;
      }
      timezoneSelection = newValue;
      if (preferencesReady && preferences.putUChar("time-zone", timezoneSelection)) {
        timezoneStatus = "Time zone saved";
        logSystemEvent(LogLevel::Info, "Display time zone set to %s", TimeZones[timezoneSelection].label);
      } else {
        timezoneStatus = "Applied for this boot";
        logSystemEvent(LogLevel::Warning, "Display time zone could not be saved");
      }
      return;
  }
  changedAt = millis();
  savePending = true;
}

void updateUi(bool full) {
  UiState state;
  state.timezone = timezoneSelection;
  state.timezoneStatus = timezoneStatus;
  const IPAddress ip = WiFi.localIP();
  state.online = !provisioning && wifiServicesEnabled() && WiFi.status() == WL_CONNECTED && ip != IPAddress();
  const String indicator = state.online ? String(LV_SYMBOL_WIFI " ") + ip.toString() :
                           String(provisioning ? "Setup mode" : networkStatus);
  state.indicator = indicator.c_str();
  state.device = deviceName.c_str();
  state.dim = autoDim;
  state.landscape = landscape;
  state.brightness = brightness;
  state.ble = bleEnabled && !blePausedAfterPanic;
  state.blePaused = blePausedAfterPanic;
  state.wifi = wifiEnabled;
  state.syncAtBoot = syncAtBoot;
  state.logging = loggingEnabled;
  state.logMinutes = logMinutes;
  state.logStatus = dataLogStatus();
  state.bluetoothSetup = bluetoothSetupText();
  state.provisioning = provisioning;
  state.resetStatus = resetStatus;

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
      state.detail = wifiEnabled || startupSyncInProgress() ?
                     "Waiting for NTP" : "Clock not synchronized";
    }
  }
  const String summary = currentPage == Page::Network ? monitorText(state.online) : String();
  state.network = summary.c_str();
  char telemetry[224];
  if (currentPage == Page::Telemetry) {
    telemetryStatus(telemetry, sizeof(telemetry));
    state.telemetry = telemetry;
  }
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
  const esp_reset_reason_t reason = esp_reset_reason();
  blePausedAfterPanic = pauseBleAfterPanic(reason == ESP_RST_PANIC);
  if (blePausedAfterPanic) {
    Serial.println("BLE broadcast paused after panic; re-enable in BLE Broadcast settings");
    logSystemEvent(LogLevel::Warning, "BLE broadcast paused after panic");
  }
  logSystemEvent(reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT ||
                         reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT ||
                         reason == ESP_RST_BROWNOUT ? LogLevel::Warning : LogLevel::Info,
                 "Firmware %s booted, reset_reason=%d", Version, int(reason));
  if (!clockReady) Serial.println("Could not select 80 MHz CPU clock");
  if (!clockReady) logSystemEvent(LogLevel::Error, "Could not select 80 MHz CPU clock");
  Serial.printf("CPU clock: %lu MHz\n", static_cast<unsigned long>(getCpuFrequencyMhz()));
  beginBoardBus();
  beginTouch();
  displayReady = beginDisplay(touchRead);
  checkFactoryReset(displayReady);
  loadNetworkSettings();
  loadTelemetryProfile();
  preferencesReady = preferences.begin("display", false);
  if (preferencesReady) {
    brightness = constrain(int(preferences.getUChar("brightness", 75)), MinimumBrightness, 100);
    autoDim = preferences.getBool("auto-dim", true);
    landscape = preferences.getBool("landscape", false);
    bleEnabled = preferences.getBool("ble", true);
    wifiEnabled = preferences.getBool("wifi-enabled", true);
    syncAtBoot = preferences.getBool("sync-at-boot", false);
    loggingEnabled = preferences.getBool("logging", false);
    logMinutes = constrain(int(preferences.getUChar("log-minutes", DefaultLogMinutes)),
                           MinimumLogMinutes, MaximumLogMinutes);
    const int savedTimezone = preferences.getUChar("time-zone", 0);
    if (savedTimezone < TimeZoneCount) timezoneSelection = savedTimezone;
  } else logSystemEvent(LogLevel::Error, "Settings storage unavailable");
  if (!setDisplayTimezone(timezoneSelection)) {
    logSystemEvent(LogLevel::Warning, "Display time zone could not be applied at startup");
  }
  configureDataLog(loggingEnabled, logMinutes);
  if (displayReady) {
    provisioning = consumeBluetoothSetupRequest();
    if (provisioning) {
      currentPage = requestedPage = Page::BluetoothSetup;
      beginBluetoothSetup();
    }
    setDisplayLandscape(landscape);
    updateUi(true);
    setBacklight(brightness);
  } else {
    Serial.println("LCD initialization failed");
    logSystemEvent(LogLevel::Error, "LCD initialization failed");
  }
  if (provisioning) return;
  setBleEnabled(bleEnabled && !blePausedAfterPanic);
  beginServices(wifiEnabled, syncAtBoot);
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
    if (wakePending) {
      lastRefresh = millis();
      updateUi(false);
      suspendDisplayRefresh(false);
      lv_refr_now(nullptr);
      setBacklight(brightness);
      wakePending = false;
    }
  }
  const uint32_t now = millis();
  if (restartForReset) ESP.restart();
  if (restartForSetup && !savePending) ESP.restart();
  if (provisioning) {
    serviceBluetoothSetup();
    serviceSystemLog(now);
    if (now - lastRefresh >= 250) {
      lastRefresh = now;
      updateUi(false);
    }
    delay(5);
    return;
  }
  if (displayReady && autoDim && !dimmed && now - lastTouch >= DimAfterMs) {
    dimmed = true;
    setBacklight(0);
    suspendDisplayRefresh(true);
  }
  if (savePending && now - changedAt >= 1000 && now - lastTouch >= 250) {
    bool saved = preferencesReady;
    if (preferencesReady) {
      saved &= preferences.putUChar("brightness", brightness) != 0;
      saved &= preferences.putBool("auto-dim", autoDim) != 0;
      saved &= preferences.putBool("landscape", landscape) != 0;
      saved &= preferences.putBool("ble", bleEnabled) != 0;
      saved &= preferences.putBool("logging", loggingEnabled) != 0;
      saved &= preferences.putUChar("log-minutes", logMinutes) != 0;
    }
    logSystemEvent(saved ? LogLevel::Info : LogLevel::Error,
                   "Settings %s: brightness=%d auto_dim=%d landscape=%d ble=%d logging=%d interval_min=%d",
                   saved ? "saved" : "applied but save failed", brightness, autoDim, landscape,
                   bleEnabled, loggingEnabled, logMinutes);
    savePending = false;
  }
  if (now - lastSample >= SampleEveryMs) {
    lastSample = now;
    sampleSensor();
  }
  if (wifiChangePending) {
    wifiChangePending = false;
    setWifiEnabled(wifiEnabled);
    logSystemEvent(LogLevel::Info, "Wi-Fi switched %s in settings", wifiEnabled ? "on" : "off");
  }
  serviceConnections();
  if (!telemetryStarted && wifiServicesEnabled()) {
    telemetryStarted = true;
    beginTelemetry();
  }
  serviceDataLog(now, reading);
  serviceTelemetry(now, reading);
  serviceSystemLog(millis());
  if (displayReady && !dimmed && now - lastRefresh >= 250) {
    lastRefresh = now;
    updateUi(false);
  }
  delay(5);
}
