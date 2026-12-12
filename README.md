# ESP32 temperature and humidity sensor

Arduino IDE firmware for the **Waveshare ESP32-C6-Touch-LCD-1.47** and the **Adafruit SHT45** breakout. The LVGL touchscreen shows temperature, relative humidity, local date and time, and display settings. Readings are available through plain-text HTTP on the local network and through BTHome v2 BLE advertisements.

**Firmware version 1.6.0** supports DHCP and static IPv4, personal and Enterprise Wi-Fi, onboard profile storage, and Bluetooth Wi-Fi setup from an iPhone. System settings include portrait or landscape layout, brightness, dimming, BLE broadcasting, a live network monitor, optional timestamped readings, a separate microSD system event log, and optional outbound HTTPS telemetry. Wi-Fi can be turned off on the device, with optional startup time sync and a fixed 80 MHz CPU clock.

![LVGL simulator screenshots of the readings and system settings](docs/images/screens-v1.4.png)

For the non-touch Waveshare ESP32-C6-LCD-1.47 without an attached sensor, see the [temperature simulator sketch and setup guide](ESP32TemperatureSimulator/README.md).

## Documentation for v1.6.0

1. [Install the sensor](docs/installation.md) for wiring, Arduino IDE setup, first boot and factory reset.
2. Configure Wi-Fi with [Bluetooth on an iPhone](docs/bluetooth-setup.md) or with a [microSD profile](docs/network-configuration.md).
3. [Use the sensor](docs/user-guide.md) for touchscreen controls, display settings, HTTP and BLE.
4. [Record readings and system events](docs/data-logging.md) for CSV format, card capacity and system diagnostics.
5. [Send readings to a cloud server](docs/cloud-telemetry.md) for HTTPS provisioning, authentication and the receiver contract.

[v1.4.0 PDF manual](docs/ESP32-Temperature-Sensor-Manual.pdf) · [Arduino sketch](ESP32TemperatureSensor/ESP32TemperatureSensor.ino)
