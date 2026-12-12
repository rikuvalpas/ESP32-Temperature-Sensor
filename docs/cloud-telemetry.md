# Send readings to a cloud server

## Choose an HTTPS receiver

The ESP32 initiates an outbound HTTPS connection. NAT requires no port forwarding. The network must permit DNS, time synchronization, and outbound access to the receiver's HTTPS port. Local touchscreen, HTTP, BLE and microSD logging continue independently.

The receiver must expose an ingestion endpoint that accepts the request below. The CS-CZ25TKE or district heating server can implement the same contract if you control its application. This firmware release provides the sending client.

## Provision the sensor

1. Find the device ID in the sensor's local `/reading` response. Register it with the receiver and generate a unique token. Run `openssl rand -hex 32` to generate 32 random bytes encoded as 64 lowercase hexadecimal characters.
2. Copy [telemetry.example.txt](../telemetry.example.txt) to the microSD root as `telemetry.txt`. Enter the HTTPS endpoint and the generated token. Copy the receiver's trusted CA certificate in PEM format to the same directory and set `ca_file` to its filename.
3. Power the sensor off, insert the card, and restart it. Open **System settings page 2 → Cloud Upload** and look for **Upload OK** and a last success time.
4. You can remove the card after a successful profile save. Power off first. On the next boot the page should show **Profile: Onboard**.

| Key | Format |
| --- | --- |
| `enabled` | Required. `true` enables uploads. A file containing only `enabled=false` disables them and replaces the saved profile. Uploads default to off. |
| `endpoint` | Required when enabled. HTTPS DNS hostname and path, up to 255 characters, with an optional port. Use a URL without credentials, query parameters or fragments. |
| `interval_minutes` | Whole minutes from 1 to 1440, default 15. This is independent of the microSD measurement interval. |
| `token` | Required when enabled. Exactly 64 lowercase hexadecimal characters. |
| `ca_file` | Required when enabled. Root-level PEM filename of up to 64 characters using letters, digits, dots, hyphens and underscores. Use a trusted CA that signs the receiver's TLS chain. |

Use one `key=value` per line in a plain-text file of up to 1,024 bytes. The combined file and PEM must total at most 3,966 bytes. A valid card profile overrides the onboard profile. An invalid card profile leaves the saved settings in use. The sensor stores the token in the profile without application-level encryption. Keep cards and configured devices under your control, and never commit a live `telemetry.txt`.

The sensor verifies the TLS certificate chain and hostname and waits for a synchronized clock. HTTP redirects are not followed. To rotate a credential, replace the server's token digest, provision the new token on the card, and restart.

![LVGL simulator showing Cloud upload in portrait and landscape](images/cloud-upload.png)


## Receiver contract

The sensor sends an HTTPS POST with `Content-Type: application/json` and an `Authorization: Bearer <token>` header.

```json
{
  "device_id": "0123456789AB",
  "reading_id": "a6a0eb69-2d55-476f-a141-5f2bdc1c4e5e",
  "measured_at_utc": "2026-11-30T10:00:00Z",
  "temperature_c": 22.60,
  "humidity_pct": 47.10
}
```

Register each token against exactly one device ID. Store the SHA-256 digest of the exact token string and compare it in constant time. To print the digest without hashing a trailing newline, run `printf '%s' "$token" | openssl dgst -sha256` after setting the shell variable to the token. An admin workflow can generate the token and download a complete `telemetry.txt` once over HTTPS while retaining only the digest.

Validate the payload and deduplicate by `(device_id, reading_id)`. Return a 2xx response after storing a reading or recognizing a previously accepted retry. Return 401 or 403 for an authentication failure. The measurement timestamp is separate from receipt time. A heating controller should apply its own freshness limit and fall back to its existing behavior when readings are stale.

## Status and outages

The device queues up to 12 readings in RAM and retries using the same reading ID. When full, it drops new readings and retains pending data. Restarting clears the queue. The CSV log remains available separately; this firmware does not upload historical CSV rows.

Transport errors, HTTP 408, 429 and server errors use exponential backoff up to five minutes. Other 3xx and 4xx responses are retried at five-minute intervals. HTTP 400, 413 and 422 discard the rejected row before that delay. The Cloud upload page shows pending and dropped readings. The system log records failures and recovery without including the token.

| Symptom | Check |
| --- | --- |
| Waiting for Wi-Fi or UTC | Confirm Wi-Fi, DNS and NTP synchronization on Date & time. |
| Invalid telemetry.txt or CA | Check profile field names, token length, PEM filename and combined size. |
| Upload failed; retrying | Confirm the endpoint is reachable and the hostname and certificate chain match. |
| Server rejected upload | Check the URL, device registration and server response. A 401 or 403 usually means a token or enrollment problem. |
| Profile not saved | The card profile is active for this boot. Leave the card inserted until an onboard save succeeds. |
