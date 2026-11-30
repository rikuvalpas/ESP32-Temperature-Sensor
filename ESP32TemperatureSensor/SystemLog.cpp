#include "SystemLog.h"
#include "Board.h"

#include <SD.h>
#include <SPI.h>
#include <fcntl.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>

namespace {
constexpr size_t Capacity = 24;
constexpr uint32_t RetryMs = 30000;
constexpr uint32_t FlushIntervalMs = 2000;
constexpr uint32_t RepeatWindowMs = 60000;

struct Event {
  time_t time;
  uint32_t uptime;
  LogLevel level;
  char message[144];
};

// Events are queued and flushed on the Arduino loop task only.
Event events[Capacity];
size_t head = 0;
size_t used = 0;
uint32_t dropped = 0;
uint32_t lastAttempt = 0;
uint32_t interval = 0;
bool sdFailed = false;

struct RecentEvent {
  uint32_t fingerprint;
  uint32_t uptime;
};
RecentEvent recent[12]{};
size_t recentCount = 0;
size_t recentNext = 0;

bool isRepeated(const Event &event) {
  uint32_t fingerprint = 2166136261u ^ static_cast<uint32_t>(event.level);
  for (const unsigned char *c = reinterpret_cast<const unsigned char *>(event.message); *c; ++c) {
    fingerprint = (fingerprint ^ *c) * 16777619u;
  }
  for (size_t i = 0; i < recentCount; ++i) {
    if (recent[i].fingerprint == fingerprint && event.uptime - recent[i].uptime < RepeatWindowMs) return true;
  }
  recent[recentNext] = {fingerprint, event.uptime};
  recentNext = (recentNext + 1) % (sizeof(recent) / sizeof(recent[0]));
  if (recentCount < sizeof(recent) / sizeof(recent[0])) ++recentCount;
  return false;
}

const char *levelName(LogLevel level) {
  switch (level) {
    case LogLevel::Warning: return "WARN";
    case LogLevel::Error: return "ERROR";
    default: return "INFO";
  }
}

bool writeLine(int fd, const Event &event) {
  char timestamp[25] = "unsynced";
  struct tm utc;
  if (event.time >= 1704067200 && gmtime_r(&event.time, &utc)) {
    strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%SZ", &utc);
  }
  char line[208];
  const int length = snprintf(line, sizeof(line), "%s uptime_ms=%lu %s %s\n",
                              timestamp, static_cast<unsigned long>(event.uptime),
                              levelName(event.level), event.message);
  return length > 0 && size_t(length) < sizeof(line) &&
         write(fd, line, length) == length;
}

bool writeBatch() {
  const int fd = open("/sd/system.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
  if (fd < 0) return false;

  bool ok = true;
  for (size_t i = 0; ok && i < used; ++i) {
    ok = writeLine(fd, events[(head + i) % Capacity]);
  }
  if (ok && (dropped || sdFailed)) {
    Event warning{time(nullptr), millis(), LogLevel::Warning, {}};
    snprintf(warning.message, sizeof(warning.message),
             "System log resumed: SD write interruption=%s, buffered events dropped=%lu",
             sdFailed ? "yes" : "no", static_cast<unsigned long>(dropped));
    ok = writeLine(fd, warning);
  }
  if (ok) ok = fsync(fd) == 0;
  return close(fd) == 0 && ok;
}
}

void logSystemEvent(LogLevel level, const char *format, ...) {
  Event event{time(nullptr), millis(), level, {}};
  va_list args;
  va_start(args, format);
  vsnprintf(event.message, sizeof(event.message), format, args);
  va_end(args);
  if (isRepeated(event)) return;
  if (used == Capacity) {
    head = (head + 1) % Capacity;
    --used;
    ++dropped;
  }
  events[(head + used) % Capacity] = event;
  ++used;
}

void serviceSystemLog(uint32_t now) {
  if (!used || now - lastAttempt < interval) return;
  lastAttempt = now;
  interval = RetryMs;
  if (!SD.begin(SdCs, SPI, 4000000, "/sd")) {
    sdFailed = true;
    return;
  }
  const bool written = writeBatch();
  SD.end();
  if (!written) {
    sdFailed = true;
    return;
  }
  head = used = 0;
  dropped = 0;
  sdFailed = false;
  interval = FlushIntervalMs;
}
