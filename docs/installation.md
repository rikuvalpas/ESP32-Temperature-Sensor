# Installation guide

You need the **Waveshare ESP32-C6-Touch-LCD-1.47**, an **Adafruit SHT45 temperature and humidity breakout**, four jumper wires or a STEMMA QT-to-wire cable, and a USB-C data cable. A FAT16 or FAT32 microSD card is optional for basic iPhone setup and required for card provisioning or logging. Check the Waveshare header labels against the board's pinout illustration. [Waveshare board documentation](https://docs.waveshare.com/ESP32-C6-Touch-LCD-1.47) · [Adafruit breakout pinout](https://learn.adafruit.com/adafruit-sht40-temperature-humidity-sensor/pinouts)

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

### Optional enclosure

The printable [bottom and lid](../enclosure/) are available as 3MF models. Check connector clearance and leave room for air to reach the SHT45.

![CAD previews of the case bottom and vented lid](images/enclosure-preview.jpg)

## 2. Compile and upload in Arduino IDE

1. Add the [Espressif stable board index](https://espressif.github.io/arduino-esp32/package_esp32_index.json) under **Arduino IDE → Settings → Additional Boards Manager URLs**. Install **esp32 by Espressif Systems** version **3.3.13** in Boards Manager.
2. Install **lvgl 9.4.0**, **GFX Library for Arduino 1.6.5**, and **Adafruit SHT4x Library 1.0.5** in Library Manager. Accept Adafruit's dependency installation prompt. Copy [lv_conf.h](../lv_conf.h) to the Arduino sketchbook's `libraries` folder, alongside the `lvgl` folder. If you already have a custom `lv_conf.h`, keep the button, dropdown, label, switch and slider widgets and RGB565 drawing enabled. Enable `LV_FONT_MONTSERRAT_44` for the larger temperature and humidity readings.
3. Open [ESP32TemperatureSensor.ino](../ESP32TemperatureSensor/ESP32TemperatureSensor.ino) from the complete sketch folder. Select **ESP32C6 Dev Module**. Set **CPU Frequency** to **80MHz (WiFi)**, **Flash Size** to **8MB**, **Partition Scheme** to **Huge APP (3MB No OTA/1MB SPIFFS)**, and **USB CDC On Boot** to **Enabled**.
4. Plug in the board, select its USB serial port, click **Verify**, and then **Upload**. If the port is missing or upload fails to connect, hold BOOT, tap RESET, release BOOT, and select the newly enumerated port. Tap RESET after uploading if the sketch does not start. [Waveshare Arduino setup](https://docs.waveshare.com/ESP32-C6-Touch-LCD-1.47)

## Power and heat

The sketch selects an 80 MHz CPU clock before starting the LCD, Wi-Fi or BLE, and reports the actual clock on the USB serial monitor at 115200 baud. This is the lowest Arduino board-menu clock marked for Wi-Fi on this ESP32-C6 target. Automatic dimming is enabled on a fresh install. After 15 seconds of inactivity, the backlight drops to 5% of its normal level, rounded to the nearest PWM step. A saved Auto dim preference continues to apply. [Espressif ESP32-C6 power management](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32c6/api-reference/system/power_management.html)

On the Waveshare ESP32-C6-Touch-LCD-1.47 schematic, the LCD backlight is controlled by GPIO23. The two separate indicator LEDs are wired to the power and charger circuit, with no GPIO control. Extinguishing those LEDs while the circuit is powered requires a hardware change. [Waveshare board schematic](https://files.waveshare.com/wiki/ESP32-C6-Touch-LCD-1.47/ESP32-C6-Touch-LCD-1.47-Schematic.pdf)

## 3. Provision Wi-Fi on first boot

For personal Wi-Fi with DHCP, you can [set up from an iPhone](bluetooth-setup.md) with no microSD card. For card setup, follow the steps below.

1. Choose a [Wi-Fi example](network-configuration.md#ready-to-copy-profiles) and copy it to the root of the card as `network.txt`.
2. Edit it in a plain-text editor. Set the 2.4 GHz network's SSID and password. For an open network, use an empty `password=`. Keep the real file on the card since it contains your Wi-Fi password.
3. Choose DHCP or static IPv4 and personal or Enterprise Wi-Fi. The [network configuration reference](network-configuration.md) covers field formats and certificates for PEAP, TTLS, and EAP-TLS.
4. With the board powered off, insert the card, then power on. In **System settings page 2 → Network Monitoring**, check the profile source. After a successful import, you can leave the card inserted for logging or power down, remove it and restart. A cardless restart should show **Onboard**. To replace the saved profile, insert a card with a valid new profile and restart.

## 4. Check the installation

1. Check that temperature and humidity populate. If they do not, verify the SHT45 wiring.
2. Wait for the green IP address and check that **Date & time** synchronizes. From the same LAN, open `http://<device-ip>/reading`. The USB serial monitor at 115200 baud reports the IP and configuration errors.
3. Open **System settings → Screen settings** and verify brightness, orientation and dimming. With Auto dim on, wait 15 seconds and tap once to restore brightness.
4. In **BLE Broadcast**, verify the broadcast switch. If enabled, look for the device in a BTHome-compatible scanner. Wait at least one second after any settings change before restarting to check persistence.
5. With a card inserted, check `system.log` for a boot entry. If you enable **Data logging**, wait for **Last write OK** and confirm that `readings.csv` contains a timestamped row. Power down before removing the card. [Logging guide](data-logging.md)

## Optional cloud upload

After verifying Wi-Fi and the clock, follow the [cloud telemetry guide](cloud-telemetry.md) to provision a receiver and enable outbound uploads.

## Factory-reset the onboard data

If you want the sensor to restart unconfigured, power it off and remove the microSD card first. If the card stays installed, valid `network.txt` and `telemetry.txt` profiles can be imported again on restart.

### Use the touchscreen

1. Open **System settings page 2 → Reset**.
2. On **Factory reset**, select **Erase flash** to confirm or **Cancel** to leave the data intact. The sensor restarts to erase the onboard data.

![Factory reset confirmation screen in portrait and landscape](images/factory-reset-screen.png)

### Use the BOOT button

![Startup factory-reset sequence with a five-second hold and release confirmation](images/factory-reset.svg)

1. Tap **RESET** with **BOOT released**. When the screen shows **Hold BOOT to reset**, press and hold **BOOT** for five seconds. You have about three seconds after the prompt appears to begin holding. Release early to cancel.
2. When the display says **Release BOOT to erase onboard data**, release it to confirm. The sensor erases the data and restarts. If an erase fails, the display reports an incomplete reset and the USB serial monitor identifies the failing partition.

The reset erases onboard NVS, including saved Wi-Fi and cloud credentials, display, BLE and logging preferences, as well as the SPIFFS and crash-dump data partitions when present. The installed firmware, bootloader, and microSD files are preserved. Holding BOOT while pressing RESET enters the ESP32-C6 downloader. [Waveshare recovery instructions](https://docs.waveshare.com/ESP32-C6-Touch-LCD-1.47/FAQ) · [Espressif boot-mode documentation](https://docs.espressif.com/projects/esptool/en/latest/esp32c6/advanced-topics/boot-mode-selection.html)
