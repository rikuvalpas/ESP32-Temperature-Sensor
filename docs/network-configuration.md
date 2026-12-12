# network.txt configuration reference

## Create and load the file

1. Format a microSD card as FAT16 or FAT32. Copy [network.example.txt](../network.example.txt) to its root as `network.txt`.
2. Enter your network settings. For Enterprise Wi-Fi, copy the required PEM files to the same directory.
3. Insert the card and restart. Check **System settings page 2 → Network Monitoring** for the profile source and link status.
4. After import, power off and remove the card. Restart and confirm that the profile source is **Onboard**.

## Ready-to-copy profiles

Choose one file, rename it to `network.txt`, and copy it to the microSD root. Replace the placeholder values before booting. For Enterprise Wi-Fi, copy the referenced PEM files to the card root as well.

| Scenario | Example file |
| --- | --- |
| Password-protected home Wi-Fi with DHCP | [Personal DHCP](../examples/network/personal-dhcp.txt) |
| Password-protected Wi-Fi with a fixed IPv4 address | [Personal static IPv4](../examples/network/personal-static.txt) |
| Open Wi-Fi without a browser sign-in | [Open DHCP](../examples/network/open-dhcp.txt) |
| Enterprise PEAP | [PEAP DHCP](../examples/network/enterprise-peap-dhcp.txt) |
| Enterprise TTLS with PAP | [TTLS DHCP](../examples/network/enterprise-ttls-dhcp.txt) |
| Certificate-based Enterprise EAP-TLS | [EAP-TLS DHCP](../examples/network/enterprise-tls-dhcp.txt) |

## DHCP example

```ini
ssid=YourNetwork
password=YourWiFiPassword
device_name=Room-SHT45
ip=dhcp
timezone=UTC0
```

## Static IPv4 example

```ini
ssid=YourNetwork
password=YourWiFiPassword
device_name=Room-SHT45
ip=192.168.1.50
subnet=255.255.255.0
gateway=192.168.1.1
dns1=192.168.1.1
dns2=1.1.1.1
timezone=EET-2EEST,M3.5.0/3,M10.5.0/4
ntp_server=time.cloudflare.com
ntp_fallback_server=time.google.com
```

## Enterprise PEAP example

```ini
ssid=Lab-Sensors
wifi_auth=peap
eap_identity=anonymous@example.org
eap_username=sensor-reader@example.org
password=YourEnterprisePassword
eap_server_name=radius.example.org
eap_ca_file=radius-ca.pem
device_name=Room-SHT45
ip=dhcp
```

For TTLS, use `wifi_auth=ttls` and set the required `eap_phase2`. For TLS use the following profile with the three referenced PEM files.

```ini
ssid=Lab-Sensors
wifi_auth=tls
eap_identity=room-sensor@example.org
eap_server_name=radius.example.org
eap_ca_file=radius-ca.pem
eap_cert_file=sensor-cert.pem
eap_key_file=sensor-key.pem
ip=dhcp
```

Replace example values for your network. Use one profile per file.

## File syntax

Use one case-sensitive `key=value` pair per line, in plain text with LF or CRLF line endings. Use UTF-8 without a byte-order mark (BOM). Blank lines and lines beginning with `#` after whitespace are ignored. Surrounding whitespace is trimmed. The first `=` separates key and value, and further `=` characters remain in the value. Use bare values and put comments on separate lines. Unknown keys and malformed lines cause rejection. Use each key once.

`network.txt` can be up to 4,096 bytes. The complete profile, including referenced PEM files and five bytes of storage overhead, must fit within 7,168 bytes. Passwords and private keys are sensitive and are stored without application-level encryption on the card and in onboard storage. Keep provisioned media and the device under your control. To erase the onboard profile from a device you are retiring, remove the microSD card and use Arduino IDE's **Erase All Flash Before Sketch Upload** option for one upload. This also resets saved display and BLE preferences.

## Common fields

| Field | Required | Format and behavior |
| --- | --- | --- |
| `ssid` | Yes | Case-sensitive 2.4 GHz Wi-Fi name, 1–32 bytes. |
| `password` | Secured personal, PEAP, TTLS | Up to 64 bytes. Leave empty or omit for open Wi-Fi. Omit for EAP-TLS. |
| `device_name` | No | Up to 15 printable ASCII characters. Used on the display, in HTTP, and in BLE. Defaults to `SHT45-` plus the last six Bluetooth MAC hex digits. |
| `wifi_auth` | No | `personal` for personal/open Wi-Fi (default), or `peap`, `ttls`, or `tls` for Enterprise Wi-Fi. |
| `ip` | Static IPv4 | Use lowercase `dhcp`, an empty value, or omit for DHCP. For static use an unused dotted-decimal IPv4 host address. |
| `subnet` | Static IPv4 | Nonzero contiguous dotted-decimal mask such as `255.255.255.0`. |
| `gateway` | Static IPv4 | Nonzero dotted-decimal IPv4 address on the same subnet as `ip`. |
| `dns1` | Static IPv4 | Nonzero dotted-decimal primary resolver IPv4 address. |
| `dns2` | No | Optional dotted-decimal secondary resolver IPv4 address for static mode. |
| `timezone` | No | Nonempty POSIX TZ rule. Defaults to `UTC0`. Athens example `EET-2EEST,M3.5.0/3,M10.5.0/4`. HTTP timestamps use UTC. |
| `ntp_server` | No | Nonempty NTP hostname or address. Defaults to `time.cloudflare.com`. Requires UDP port 123 access. |
| `ntp_fallback_server` | No | Nonempty fallback NTP hostname or address. Defaults to `time.google.com`. Also requires UDP port 123 access. |

In DHCP mode, omit or leave blank `subnet`, `gateway`, `dns1` and `dns2`. The network supplies these fields. Use a DHCP reservation if the polling address needs to remain stable. DHCP and static IPv4 work with either authentication type.

## Enterprise Wi-Fi fields

Use the values and PEM files supplied by the network administrator. The device validates the authentication server against the configured CA and server name. The ESP32 has no battery-backed clock for initial authentication, so certificate validity dates are not checked by this firmware. Use the organization's current CA and rotate provisioned certificates when instructed.

| Field | Required | Format and behavior |
| --- | --- | --- |
| `eap_identity` | EAP-TLS | Outer identity, up to 64 bytes. In PEAP and TTLS it defaults to `eap_username`. Set it explicitly if the network uses an anonymous outer identity. |
| `eap_username` | PEAP, TTLS | Inner username, up to 64 bytes. Omit for EAP-TLS. |
| `eap_server_name` | All Enterprise modes | Expected certificate DNS name from your administrator, up to 255 characters. Use letters, digits, dots and hyphens. |
| `eap_ca_file` | All Enterprise modes | Root-level PEM CA certificate filename, for example `radius-ca.pem`. |
| `eap_phase2` | No | TTLS only. Use `mschapv2` (default), `pap`, `mschap`, or `chap` as specified by the network. |
| `eap_cert_file` | EAP-TLS | Root-level PEM client certificate filename. |
| `eap_key_file` | EAP-TLS | Root-level unencrypted PEM private key filename matching the client certificate. |

Filenames can contain up to 64 letters, digits, dots, hyphens and underscores. Use bare filenames, without a slash or directory path. Omit Enterprise fields in personal mode.

## Replace or recover a profile

At startup a valid card profile takes precedence and replaces a different saved onboard profile. The firmware copies the configuration and its referenced certificates and key as one profile. With no valid profile on the card, it uses the last saved valid profile. The monitor displays a warning for a rejected card profile or a failed onboard save. **Profile not saved** means the card profile is active for this boot. Keep the card available until a cardless restart succeeds.

A profile can pass validation and still fail to join a network, for example if the password is wrong. Correct it on the card and restart. Reinsert a card containing the previous settings to roll back. Removing the card alone keeps the most recently saved profile.

Saved primary NTP values are preserved on upgrade, including ones saved by Bluetooth setup. To switch an existing profile to the new defaults, set both NTP fields to the values in the example above, import the updated card profile at startup, and verify that Date & time synchronizes.


## Check the result

| Monitor message | What to check |
| --- | --- |
| No saved profile | Insert a FAT32 card with the configuration in its root and restart. |
| Missing network.txt | Check the filename, including hidden extensions such as `.txt.txt`. |
| Invalid network.txt | Check field values, PEM files and size limits. A valid onboard profile is used when available. |
| Profile too large | Reduce the total configuration and PEM size. |
| Profile not saved | The card profile is active for this boot. Check the onboard storage before removing the card. |
| Wi-Fi setup failed | Review addressing and Enterprise certificate settings. |
| Wi-Fi connecting | Check 2.4 GHz coverage and credentials. For Enterprise Wi-Fi, confirm the method and certificate name with the administrator. |
| Green IP address | Use the address for HTTP polling. See the [user guide](user-guide.md). |

If the clock stays on **Waiting for NTP** after Wi-Fi connects, check the gateway, DNS and UDP port 123. The USB serial monitor at 115200 baud reports import and connection information.

[Espressif ESP32-C6 Enterprise Wi-Fi documentation](https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32c6/api-guides/wifi-security.html)
