#pragma once
#include <Arduino.h>
#include <time.h>

struct Reading {
  float temperature = 0;
  float humidity = 0;
  bool valid = false;
  time_t measuredAt = 0;
};

extern Reading reading;
extern String deviceName;
extern String deviceId;
extern const char *networkStatus;

void loadNetworkSettings();
void beginServices(bool wifiEnabled, bool syncAtBoot);
void setWifiEnabled(bool enabled);
bool wifiServicesEnabled();
const char *startupSyncStatus();
bool startupSyncInProgress();
void serviceConnections();
void sampleSensor();
void setBleEnabled(bool enabled);
bool pauseBleAfterPanic(bool panicReset);
bool setDisplayTimezone(int selection);
