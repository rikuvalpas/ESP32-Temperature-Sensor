# User guide

![Four example screens showing the IP indicator, readings, clock and settings](images/screens.svg)

## Readings and controls

- **Temperature** shows degrees Celsius. **Humidity** shows relative humidity in percent. The SHT45 is sampled every five seconds.
- **Date & time** uses the configured time zone. After power-up, the clock shows **Waiting for NTP** until it synchronizes. Once synchronized, it keeps running through a Wi-Fi outage while the board has power.
- Tap a reading or clock screen, or tap **Next screen**, to advance. On **Settings**, use **Next screen** to return to Temperature.
- On **Settings**, use the switch to turn automatic dimming on or off. The slider sets normal brightness from 10% to 100%. With dimming enabled, the backlight drops to one-fifth of normal brightness after 15 seconds without touch. The first tap restores brightness. The next tap operates the screen. Settings are saved automatically shortly after adjustment.
- The green IP address on each page indicates a Wi-Fi connection. An amber message indicates that the board is connecting or reports a microSD or configuration problem. The local sensor screens and BLE can operate without Wi-Fi.

## Change Wi-Fi or clock settings

Edit `network.txt` at the root of the microSD card, reinsert the card, and restart the board. The [network configuration reference](network-configuration.md) covers credentials, DHCP, static IPv4, the device name, time zone and NTP server.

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

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Sensor unavailable | Verify VIN, common ground, SDA and SCL. The SHT45 should respond at I²C address `0x44`. |
| microSD unavailable or missing network.txt | Check FAT32 formatting, card seating, and the filename at the root of the card. |
| Invalid network.txt | Check spelling, static IPv4 settings, and the device name length. Restart after edits. |
| Wi-Fi connecting | Check the 2.4 GHz network and password. For a static IP, check the subnet and ensure the address is unused. |
| Waiting for NTP | Check the gateway, DNS and whether the configured NTP server is reachable on UDP port 123. |
| HTTP timeout | Check the displayed IP, LAN client isolation and reachability from the poller. |
| No BLE readings | Move the receiver closer and check for a valid reading on the display. Look for service data UUID `0xFCD2` in the scan. |
