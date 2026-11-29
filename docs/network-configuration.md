# network.txt configuration reference

## Create and load the file

1. Format a microSD card as FAT32 and copy [network.example.txt](../network.example.txt) to its root as `network.txt`.
2. Replace the example credentials and choose DHCP or static IPv4. Save the file as plain text, preferably UTF-8 without a byte-order mark (BOM), and keep it at or below 4,096 bytes.
3. Insert the card before power-up or press RESET after inserting it. The firmware reads the file at startup. Restart after every edit.

The Wi-Fi password is stored in clear text on the card. Keep the configured file private and share only the example template.

## File syntax

Write one case-sensitive `key=value` pair per line. LF and CRLF line endings work. Blank lines and lines beginning with `#` after whitespace are ignored. The first `=` separates the key and value, so values may contain additional `=` characters. Surrounding whitespace is trimmed. Use bare values without quotes and put comments on separate lines. Unknown keys and malformed lines cause the configuration to be rejected. Use each key once to keep the configuration unambiguous.

## Field reference

| Field | Required | Format and behavior |
| --- | --- | --- |
| `ssid` | Yes | Case-sensitive 2.4 GHz Wi-Fi network name. The parser accepts 1–32 bytes after trimming. |
| `password` | Secured network | Exact Wi-Fi password, up to 64 bytes after trimming. Leave empty or omit for an open network. The access point determines which credentials are accepted. |
| `device_name` | No | Up to 15 printable ASCII characters. Used on the display, in HTTP responses and in the BLE advertisement. If omitted or empty, defaults to `SHT45-` followed by the last six hexadecimal digits of the Bluetooth MAC. |
| `ip` | Static IPv4 | Use lowercase `dhcp`, an empty value or omit for DHCP. For static mode enter a dotted-decimal host address such as `192.168.1.50`. Choose an unused address that is neither the subnet's network nor broadcast address. |
| `subnet` | Static IPv4 | Nonzero contiguous dotted-decimal IPv4 mask, such as `255.255.255.0`. Use the mask itself in place of CIDR notation such as `/24`. |
| `gateway` | Static IPv4 | Nonzero dotted-decimal IPv4 address in the same subnet as `ip`, usually the router. |
| `dns1` | Static IPv4 | Nonzero dotted-decimal IPv4 address of the primary DNS resolver. |
| `dns2` | No | Optional dotted-decimal IPv4 address of the secondary DNS resolver in static mode. Omit or leave empty to skip it. |
| `timezone` | No | Nonempty POSIX TZ rule, such as `UTC0` or `EET-2EEST,M3.5.0/3,M10.5.0/4` for Athens. Omit to use `UTC0`. An empty assignment is invalid. This controls the display clock. HTTP timestamps use UTC. |
| `ntp_server` | No | Nonempty NTP hostname or address, such as `pool.ntp.org`. Omit to use that default. An empty assignment is invalid. The server must be reachable via UDP port 123. |

In DHCP mode, omit or leave blank `subnet`, `gateway`, `dns1` and `dns2`. The router supplies these settings. If you need a predictable polling address with DHCP, reserve one for the board in your router.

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
ntp_server=pool.ntp.org
```

Replace the addresses with values for your LAN. Use only one example per file.

## Check the result

| Display message | What to check |
| --- | --- |
| `microSD unavailable` | Check card seating and FAT32 formatting. |
| `Missing network.txt` | Check the card root and exact filename, including hidden extensions such as `.txt.txt`. |
| `Invalid network.txt` | Check the syntax, file size, field names, lengths and addressing mode. |
| `Static IP failed` | Check the static IPv4 values and try DHCP to isolate the issue. |
| `Wi-Fi connecting` | Check the SSID, password and 2.4 GHz coverage. With DHCP, check that the router has an available lease. |
| Green IP address | Use this address for HTTP polling. See the [user guide](user-guide.md). |

If the clock stays on **Waiting for NTP** after Wi-Fi connects, check DNS, the gateway and access to UDP port 123. The USB serial monitor at 115200 baud reports card or configuration errors and the IP address when connected. Temperature, humidity and BLE can operate while Wi-Fi is unavailable.
