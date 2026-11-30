#include "DataLog.h"
#include "Board.h"
#include "Services.h"
#include "SystemLog.h"

#include <SD.h>
#include <SPI.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace {
constexpr char MountPoint[] = "/sd";
constexpr char LogPath[] = "/sd/readings.csv";
constexpr char Header[] = "time_utc,temperature_c,humidity_pct\n";
constexpr uint32_t CardRetryMs = 30000;
constexpr uint32_t ReadingRetryMs = 5000;

bool enabled = false;
int interval = DefaultLogMinutes;
bool hasLogged = false;
uint32_t lastLog = 0;
uint32_t lastAttempt = 0;
uint32_t retryDelay = 0;
const char *status = "Logging off";
const char *storageIssue = nullptr;

void reportStorageIssue(const char *issue) {
  if (!storageIssue || strcmp(storageIssue, issue) != 0) {
    logSystemEvent(LogLevel::Warning, "Measurement log: %s", issue);
  }
  storageIssue = status = issue;
  retryDelay = CardRetryMs;
}

bool appendReading(const char *row, size_t length) {
  const int fd = open(LogPath, O_WRONLY | O_CREAT | O_APPEND, 0644);
  if (fd < 0) return false;
  struct stat info;
  bool ok = fstat(fd, &info) == 0;
  if (ok && info.st_size == 0) {
    ok = write(fd, Header, sizeof(Header) - 1) == sizeof(Header) - 1;
  }
  if (ok) ok = write(fd, row, length) == static_cast<ssize_t>(length) && fsync(fd) == 0;
  return close(fd) == 0 && ok;
}
}

void configureDataLog(bool active, int intervalMinutes) {
  if (enabled != active) {
    enabled = active;
    hasLogged = false;
    retryDelay = 0;
    storageIssue = nullptr;
    status = enabled ? "Starting log" : "Logging off";
  }
  interval = constrain(intervalMinutes, MinimumLogMinutes, MaximumLogMinutes);
}

void serviceDataLog(uint32_t now, const Reading &reading) {
  if (!enabled || (hasLogged && now - lastLog < uint32_t(interval) * 60000) ||
      now - lastAttempt < retryDelay) return;
  lastAttempt = now;
  retryDelay = ReadingRetryMs;

  const time_t seconds = time(nullptr);
  struct tm utc;
  if (seconds < 1704067200 || !gmtime_r(&seconds, &utc)) {
    status = "Waiting for NTP";
    return;
  }
  if (!reading.valid) {
    status = "Sensor unavailable";
    return;
  }

  char timestamp[25], row[64];
  if (!strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%SZ", &utc)) return;
  const int length = snprintf(row, sizeof(row), "%s,%.2f,%.2f\n",
                              timestamp, reading.temperature, reading.humidity);
  if (length <= 0 || size_t(length) >= sizeof(row)) return;

  if (!SD.begin(SdCs, SPI, 4000000, MountPoint)) {
    reportStorageIssue("microSD unavailable");
    return;
  }
  const bool written = appendReading(row, length);
  SD.end();
  if (!written) {
    reportStorageIssue("Log write failed");
    return;
  }

  lastLog = now;
  hasLogged = true;
  if (storageIssue) {
    logSystemEvent(LogLevel::Info, "Measurement log storage recovered");
    storageIssue = nullptr;
  }
  status = "Last write OK";
}

const char *dataLogStatus() { return status; }
