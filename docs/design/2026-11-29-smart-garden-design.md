# Smart Garden IoT System — Design

Date: 2026-11-29 · Author: solo project (IoT course, HCMUT, semester 261) · Deadline: 18/12/2026

## 1. Intent

Build a small, working smart-garden system on the CoreIOT platform that earns the full
technology score (8/8) plus the 1-point bonus, with evidence that is easy to capture for the
report and the demo video. The system waters a plant pot from a water tank, keeps the air
cool and the plant lit, watches for intruders, and lets the owner monitor and control it from
three places: the device itself, a PC on the same network, and the CoreIOT cloud.

The design is shaped by the grading scheme in `Project_Annoucement_IoT.pdf`:
technology elements are capped at 8, so the plan claims 11 points and orders the work so
the cheap, low-risk elements are finished first and the riskiest one (OTA) is a buffer.

### Goals
- Every claimed technology element (T06, T07, T08, T10, T11, T12, T13, T14, T15) and the
  bonus N07 works end to end and has evidence (screenshot, log, video timestamp, code link).
- At least two devices really cooperate: Node B's data reaches CoreIOT only through Node A
  and the PC gateway; CoreIOT commands reach Node B the same way back.
- The system keeps working locally when the Internet is down (local web pages, local
  safety rules), and loses no telemetry during a short outage (store-and-forward).
- Measurable targets for report Chapter 4 (see §10).

### Non-goals
- Tasmota, Modbus RS485, BLE sensors, TinyML (T01–T05, T09): no suitable hardware or not
  needed to reach 8 points.
- Battery/solar power, outdoor enclosure, more than one garden, user accounts on the local UIs.
- Production-grade security (TLS on the LAN, auth on local pages). Secrets stay out of Git.

### Anti-goals (would count as failure even if it "works")
- A feature that cannot be shown in the demo or has no evidence in the report.
- Real tokens, Wi-Fi passwords or SMTP passwords committed to GitHub.
- A pump that can run dry or flood the pot because of a lost command or a network outage.
- Code the student cannot explain in the oral exam: keep each part small and conventional.

## 2. Constraints

| Constraint | Value |
|---|---|
| Team | 1 person (task table = 100 % one member) |
| Deadline | 18/12/2026 (≈ 19 days from today) |
| Required platform | CoreIOT (ThingsBoard-based, MQTT `app.coreiot.io:1883`) + YoloUNO (ESP32-S3) |
| Hardware | 1 YoloUNO, OhStem AIoT kit (Yolo:Bit = classic ESP32 + expansion board, DHT20, LCD 16x2 I2C, 4-LED RGB module, IR receiver + remote, mini fan, light sensor, soil-moisture sensor, relay, PIR, MG90 servo, ultrasonic distance sensor, 2-channel USB switch, mini USB pump, cables) |
| Gateway host | Windows 11 PC (no Raspberry Pi) |
| Installed tools | PlatformIO Core 6.1.19 with `espressif32` 6.12.0 (Arduino-ESP32 2.0.17), Python 3.14, Docker 29 + Compose, git, gh |
| Report | Must follow `IoTReport_Template.docx`; ≥ 5 references; AI-tool use must be declared |

## 3. Scoring plan

| Code | Element | Pts | Tier | Delivered by |
|---|---|---|---|---|
| T06 | ESP-NOW | 1.5 | Core | Node B ⇄ Node A |
| T07 | On-device web server | 1.0 | Core | Node A |
| T08 | PC gateway: aggregate, upload, distribute commands | 1.0 | Core | Gateway |
| T10 | Gateway monitoring/control UI | 1.0 | Core | Gateway |
| T11 | Templates/profiles + dashboard + remote control | 1.0 | Core | CoreIOT |
| T12 | RuleChain smart features | 1.0 | Core | CoreIOT |
| T13 | Threshold alert notifications | 0.5 | Core | CoreIOT |
| T15 | CoreIOT gateway synced with local gateway | 2.0 | Core | Gateway + CoreIOT |
| T14 | OTA firmware update | 2.0 | **Buffer** | CoreIOT → Gateway → Node A |
| N07 | Self-hosted ThingsBoard on the PC | 1.0 (bonus) | Bonus | Docker |

Core tier = 9.0 points (1 point of margin over the cap). With T14 = 11.0.
Go/no-go for T14 on **12/12**: start it only if every core element already has evidence.

## 4. Architecture

Model: **IoT Gateway model** (allowed by the spec). Node A is the only device on Wi-Fi;
Node B talks to Node A over ESP-NOW; the PC gateway is the only thing that talks to CoreIOT.

```
                         CoreIOT (app.coreiot.io)  ──or──  ThingsBoard CE on the PC (N07)
                           ▲  MQTT 1883, ThingsBoard Gateway API (v1/gateway/*)
                           │  telemetry / attributes ▲      ▼ RPC, shared attributes, OTA info
                           │                         │      │  HTTPS: firmware download
                 ┌─────────┴─────────────────────────┴──────┴───────────┐
                 │ PC Gateway (Python)                                   │
                 │  • bridge local MQTT ⇄ CoreIOT gateway API (T08,T15)  │
                 │  • store-and-forward buffer (SQLite)                  │
                 │  • local web UI :8080 (T10)  • firmware file server   │
                 │  • Mosquitto broker :1883 (Docker)                    │
                 └─────────────────────────┬────────────────────────────┘
                     Wi-Fi LAN, MQTT        │ telemetry ▲   ▼ commands, OTA trigger
                 ┌─────────────────────────┴────────────────────────────┐
                 │ Node A — Garden Controller (YoloUNO, ESP32-S3)        │
                 │  sensors: DHT20, light, soil   actuators: pump, fan,  │
                 │  RGB grow light   local: LCD, IR remote, web :80 (T07)│
                 │  safety interlocks, ESP-NOW hub                       │
                 └─────────────────────────┬────────────────────────────┘
                     ESP-NOW (same channel as the AP)  ▲ telemetry, ACKs  ▼ commands (T06)
                 ┌─────────────────────────┴────────────────────────────┐
                 │ Node B — Tank & Security (Yolo:Bit, ESP32)            │
                 │  sensors: ultrasonic (tank level), PIR                │
                 │  actuators: shade servo, buzzer, 5x5 LED matrix       │
                 └──────────────────────────────────────────────────────┘
```

Users: owner on the CoreIOT dashboard (web/mobile), on the gateway page (PC/LAN), on Node A's
own page (LAN), or at the pot (LCD + IR remote).

## 5. Features

Priority: **R** = required (core tier), **B** = buffer, **X** = bonus.

| ID | Feature (verifiable) | Device | Codes | Pri |
|---|---|---|---|---|
| F01 | Read air temperature (°C) and humidity (%RH) from DHT20 every 10 s | Node A | — | R |
| F02 | Read light level (0–100 %) and soil moisture (0–100 %, calibrated dry/wet points) every 10 s | Node A | — | R |
| F03 | Measure tank water level (cm → %) every 5 s; report PIR motion within 1 s of detection | Node B | — | R |
| F04 | Node B → Node A telemetry over ESP-NOW with sequence numbers and CRC; Node A → Node B commands (shade angle, buzzer) with application ACK and up to 3 retries | Node A, B | T06 | R |
| F05 | Actuators: pump (USB switch), fan (PWM 0–100 %), grow light (4 RGB LEDs), shade servo (0–180°, Node B), buzzer (Node B) | Node A, B | — | R |
| F06 | Safety interlocks enforced on Node A for every command source: pump max 30 s per run, ≥ 5 min between automatic runs, pump refused when tank < 10 % or Node B silent > 60 s | Node A | — | R |
| F07 | LCD shows rotating pages (climate, soil/light, tank, mode + IP); IR remote toggles pump/fan/light/mode | Node A | — | R |
| F08 | Node A web page `http://<node-a-ip>/`: live values every 2 s, buttons for all actuators incl. shade, mode switch, firmware version | Node A | T07 | R |
| F09 | PC gateway aggregates both nodes from local MQTT, uploads to CoreIOT as gateway child devices, routes CoreIOT RPC to the right node, buffers data while offline and flushes on reconnect | Gateway | T08 | R |
| F10 | Gateway ⇄ CoreIOT sync: child devices auto-created and connect/disconnect state mirrored; gateway status telemetry; thresholds/report interval edited on CoreIOT (shared attributes) flow down to the gateway and nodes; the gateway reports its device list and config back | Gateway, CoreIOT | T15 | R |
| F11 | Gateway local page `http://<pc>:8080`: all nodes' live values, online/offline, CoreIOT link state, controls, event log, OTA status — usable without Internet | Gateway | T10 | R |
| F12 | Device profiles for the 3 device types and a dashboard (aliases by profile, so it works as a template) with charts, gauges, control switches, mode selector, threshold settings and an alarm table | CoreIOT | T11 | R |
| F13 | RuleChain automation in AUTO mode: water when soil < threshold and tank OK; fan on when temperature > threshold; grow light on when light < threshold between 06:00–18:00 | CoreIOT | T12 | R |
| F14 | Alarms + email notifications: temperature > 35 °C, tank < 15 %, motion between 22:00–05:00, any node offline > 2 min | CoreIOT | T13 | R |
| F15 | OTA: a new Node A firmware uploaded and assigned on CoreIOT is downloaded by the gateway, checksum-verified, served on the LAN and flashed by Node A, which reports `fw_state` and the new version | All | T14 | B |
| F16 | ThingsBoard CE runs on the PC in Docker; the gateway switches between CoreIOT and local TB with one config value; the same profiles/dashboard/rule chain are imported there | PC | N07 | X |
| F17 | Safety sensors on Node B (added 01/12): flame sensor (local beep + LED at once, `flame` telemetry, *Fire detected* alarm) and MQ-135 (`air_mv`, `air_ratio` to a learned clean-air baseline, *Poor air* alarm) | Node B, CoreIOT | T06, T13 | R |

## 6. Devices and wiring

### Node A — YoloUNO (ESP32-S3)
Pin numbers come from OhStem's Arduino core (`variants/yolo_uno/pins_arduino.h`, core 3.1.3).
The exact Grove port that carries each signal must be confirmed against the board silkscreen
on day 1.

| Function | Module | Port / Arduino pin | GPIO |
|---|---|---|---|
| I2C bus | DHT20 (0x38), LCD 1602 (0x21 per OhStem example) | I2C Grove ports, SDA/SCL | 11 / 12 |
| Light | light sensor (analog) | A0 | 1 (ADC1) |
| Soil moisture | soil sensor (analog) | A2 | 3 (ADC1) |
| Grow light | 4× RGB LED (NeoPixel) | D3 (OhStem example) | 6 |
| Fan | mini fan, PWM | D5 (OhStem example) | 8 |
| Pump | USB switch channel 1 | D7 | 10 |
| Spare | USB switch channel 2 | D8 | 17 |
| IR receiver | IR eye | D9 | 18 |
| Status | on-board RGB LED | RGB_LED | 45 |

ADC1 pins are required because ADC2 cannot be used while Wi-Fi is on.
Pump and fan current may brown-out the board over USB; if Node A resets when the pump
starts, the USB switch gets its own 5 V supply.

### Node B — Yolo:Bit (ESP32) + expansion board (final, 01/12)
Flame sensor on P0 (GPIO 32) and MQ-135 on P1 (GPIO 33) — with ESP-NOW running only
ADC1 (P0, P1, P2 via GPIO 39) can read analog — PIR on P2, ultrasonic trigger/echo on
the P14.P15 port, MG90 servo on the P10 servo header, on-board buzzer, 5×5 RGB matrix
and buttons A/B. P3.P6 and P16.P12 stay free (strapping pins). Full table:
`docs/hardware/wiring.md`. Node B does not join Wi-Fi; it only uses ESP-NOW
(protocol v2 carries the safety sensors).
On the laptop bench (01/12) Node B ran on a second YoloUNO while the kit was missing;
that build is a stopgap and the firmware is to be ported back to the Yolo:Bit.

## 7. Communication

### 7.1 ESP-NOW (Node B ⇄ Node A) — T06
- Channel: Node A is on the router's channel; Node B scans for the router's SSID at boot
  (or, failing that, tries channels 1–13 with a HELLO until Node A answers) and remembers it.
- Peers: Node A's MAC is learned from the HELLO reply, not hard-coded.
- Frame (packed struct, little-endian): `magic(1) version(1) type(1) seq(2) payload(n) crc16(2)`.
  Types: `HELLO`, `TELEMETRY` (tank_cm, tank_pct, motion, motion_count, servo_angle, uptime_s),
  `MOTION_EVENT`, `COMMAND` (cmd_id, op, arg), `ACK` (cmd_id, result).
- Reliability: telemetry is fire-and-forget with seq numbers (Node A counts gaps → packet-loss
  metric). Commands are retried up to 3 times until an ACK with the same `cmd_id` arrives.
- One shared header `espnow_protocol.h` is compiled into both firmwares.

### 7.2 Local MQTT (Node A ⇄ PC gateway)
Broker: Mosquitto on the PC (Docker), host port 1885, LAN only. Node A publishes on behalf of Node B.

| Topic | Direction | Payload (JSON) |
|---|---|---|
| `garden/node-a/telemetry` | A → GW | `{"ts":1764400000000,"temperature":29.1,"humidity":70,"light":55,"soil":41,"tank_pct":72,"pump":false,"pump_ready":true,"fan":0,"grow_light":false,"mode":"auto","rssi":-61}` |
| `garden/node-b/telemetry` | A → GW | `{"tank_pct":72,"tank_cm":8.4,"motion":false,"motion_count":3,"shade":90,"espnow_loss_pct":0.4}` |
| `garden/<node>/event` | A → GW | `{"type":"motion"}`, `{"type":"interlock","reason":"tank_low"}` |
| `garden/<node>/status` | A → GW (retained, LWT) | `{"online":true,"fw":"1.0.0","ip":"192.168.1.23"}` |
| `garden/<node>/cmd` | GW → A | `{"id":17,"method":"setPump","params":{"on":true,"duration":15}}` |
| `garden/<node>/cmd/resp` | A → GW | `{"id":17,"ok":true,"result":{...}}` |
| `garden/node-a/config` | GW → A (retained) | thresholds, report interval |
| `garden/node-a/ota` | GW → A | `{"url":"http://<pc>:8080/fw/<file>.bin","version":"1.1.0","sha256":"..."}` |

RPC methods: `setPump{on,duration}`, `setFan{level}`, `setGrowLight{on,color}`, `setMode{mode}`,
`setShade{angle}` and `buzz{ms}` (forwarded to Node B), `getState{}`.

### 7.3 CoreIOT (gateway ⇄ cloud) — T08, T15
The gateway is one CoreIOT device with **"Is gateway"** enabled and uses the standard
ThingsBoard Gateway MQTT API with its access token:
- `v1/gateway/connect` / `disconnect` — mirror node online state; child devices
  `SG-NodeA-Controller` (profile `garden-controller`) and `SG-NodeB-Tank` (profile `garden-tank`)
  are created automatically on first connect.
- `v1/gateway/telemetry`, `v1/gateway/attributes` — child data (with device timestamps).
- Subscribe `v1/gateway/attributes` (shared-attribute updates incl. `fw_*`) and `v1/gateway/rpc`
  (server RPC to child devices; replies on the same topic).
- Gateway's own channel: `v1/devices/me/telemetry` (nodes_online, msgs_up/down, buffer_len,
  cloud_rtt_ms, uptime), `v1/devices/me/attributes` (shared config: thresholds, report interval →
  pushed to nodes; client attribute `devices` with the current child list),
  `v1/devices/me/rpc/request/+` (e.g. `listDevices`, `resyncConfig`).

Store-and-forward: when the cloud link is down, telemetry goes into SQLite with original
timestamps and is replayed in order after reconnect.

## 8. Components

### 8.1 Firmware (PlatformIO, Arduino framework)
- One PlatformIO project, two environments: `node_a` (board based on `esp32-s3-devkitc-1`,
  4 MB flash, `min_spiffs.csv` partitions so each OTA slot is 1.9 MB, USB CDC on boot) and
  `node_b` (board `esp32dev`). Pin maps live in our own `pins_*.h`, copied from the OhStem
  variant files with attribution, so the stock platform can be used.
- Libraries: PubSubClient, ArduinoJson 7, Adafruit NeoPixel, LiquidCrystal_I2C, DHT20 (RobTillaart),
  IRremote, ESP32Servo; ESP32 core `WebServer`, `HTTPUpdate`, `esp_now`, `Preferences`.
- Node A tasks (FreeRTOS or a cooperative loop): sensors, actuators + interlocks, MQTT, ESP-NOW,
  web server, LCD/IR. Wi-Fi + MQTT reconnect with back-off. NTP time for timestamps.
- Node A local fallback: if the gateway is unreachable for > 60 s while in AUTO, Node A applies
  the last thresholds itself (simple version of F13) until the link returns.
- Web page (T07) is a single HTML/JS file embedded in flash, talking to `/api/state` and
  `/api/cmd` (JSON).

### 8.2 PC gateway (Python 3.12+)
- `paho-mqtt` 2.x for both the local broker and the cloud, FastAPI + Uvicorn for the local UI
  and the firmware file server, SQLite for buffer + event log, `httpx` for firmware download.
- Config: `gateway/config.yaml` (non-secret) + `gateway/.env` (tokens); `--target coreiot|local`
  picks the cloud profile.
- Local UI (T10): one page, server-sent events for live values, controls that publish the same
  `cmd` messages as CoreIOT RPC, tables for events and OTA progress.
- Infrastructure: `infra/docker-compose.yml` with `mosquitto` (always) and `thingsboard`
  (profile `local-tb`, image `thingsboard/tb-postgres`, HTTP 9090, MQTT mapped to 1884 so it
  does not clash with Mosquitto).

### 8.3 CoreIOT configuration (exported as JSON into `coreiot/`)
- Device profiles: `garden-gateway`, `garden-controller`, `garden-tank` with alarm rules
  (F14) and the profile's rule chain.
- Thresholds are shared attributes of `SG-NodeA-Controller` (edited on the dashboard, pushed
  to Node A through the gateway). Node A's telemetry carries the tank level and a `pump_ready`
  flag it computes from its interlock, so every automation decision needs only Node A's own
  message plus its shared attributes (no asset needed).
- Rule chain (T12): Node A telemetry enriched with its shared attributes → filter/transform
  branches → `rpc call request` (`setPump`/`setFan`/`setGrowLight`) only when the desired state
  differs from the reported one; Node B night motion → `Night motion` alarm + `buzz` RPC;
  inactivity events → `Node offline` alarm. Decisions are logged as events.
- Notifications (T13): profile alarm rules create/clear alarms → a Notification center rule
  ("Alarm" trigger) sends an email to the student. If CoreIOT's system mail server does not
  deliver, fallback: rule chain `to email` + `send email` nodes with the student's own SMTP
  (e.g. a Gmail app password, kept only in CoreIOT and scrubbed from the export).
  Dashboard alarm widget as well.
- Dashboard (T11): states for Overview, Node A, Node B, Gateway, Alarms; entity aliases by
  device profile so the same dashboard works on local ThingsBoard (N07).

### 8.4 OTA (T14, buffer tier)
1. Build Node A firmware with a bumped `FW_VERSION`; upload the `.bin` as an OTA package
   (title `garden-node-a`) on CoreIOT and assign it to `SG-NodeA-Controller`.
2. CoreIOT sets `fw_title`, `fw_version`, `fw_checksum(_algorithm)`, `fw_size` → delivered to the
   gateway via `v1/gateway/attributes`.
3. Gateway reports `fw_state=DOWNLOADING` for Node A, downloads the binary through the
   ThingsBoard device HTTP firmware API using Node A's access token (copied from CoreIOT into
   `.env`), verifies the checksum → `DOWNLOADED`, `VERIFIED`.
4. Gateway publishes `garden/node-a/ota`; Node A reports `UPDATING`, runs `HTTPUpdate` from the
   gateway's file server, reboots, then reports `current_fw_version` and `fw_state=UPDATED`
   (or `FAILED` + reason). The OTA dashboard widget shows the progression.

## 9. Repository layout (GitHub)

```
smart-garden-iot/
├── firmware/            # PlatformIO project, envs node_a + node_b
│   ├── include/         # ESP-NOW protocol header, pins_*.h, config.example.h
│   ├── src/node_a/ src/node_b/
│   └── platformio.ini
├── gateway/             # Python gateway + local UI (+ tests)
├── coreiot/             # exported profiles, dashboard, rule chain (secrets scrubbed)
├── infra/               # docker-compose: Mosquitto, ThingsBoard CE (N07)
├── tools/               # measurement scripts (latency, packet loss, OTA timing)
├── docs/                # design, diagrams, screenshots, report sources
└── README.md            # = report Chapter 6
```
Secrets: `config.h`, `.env` are git-ignored; `config.example.h`, `.env.example` are committed.

## 10. Measurement and evidence plan (report Chapter 4)

| Metric | Method | Target |
|---|---|---|
| Sensor → CoreIOT dashboard latency | device timestamp vs server-received time, 30 samples | < 3 s |
| Dashboard command → actuator | RPC timestamps in gateway log + node log, 20 samples | < 2 s |
| ESP-NOW packet loss | seq gaps over 1 000 packets at 1 m / 5 m / 10 m | < 2 % at 5 m |
| ESP-NOW command success | 100 commands, success with ≤ 3 retries | ≥ 99 % |
| Outage recovery | unplug Internet 5 min, count buffered vs. replayed points | 0 points lost |
| Alert latency | threshold crossing → alarm on dashboard / email received, 10 samples | < 5 s / < 60 s |
| OTA duration | assign on CoreIOT → `UPDATED`, 5 runs | < 90 s |

Evidence per element is collected as it is finished (screenshot + log + note of the video
timestamp) into `docs/evidence/`, so the report is assembled, not reconstructed.

## 11. Schedule

| Dates | Work |
|---|---|
| 29–30/11 | Design + plan; day-1 hardware check (flash both boards, confirm pins, flash size, CoreIOT features) |
| 01–03/12 | Node A firmware: sensors, actuators, interlocks, LCD, IR, web page (T07) |
| 03–05/12 | Node B firmware + ESP-NOW link (T06) |
| 05–08/12 | PC gateway: local MQTT, CoreIOT gateway API, buffer, local UI (T08, T10, T15) |
| 08–10/12 | CoreIOT profiles, asset, dashboard, rule chain, alarms + email (T11–T13) |
| 10–12/12 | N07 local ThingsBoard; **12/12 go/no-go for OTA** |
| 12–14/12 | OTA (T14) if go; otherwise more testing/polish |
| 14–16/12 | Measurements, screenshots, demo video (5–10 min) |
| 16–18/12 | Report in the template, README, final check, submit |

## 12. Risks and fallbacks

| Risk | Fallback |
|---|---|
| A CoreIOT feature behaves differently than in ThingsBoard docs (all four menus — rule chains, OTA, notifications, "Is gateway" — are confirmed present) | Prototype each against CoreIOT early (gateway API on day 5, OTA package upload on day 10); local ThingsBoard (N07) for debugging only |
| CoreIOT system mail does not deliver | Rule-chain `send email` node with own SMTP |
| ESP-NOW and Wi-Fi channel mismatch | Channel scan + HELLO on all channels; router channel pinned for the demo |
| Pump/fan brown-out | Separate 5 V supply for the USB switch |
| Windows firewall blocks MQTT/UI ports | Documented firewall rules for 1885, 8080 |
| Python 3.14 wheels missing | Use a 3.12 virtual environment |
| Node A firmware too big for the OTA slot | `min_spiffs` partitions; if the board really has 16 MB flash, use a larger table |

## 13. Decisions

Made by the student: smart-garden topic; PC as gateway; YoloUNO + Yolo:Bit; claimed elements
T06, T07, T08, T10–T15; bonus N07; solo; deadline 18/12; email for alerts; report in English;
a custom-written gateway using the ThingsBoard Gateway API is acceptable for T15.

Made by Claude (open to change): gateway model with Node A as the only Wi-Fi node;
Mosquitto in Docker; PlatformIO with Arduino-ESP32 2.0.17 instead of the OhStem core 3.1.3;
Python gateway with FastAPI; gateway-mediated OTA; OTA as the buffer tier;
English for code, README and this document. Also (builder-level calls):
- Default thresholds (editable on the dashboard): soil dry < 35 %, fan 50 % > 33 °C and 100 %
  > 35 °C, grow light on < 30 % light between 06:00 and 18:00 (hours editable), pump blocked
  < 10 % tank, alarms at > 35 °C and < 15 % tank. Time zone Asia/Ho_Chi_Minh for the day/night
  rules.
- Demo network: a home router or phone hotspot without client isolation (campus Wi-Fi often
  blocks device-to-device traffic). The router channel is fixed for the demo.
- Yolo:Bit pin numbers are taken from OhStem's `variants/yolobit/pins_arduino.h`; the ultrasonic
  module type (trigger/echo vs. single-pin) and the USB switch logic level are confirmed on the
  bench on day 1.

Bench decisions by the student, 01/12 (laptop bring-up; details in
`docs/handoff/2026-12-01-laptop-bench.md`):
- Final hardware: one YoloUNO = Node A, the AIoT kit's Yolo:Bit = Node B (after a
  day of running Node B on a borrowed YoloUNO). YoloUNO flash is 16 MB, so Node A
  uses `default_16MB.csv` partitions.
- Flame sensor and MQ-135 added to Node B (F17), with *Fire detected* (CRITICAL) and
  *Poor air* (WARNING, `air_ratio` > 1.5, clear < 1.3) alarms.
- Network: a 2.4 GHz phone hotspot (campus HCMUT01 is WPA2-Enterprise on 5 GHz).
- Firmware unit tests run in Docker on the laptop (`tools/test_native.ps1`).

Bench decisions, 01/12 evening (student asked Claude to decide on the cable shortage):
- Not enough cables for the ultrasonic: the MQ-135 is unplugged and its cable goes to the
  ultrasonic, because the tank level (F03) drives the pump interlock and the *Tank low*
  alarm, while the MQ-135 is an add-on that the Yolo:Bit ADC barely reads (~50 mV output).
- Sensors without a suitable environment are **simulated on Node A** (`lib/garden_sim`):
  soil, light, tank, flame and air, each switchable between real and simulated by serial
  command or on the Node A page. The simulated garden reacts to the pump (soil wetter, tank
  lower) and dries over time. Telemetry always names the simulated sensors in `sim`, so the
  report and the demo can declare them. Default: soil + air.
- Node B firmware targets the Yolo:Bit again (`node_b`); the YoloUNO build is `node_b_uno`.

Bench decisions, 02/12 (desktop):
- The kit's Yolo:Bit is the ESP32-S3 revision; `node_b` targets it (GPIOs read from the board's
  own firmware), `node_b_esp32` keeps the classic-ESP32 map. Node B's buzzer is capped at 200 ms
  and silent at boot (the student found it too loud).
- RuleChain watering is an *automatic* run: its `setPump` carries `"auto": true`, so Node A's
  interlock applies the 5-minute minimum interval and reports `pump_ready=false` meanwhile
  (before, a constantly dry sensor could be watered every ~25 s). People's commands (dashboard,
  web page, IR) are not limited by the interval.

## 14. Answered questions (29/11)
1. CoreIOT account shows: editable Rule chains, OTA updates, Notification center, "Is gateway".
2. No reference example for T15 was shown; a custom gateway is acceptable.
3. Alerts by email.
4. Report in English.
