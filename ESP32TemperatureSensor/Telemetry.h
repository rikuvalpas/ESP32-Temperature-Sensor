#pragma once
#include <stdint.h>

struct Reading;

void loadTelemetryProfile();
void beginTelemetry();
void serviceTelemetry(uint32_t now, const Reading &reading);
void telemetryStatus(char *buffer, unsigned size);
