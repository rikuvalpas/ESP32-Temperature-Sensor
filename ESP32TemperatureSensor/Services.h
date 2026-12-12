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
void beginServices();
void serviceConnections();
void sampleSensor();
void setBleEnabled(bool enabled);
bool setDisplayTimezone(int selection);
