#pragma once

#include <stdint.h>

enum class LogLevel { Info, Warning, Error };

void logSystemEvent(LogLevel level, const char *format, ...) __attribute__((format(printf, 2, 3)));
void serviceSystemLog(uint32_t now);
