# Installation guide

You need the **Waveshare ESP32-C6-Touch-LCD-1.47**, an **Adafruit SHT45 temperature and humidity breakout**, four jumper wires or a STEMMA QT-to-wire cable, a FAT32 microSD card, and a USB-C data cable. Check the Waveshare header labels against the board's pinout illustration. [Waveshare board documentation](https://docs.waveshare.com/ESP32-C6-Touch-LCD-1.47) · [Adafruit breakout pinout](https://learn.adafruit.com/adafruit-sht40-temperature-humidity-sensor/pinouts)

## 1. Wire the sensor

Disconnect USB power before wiring. Use the indicated signals on the Waveshare expansion header.

![Four-wire connection diagram](images/wiring.svg)

| Waveshare header | SHT45 breakout |
| --- | --- |
| 3V3 | VIN |
| GND | GND |
| ESP_SDA / GPIO18 | SDA |
| ESP_SCL / GPIO19 | SCL |

The breakout's 3V pad is its regulator output. When using a STEMMA QT cable, verify its pin assignments against the breakout labels. Keep the sensor in moving room air a short distance from the LCD and ESP32 to reduce self-heating bias.

## 2. Prepare the microSD card

1. Copy [network.example.txt](../network.example.txt) to the root of the card as `network.txt`.
2. Edit it in a plain-text editor. Set the 2.4 GHz network's SSID and password. For an open network, use an empty `password=`. Keep the real file on the card since it contains your Wi-Fi password.
3. Choose DHCP or static IPv4 using the settings below. The file is read at startup. Insert the card before powering the board and restart after edits.

| Key | Value |
| --- | --- |
| `ssid`, `password` | Wi-Fi name and password |
| `device_name` | Up to 15 printable ASCII characters. Used in BLE, HTTP, and the display. If omitted, firmware uses a name derived from the device MAC. |
| `ip` | `dhcp` or the static IPv4 address |
| `subnet`, `gateway`, `dns1` | Required for static IPv4. Enter a dotted-decimal subnet mask and IPv4 addresses. Leave these entries commented out with DHCP. |
| `dns2` | Optional secondary DNS for static IPv4 |
| `timezone` | POSIX TZ string. The sample uses Athens time with daylight saving. Firmware defaults to UTC when the key is omitted. |
| `ntp_server` | Reachable NTP hostname or address. Defaults to `pool.ntp.org`. |

Use one `key=value` per line and `#` for full-line comments. Values can contain `=`. Surrounding whitespace is trimmed. For a static IP, choose an unused address in the gateway's subnet. With DHCP, a router reservation can keep the sensor at a consistent address.

## 3. Compile and upload in Arduino IDE

1. Add the [Espressif stable board index](https://espressif.github.io/arduino-esp32/package_esp32_index.json) under **Arduino IDE → Settings → Additional Boards Manager URLs**. Install **esp32 by Espressif Systems** version **3.3.13** in Boards Manager.
2. Install **lvgl 9.4.0**, **GFX Library for Arduino 1.6.5**, and **Adafruit SHT4x Library 1.0.5** in Library Manager. Accept Adafruit's dependency installation prompt. Copy [lv_conf.h](../lv_conf.h) to the Arduino sketchbook's `libraries` folder, alongside the `lvgl` folder. If you already have a custom `lv_conf.h`, keep the button, label, switch and slider widgets and RGB565 drawing enabled.
3. Open [ESP32TemperatureSensor.ino](../ESP32TemperatureSensor/ESP32TemperatureSensor.ino) from the complete sketch folder. Select **ESP32C6 Dev Module**. Set **Flash Size** to **8MB**, **Partition Scheme** to **Huge APP (3MB No OTA/1MB SPIFFS)**, and **USB CDC On Boot** to **Enabled**.
4. Plug in the board, select its USB serial port, click **Verify**, and then **Upload**. If the port is missing or upload fails to connect, hold BOOT, tap RESET, release BOOT, and select the newly enumerated port. Tap RESET after uploading if the sketch does not start. [Waveshare Arduino setup](https://docs.waveshare.com/ESP32-C6-Touch-LCD-1.47)

## 4. Check the installation

1. Check that temperature and humidity populate with the sensor attached.
2. Tap through all four pages. Disable dimming, adjust the brightness, and then re-enable dimming. Wait 15 seconds and check that one tap restores brightness. Wait at least one second after adjusting settings before resetting to check persistence.
3. Wait for a green IP address. Open `http://<device-ip>/reading` from the same LAN. The serial monitor at 115200 baud also reports the IP or configuration errors.
4. Switch to Date & time and wait for NTP. Scan nearby BLE advertisements and confirm the device name and BTHome temperature and humidity. See the [user guide](user-guide.md) for the response and advertisement formats.
