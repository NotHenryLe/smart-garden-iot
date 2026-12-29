# Smart Garden IoT

Course project for *Internet of Things* (CO3037), HCMUT, semester 261 — Lê Quốc Hoàng
(2352349), group CC01.

Smart Garden looks after a plant pot and its water tank. A **YoloUNO** (ESP32-S3) garden
controller and a **Yolo:Bit** (ESP32-S3) tank-and-safety node talk over **ESP-NOW**; a
**Python IoT gateway** on a PC collects their data from a local MQTT broker, forwards it
to **CoreIOT** through the ThingsBoard Gateway API and relays dashboard and rule-chain
commands back to the devices. The same configuration also runs on a self-hosted
ThingsBoard CE.

**Demo video:** [Google Drive folder](https://drive.google.com/drive/folders/1flvC-S2XX6UaJ1lQZ1e9OOdDZiWF1NEJ)
(sign in with an HCMUT account to view).

| Code | Technology element | Where |
|---|---|---|
| T06 | ESP-NOW between Node B and Node A | `firmware/lib/garden_proto`, `firmware/src/node_a/espnow_hub.cpp`, `firmware/src/node_b/espnow_link.cpp` |
| T07 | Web server on Node A | `firmware/src/node_a/web_ui.cpp`, `web_page.h` |
| T08 | IoT gateway on a PC | `gateway/smart_gateway/` |
| T10 | Gateway monitoring/control page | `gateway/smart_gateway/local_api.py`, `static/index.html` |
| T11 | Device profiles and dashboard template | `coreiot/profiles.py`, `coreiot/dashboards/smart_garden.json` |
| T12 | RuleChain automation | `coreiot/rule_chains/garden_automation.json` |
| T13 | Alarms and e-mail notifications | `coreiot/profiles.py`, [coreiot/README.md](coreiot/README.md#e-mail-alerts-t13) |
| T14 | OTA firmware update through the gateway | `gateway/smart_gateway/ota.py`, `firmware/src/node_a/ota_client.cpp` |
| T15 | CoreIOT gateway synchronised with the local gateway | `gateway/smart_gateway/router.py`, `tb_api.py` |
| N07 | Self-hosted ThingsBoard | `infra/docker-compose.yml` |

The design, the measurements and the evidence for each element are in the project report;
this README covers installing, configuring and running the code. The wiring is in
section 3.4.

## 1. Repository layout

```
smart-garden-iot/
├── firmware/                 PlatformIO project (Arduino-ESP32 2.0.17)
│   ├── include/              pin maps, fw_config.h, secrets.example.h
│   ├── lib/                  garden_proto (ESP-NOW frames), garden_logic (interlock,
│   │                         automation), garden_msgs (MQTT JSON), garden_sim (simulation)
│   ├── src/node_a/           Node A: garden controller (YoloUNO)
│   ├── src/node_b/           Node B: tank & safety node (Yolo:Bit)
│   └── test/                 unit tests of lib/ (native environment)
├── gateway/                  Python IoT gateway
│   ├── smart_gateway/        router, MQTT links, buffer, OTA manager, local page (static/)
│   ├── tests/                unit tests; tests/integration runs against ThingsBoard
│   ├── config.yaml           settings (no secrets)
│   └── .env.example          device tokens template
├── coreiot/                  provision.py, profiles, rule chain and dashboard (JSON), .env.example
├── infra/                    Docker Compose: Mosquitto broker, ThingsBoard CE
└── tools/sim_nodes.py        simulated Node A/B used by the integration tests
```

## 2. Requirements

**Hardware**
- 1 × OhStem YoloUNO (ESP32-S3) with: DHT20, LCD 1602 I2C, light sensor, soil-moisture
  sensor, 4-LED RGB module, mini fan, 2-channel USB switch + mini USB pump, IR receiver
  and remote.
- 1 × OhStem Yolo:Bit (ESP32-S3) on the AIoT expansion board with: flame sensor, PIR,
  ultrasonic distance sensor, MG90 servo (buzzer and 5×5 matrix are on the board).
- A PC on the same **2.4 GHz** network as the boards (router or phone hotspot without
  client isolation), USB cables.

**Software** (versions used)
- Windows 10/11 (the commands below use PowerShell; Linux/macOS work with `/` paths).
- Git; Python 3.12 or newer; Docker Desktop with Compose.
- PlatformIO Core 6.1 (or VS Code with the PlatformIO IDE extension); the platform
  `espressif32@6.12.0` is installed automatically on the first build.
- A CoreIOT account (https://app.coreiot.io) with tenant-administrator rights.

## 3. Installation and configuration

### 3.1 Clone and install the gateway

```powershell
git clone https://github.com/NotHenryLe/smart-garden-iot.git
cd smart-garden-iot
python -m venv gateway\.venv
gateway\.venv\Scripts\python.exe -m pip install -e "gateway[dev]"
```

### 3.2 Start the MQTT broker (and, for N07, ThingsBoard)

```powershell
docker compose -f infra/docker-compose.yml up -d mosquitto
docker compose -f infra/docker-compose.yml --profile local-tb up -d
```

Mosquitto listens on host port **1885**; ThingsBoard CE on http://localhost:9090
(device MQTT on 1884). The second command is only needed for the self-hosted server.

Allow the nodes to reach the PC (PowerShell **as administrator**; the network profile
must be *Private*):

```powershell
New-NetFirewallRule -DisplayName "Smart Garden MQTT" -Direction Inbound -Protocol TCP -LocalPort 1885 -Action Allow -Profile Private
```

```powershell
New-NetFirewallRule -DisplayName "Smart Garden gateway page" -Direction Inbound -Protocol TCP -LocalPort 8080 -Action Allow -Profile Private
```

### 3.3 Create the CoreIOT objects

1. Copy `coreiot/.env.example` to `coreiot/.env` and fill in your CoreIOT login
   (`TB_USER`, `TB_PASSWORD`).
2. Run the provisioning script. It creates the device profiles with their alarms, the
   *Garden automation* rule chain, the devices `SG-Gateway` (Is gateway),
   `SG-NodeA-Controller` and `SG-NodeB-Tank`, the default thresholds and the *Smart
   Garden* dashboard, and writes the gateway tokens into `gateway/.env`. Accounts with
   two-factor authentication are asked for the e-mailed code.

   ```powershell
   gateway\.venv\Scripts\python.exe coreiot\provision.py --env-prefix COREIOT
   ```

   For the self-hosted ThingsBoard (N07) use its test tenant:

   ```powershell
   $env:TB_URL="http://localhost:9090"; $env:TB_USER="tenant@thingsboard.org"; $env:TB_PASSWORD="tenant"; gateway\.venv\Scripts\python.exe coreiot\provision.py --env-prefix LOCAL
   ```

3. E-mail alerts are a Notification center rule created once in the CoreIOT web UI:
   follow [coreiot/README.md → E-mail alerts](coreiot/README.md#e-mail-alerts-t13).

The rule chain and the dashboard can also be imported by hand from
`coreiot/rule_chains/garden_automation.json` and `coreiot/dashboards/smart_garden.json`.

### 3.4 Configure the firmware

Copy `firmware/include/secrets.example.h` to `firmware/include/secrets.h` and set:

```c
#define WIFI_SSID "your-2.4GHz-network"
#define WIFI_PASS "your-password"
#define MQTT_HOST "192.168.1.66"   // the PC's IPv4 address (ipconfig)
#define MQTT_PORT 1885
```

Wire the modules as below; the GPIO numbers are in `firmware/include/pins_node_a.h` and
`pins_node_b.h`. Calibration values (soil dry/wet raw points, tank empty/full distances, IR
key codes) are in `firmware/include/fw_config.h`.

**Node A — YoloUNO**

| Module | Port | GPIO |
|---|---|---|
| DHT20 (0x38), LCD 1602 I2C (0x21) | I2C1, I2C2 | SDA 11 / SCL 12 |
| Light sensor | A1-A0 | 1 |
| Soil-moisture sensor | A3-A2 | 3 |
| 4× RGB LED module | D4-D3 | 6 |
| Mini fan | D6-D5 | 8 (GPIO 9 held LOW) |
| USB switch, pump on output 1 | D8-D7 | 10 |
| IR receiver | D10-D9 | 18 |

**Node B — Yolo:Bit on the AIoT expansion board**

| Module | Port | GPIO |
|---|---|---|
| Flame sensor | P0 | 1 |
| PIR | P2 | 4 |
| Ultrasonic sensor (trigger / echo) | P14.P15 | 21 / 10 |
| Servo MG90 | P10 servo header | 16 |

Analog sensors must stay on ADC1 pins (GPIO 1–10): ADC2 does not work while Wi-Fi or
ESP-NOW runs. The pump and the fan draw from Node A's USB supply; if the YoloUNO resets when
the pump starts, give the USB switch its own 5 V supply. An older Yolo:Bit with a classic
ESP32 uses other GPIOs: build `node_b_esp32` for it.

## 4. Build, flash and run

Flash both boards (find the COM ports in Device Manager or with `pio device list`):

```powershell
pio run -d firmware -e node_a -t upload --upload-port COM7
```

```powershell
pio run -d firmware -e node_b -t upload --upload-port COM5
```

A Yolo:Bit that still runs the factory MicroPython cannot be reset by the uploader: hold
button B while plugging in the USB cable (or run `machine.bootloader()` in its REPL), then
upload. An older Yolo:Bit with a classic ESP32 uses `-e node_b_esp32`.

Power-on order: **broker → gateway → Node A → Node B**. Start the gateway:

```powershell
gateway\.venv\Scripts\python.exe -m smart_gateway --target coreiot
```

Use `--target local` for the self-hosted ThingsBoard.

### Check that the system works

| Where | What you should see |
|---|---|
| Node A | LCD pages every 3 s; page 3 shows the IP address; status LED green (amber = Wi-Fi but no broker) |
| Node B | top-left dot of the matrix green (linked to Node A over ESP-NOW) |
| http://localhost:8080 | badge *cloud: coreiot connected*, both nodes *online*, values updating, events (motion, commands) |
| http://&lt;Node A IP&gt;/ | Node A's own page with live values and controls |
| CoreIOT → Dashboards → *Smart Garden* | sensor cards and charts updating every 10 s, *Nodes online* = 2 |

## 5. Using the system

- **Modes**: in *AUTO* the rule chain waters (soil below *Water below*), runs the fan at
  50 % / 100 % above the two temperature thresholds and switches the grow light within its
  hours; in *MANUAL* only people's commands act. Switch from the dashboard, either web
  page or the IR remote (key 0).
- **Thresholds** are edited in the dashboard's *Automation thresholds* card; the gateway
  pushes them to Node A within seconds.
- **Safety**: every pump command is limited to 30 s; automatic watering waits at least
  5 min between runs; the pump is refused when the tank is below 10 % or unknown.
- **Simulation**: on Node A's page (*Simulation* panel) or its serial console:
  `sim` (status), `sim soil 20`, `sim tank 80`, `sim flame 1`, `sim <sensor> real`,
  `sim off`. Simulated inputs are always listed in the `sim` telemetry key and on the
  dashboard card *Simulated (Node A)*.

### Firmware update over the air (T14)

Node A flashed over USB runs 1.1.0. To update it from CoreIOT:

1. Build the new image (the `node_a_next` environment is the same firmware as 1.2.0):

   ```powershell
   pio run -d firmware -e node_a_next
   ```

2. CoreIOT → *Advanced features* → *OTA updates* → **+**: title `garden-node-a`,
   version `1.2.0`, device profile `garden-controller`, upload
   `firmware/.pio/build/node_a_next/firmware.bin`, checksum algorithm SHA-256 (leave the
   checksum empty so CoreIOT computes it).
3. *Entities* → *Devices* → `SG-NodeA-Controller` → edit → *Assigned firmware*
   `garden-node-a 1.2.0` → save. The gateway must be running.
4. Watch the progress on the gateway page (*Node A firmware … OTA: …*) and in the
   device's latest telemetry: `DOWNLOADING`, `DOWNLOADED`, `VERIFIED`, `UPDATING`,
   `UPDATED`. Node A's LCD shows *OTA 1.2.0 nn %* and the board restarts on 1.2.0.

A failed update (`FAILED`, reason in `fw_error`) leaves Node A on its old firmware. A new
firmware that cannot connect to the broker within 2 minutes is rolled back by Node A
itself; `pio run -d firmware -e node_a_broken` builds such a 1.2.1 image to show it.
Assigning the same package again does not restart a failed update: assign another
version, or restart the gateway.

## 6. Tests

```powershell
pio test -d firmware -e native
```

```powershell
gateway\.venv\Scripts\python.exe -m pytest gateway/tests coreiot/tests --ignore=gateway/tests/integration
```

The integration tests run the gateway, simulated nodes and the rule chain against the
self-hosted ThingsBoard. Start it first and switch the real boards off, because the tests
use the same broker:

```powershell
$env:RUN_INTEGRATION="1"; gateway\.venv\Scripts\python.exe -m pytest gateway/tests/integration
```

## 7. Troubleshooting

| Symptom | Cause and fix |
|---|---|
| Every command from the gateway or the dashboard times out | Node A cannot reach the broker: the PC's IP address changed. Update `MQTT_HOST`, re-flash Node A, and reserve the PC's address in the router |
| Node B's matrix dot stays red | Node B searches the router's channel at boot; check that Node A is on Wi-Fi and the network is 2.4 GHz |
| Fan or grow light switch back right after a manual command | Node A is in AUTO mode and the rule chain corrects the state; switch to MANUAL |
| The pump does not start | See *Last refusal* on Node A's page: `tank_low`, `tank_unknown`, `node_b_stale` or `too_soon` (5-min interval) |
| No e-mail for an alarm | Check the Notification center rule and the Spam folder |
| OTA stops at `VERIFIED` | Node A is offline or cannot reach port 8080 on the PC: check the firewall rule for 8080 and `public_host` in `config.yaml` |

## 8. Credits

- OhStem board packages and pin maps: https://github.com/AITT-VN/ohstem_arduino_board
- ThingsBoard Gateway MQTT API and rule engine: https://thingsboard.io/docs/
- Libraries: ArduinoJson, PubSubClient, Adafruit NeoPixel, LiquidCrystal_I2C, DHT20
  (Rob Tillaart), IRremote, paho-mqtt, FastAPI, Uvicorn, httpx, PyYAML, python-dotenv.
