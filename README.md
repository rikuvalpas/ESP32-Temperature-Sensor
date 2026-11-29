# ESP32 temperature and humidity sensor

Arduino IDE firmware for the **Waveshare ESP32-C6-Touch-LCD-1.47** and the **Adafruit SHT45** breakout. The LVGL touchscreen shows temperature, relative humidity, local date and time, and display settings. Readings are available through plain-text HTTP on the local network and through BTHome v2 BLE advertisements.

![Illustrations of the four LVGL screens](docs/images/screens.svg)

- [Installation guide](docs/installation.md) for wiring, Arduino IDE setup, and microSD configuration.
- [User guide](docs/user-guide.md) for touch controls, HTTP polling, and BLE reception.
- [Network configuration reference](docs/network-configuration.md) with field formats and DHCP and static IPv4 examples.
- [Complete PDF manual](docs/ESP32-Temperature-Sensor-Manual.pdf) for setup, operation, integrations and troubleshooting.
- [Arduino sketch](ESP32TemperatureSensor/ESP32TemperatureSensor.ino)
- [Example microSD configuration](network.example.txt)
