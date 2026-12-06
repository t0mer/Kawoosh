# Kawoosh

ESP32 firmware that turns a TV on and off over **HDMI-CEC** (LG calls it
*SimpLink*). No IR codes and no remote needed: the ESP32 sits on the HDMI
cable's CEC wire and sends the same "wake up" and "standby" messages a
CEC-capable player would.

Control it from:

- **Home Assistant**, through MQTT auto-discovery (switch, buttons, sensors)
- **HTTP**: a small status page and a JSON API
- **Serial**: a command line over USB, with a live CEC bus monitor

The CEC stack is written from scratch for the ESP32 (no ESPHome, no CEC
libraries). It claims a proper CEC address, answers the TV's mandatory queries,
and leaves other devices on the bus alone.

![Status page](assets/screenshots/status-page.png)

---

## Contents

- [Hardware](#hardware)
- [TV setup](#tv-setup)
- [Build and flash](#build-and-flash)
- [Configuration](#configuration)
- [Web page and HTTP API](#web-page-and-http-api)
- [MQTT and Home Assistant](#mqtt-and-home-assistant)
- [Serial commands](#serial-commands)
- [Troubleshooting](#troubleshooting)
- [Development](#development)

---

## Hardware

### Parts

- **ESP32-WROOM-32** dev board (classic ESP32, not S2, S3 or C3).
- **HDMI type-A male/female passthrough breakout** with a 2×10 header
  (pins 1–19 + shield). The male end goes into the TV. Your existing source
  can still plug into the female end and keeps working.
- A **5 V USB wall adapter** that stays on all the time (see the power warning).

### Wiring

| HDMI pin | Signal | Connect to | Notes |
|---|---|---|---|
| 13 | CEC | ESP32 **GPIO26** | Direct wire. CEC is open-drain and the TV pulls it up to 3.3 V, so no level shifter is needed. |
| 17 | DDC/CEC ground | ESP32 **GND** | Required. |
| 18 | +5 V | not connected | Comes from the *source*, limited to 55 mA. **Never power the ESP32 from it.** |
| 19 | Hot Plug Detect | not connected | |
| 15 / 16 | DDC SCL / SDA | not connected | |

<!-- Photo of the wired breakout goes here: assets/wiring.jpg -->

To use a different pin, change `CEC_GPIO` in `config.h`. Good choices: 25, 26,
27, 32, 33. Avoid the strapping pins (0, 2, 5, 12, 15), the flash pins (6–11)
and the input-only pins (34–39).

### ⚠️ Power

- Power the ESP32 from an **always-on** USB adapter. Don't use the TV's USB
  port: most TVs switch it off in standby, so the ESP32 would lose power at
  exactly the moment it needs to wake the TV.
- **Keep the ESP32 powered while it is wired to the TV.** An unpowered ESP32
  can pull the CEC line low through its pin protection diode. That breaks
  SimpLink for *every* device connected to the TV, not just this one.

---

## TV setup

1. Turn on **SimpLink** (HDMI-CEC) in the TV menu. On LG it is usually under
   *General → SimpLink* or *Connection → HDMI Device Settings*.
2. If the TV stops answering after a long time in standby, turn on
   **Quick Start** (or similar). Some LG models stop listening to CEC in deep
   standby.
3. LG TVs from about 2008 and earlier may not support CEC at all.

---

## Build and flash

### 1. Arduino IDE setup

1. Install the **ESP32 board package** (Espressif Systems), version 3.x or
   newer. Tested with 4.0.0. In *File → Preferences → Additional boards
   manager URLs* add
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`,
   then install **esp32** from *Tools → Board → Boards Manager*.
2. Install the libraries from *Tools → Manage Libraries*:
   - **PubSubClient** by Nick O'Leary (2.8)
   - **ArduinoJson** by Benoit Blanchon (7.x)

### 2. Secrets

Copy `secrets.h.example` to `secrets.h`, in the same folder as `Kawoosh.ino`,
and fill it in:

```c
#define WIFI_SSID   "your-ssid"
#define WIFI_PASS   "your-wifi-password"

#define MQTT_HOST   "192.168.1.10"   // "" = no MQTT
#define MQTT_PORT   1883
#define MQTT_USER   ""
#define MQTT_PASS   ""

#define OTA_PASS    ""   // "" = OTA disabled; set a strong password to enable

#define HTTP_USER   ""   // "" = no login on the web page and API
#define HTTP_PASS   ""
```

`secrets.h` is gitignored. The sketch refuses to compile without it.

### 3. Flash over USB

Open `Kawoosh.ino`, select **Tools → Board → ESP32 Dev Module** and your COM
port, then click **Upload**. Open the Serial Monitor at **115200** baud with
line ending **Newline**. You should see:

```
Kawoosh 2026.12.0 starting
Wi-Fi connected, IP 192.168.1.50, RSSI -58 dBm
mDNS: http://kawoosh-a1b2c3.local/
```

`a1b2c3` is the last 6 hex digits of the board's MAC address. It is the
device id used in the hostname and the MQTT topics.

> **Flash space:** the firmware uses about 85% of the default app partition.
> If you add features, select *Tools → Partition Scheme → Minimal SPIFFS
> (1.9MB APP with OTA)*.

### 4. Updates over Wi-Fi (OTA)

Set `OTA_PASS` in `secrets.h` and flash once over USB. After that the board
appears as a network port (`kawoosh-<id>`) under *Tools → Port* in Arduino
IDE, and uploads go over Wi-Fi. OTA is never enabled without a password.

### Prebuilt firmware

Each [GitHub release](https://github.com/t0mer/kawoosh/releases) has two
files. Prebuilt images contain **no Wi-Fi credentials**, so they are mainly
useful for checking the hardware over the serial console. For daily use,
build with your own `secrets.h`.

| File | Flash at | Use |
|---|---|---|
| `kawoosh-<version>-factory.bin` | `0x0` | Blank board: bootloader, partitions and app in one file |
| `kawoosh-<version>.bin` | `0x10000` | App only |

```sh
esptool.py --chip esp32 write_flash 0x0 kawoosh-2026.12.0-factory.bin
```

---

## Configuration

Compile-time defaults live in `config.h`. Edit them there.

| Define | Default | Meaning |
|---|---|---|
| `CEC_GPIO` | `26` | Pin wired to HDMI pin 13 |
| `CEC_TX_RETRIES` | `2` | Retries after a NACK or a lost arbitration (spec max 5) |
| `CEC_PHYSICAL_ADDRESS` | `0x1000` | HDMI port we report: `0x1000` = port 1, `0x2000` = port 2, … |
| `CEC_OSD_NAME` | `"Kawoosh"` | Name in the TV's SimpLink device list (max 14 characters) |
| `CEC_VENDOR_ID` | `0x000000` | Reported vendor id. Unknown by default; we don't impersonate LG |
| `CEC_SEND_ACTIVE_SOURCE` | `0` | `1` = also claim Active Source on "on". This **switches the TV input** to our port. |
| `TV_POLL_INTERVAL_S` | `30` | How often the TV's power state is polled |
| `CEC_LOG_SIZE` | `100` | Frames kept in the in-memory log |
| `MQTT_BASE_TOPIC` | `"kawoosh"` | Topic prefix; the full base is `kawoosh/<id>` |
| `HA_DISCOVERY_PREFIX` | `"homeassistant"` | Home Assistant discovery prefix |
| `CEC_LOG_MQTT` | `0` | `1` = publish every CEC frame to `…/cec/rx` (noisy) |
| `MQTT_DIAG_INTERVAL_S` | `60` | How often `…/diag` is published |

Set `CEC_PHYSICAL_ADDRESS` to the TV port you are actually plugged into. On/off
works either way, but the TV's device list will be more accurate.

---

## Web page and HTTP API

Open `http://kawoosh-<id>.local/` (or the IP from the serial log). The page
shows the TV state, On/Off/Toggle buttons and the last 50 CEC frames, and
refreshes every 5 seconds. It follows your system's light/dark setting.

| Light | Dark |
|---|---|
| ![Status page, light](assets/screenshots/status-page.png) | ![Status page, dark](assets/screenshots/status-page-dark.png) |

### Endpoints

| Method | Path | Body | Response |
|---|---|---|---|
| `GET` | `/` | | Status page |
| `GET` | `/api/status` | | `{"tv_state":"ON","power_status":"on","logical_address":4,"physical_address":"1.0.0.0","version":"…","uptime":86400,"rssi":-58}` |
| `POST` | `/api/tv/on` | `{}` | `{"result":"ACK"}` |
| `POST` | `/api/tv/off` | `{}` | `{"result":"ACK"}` |
| `POST` | `/api/tv/toggle` | `{}` | `{"result":"ACK"}` |
| `POST` | `/api/cec/send` | `{"dest":0,"data":"8f"}` | `{"result":"ACK"}` |
| `GET` | `/api/cec/log` | | Array of the last frames (oldest first) |
| `GET` | `/metrics` | | Prometheus text format |

- **POST requests must send `Content-Type: application/json`.** This stops
  other web pages from switching your TV off through your browser.
- `tv_state` is the Home Assistant style `ON` / `OFF` / `UNKNOWN`;
  `power_status` is the detailed state: `on`, `standby`, `to_on`,
  `to_standby`, `unknown`, `unreachable`.
- `result` is the CEC outcome: `ACK`, `NACK` (the TV didn't acknowledge),
  `ARBITRATION_LOST`, `BUS_BUSY_TIMEOUT` or `LINE_ERROR`. HTTP status is 200
  for `ACK`, 400 for invalid input, 503 for a busy bus, 502 otherwise.
- `data` in `/api/cec/send` is the opcode and operands as hex, no spaces, up to
  15 bytes. An empty string sends a polling message.
- When `HTTP_USER` is set, every route requires HTTP Basic auth.

```sh
curl http://kawoosh-a1b2c3.local/api/status
curl -X POST -H 'Content-Type: application/json' -d '{}' http://kawoosh-a1b2c3.local/api/tv/off
curl -X POST -H 'Content-Type: application/json' -d '{"dest":0,"data":"8f"}' \
     http://kawoosh-a1b2c3.local/api/cec/send
```

### Metrics

`/metrics` exposes `kawoosh_cec_rx_frames_total`,
`kawoosh_cec_tx_total{result=…}`, `kawoosh_cec_address_conflicts_total`,
`kawoosh_tv_state{state=…}`, `kawoosh_wifi_rssi_dbm`,
`kawoosh_heap_free_bytes`, `kawoosh_uptime_seconds` and `kawoosh_build_info`.

---

## MQTT and Home Assistant

MQTT is enabled when `MQTT_HOST` is set. The client id is `kawoosh-<full MAC>`.
The board reconnects with backoff (1 s doubling to 60 s, or 60 s straight away
after an authentication failure).

### Topics

Base topic: `kawoosh/<id>`.

| Topic | Direction | Payload |
|---|---|---|
| `…/availability` | publish, retained, LWT | `online` / `offline` |
| `…/tv/state` | publish, retained | `ON` / `OFF` |
| `…/tv/power_status` | publish, retained | `on`, `standby`, `to_on`, `to_standby`, `unknown`, `unreachable` |
| `…/tv/set` | subscribe | `ON` / `OFF` / `TOGGLE` (case-insensitive) |
| `…/cec/tx` | subscribe | `{"dest":0,"data":"36"}` |
| `…/cec/rx` | publish | One JSON object per frame (only with `CEC_LOG_MQTT 1`) |
| `…/diag` | publish, retained | Addresses, RSSI, uptime, free heap, version, counters |

- Commands are not retained. On connect, the board clears any retained message
  on `…/tv/set` and `…/cec/tx`, so an old command doesn't fire again after a
  reconnect. Empty payloads are ignored.
- `…/tv/state` is not updated while the state is `unknown`, so Home Assistant
  keeps the last known value instead of flipping to OFF.

### Home Assistant

With the MQTT integration set up, the device appears by itself as
**Kawoosh &lt;id&gt;**, with these entities:

- **TV Power** switch
- **TV On** and **TV Off** buttons
- **TV Power Status** sensor
- Diagnostic sensors: **Wi-Fi Signal**, **Uptime**, **CEC Logical Address**

---

## Serial commands

115200 baud, line ending *Newline*.

| Command | What it does |
|---|---|
| `help` | List the commands |
| `status` | Device, TV and network status |
| `on` / `off` / `toggle` | TV power |
| `send <dest> <hex>` | Raw frame, e.g. `send 0 8f` (Give Device Power Status to the TV) |
| `scan` | Poll addresses 0–14 and list the devices that answer |
| `mon on` / `mon off` | Live decoded bus traffic |
| `log` | Print the frame log |
| `line` | Check the CEC wiring: samples the pin for 1 s and says whether it's pulled up, stuck low or floating |
| `reboot` | Restart the ESP32 |

Frames are printed like this:

```
12110 RX 0->4 0x90 REPORT_POWER_STATUS [00] ack
9050 TX 4->0 0x04 IMAGE_VIEW_ON [] ack
```

Fields: time in ms, direction, initiator → destination (hex logical
addresses; `0` is the TV, `F` is broadcast), opcode, operands, and the
ACK/TX result.

---

## Troubleshooting

| Symptom | Likely cause |
|---|---|
| `scan` shows nothing at address 0, or every command returns `NACK` | SimpLink/CEC is off on the TV, the TV has no CEC, or pin 13/17 isn't connected. Check the wiring and the [TV setup](#tv-setup). |
| `LINE_ERROR` | The CEC line is stuck low: bad wiring, a short, or an **unpowered device** on the bus (including an unpowered ESP32). Run `line` to check. |
| Every command fails with `LINE_ERROR` or `BUS_BUSY_TIMEOUT`, and nothing is received | The pin isn't on a live CEC line. Run `line`: it should say `OK: pulled up`. If not, measure about 3.3 V between the breakout's pin 13 and pin 17 with the TV on and SimpLink on. Some breakouts number or mirror their headers differently from the HDMI pins, so check continuity to the plug's contact 13. |
| `BUS_BUSY_TIMEOUT` | The bus was never idle for long enough. Check for noise or a device that keeps transmitting. |
| `on` works only from short standby | Turn on *Quick Start* on the TV. |
| TV state stays `unknown` | Many LG TVs don't answer power queries in standby. After an `off`, Kawoosh assumes standby after two unanswered polls. |
| The TV input switches to the ESP32's port | `CEC_SEND_ACTIVE_SOURCE` is `1`. Set it back to `0`. |
| `mon on` shows nothing while you use the TV menu | Wrong GPIO, or pin 13 isn't connected. |
| Logical address shows 15 | Addresses 4, 8 and 11 are all taken by other players. On/off still works from 15. |
| MQTT keeps reconnecting | Check `MQTT_HOST`/credentials; `status` shows the last error. |

---

## Development

```
Kawoosh.ino            sketch entry point: wiring of all modules
config.h               compile-time defaults
secrets.h.example      template for secrets.h (gitignored)
src/cec/               CEC timing, frames, protocol and device logic; CecBus = ESP32 PHY
src/app/               TvController (on/off/toggle) and CecService (CEC task)
src/cli/               serial command line
src/net/               Wi-Fi, MQTT, HTTP and payload builders
test/                  host unit tests (Unity)
scripts/               build.sh, next-version.sh
```

CEC runs in its own FreeRTOS task on core 1. Wi-Fi, MQTT or HTTP trouble
never stops it from answering the bus. Everything except `CecBus`,
`CecService` and the Arduino-facing network and CLI code is plain C++, so it is
unit-tested on a PC.

### Host tests

Needs `g++`. Unity and ArduinoJson are fetched on the first run.

```sh
bash test/run_tests.sh
```

### Command-line build

With [arduino-cli](https://arduino.github.io/arduino-cli/), the esp32 core and
both libraries installed:

```sh
VERSION=2026.12.0 bash scripts/build.sh   # writes dist/kawoosh-<version>[-factory].bin
```

### Releases

Versions are `YYYY.M.PATCH` (no leading zero on the month). CI runs the host
tests and builds the firmware on every push and pull request. To release, run
the **Build** workflow manually from the Actions tab (leave the version blank
to auto-compute it) or push a version tag. The workflow tags the commit and
attaches both `.bin` files to a GitHub release.

## License

[Apache-2.0](LICENSE)
