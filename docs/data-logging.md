# Record readings to microSD

1. Insert a FAT16 or FAT32 microSD card and connect the sensor to a network that can reach its configured NTP server.
2. From the readings, advance to **System settings → Data logging**.
3. Set **Interval** between 10 and 120 minutes. The default is **60 minutes**.
4. Turn **Log to microSD** on. Check for **Last write OK**. Logging is off by default and the switch and interval are saved onboard.

The first row is written as soon as a valid sensor reading, a synchronized clock and a writable card are available. Later rows are spaced by the selected interval, measured from the last successful write. If a row is due and the card is unavailable or a write fails, the sensor retries after 30 seconds. If the clock or sensor is unavailable, it waits for a valid timestamp and reading. Missed rows are not backfilled. After a reboot, logging resumes with a new first row once the clock and sensor are ready. The clock continues running through a network outage while the board remains powered.

Power down before removing the card. The system log can write even when measurement logging is off. The status describes the last write attempt. Card removal may only be detected when the next row is due.

![LVGL simulator screenshots showing data logging in portrait and landscape](images/data-logging.png)


## CSV format

The firmware appends to **`readings.csv`** at the card root, including across restarts. It writes a header when the file is empty. Each row contains an ISO 8601 UTC timestamp, temperature in degrees Celsius, and relative humidity in percent. Measurements have two decimal places.

```csv
time_utc,temperature_c,humidity_pct
2026-11-30T10:00:00Z,22.60,47.10
2026-11-30T11:00:00Z,22.55,47.30
```

## Capacity of a 256 MB card

Using 256,000,000 nominal bytes and a typical 33-byte CSV row, a card holds about **7.76 million readings**, or **323,000 days** at one reading per hour (about **885 years**). With 35-byte rows, the estimate is about **7.31 million readings** or **305,000 days** (about **834 years**). Formatting and other files reduce usable space. These figures describe file capacity.

## System event log

The firmware appends meaningful events to **`system.log`** at the card root, independently of the measurement logging switch and interval.

- Boot and reset reason, including watchdog, panic, or brownout resets reported at the next boot.
- Network profile imports or changes, configuration failures, Wi-Fi connection or loss, and clock synchronization problems or recovery.
- Saved settings changes, sensor outages and recovery, and display, BLE, or storage failures.

There are no periodic heartbeat records or copies of measurement rows. Slider changes are grouped after adjustment, and recent duplicate events are suppressed. Passwords, identities and certificate contents are excluded.

Each line includes its UTC timestamp when available, uptime in milliseconds, severity and an event message. Boot events can have an `unsynced` timestamp.

```text
unsynced uptime_ms=41 INFO Firmware 1.2.0 booted, reset_reason=1
2026-11-30T10:00:04Z uptime_ms=6321 INFO UTC clock synchronized
2026-11-30T10:03:14Z uptime_ms=196321 WARN Wi-Fi disconnected
```

If the card is unavailable or a write fails, the firmware keeps up to 24 recent pending events in RAM and retries after 30 seconds. Once writing resumes, a diagnostic entry reports the interruption and any discarded events. Pending events are lost on power removal or reset. A failed write can leave a partial or duplicate line on retry.
