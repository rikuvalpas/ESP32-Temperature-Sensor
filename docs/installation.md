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

1. Choose a [Wi-Fi example](network-configuration.md#ready-to-copy-profiles) and copy it to the root of the card as `network.txt`.
2. Edit it in a plain-text editor. Set the 2.4 GHz network's SSID and password. For an open network, use an empty `password=`. Keep the real file on the card since it contains your Wi-Fi password.
3. Choose DHCP or static IPv4 and personal or Enterprise Wi-Fi. The [network configuration reference](network-configuration.md) covers field formats and certificates for PEAP, TTLS, and EAP-TLS.
4. Insert the card before powering on. Once the profile is imported, power off, remove the card, and restart. In **System settings → Network monitor**, check that the source is **Onboard**. To replace it, insert a card with a valid new profile and restart.

## 3. Compile and upload in Arduino IDE

1. Add the [Espressif stable board index](https://espressif.github.io/arduino-esp32/package_esp32_index.json) under **Arduino IDE → Settings → Additional Boards Manager URLs**. Install **esp32 by Espressif Systems** version **3.3.13** in Boards Manager.
2. Install **lvgl 9.4.0**, **GFX Library for Arduino 1.6.5**, and **Adafruit SHT4x Library 1.0.5** in Library Manager. Accept Adafruit's dependency installation prompt. Copy [lv_conf.h](../lv_conf.h) to the Arduino sketchbook's `libraries` folder, alongside the `lvgl` folder. If you already have a custom `lv_conf.h`, keep the button, label, switch and slider widgets and RGB565 drawing enabled.
3. Open [ESP32TemperatureSensor.ino](../ESP32TemperatureSensor/ESP32TemperatureSensor.ino) from the complete sketch folder. Select **ESP32C6 Dev Module**. Set **CPU Frequency** to **80MHz (WiFi)**, **Flash Size** to **8MB**, **Partition Scheme** to **Huge APP (3MB No OTA/1MB SPIFFS)**, and **USB CDC On Boot** to **Enabled**.
4. Plug in the board, select its USB serial port, click **Verify**, and then **Upload**. If the port is missing or upload fails to connect, hold BOOT, tap RESET, release BOOT, and select the newly enumerated port. Tap RESET after uploading if the sketch does not start. [Waveshare Arduino setup](https://docs.waveshare.com/ESP32-C6-Touch-LCD-1.47)

## 4. Check the installation

1. Check that temperature and humidity populate with the sensor attached.
2. Tap through the three readings and open **System settings → Screen settings**. Check brightness, dimming and orientation. Wait 15 seconds with dimming enabled, then tap once to restore brightness. Check the BLE switch under **BLE settings**, and wait at least one second before resetting to verify persistence.
3. Wait for a green IP address. Open `http://<device-ip>/reading` from the same LAN. The serial monitor at 115200 baud also reports the IP or configuration errors.
4. Switch to Date & time and wait for NTP. Scan nearby BLE advertisements and confirm the device name and BTHome temperature and humidity. See the [user guide](user-guide.md) for the response and advertisement formats.

## Power and heat

The sketch selects an 80 MHz CPU clock before starting the LCD, Wi-Fi or BLE, and reports the actual clock on the USB serial monitor at 115200 baud. This is the lowest Arduino board-menu clock marked for Wi-Fi on this ESP32-C6 target. Automatic dimming is enabled on a fresh install. After 15 seconds of inactivity, the backlight drops to 5% of its normal level, rounded to the nearest PWM step. A saved Auto dim preference continues to apply. [Espressif ESP32-C6 power management](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32c6/api-reference/system/power_management.html)

On the Waveshare ESP32-C6-Touch-LCD-1.47 schematic, the LCD backlight is controlled by GPIO23. The two separate indicator LEDs are wired to the power and charger circuit, with no GPIO control. Extinguishing those LEDs while the circuit is powered requires a hardware change. [Waveshare board schematic](https://files.waveshare.com/wiki/ESP32-C6-Touch-LCD-1.47/ESP32-C6-Touch-LCD-1.47-Schematic.pdf)
