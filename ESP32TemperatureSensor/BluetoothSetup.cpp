#include "BluetoothSetup.h"
#include "NetworkConfig.h"
#include "Services.h"
#include "SystemLog.h"

#include <Preferences.h>
#include <WiFi.h>
#include <atomic>
#include <esp_random.h>
#include <esp_wifi.h>
#include <network_provisioning/manager.h>
#include <network_provisioning/scheme_ble.h>

namespace {
constexpr uint32_t SetupTimeoutMs = 180000;
constexpr uint32_t ResultDisplayMs = 6000;
enum class SetupEvent { Waiting, Connecting, Failed, Connected };
std::atomic<SetupEvent> event{SetupEvent::Waiting};
char serviceName[20];
char code[13];
char instructions[96];
uint32_t startedAt;
uint32_t finishedAt;
bool active = false;
bool finished = false;
const char *message = "Use ESP BLE Provisioning\nPersonal Wi-Fi and DHCP";

void onProvisioning(void *, esp_event_base_t, int32_t id, void *) {
  if (id == NETWORK_PROV_WIFI_CRED_RECV) event = SetupEvent::Connecting;
  else if (id == NETWORK_PROV_WIFI_CRED_FAIL) event = SetupEvent::Failed;
  else if (id == NETWORK_PROV_WIFI_CRED_SUCCESS) event = SetupEvent::Connected;
}

void finish(const char *text, LogLevel level, const char *diagnostic) {
  message = text;
  finished = true;
  finishedAt = millis();
  logSystemEvent(level, "%s", diagnostic);
}

bool saveVerifiedCredentials() {
  wifi_config_t candidate{};
  if (esp_wifi_get_config(WIFI_IF_STA, &candidate) != ESP_OK) return false;
  const char *ssid = reinterpret_cast<const char *>(candidate.sta.ssid);
  const char *password = reinterpret_cast<const char *>(candidate.sta.password);
  return saveBluetoothNetwork(String(ssid, strnlen(ssid, sizeof(candidate.sta.ssid))),
                              String(password, strnlen(password, sizeof(candidate.sta.password))));
}
}

bool requestBluetoothSetup() {
  if (strcmp(configSource, "microSD") == 0) {
    message = "Power off and remove\nnetwork.txt first";
    return false;
  }
  Preferences storage;
  if (!storage.begin("ble-setup", false) || !storage.putBool("next-boot", true)) {
    message = "Setup could not start";
    logSystemEvent(LogLevel::Error, "Bluetooth setup request could not be saved");
    return false;
  }
  return true;
}

bool consumeBluetoothSetupRequest() {
  Preferences storage;
  return storage.begin("ble-setup", false) && storage.getBool("next-boot", false) &&
         storage.remove("next-boot") && strcmp(configSource, "microSD") != 0;
}

void beginBluetoothSetup() {
  WiFi.persistent(false);
  if (!WiFi.STA.begin(false) || esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK ||
      !WiFi.STA.config()) {
    finish("Wi-Fi setup failed", LogLevel::Error, "Bluetooth setup Wi-Fi initialization failed");
    return;
  }

  const network_prov_mgr_config_t config{
    .scheme = network_prov_scheme_ble,
    .scheme_event_handler = NETWORK_PROV_EVENT_HANDLER_NONE,
    .app_event_handler = NETWORK_PROV_EVENT_HANDLER_NONE
  };
  if (network_prov_mgr_init(config) != ESP_OK ||
      esp_event_handler_register(NETWORK_PROV_EVENT, ESP_EVENT_ANY_ID, onProvisioning, nullptr) != ESP_OK) {
    finish("Bluetooth setup failed", LogLevel::Error, "Bluetooth provisioning initialization failed");
    return;
  }
  const String suffix = deviceId.substring(6);
  snprintf(serviceName, sizeof(serviceName), "PROV_%s", suffix.c_str());
  snprintf(code, sizeof(code), "%08lx%04lx", static_cast<unsigned long>(esp_random()),
           static_cast<unsigned long>(esp_random() & 0xffff));
  if (network_prov_mgr_start_provisioning(NETWORK_PROV_SECURITY_1, code, serviceName, nullptr) != ESP_OK) {
    finish("Bluetooth setup failed", LogLevel::Error, "Bluetooth provisioning could not start");
    return;
  }
  snprintf(instructions, sizeof(instructions), "%s\nSetup code: %s", serviceName, code);
  message = instructions;
  startedAt = millis();
  active = true;
  logSystemEvent(LogLevel::Info, "Bluetooth Wi-Fi setup started");
}

void serviceBluetoothSetup() {
  if (finished) {
    if (millis() - finishedAt >= ResultDisplayMs) ESP.restart();
    return;
  }
  if (!active) return;
  if (millis() - startedAt >= SetupTimeoutMs) {
    network_prov_mgr_stop_provisioning();
    finish("Setup timed out", LogLevel::Warning, "Bluetooth setup timed out; previous profile retained");
    return;
  }
  switch (event.load()) {
    case SetupEvent::Connecting:
      snprintf(instructions, sizeof(instructions), "Testing Wi-Fi and DHCP");
      message = instructions;
      break;
    case SetupEvent::Connected:
      if (WiFi.localIP() == IPAddress()) break;
      if (saveVerifiedCredentials()) {
        finish("Wi-Fi saved. Restarting", LogLevel::Info, "Bluetooth Wi-Fi profile verified and saved");
      } else {
        finish("Could not save Wi-Fi", LogLevel::Error, "Bluetooth Wi-Fi profile save failed");
      }
      break;
    case SetupEvent::Failed:
      finish("Could not join Wi-Fi", LogLevel::Warning, "Bluetooth setup connection failed; previous profile retained");
      break;
    case SetupEvent::Waiting:
      break;
  }
}

void cancelBluetoothSetup() {
  if (finished) return;
  if (active) network_prov_mgr_stop_provisioning();
  finish("Setup cancelled", LogLevel::Info, "Bluetooth setup cancelled");
}

const char *bluetoothSetupText() { return message; }
