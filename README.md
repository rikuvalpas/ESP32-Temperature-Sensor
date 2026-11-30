# ESP32 temperature and humidity sensor

Arduino IDE firmware for the **Waveshare ESP32-C6-Touch-LCD-1.47** and the **Adafruit SHT45** breakout. The LVGL touchscreen shows temperature, relative humidity, local date and time, and display settings. Readings are available through plain-text HTTP on the local network and through BTHome v2 BLE advertisements.

**Firmware version 1.2.0** supports DHCP and static IPv4, personal and Enterprise Wi-Fi, and onboard storage of the provisioning profile. System settings include portrait or landscape layout, brightness, dimming, BLE broadcasting, a live network monitor, optional timestamped readings, and a separate microSD system event log.

![LVGL simulator screenshots of the readings and system settings](docs/images/screens-v1.1.png)

- [Installation guide](docs/installation.md) for wiring, Arduino IDE setup, and microSD configuration.
- [User guide](docs/user-guide.md) for touch controls, HTTP polling, and BLE reception.
- [Network configuration reference](docs/network-configuration.md) with field formats, DHCP and static IPv4 examples, and Enterprise Wi-Fi setup.
- [microSD data logging](docs/data-logging.md) for settings, CSV format, estimated card capacity, and system event logging.
- [Version 1.1.1 PDF manual](docs/ESP32-Temperature-Sensor-Manual.pdf) for setup, operation, integrations and troubleshooting.
- [Arduino sketch](ESP32TemperatureSensor/ESP32TemperatureSensor.ino)
- [Wi-Fi configuration examples](docs/network-configuration.md#ready-to-copy-profiles) for personal, open, and Enterprise networks.
