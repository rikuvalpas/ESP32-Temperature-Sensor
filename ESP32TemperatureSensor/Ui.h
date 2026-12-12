#pragma once

#include <lvgl.h>
#include "DataLog.h"

enum class Page { Temperature, Humidity, Clock, System, Screen, Ble, Network, Logging, Telemetry, BluetoothSetup, Reset, System2, Timezone };
enum class Action { Navigate, Dim, Brightness, Landscape, Ble, Logging, LogInterval, StartBluetooth, CancelBluetooth, FactoryReset, Timezone, Wifi, StartupSync };

struct UiState {
  const char *indicator = "";
  const char *device = "";
  const char *value = "";
  const char *detail = "";
  const char *network = "";
  const char *logStatus = "";
  const char *telemetry = "";
  const char *bluetoothSetup = "";
  const char *resetStatus = "";
  bool provisioning = false;
  bool online = false;
  bool dim = true;
  bool landscape = false;
  bool ble = true;
  bool blePaused = false;
  bool wifi = true;
  bool syncAtBoot = false;
  bool logging = false;
  int brightness = 75;
  int logMinutes = DefaultLogMinutes;
  int timezone = 0;
  const char *timezoneStatus = "";
};

using UiAction = void (*)(Action, int);
void buildUi(Page page, const UiState &state, UiAction action);
void refreshUi(const UiState &state);
