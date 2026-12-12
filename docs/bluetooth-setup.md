# Set up Wi-Fi from an iPhone

Bluetooth setup provisions a 2.4 GHz personal Wi-Fi network using DHCP. It uses Espressif's [ESP BLE Provisioning app for iPhone](https://apps.apple.com/us/app/esp-ble-provisioning/id1473590141) and its encrypted Security 1 session with proof of possession. You can use this flow on the first boot even if the sensor has never joined Wi-Fi. [Espressif provisioning protocol](https://docs.espressif.com/projects/esp-idf/en/v5.5.2/esp32c6/api-reference/provisioning/provisioning.html)

## Connect the sensor

1. Install **ESP BLE Provisioning** on your iPhone, enable Bluetooth, and grant the app Bluetooth access.
2. On the sensor, tap through the reading screens to **System settings page 2 → Bluetooth Setup** and select **Start setup**. The sensor restarts into setup mode and displays a name like `PROV_89ABCD` and a temporary, case-sensitive setup code.
3. In the app, select **Provision New Device**, then **I don't have a QR code**. Use the `PROV_` prefix and select the name shown on the sensor. Keep encrypted communication enabled. When the app asks for proof of possession, enter the code from the display.
4. Select your Wi-Fi network, enter its password, and submit. Wait for **Wi-Fi saved. Restarting** on the sensor. It stores the new profile only after the connection gets an IPv4 address and the onboard write succeeds.
5. After restart, check that the display shows a green IP address. **System settings page 2 → Network Monitoring** should show **Onboard** and **DHCP**.

![LVGL simulator showing the temporary Bluetooth name and setup code](images/bluetooth-setup.png)

## Switching networks and recovering

- A valid `network.txt` on a microSD card still takes precedence. If setup asks you to remove it, power off and remove the card or move `network.txt` off the card, then restart and try again. You can keep a card inserted for logging or telemetry configuration if it has no active network profile.
- **Cancel**, a failed connection, or the three-minute timeout leaves the previous profile available. The sensor restarts after displaying the outcome. A successful change retains the configured device name, time zone and NTP servers.
- Ordinary services, including BTHome advertisements, pause during setup and resume on restart if enabled. Bluetooth setup works independently of the BTHome broadcast toggle.
- For static IPv4 or Enterprise Wi-Fi, use [network.txt](network-configuration.md). Cloud tokens and certificates still use [telemetry.txt](cloud-telemetry.md).

To clear the onboard Wi-Fi and telemetry profiles along with the sensor's other settings, follow the [factory-reset instructions](installation.md#factory-reset-the-onboard-data).
