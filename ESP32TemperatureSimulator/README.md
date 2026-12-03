# ESP32 temperature and humidity simulator

This Arduino sketch runs on the **Waveshare ESP32-C6-LCD-1.47** (non-touch, 4 MB flash). It generates readings in firmware and needs only USB power. The onboard LCD shows temperature, relative humidity, UTC time, and the board's IPv4 address. [Waveshare board documentation](https://docs.waveshare.com/ESP32-C6-LCD-1.47)

## Arduino IDE setup

1. Add the [Espressif stable boards index](https://espressif.github.io/arduino-esp32/package_esp32_index.json) under **Arduino IDE → Settings → Additional Boards Manager URLs**. Install **esp32 by Espressif Systems 3.3.13** in Boards Manager.
2. Install **GFX Library for Arduino 1.6.9** in Library Manager.
3. Open [ESP32TemperatureSimulator.ino](ESP32TemperatureSimulator.ino). In **Tools**, select **ESP32C6 Dev Module**, **Flash Size → 4MB**, **Partition Scheme → Huge APP (3MB No OTA/1MB SPIFFS)**, and **USB CDC On Boot → Enabled**.
4. Connect the board with a USB-C data cable, select its serial port, and click **Verify**, then **Upload**. Tap **RESET** if the sketch does not start. The Serial Monitor runs at 115200 baud.

## Set up Wi-Fi from microSD

1. Copy [network.example.txt](network.example.txt) to the root of a FAT32 microSD card and name the copy `network.txt`.
2. Edit `ssid` and `password` for your 2.4 GHz personal Wi-Fi network. Keep `ip=dhcp` so your router assigns the IPv4 address. Use an empty `password=` for an open network. Save as plain text.
3. Insert the card with the board powered off, then power it on. The LCD shows the assigned address once the board connects.

A readable card profile takes precedence during normal startup and is used for that boot. Leave the card inserted for future boots that should use that profile. With it removed, the simulator uses any previously saved iPhone profile.

## Set up Wi-Fi from an iPhone

1. Power off and remove any card containing `network.txt`. Install Espressif's **ESP BLE Provisioning** app, enable Bluetooth, and grant the app Bluetooth access. [App Store](https://apps.apple.com/us/app/esp-ble-provisioning/id1473590141)
2. Power on or tap **RESET** with **BOOT** released. When the display says **Press BOOT for Wi-Fi setup**, press and release **BOOT** within three seconds. The display shows a device name beginning with `PROV_` and an eight-character setup code.
3. In the app, choose **Provision New Device** and **I don't have a QR code**. Scan with the `PROV_` prefix and select the name on the display. Keep encrypted communication enabled and enter the displayed code when asked for proof of possession.
4. Choose your 2.4 GHz personal Wi-Fi network, enter its password, and submit. After the board gets an IPv4 address through DHCP, it saves the profile and restarts. Check that the LCD shows an IPv4 address. Following a failure or a three-minute timeout, the board returns to simulator mode and keeps any previously saved profile. The same BOOT sequence lets you try again or change networks.

The board broadcasts BTHome readings in simulator mode, including when Wi-Fi is unconfigured or unavailable. During Wi-Fi setup it advertises the provisioning service. [Espressif Wi-Fi provisioning](https://github.com/espressif/arduino-esp32/tree/master/libraries/WiFiProv/examples/WiFiProv)

## Read the simulated values

The two readings update every five seconds and drift smoothly around **21 °C** and **45% RH**. Temperature cycles through **18.90–23.10 °C** over 12 minutes. Humidity cycles through **40.50–49.50% RH** over 17 minutes. The LCD, HTTP response, and BLE packet use the same sample.

- **IPv4 polling** — From the same LAN, open `http://<displayed-ip>/reading` or use `curl http://<displayed-ip>/reading` with your board's actual address. The plain-text response includes `device_name`, `device_id`, `temperature_c`, `humidity_pct`, and `time_utc`. The root path `/` returns the same response.
- **BLE advertisements** — Look for `Sim-XXXXXX` with a BTHome v2 receiver. The unencrypted service data uses UUID `0xFCD2`, temperature object `0x02`, and humidity object `0x03`. [BTHome v2 data format](https://bthome.io/format/)
- **Clock** — The display uses UTC and synchronizes via `pool.ntp.org` after Wi-Fi connects. It shows `--:--:--` before synchronization. The HTTP timestamp marks the sample time and reports `unsynced` until a synchronized sample is available.
