# User guide

![v1.4 LVGL simulator screenshots in portrait mode](images/screens-v1.4.png)

## Readings and controls

- **Temperature** shows degrees Celsius. **Humidity** shows relative humidity in percent. The SHT45 is sampled every five seconds.
- **Date & time** uses the configured time zone. After power-up, the clock shows its sync status until a valid time is available. Once synchronized, it keeps running through a Wi-Fi outage while the board has power.
- Tap a reading or clock screen, or select **Next screen**. The sequence is Temperature → Humidity → Date & time → System settings 1/2 → System settings 2/2 → Temperature.
- A green IP address indicates an active Wi-Fi connection. Amber text shows connection or setup status. Local readings and enabled BLE broadcasts can operate without Wi-Fi.

## System settings

**Next Screen** opens page 2 from page 1, then returns to Temperature from page 2.

![Two-page system settings layout](images/settings-navigation.svg)

### Page 1

| Setting | Controls and information |
| --- | --- |
| Screen Settings | **Auto dim** switches the backlight fully off and suspends LCD redraws after 15 seconds of inactivity. The first touch wakes the display without activating a control. Measurements, networking and enabled logging continue. **Brightness** adjusts normal brightness from 10% to 100%. Turn **Landscape** on for the horizontal layout and off for portrait. |
| Timezone Settings | Choose a display time zone such as **Athens / Helsinki**. Presets with daylight saving switch automatically. **Network profile** uses the `timezone` setting from `network.txt`, or UTC if absent. The time zone changes the display clock. HTTP timestamps, cloud readings and both logs stay in UTC. **Sync time at startup** allows brief Wi-Fi access at boot when regular Wi-Fi is off. |
| Data logging | Turn microSD CSV logging on or off and choose a 10–120 minute interval. Defaults to off and 60 minutes. See [microSD data logging](data-logging.md). |
| BLE Broadcast | **Broadcast** starts or stops BTHome v2 advertisements. If the previous boot panicked after the broadcast controller started, the firmware pauses broadcasts for the current boot. You can enable them again here. Temperature and humidity remain available on the screen and over HTTP. |

### Page 2

| Setting | Controls and information |
| --- | --- |
| Cloud Upload | Shows HTTPS upload status, profile source, interval, last success, and queue counts. Configure it with [telemetry.txt](cloud-telemetry.md). |
| Network Monitoring | **Wi-Fi** enables or disables regular Wi-Fi operation. The monitor shows link status, startup sync result, actual CPU clock, profile source, SSID, authentication, and DHCP or static mode. When connected, it shows address, subnet mask, gateway, DNS and signal strength. For a disconnected static profile, it shows configured addresses. Scroll to see all fields, especially in landscape. |
| Bluetooth Setup | Set up personal Wi-Fi with DHCP from an iPhone. The sensor restarts into a temporary setup session. [Bluetooth setup guide](bluetooth-setup.md) |
| Reset | Clears onboard data after confirmation. Use [factory reset](installation.md#factory-reset-the-onboard-data) for the touchscreen and BOOT procedures. |

The display, BLE and logging preferences save automatically shortly after adjustment. The default is portrait, 75% brightness, auto dim enabled and BLE broadcast enabled. **Back** returns from each settings page to the system menu.

![v1.4 LVGL simulator screenshots in landscape mode](images/landscape-v1.4.png)

## Run with Wi-Fi off

1. If you need the date and time after a power cycle, enable **System settings 1/2 → Timezone Settings → Sync time at startup**.
2. Go to **System settings 2/2 → Network Monitoring** and switch **Wi-Fi** off. The setting is saved immediately and the network profile stays onboard. Leave **BLE Broadcast** on to keep receiving readings wirelessly.
3. The CPU stays at 80 MHz in both Wi-Fi modes. **Network Monitoring** shows the actual CPU clock. Wi-Fi defaults to on and startup-only sync defaults to off.

At startup with regular Wi-Fi off and startup sync enabled, the sensor uses the saved profile and configured NTP servers. Wi-Fi shuts down after successful sync or after a shared 30-second connection and sync window. BLE broadcasting starts after that window ends. The attempt is skipped if no profile is available. HTTP and cloud uploads are paused while regular Wi-Fi is off, including during startup sync. A BLE provisioning session started from **Bluetooth Setup** can also use Wi-Fi to verify the new credentials.

Once synchronized, the device keeps time while powered, with possible drift over long offline periods. If startup sync times out and the clock is unset, timestamped CSV logging waits for a valid clock. The display and enabled BLE broadcasts still report readings. To sync again, turn regular Wi-Fi on or restart with startup sync enabled.

## Record and retrieve logs

In **System settings → Data logging**, choose an interval and turn on **Log to microSD** to record readings. The separate system event log is automatic whenever the card can be written. Power down before removing the card to read the files. [Logging controls, file formats and capacity](data-logging.md)

## Poll over HTTP

From a computer on the same LAN, replace the address below with the one displayed on the board.

```sh
curl --fail --silent --show-error http://192.168.1.50/reading
```

A successful request returns HTTP 200 and `text/plain`, with one `key=value` per line.

```text
device_name=Room-SHT45
device_id=0123456789AB
temperature_c=22.60
humidity_pct=47.10
time_utc=2026-11-28T16:24:07Z
```

The `device_id` is derived from the Bluetooth MAC. `time_utc` is the device clock at response time, or `unsynced` before NTP. The root endpoint `/` also returns this response. A failed sensor sample returns HTTP 503 with `error=sensor_unavailable`. Polling every five seconds matches the measurement update rate. HTTP is unauthenticated and intended for a trusted local network.

## Receive BLE readings

Scan with a BTHome v2-compatible receiver or inspect the packet with a BLE scanner. Look for the configured device name in the advertisement and use the address or name to distinguish devices. This is a non-connectable, unencrypted advertisement and works without Wi-Fi or pairing. The firmware refreshes the data every five seconds and stops advertising if the sensor reading becomes unavailable. Receivers may retain their last received value. [BTHome v2 format](https://bthome.io/format/)

| BLE field | Meaning |
| --- | --- |
| Complete local name | Name configured on the microSD card |
| Service data UUID `0xFCD2`, device information `0x40` | BTHome v2, periodic and unencrypted |
| Object `0x02` | Temperature, signed little-endian 16-bit integer × 0.01 °C |
| Object `0x03` | Relative humidity, unsigned little-endian 16-bit integer × 0.01% |

## Send readings to a cloud server

Use **System settings page 2 → Cloud Upload** to monitor outbound HTTPS telemetry. The [cloud telemetry guide](cloud-telemetry.md) covers provisioning, authentication and the receiver contract.

## Change Wi-Fi settings or reset the sensor

Use [Bluetooth setup](bluetooth-setup.md) to switch to another personal Wi-Fi network with DHCP. Use [microSD provisioning](network-configuration.md) to change the network profile, device name, time zone or NTP server. The [factory reset](installation.md#factory-reset-the-onboard-data) clears profiles and preferences from onboard flash.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Sensor unavailable | Verify VIN, common ground, SDA and SCL. The SHT45 should respond at I²C address `0x44`. |
| microSD unavailable or missing network.txt | Check FAT16 or FAT32 formatting, card seating, and the filename at the root of the card. |
| Invalid network.txt | Check spelling, static IPv4 settings, and the device name length. Restart after edits. |
| Wi-Fi connecting | Check the 2.4 GHz network and password. For a static IP, check the subnet and ensure the address is unused. |
| Waiting for NTP | Check the gateway, DNS and whether the configured NTP server is reachable on UDP port 123. |
| HTTP timeout | Check that regular Wi-Fi is enabled. Verify the displayed IP, LAN client isolation and reachability from the poller. |
| Log write failed | Check the card is writable and has free space. Power down before reseating it. |
| No BLE readings | Check that Broadcast is enabled, then move the receiver closer and check for a valid reading on the display. Look for service data UUID `0xFCD2` in the scan. |
