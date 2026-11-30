# ESP32 temperature and humidity sensor

Arduino IDE firmware for the **Waveshare ESP32-C6-Touch-LCD-1.47** and the **Adafruit SHT45** breakout. The LVGL touchscreen shows temperature, relative humidity, local date and time, and display settings. Readings are available through plain-text HTTP on the local network and through BTHome v2 BLE advertisements.

**Firmware version 1.3.0** supports DHCP and static IPv4, personal and Enterprise Wi-Fi, and onboard storage of the provisioning profile. System settings include portrait or landscape layout, brightness, dimming, BLE broadcasting, a live network monitor, optional timestamped readings, and a separate microSD system event log, and optional outbound HTTPS telemetry.

![LVGL simulator screenshots of the readings and system settings](docs/images/screens-v1.1.png)

## Documentation for v1.3.0

1. [Install the sensor](docs/installation.md) for wiring, Arduino IDE setup, provisioning and first boot.
2. [Configure Wi-Fi](docs/network-configuration.md) for ready-to-copy profiles, field formats and recovery.
3. [Use the sensor](docs/user-guide.md) for touchscreen controls, display settings, HTTP and BLE.
4. [Record readings and system events](docs/data-logging.md) for CSV format, card capacity and system diagnostics.
5. [Send readings to a cloud server](docs/cloud-telemetry.md) for HTTPS provisioning, authentication and the receiver contract.

[Complete PDF manual](docs/ESP32-Temperature-Sensor-Manual.pdf) · [Arduino sketch](ESP32TemperatureSensor/ESP32TemperatureSensor.ino)
