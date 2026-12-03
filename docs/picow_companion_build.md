# Building the Raspberry Pi Pico W Companion Firmwares (USB + WiFi / BLE / All)

This guide explains how to compile the three combined‑transport companion
firmware variants for the **Raspberry Pi Pico W** (RP2040 + onboard CYW43 WiFi/BLE,
with an external SX1262 LoRa module):

| UF2 output | PlatformIO environment | Transports enabled |
|------------|------------------------|--------------------|
| `PicoW_companion_usb_wifi.uf2` | `PicoW_companion_radio_usb_wifi` | USB serial + WiFi (TCP) |
| `PicoW_companion_usb_ble.uf2`  | `PicoW_companion_radio_usb_ble`  | USB serial + Bluetooth LE |
| `PicoW_companion_all.uf2`      | `PicoW_companion_radio_all`      | USB serial + WiFi + Bluetooth LE |

All three are companion‑radio builds (binary frame protocol used by the MeshCore
apps), defined in [`variants/rpi_picow/platformio.ini`](variants/rpi_picow/platformio.ini).

---

## 1. Prerequisites

- **macOS / Linux / Windows** with **Python 3.9+**.
- **Git** (the project pulls its Arduino core/toolchain automatically on first build).
- Internet access on the first build (PlatformIO downloads the `platform-raspberrypi`
  Arduino‑Pico toolchain, RadioLib, etc.).
- No IDE required — everything below uses the PlatformIO CLI.

> The RP2040 toolchain, `picotool`, and the CYW43 WiFi/BLE stack are all fetched and
> managed by PlatformIO. You do **not** need to install the Pico SDK separately.

---

## 2. Install PlatformIO CLI (one time)

Install PlatformIO into an isolated virtual environment so it never conflicts with
system Python:

```bash
python3 -m venv ~/.pio-venv
~/.pio-venv/bin/pip install --upgrade pip platformio
```

Add it to your PATH for the current shell (repeat in new shells, or add to your
shell profile):

```bash
export PATH="$HOME/.pio-venv/bin:$PATH"
pio --version        # should print: PlatformIO Core, version 6.x
```

---

## 3. Get the source

```bash
cd ~/Desktop            # or wherever you keep projects
git clone https://github.com/meshcore-dev/MeshCore
cd MeshCore
```

(If you already have the repo with these variants, just `cd` into it.)

---

## 4. Configure WiFi credentials (WiFi and All builds only)

The WiFi transport uses **build-time credentials** embedded into the firmware.
Set these environment variables in the shell where you run PlatformIO:

```bash
export WIFI_SSID='your-network-name'
export WIFI_PWD='your-network-password'
```

Both `PicoW_companion_radio_usb_wifi` and `PicoW_companion_radio_all` read
these variables at build time; no tracked configuration edits are needed.
The BLE-only build (`PicoW_companion_radio_usb_ble`) needs neither variable.
Set both variables before building, even for an open network (`WIFI_PWD=''`).
Rebuild and reflash to change credentials.

To change the WiFi TCP port (default **5000**), add `-D TCP_PORT=xxxx` to the
relevant environment in
[`variants/rpi_picow/platformio.ini`](../variants/rpi_picow/platformio.ini).

The BLE builds now use upstream's authenticated BLE implementation. The default
pairing PIN is defined by `-D BLE_PIN_CODE=123456`.

---

## 5. Build

Run these from the repository root with PlatformIO on your PATH
(`export PATH="$HOME/.pio-venv/bin:$PATH"`).

### Build one variant at a time

```bash
# USB + WiFi
pio run -e PicoW_companion_radio_usb_wifi

# USB + Bluetooth LE
pio run -e PicoW_companion_radio_usb_ble

# USB + WiFi + Bluetooth LE (everything)
pio run -e PicoW_companion_radio_all
```

### Build all three in one command

```bash
pio run \
  -e PicoW_companion_radio_usb_wifi \
  -e PicoW_companion_radio_usb_ble \
  -e PicoW_companion_radio_all
```

Each successful build ends with a size summary and generates a ready‑to‑flash UF2.
The Arduino‑Pico core produces the `.uf2` automatically via `picotool`
(no extra conversion step is needed for RP2040).

---

## 6. Where the UF2 files land

After a build, the firmware for each environment is here:

```
.pio/build/PicoW_companion_radio_usb_wifi/firmware.uf2
.pio/build/PicoW_companion_radio_usb_ble/firmware.uf2
.pio/build/PicoW_companion_radio_all/firmware.uf2
```

Optionally copy them to a single `out/` folder with friendly names:

```bash
mkdir -p out
cp .pio/build/PicoW_companion_radio_usb_wifi/firmware.uf2 out/PicoW_companion_usb_wifi.uf2
cp .pio/build/PicoW_companion_radio_usb_ble/firmware.uf2  out/PicoW_companion_usb_ble.uf2
cp .pio/build/PicoW_companion_radio_all/firmware.uf2      out/PicoW_companion_all.uf2
ls -lh out/PicoW_companion_*.uf2
```

### (Optional) Official versioned artifacts via `build.sh`

The repo's build wrapper adds a version/commit suffix and copies `.uf2` + `.bin`
into `out/`:

```bash
export FIRMWARE_VERSION=v1.0.0
sh build.sh build-firmware PicoW_companion_radio_usb_wifi
sh build.sh build-firmware PicoW_companion_radio_usb_ble
sh build.sh build-firmware PicoW_companion_radio_all
# → out/PicoW_companion_radio_all-v1.0.0-<sha>.uf2, etc.
```

---

## 7. Flash to the Pico W

1. Hold the **BOOTSEL** button on the Pico W and plug it into USB.
2. It mounts as a mass‑storage drive named **`RPI-RP2`**.
3. Drag‑and‑drop the chosen `.uf2` onto that drive (or `cp firmware.uf2 /Volumes/RPI-RP2/` on macOS).
4. The board reboots automatically into the new firmware.

Alternatively, with the board in BOOTSEL mode you can use PlatformIO's uploader:

```bash
pio run -e PicoW_companion_radio_all -t upload
```

---

## 8. Security notes

- **WiFi credentials are compiled into the firmware.** Anyone with the `.uf2` /
  `.bin` can extract them. Don't share built binaries that contain real credentials.
- **BLE now uses upstream's authenticated passkey pairing.** Keep the configured
  PIN private. The fork's build-time WiFi credentials and reconnect behavior are
  retained; runtime WiFi preference changes do not override those credentials.

---

## 9. Clean / rebuild

```bash
# Clean a single environment
pio run -e PicoW_companion_radio_all -t clean

# Force a full re-resolve of libraries and rebuild
pio run -e PicoW_companion_radio_all -t clean && pio run -e PicoW_companion_radio_all
```

---

## 10. Troubleshooting

| Symptom | Cause / Fix |
|---------|-------------|
| `pio: command not found` | PlatformIO not on PATH. Run `export PATH="$HOME/.pio-venv/bin:$PATH"`. |
| `NotPlatformIOProjectError: platformio.ini ... not found` | You're not in the repo root. `cd` back into the `MeshCore` directory. |
| `This library needs Bluetooth enabled` / `BTstack` errors in a WiFi‑only build | The BLE stack must stay out of non‑BLE builds. This is handled by `lib_ignore = BLE, BTstack` and per‑env source filters in the WiFi env — don't remove them. |
| BLE builds fail without `PIO_FRAMEWORK_ARDUINO_ENABLE_BLUETOOTH` | The `usb_ble` and `all` envs must keep `-D PIO_FRAMEWORK_ARDUINO_ENABLE_BLUETOOTH`; it links the CYW43 Bluetooth stack. |
| First build is very slow | Expected — PlatformIO downloads the Arduino‑Pico toolchain/framework once, then caches it. |
| WiFi never connects | Check the `WIFI_SSID` / `WIFI_PWD` environment variables used for the build and that the network is 2.4 GHz (the Pico W has no 5 GHz radio). |

---

## 11. Quick reference

```bash
# One-time setup
python3 -m venv ~/.pio-venv
~/.pio-venv/bin/pip install --upgrade pip platformio
export PATH="$HOME/.pio-venv/bin:$PATH"

# From the MeshCore repo root:
export WIFI_SSID='your-network-name'
export WIFI_PWD='your-network-password'
pio run -e PicoW_companion_radio_usb_wifi \
        -e PicoW_companion_radio_usb_ble \
        -e PicoW_companion_radio_all

# UF2s: .pio/build/<env>/firmware.uf2
# Flash: hold BOOTSEL, plug in, drop the .uf2 on the RPI-RP2 drive
```

## 12. Special WiFi-to-MQTT build

`PicoW_companion_radio_mqtt` extends the USB + WiFi build, without BLE.
It publishes to `192.168.1.226:1883` without authentication or TLS.
To change the broker, edit `MQTT_HOST` and `MQTT_PORT` in that environment.

```bash
export WIFI_SSID='your-network-name'
export WIFI_PWD='your-network-password'
pio run -e PicoW_companion_radio_mqtt
```

Flash `.pio/build/PicoW_companion_radio_mqtt/firmware.uf2`. Configure channels
and contacts using the companion app over USB or WiFi as usual.

The gateway publishes received, decrypted channel text and private messages
addressed to this Pico, even when no app is connected. It cannot decrypt
private messages between other nodes or channels whose keys it does not have.
It does not publish its own outgoing messages, adverts, or arbitrary radio
packets. Normal companion delivery and the repeater setting are unchanged.

Send valid JSON, including the comma between fields:

```json
{"topic":"lights/livingroom","value":1}
```

| Received on | MQTT topic | MQTT payload |
|---|---|---|
| Public | `Public/lights/livingroom` | `1` |
| #test | `test/lights/livingroom` | `1` |
| Private message from Alice | `Alice/lights/livingroom` | `1` |

Leading `#` is removed from channel names because MQTT publish topics cannot
contain wildcards. Slashes, wildcards, and ASCII control characters in source
names become underscores so each source occupies a single MQTT topic level.
Sender names are not unique or authenticated identifiers for channel traffic.

`value` is serialized as JSON: numbers, booleans, null, arrays, and objects retain
their JSON types; string values include JSON quotes. The MeshCore channel
`sender: ` prefix is removed before parsing, but is preserved for raw messages.
JSON must have a nonempty string `topic` and a `value` field. Subtopics may
contain `/`, but cannot start with `/` or contain `#`, `+`, or ASCII control
characters. Messages without valid routing JSON are published unchanged under
`Public/raw`, `test/raw`, or `Alice/raw`.

Publishes are non-retained, QoS 0. An eight-message RAM queue holds messages
while disconnected. The newest message is dropped with a USB serial diagnostic
when full; the queue is lost on reboot. MQTT topics are limited to 191 bytes
and payloads to 255 bytes; oversized messages are dropped with a diagnostic.
The bridge retries connections every 10 seconds, services one queued message
per loop, and bounds TCP connection/write and MQTT handshake waits to one
second each. Failed local publishes remain queued, but QoS 0 does not guarantee
broker receipt and reconnects may lose or duplicate messages.

**Automation safety:** anyone able to send on Public or a configured channel
can cause MQTT publishes under that channel prefix. Private senders use their
display name as the prefix, so names can collide with each other or channel
names. Do not use topic names or public-channel messages as authorization.
Use this unauthenticated broker only on a trusted network, and avoid safety-
critical actions or exposing these topics to untrusted users.

Routing and queue tests:

```bash
pio test -e native_mqtt
```

### Raw message history

Individual raw messages still publish non-retained to `<source>/raw`.
The Pico also keeps the latest **100 raw messages per source** in RAM and
publishes an updated, **retained** JSON array to `<source>/raw/history`:

```text
Public/raw/history  -> ["Alice: hello", "Bob: good evening"]
test/raw/history    -> ["Alice: test message"]
Alice/raw/history   -> ["private message text"]
```

Arrays run from oldest to newest. Once a source reaches 100 messages, the next
message replaces its oldest entry. Valid `topic`/`value` commands do not enter
raw history. Raw messages enter history even if the eight-message individual
publish queue is full; the latest snapshot publishes after that queue drains.

The Pico W has limited RAM, so history is reserved for **four source topics**.
Hearing a fifth source replaces the least recently used source history and
logs the eviction. Its old retained snapshot remains on the broker; hearing
that source again starts a new in-memory list. Source-name normalization and
collisions are the same as for individual messages.

All in-memory histories reset on reboot. Retained snapshots can remain on the
broker across Pico reboots, so a snapshot is not proof the device is online.
Snapshots for in-memory histories are republished after MQTT reconnects.
Broker retention across broker restarts depends on the broker's persistence
configuration. History publishing is still QoS 0 and may be retried after an
interrupted write.

History reserves approximately 101 KiB of RAM. JSON arrays are streamed without
allocating another full-size copy; sending a large snapshot can delay radio-loop
servicing. Retained histories include private-message contents: restrict access
to your broker accordingly.
