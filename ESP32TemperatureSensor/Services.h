#pragma once
#include <Arduino.h>

struct Reading {
  float temperature = 0;
  float humidity = 0;
  bool valid = false;
};

extern Reading reading;
extern String deviceName;
extern const char *networkStatus;

void loadNetworkSettings();
void beginServices();
void serviceConnections();
void sampleSensor();
void setBleEnabled(bool enabled);
