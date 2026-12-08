# Smart Garden IoT — System Design

Course project for *Internet of Things* (CO3037), HCMUT, semester 261.
Author: Lê Quốc Hoàng (2352349), group CC01 (one member).

## Project introduction

Small home gardens — a few pots on a balcony or a rooftop — fail for simple reasons: the
soil dries out while the owner is away, the plants overheat on hot afternoons, the water
tank runs empty unnoticed, and nobody is warned when something goes wrong. Smart Garden
is a working IoT system that looks after one plant pot and its water tank, and lets the
owner monitor and control it from three places: at the pot itself, from a PC on the home
network, and from the CoreIOT cloud platform.

The system has two device nodes and a PC gateway:

- **Node A — garden controller** (OhStem YoloUNO, ESP32-S3): measures air temperature,
  humidity, light and soil moisture; drives the pump, the fan and an RGB grow light; shows
  values on an LCD, takes IR-remote commands and serves its own web page. It is the only
  node on Wi-Fi and enforces the pump safety rules.
- **Node B — tank and safety node** (OhStem Yolo:Bit, ESP32-S3, on the AIoT expansion
  board): measures the tank level, detects motion and flames, moves a shade servo and
  sounds a buzzer. It talks only to Node A, over ESP-NOW.
- **PC gateway** (Python, Windows 11): collects both nodes' data from a local MQTT broker,
  forwards it to CoreIOT through the ThingsBoard Gateway API, relays CoreIOT commands back
  to the right node, buffers data while the Internet is down and offers a local
  monitoring/control page.

On CoreIOT, device profiles, a dashboard template, a rule chain and a notification rule
turn the data into automation (watering, cooling, lighting), alarms and e-mail alerts. The
same configuration also runs on a ThingsBoard CE server deployed on the PC.

## Goals (chosen and achieved)

| Code | Technology element | How the system achieves it |
|---|---|---|
| T06 | ESP-NOW | Node B ⇄ Node A link with sequence numbers, CRC, command ACKs and retries; Node B finds Node A's channel by itself |
| T07 | On-device web server | Node A serves a page and a JSON API (`/api/state`, `/api/cmd`, `/api/sim`) on port 80 |
| T08 | IoT gateway on a PC | The Python gateway aggregates both nodes, uploads to CoreIOT and distributes CoreIOT RPCs to the nodes |
| T10 | Gateway monitoring/control UI | Local page on port 8080 with live values, controls and an event log, usable without Internet |
| T11 | Templates and dashboard | Three device profiles and the *Smart Garden* dashboard whose aliases select devices by profile |
| T12 | RuleChain smart features | *Garden automation* chain: watering, two-step fan, grow light within configurable hours, night-motion buzzer |
| T13 | Threshold alerts | Six alarm types and a Notification center rule that sends web and e-mail notifications |
| T14 | OTA firmware update | A package assigned on CoreIOT is downloaded and verified by the gateway, then installed by Node A from the LAN; every step is reported in `fw_state` |
| T15 | CoreIOT gateway synced with the local gateway | `SG-Gateway` ("Is gateway") with its two child devices, mirrored online state, gateway statistics and thresholds flowing down to Node A |
| N07 | Self-hosted ThingsBoard | ThingsBoard CE 4.2.1 in Docker on the PC runs the identical configuration |

System-level goals that were met:

- The two nodes really cooperate: Node B's data reaches CoreIOT only through Node A and the
  gateway, and CoreIOT commands reach Node B the same way back.
- The garden keeps working when the Internet is down: Node A applies the automation rules
  itself after 60 s without the gateway, both local pages keep working, and the gateway
  stores telemetry in SQLite and replays it after reconnecting.
- The pump cannot run dry or flood the pot whatever sends the command (see F07).
- No password or token is in the repository (`secrets.h` and `.env` files are git-ignored;
  example files are committed).

Two inputs are simulated on Node A because no suitable physical setup was available: the
**soil moisture** (no potted soil for the probe) and the **air quality** (the MQ-135 cable
was needed for the ultrasonic sensor). The simulated garden reacts to the pump and dries
over time, and every telemetry message names the simulated inputs in its `sim` key, so the
dashboard and the demo always show which values are simulated. The tank level can also be
simulated when no water container sits under the ultrasonic sensor.

## 1. Architecture

The system follows the **IoT Gateway model** of the project requirements. Node A is the
only device on Wi-Fi; Node B talks to Node A over ESP-NOW; the PC gateway is the only
component that talks to the cloud.

```
                  CoreIOT (app.coreiot.io)   ──or──   ThingsBoard CE on the PC (N07)
                    ▲  MQTT 1883, ThingsBoard Gateway API (v1/gateway/*)
                    │  telemetry, attributes ▲        ▼ RPC, shared attributes
          ┌─────────┴────────────────────────┴────────┴──────────────┐
          │ PC gateway (Python)                                       │
          │  • local MQTT ⇄ CoreIOT gateway API (T08, T15)            │
          │  • store-and-forward buffer and event log (SQLite)        │
          │  • local web page :8080 (T10)                             │
          │  • Mosquitto broker in Docker, host port 1885             │
          └──────────────────────────┬────────────────────────────────┘
               Wi-Fi LAN, MQTT        │  telemetry, events ▲  ▼ commands, config
          ┌──────────────────────────┴────────────────────────────────┐
          │ Node A — garden controller (YoloUNO, ESP32-S3)            │
          │  DHT20, light, soil | pump, fan, RGB grow light           │
          │  LCD + IR remote, web page :80 (T07), safety interlocks   │
          │  ESP-NOW hub for Node B                                    │
          └──────────────────────────┬────────────────────────────────┘
               ESP-NOW, router channel│  telemetry, motion, ACK ▲  ▼ commands (T06)
          ┌──────────────────────────┴────────────────────────────────┐
          │ Node B — tank & safety (Yolo:Bit, ESP32-S3)               │
          │  ultrasonic tank level, PIR, flame | shade servo, buzzer, │
          │  5×5 RGB matrix                                            │
          └───────────────────────────────────────────────────────────┘
```

The owner can use the CoreIOT dashboard (web or mobile), the gateway page (PC or LAN),
Node A's own page (LAN) or, at the pot, the LCD and the IR remote.

## 2. Features

| ID | Feature | Device | Codes |
|---|---|---|---|
| F01 | Measure air temperature (°C) and humidity (%RH) with the DHT20 and report them every 10 s | Node A | — |
| F02 | Measure light (0–100 %) and soil moisture (0–100 %, calibrated dry/wet points) every 10 s | Node A | — |
| F03 | Measure the tank level (distance → %) every 5 s; report PIR motion as an event within 1 s (2 s debounce) | Node B | T06 |
| F04 | Detect flames with hysteresis and react locally at once (buzzer + flashing matrix dot); report air quality as a ratio to a learned clean-air baseline | Node B | T06 |
| F05 | ESP-NOW link: Node B telemetry with sequence numbers and CRC16; Node A commands (shade angle, buzzer) acknowledged by Node B and retried up to 3 times; automatic channel discovery and pairing | Node A, B | T06 |
| F06 | Actuators: pump (USB switch), fan (PWM 0–100 %), grow light (4 RGB LEDs), shade servo (0–180°, Node B), buzzer (Node B, at most 200 ms) | Node A, B | — |
| F07 | Pump interlock for every command source: at most 30 s per run, at least 5 min between automatic runs, refused when the tank is below 10 % or unknown, or Node B has been silent for 60 s | Node A | — |
| F08 | LCD 16×2 with three pages rotating every 3 s (climate, soil and light; tank, Node B link, pump and fan; mode and IP address); IR remote: pump 10 s, fan, grow light, AUTO/MANUAL, next page | Node A | — |
| F09 | Web page `http://<node-a-ip>/`: live values every 2 s, buttons for every actuator including Node B's shade and buzzer, mode switch, simulation panel | Node A | T07 |
| F10 | Gateway: aggregate both nodes from local MQTT, upload to CoreIOT as gateway child devices, route CoreIOT RPCs to the right node with a 10 s timeout, buffer telemetry while offline and replay it in order | Gateway | T08 |
| F11 | Gateway page `http://<pc>:8080`: both nodes' live values and online state, CoreIOT link state, statistics, controls for both nodes, event log — usable without Internet | Gateway | T10 |
| F12 | Gateway ⇄ CoreIOT synchronisation: child devices created and connected/disconnected with the nodes, gateway statistics as telemetry, device list and target as attributes, Node A thresholds (shared attributes) pushed down to Node A, `listDevices` / `resyncConfig` RPCs | Gateway, CoreIOT | T15 |
| F13 | Device profiles for the three device types and a dashboard template with sensor cards, controls, charts, a threshold editor, an alarm table and system cards | CoreIOT | T11 |
| F14 | RuleChain automation in AUTO mode: water 15 s when the soil is below its threshold (pump ready); fan 50 % above 33 °C and 100 % above 35 °C; grow light below 30 % light between 06:00 and 18:00 (hours editable); buzzer and alarm on motion between 22:00 and 05:00 | CoreIOT | T12 |
| F15 | Alarms and notifications: *High temperature*, *Tank low*, *Fire detected*, *Poor air*, *Night motion*, *Node offline*, delivered as web and e-mail notifications | CoreIOT | T13 |
| F16 | ThingsBoard CE in Docker on the PC with the same profiles, rule chain and dashboard; the gateway switches between CoreIOT and it with `--target` | PC | N07 |
| F17 | Simulation of selected inputs (soil, light, tank, flame, air) switchable from the serial console or Node A's page, always declared in the `sim` telemetry key | Node A | — |
| F18 | Firmware update over the air: an OTA package assigned to `SG-NodeA-Controller` on CoreIOT reaches Node A through the gateway, which checks its size and checksum; Node A turns its outputs off, installs it with an MD5 check and restarts; a new image that cannot reach the broker within 2 min is rolled back; progress and errors are reported as `fw_state` / `fw_error` | Node A, Gateway, CoreIOT | T14 |

## 3. Devices and wiring

### Node A — YoloUNO (ESP32-S3, 16 MB flash)

| Function | Module | YoloUNO port | GPIO |
|---|---|---|---|
| I2C bus | DHT20 (0x38), LCD 1602 (0x21) | I2C1, I2C2 | SDA 11 / SCL 12 |
| Light | light sensor (analog) | A1-A0 | 1 (ADC1) |
| Soil moisture | soil sensor (analog) | A3-A2 | 3 (ADC1) |
| Grow light | 4× RGB LED (NeoPixel) | D4-D3 | 6 |
| Fan | mini fan, PWM | D6-D5 | 8 (GPIO 9 held LOW) |
| Pump | USB switch channel 1 | D8-D7 | 10 |
| IR receiver | IR eye | D10-D9 | 18 |
| Status | on-board RGB LED | — | 45 |

Analog sensors use ADC1 pins because ADC2 cannot be read while Wi-Fi is on.

### Node B — Yolo:Bit (ESP32-S3) on the AIoT expansion board

| Function | Module | Expansion-board port | GPIO |
|---|---|---|---|
| Flame | flame sensor (analog, idles at 4095) | P0 | 1 (ADC1) |
| Motion | PIR | P2 | 4 |
| Tank level | ultrasonic, trigger / echo | P14.P15 | 21 / 10 |
| Shade | MG90 servo | P10 servo header | 16 |
| Buzzer | on-board speaker | — | 48 |
| Display | on-board 5×5 RGB matrix (link dot, tank bar, flame flash) | — | 45 |
| Button A | on-board | — | 47 |

The full pin notes, including the classic-ESP32 Yolo:Bit variant, are in
[hardware/wiring.md](hardware/wiring.md).

## 4. Communication

### 4.1 ESP-NOW (Node B ⇄ Node A) — T06

- **Frame** (packed, little-endian): `magic 0x5A (1) | version 2 (1) | type (1) | seq (2) |
  payload (n) | CRC16 (2)`. Types: `HELLO`, `HELLO_ACK`, `TELEMETRY`, `MOTION_EVENT`,
  `COMMAND`, `ACK`. A frame with a wrong magic, version or CRC is dropped.
- **Pairing**: Node A stays on the router's channel. Node B tries the last known channel,
  then the channel of the router found by a Wi-Fi scan, then every channel, broadcasting a
  `HELLO` until Node A answers with `HELLO_ACK`; it then stores the channel and Node A's MAC.
- **Telemetry** (tank distance and validity, motion, motion count, shade angle, uptime,
  flame raw value and state, air millivolts and baseline) is sent every 5 s; a motion
  event is sent at once. Node A counts sequence gaps and reports `espnow_rx`,
  `espnow_lost` and `espnow_loss_pct`.
- **Commands** (`SET_SHADE`, `BUZZ`) carry a command id; Node B answers with an `ACK`.
  Node A retries every 300 ms, up to 3 times, before reporting `node_b_unreachable`.
- One library, `firmware/lib/garden_proto`, is compiled into both firmwares and unit-tested
  on the PC.

### 4.2 Local MQTT (Node A ⇄ PC gateway)

Mosquitto runs in Docker on the PC (host port 1885). Node A publishes for both nodes.

| Topic | Direction | Example payload |
|---|---|---|
| `garden/node-a/telemetry` | A → gateway | `{"ts":1796182661438,"temperature":32.2,"humidity":63,"light":62,"soil":15,"tank_pct":80,"pump":false,"pump_ready":true,"fan":0,"grow_light":false,"mode":"auto","rssi":-33,"sim":"soil"}` |
| `garden/node-b/telemetry` | A → gateway | `{"tank_pct":9,"tank_cm":251.2,"motion":false,"motion_count":129,"shade":0,"espnow_loss_pct":0,"espnow_rx":292,"espnow_lost":0,"flame":false,"flame_raw":4095,"air_ratio":1,"sim":"tank,air"}` |
| `garden/<node>/event` | A → gateway | `{"type":"motion"}`, `{"type":"flame"}`, `{"type":"interlock","reason":"tank_low"}` |
| `garden/<node>/status` | A → gateway (retained, last will) | `{"online":true,"fw":"1.1.0","fw_title":"garden-node-a","ip":"192.168.1.67"}` |
| `garden/<node>/cmd` | gateway → A | `{"id":17,"method":"setPump","params":{"on":true,"duration":15}}` |
| `garden/<node>/cmd/resp` | A → gateway | `{"id":17,"ok":true}` or `{"id":17,"ok":false,"error":"tank_low"}` |
| `garden/node-a/config` | gateway → A (retained) | `{"soil_dry":35,"fan_on_c":33,"fan_full_c":35,"light_low":30,"light_from_h":6,"light_to_h":18,"tank_block":10,...}` |
| `garden/node-a/ota` | gateway → A | `{"url":"http://192.168.1.79:8080/fw/garden-node-a-1.2.0.bin","version":"1.2.0","md5":"<32 hex digits>"}` |
| `garden/node-a/fw_state` | A → gateway | `{"fw_state":"UPDATING"}` or `{"fw_state":"FAILED","fw_error":"Verify Bin Header Failed"}` |

RPC methods: `setPump {on, duration, auto}`, `setFan {level}`, `setGrowLight {on}`,
`setMode {mode}`, and, forwarded to Node B over ESP-NOW, `setShade {angle}` and
`buzz {ms}`.

### 4.3 Gateway ⇄ CoreIOT — T08, T15

The gateway is one CoreIOT device with **Is gateway** enabled and uses the ThingsBoard
Gateway MQTT API with its access token:

- `v1/gateway/connect` / `disconnect` mirror each node's online state; the child devices
  `SG-NodeA-Controller` (profile `garden-controller`) and `SG-NodeB-Tank` (profile
  `garden-tank`) are created on the first connect.
- `v1/gateway/telemetry` and `v1/gateway/attributes` carry the children's data with the
  devices' own timestamps.
- `v1/gateway/rpc` delivers server RPCs to the children; the gateway publishes the node's
  reply on the same topic.
- `v1/gateway/attributes/request` and `v1/gateway/attributes` bring Node A's shared
  attributes (thresholds); the gateway pushes them to `garden/node-a/config`.
- The gateway's own channel: `v1/devices/me/telemetry` (`nodes_online`, `msgs_up`,
  `msgs_down`, `buffer_len`, `uptime_s`), `v1/devices/me/attributes` (`devices`, `target`,
  `gateway_version`; shared `report_interval_s`), `v1/devices/me/rpc/request/+`
  (`listDevices`, `resyncConfig`).

When the cloud link is down, telemetry is written to SQLite with its original timestamps
and replayed oldest-first after the reconnection.

### 4.4 Firmware update over the air — T14

Node A has no CoreIOT token and may have no Internet access, so the gateway carries the
update:

1. On CoreIOT an OTA package (title `garden-node-a`, the firmware's `FW_TITLE`) is
   assigned to `SG-NodeA-Controller` or to its profile. ThingsBoard sets the shared
   attributes `fw_title`, `fw_version`, `fw_size`, `fw_checksum` and
   `fw_checksum_algorithm`; the gateway receives them on `v1/gateway/attributes` (or in the
   attribute response it requests at every connection).
2. The gateway reports `DOWNLOADING`, downloads the image from
   `/api/v1/<Node A token>/firmware?title=…&version=…`, checks the size and the checksum
   (MD5, SHA-256/384/512 or CRC32), stores it in `gateway/fw/` and reports `DOWNLOADED`
   and `VERIFIED`. A mismatch ends in `FAILED` and nothing reaches Node A.
3. Once Node A's status (version, IP) is known, the gateway publishes
   `garden/node-a/ota` with the LAN URL of the file and its MD5. The file server sends the
   MD5 again in an `x-MD5` header.
4. Node A turns the pump, fan and grow light off, shows the progress on the LCD, reports
   `UPDATING` and writes the image to the other OTA slot with `HTTPUpdate`, which checks
   the image header and the MD5. It then restarts, or reports `FAILED` with the reason and
   carries on with the old firmware.
5. The new image boots on probation (ESP-IDF app rollback, enabled in the core's
   bootloader): Node A confirms it as soon as it connects to the broker. If it has not
   connected within 120 s, or resets before that, the previous image is restored.
6. After the restart Node A's status carries the new version: the gateway sends
   `current_fw_version` and `UPDATED`. If Node A comes back on the old version (failed
   download or rollback), or says nothing for 180 s, the gateway reports `FAILED`.

An order is sent again when Node A reconnects without having started (at most three
times). Error texts never contain the download URL, which holds the device token.

Tested on 08/12 against the local ThingsBoard with the real Node A:

| Case | Result |
|---|---|
| 1.1.0 → 1.2.0 (921 KB) | `UPDATED` 10–11 s after the assignment (2 runs): download and flash 6.3 s, restart 0.6 s, Wi-Fi + MQTT and confirmation 3.5 s |
| Package that is not an ESP32 image | `FAILED` (*Verify Bin Header Failed*) 1.2 s after the assignment; Node A kept running 1.2.0 |
| 1.2.1 built without networking (`node_a_broken`) | Rolled back to 1.2.0 exactly 120 s after booting it; `FAILED` (*Node A came back on 1.2.0 instead of 1.2.1*) at 131 s |

## 5. Components

### 5.1 Firmware (PlatformIO, Arduino-ESP32 2.0.17)

- One PlatformIO project: `node_a` (YoloUNO), `node_b` (Yolo:Bit ESP32-S3), `node_b_esp32`
  and `node_b_uno` (other boards for Node B) and `native` (unit tests on the PC).
- Libraries: ArduinoJson 7, PubSubClient, Adafruit NeoPixel, LiquidCrystal_I2C, DHT20,
  IRremote; the ESP32 core's `WebServer`, `esp_now` and `Preferences`.
- Pure C++ libraries shared by the nodes and tested on the PC: `garden_proto` (ESP-NOW
  frames), `garden_logic` (conversions, pump interlock, local automation, flame detector,
  air baseline), `garden_msgs` (the MQTT JSON contract), `garden_sim` (simulation).
- Node A runs a cooperative `millis()` loop: sensors, interlock tick, actuators, Wi-Fi and
  MQTT with reconnection, NTP time, ESP-NOW hub, web server, LCD and IR. In AUTO mode, when
  the gateway has been unreachable for 60 s, Node A applies the same rules as the rule
  chain itself until the link returns.
- The web page is one HTML/JS file stored in flash; it uses `/api/state`, `/api/cmd` and
  `/api/sim`.
- OTA (`ota_client.cpp`): the MQTT callback only stores a valid order; the main loop runs
  it with the core's `HTTPUpdate` on the 16 MB flash's two 6.25 MB app slots, and
  `ota_poll()` confirms or rolls back a new image (`gl::ota_probation()`). The
  `node_a_next` environment builds the same firmware as version 1.2.0 for the demo, and
  `node_a_broken` a 1.2.1 without networking to show the rollback.

### 5.2 PC gateway (Python ≥ 3.12)

- `paho-mqtt` 2 for the local broker and the cloud, FastAPI + Uvicorn for the local page,
  SQLite for the telemetry buffer and the event log.
- Configuration: `gateway/config.yaml` (no secrets) and `gateway/.env` (device tokens);
  `--target coreiot|local` chooses CoreIOT or the self-hosted ThingsBoard.
- The local page receives live values through server-sent events; its buttons publish
  the same `cmd` messages as CoreIOT RPCs.
- `ota.py` runs the OTA steps of section 4.4; the download runs in its own thread and
  `/fw/<file>` serves the verified image to Node A.
- `infra/docker-compose.yml` runs Mosquitto (always) and ThingsBoard CE 4.2.1 (profile
  `local-tb`, web 9090, device MQTT 1884).

### 5.3 CoreIOT configuration (`coreiot/`, created by `provision.py`)

- **Device profiles**: `garden-gateway`; `garden-controller` with the *High temperature*
  alarm (> 35 °C, cleared below 33 °C); `garden-tank` with *Tank low* (< 15 %, cleared
  at 20 %), *Fire detected* and *Poor air* (`air_ratio` > 1.5, cleared below 1.3).
- **Thresholds** are shared attributes of `SG-NodeA-Controller`, edited on the dashboard
  and pushed to Node A by the gateway. Node A's telemetry carries the tank level and a
  `pump_ready` flag computed by its interlock, so each decision needs only Node A's own
  message and its shared attributes.
- **Rule chain *Garden automation*** (default chain of both node profiles): it keeps the
  root chain's work (profile alarm rules, saving telemetry and attributes, delivering
  dashboard RPCs, inactivity → *Node offline* alarm) and adds the automation branch:
  telemetry → fetch the shared thresholds → four script filters (soil dry, fan state,
  grow-light state, night motion) → transform nodes that build `setPump`, `setFan`,
  `setGrowLight` and `buzz` RPCs → *RPC call request*. A command is sent only when the
  desired state differs from the reported one.
- **Notifications**: the Notification center rule *Garden alarms* (trigger *Alarm*)
  sends web and e-mail notifications to the tenant administrator when an alarm is
  created, changes severity or is cleared.
- **Dashboard *Smart Garden***: entity aliases select devices by profile, so the same JSON
  works on any tenant (CoreIOT or the local ThingsBoard). Controls read their state from
  telemetry, so they never wait on a device that is offline.

## 6. Repository layout

```
smart-garden-iot/
├── firmware/            PlatformIO project
│   ├── include/         pin maps, firmware settings, secrets.example.h
│   ├── lib/             garden_proto, garden_logic, garden_msgs, garden_sim
│   ├── src/node_a/      garden controller
│   ├── src/node_b/      tank & safety node
│   └── test/            unit tests (native environment)
├── gateway/             Python gateway, local page, tests
├── coreiot/             provisioning script, profiles, rule chain and dashboard (JSON)
├── infra/               Docker Compose: Mosquitto, ThingsBoard CE
├── tools/               node simulator used by the integration tests
├── docs/                this design, wiring notes, screenshots
└── README.md            installation and user guide
```
