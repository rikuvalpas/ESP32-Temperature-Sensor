#pragma once

#include <stdint.h>

struct Reading;

constexpr int MinimumLogMinutes = 10;
constexpr int MaximumLogMinutes = 120;
constexpr int DefaultLogMinutes = 60;

void configureDataLog(bool enabled, int intervalMinutes);
void serviceDataLog(uint32_t now, const Reading &reading);
const char *dataLogStatus();
