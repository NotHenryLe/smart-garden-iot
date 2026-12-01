# Smart Garden IoT Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A smart-garden system (YoloUNO controller, Yolo:Bit tank/security node, PC gateway, CoreIOT) that earns T06, T07, T08, T10–T15 and N07 with evidence, by 18/12/2026.

**Architecture:** Node B (Yolo:Bit) → ESP-NOW → Node A (YoloUNO) → local MQTT (Mosquitto on the PC) → Python gateway → ThingsBoard Gateway MQTT API → CoreIOT (or a local ThingsBoard CE for N07). Pure logic (protocol, interlocks, message formats, routing) is unit-tested on the PC; hardware glue is verified on the bench by the student.

**Tech Stack:** PlatformIO `espressif32@6.12.0` (Arduino-ESP32 2.0.17) + Unity native tests; ArduinoJson 7, PubSubClient, Adafruit NeoPixel, LiquidCrystal_I2C, DHT20 (RobTillaart), IRremote 4; Python 3.12 (`paho-mqtt` 2, FastAPI, Uvicorn, httpx, PyYAML, python-dotenv, pytest); Docker Compose (Mosquitto 2, ThingsBoard CE).

**Spec:** `docs/design/2026-11-29-smart-garden-design.md`

## Global Constraints

- Repository root: `D:\IoT_Assignment` (becomes the GitHub repo). The lecturer's PDF/DOCX stay untracked (listed in `.gitignore`).
- Code, comments, README and report in English. Commit messages: conventional (`feat:`, `fix:`, `test:`, `docs:`, `chore:`), ending with the attribution trailer.
- Secrets never committed: `firmware/include/secrets.h` (from `secrets.example.h`), `gateway/.env` (from `.env.example`), `coreiot/.env`.
- Device names: `SG-Gateway` (profile `garden-gateway`, "Is gateway"), `SG-NodeA-Controller` (profile `garden-controller`), `SG-NodeB-Tank` (profile `garden-tank`). Local node ids: `node-a`, `node-b`.
- Ports on the PC: Mosquitto 1885 (host port; 1883 inside the container — 1883 on this PC is used by another project), gateway UI + firmware server 8080, local ThingsBoard HTTP 9090, local ThingsBoard MQTT 1884.
- CoreIOT: MQTT `app.coreiot.io:1883`, HTTP base `https://app.coreiot.io`.
- Firmware identity: title `garden-node-a`, `FW_VERSION "1.0.0"` (OTA demo bumps to `1.1.0`).
- Timing: Node A reports every 10 s; Node B tank every 5 s; motion sent within 1 s; node considered offline after 30 s silence (gateway) / Node B stale after 60 s (Node A); RPC timeout 10 s.
- Default thresholds: `soil_dry=35` %, `fan_on_c=30.0` °C, `light_low=30` %, `tank_block=10` %, `pump_max_s=30`, `auto_min_interval_s=300`. Alarms: temperature > 35 °C (clear < 33), tank < 15 % (clear ≥ 20), motion 22:00–05:00, node inactive > 120 s.
- Time zone Asia/Ho_Chi_Minh (POSIX TZ `ICT-7`; rule-chain hour = `(floor(ts/3600000) + 7) % 24`).
- Steps marked **[You]** need the student's hands (hardware, CoreIOT UI, Windows settings, passwords); everything else Claude runs.

## Review Focus

1. Network drops while the pump runs → the pump still stops at its deadline (interlock runs from `loop()`, never waits on Wi-Fi/MQTT). Test: Task 4 `test_pump_stops_at_deadline_without_further_calls`.
2. Node B reboots and its sequence restarts at 0 → loss statistics must not jump by ~65 000. Test: Task 3 `test_seq_reset_is_restart_not_loss`.
3. Cloud link down for minutes, then back → buffered points replayed oldest-first, no duplicates, live points not overtaking buffered ones. Test: Task 13 `test_live_points_queue_behind_buffer`.
4. CoreIOT sends an RPC to a node that is offline or never answers → an error reply within 10 s, never a silent hang. Tests: Task 13 `test_rpc_to_offline_node_fails_fast`, `test_rpc_timeout_replies_error`.
5. A sensor is unplugged (DHT20 read fails, ultrasonic no echo) → its keys are omitted and `sensor_error` is set; the pump treats an unknown tank level as "not OK". Tests: Task 4 `test_unknown_tank_blocks_pump`, Task 5 `test_invalid_climate_omits_keys`.

---

## Schedule

| Dates | Tasks |
|---|---|
| 29–30/11 | 1, 2, 3, 4, 5 |
| 01–03/12 | 6, 7, 8 |
| 03–05/12 | 9, 10 |
| 05–08/12 | 11, 12, 13, 14, 15 |
| 08–10/12 | 16, 17, 18 |
| **12/12** | Go/no-go for OTA: go only if Tasks 1–18 have evidence in `docs/evidence/` |
| 12–14/12 | 19, 20 |
| 14–18/12 | 21, 22 |

## File Structure

```
.gitignore  README.md
infra/docker-compose.yml               Mosquitto + ThingsBoard CE (profile local-tb)
infra/mosquitto/mosquitto.conf
firmware/platformio.ini                envs node_a, node_b, native
firmware/include/fw_config.h           versions, intervals, default thresholds, calibration
firmware/include/pins_node_a.h         YoloUNO GPIOs (from OhStem variant yolo_uno)
firmware/include/pins_node_b.h         Yolo:Bit GPIOs (from OhStem variant yolobit)
firmware/include/secrets.example.h     WIFI_SSID, WIFI_PASS, MQTT_HOST
firmware/lib/garden_proto/             ESP-NOW frames, CRC, sequence tracking (pure C++)
firmware/lib/garden_logic/             conversions, PumpInterlock, local_auto (pure C++)
firmware/lib/garden_msgs/              JSON command parsing + telemetry building (ArduinoJson)
firmware/src/node_a/                   main, sensors, actuators, local_ui, net, commands, espnow_hub, web_ui, web_page.h, ota_client
firmware/src/node_b/                   main, tank, motion, shade, feedback, espnow_link
firmware/test/test_proto|test_logic|test_msgs/
gateway/pyproject.toml  gateway/config.yaml  gateway/.env.example
gateway/smart_gateway/                 config, tb_api, local_api, store, router, links, ota, web, static/index.html, __main__
gateway/tests/                         unit tests; tests/integration/ (needs Docker stack)
coreiot/provision.py  coreiot/rule_chains/garden_automation.json  coreiot/dashboards/smart_garden.json  coreiot/README.md
tools/sim_nodes.py  tools/measure_e2e.py  tools/measure_rpc.py  tools/measure_outage.py
docs/evidence/                         screenshots, logs, measurements.md, evidence.md (T-code → proof)
```

---

### Task 1: Repository, Docker stack and local ThingsBoard (N07)

**Files:**
- Create: `.gitignore`, `README.md` (title + one-paragraph summary + "see docs/"), `infra/docker-compose.yml`, `infra/mosquitto/mosquitto.conf`, `docs/evidence/evidence.md`

**Interfaces:**
- Produces: Mosquitto on `localhost:1885` (anonymous, LAN only); ThingsBoard CE on `http://localhost:9090` + MQTT `1884` under compose profile `local-tb`; default local tenant `tenant@thingsboard.org` / `tenant` (local test credentials).

- [ ] **Step 1:** `git init -b main`; `.gitignore` covers `.pio/`, `.venv/`, `__pycache__/`, `*.env`, `.env`, `secrets.h`, `gateway/data/`, `gateway/fw/`, `Project_Annoucement_IoT.pdf`, `IoTReport_Template.docx`, `~$*`.
- [ ] **Step 2: [You]** Read the ThingsBoard version shown by CoreIOT (Help/About or page footer) and tell Claude. Claude pins the ThingsBoard image to that version (the all-in-one PostgreSQL image from thingsboard.io's "Docker (Windows)" install page); if no exact tag exists, the nearest older patch of the same minor.
- [ ] **Step 3:** Write `mosquitto.conf` (`listener 1883 0.0.0.0`, `allow_anonymous true`, `persistence false`) and the compose file: service `mosquitto` (`eclipse-mosquitto:2`, port 1883) always on; service `thingsboard` with `profiles: [local-tb]`, ports `9090:9090`, `1884:1883`, named volumes for data and logs.
- [ ] **Step 4: Verify broker**
  Run: `docker compose -f infra/docker-compose.yml up -d mosquitto` then `docker exec <mosquitto> mosquitto_sub -t test -C 1 -W 5 & docker exec <mosquitto> mosquitto_pub -t test -m hi`
  Expected: `hi` printed.
- [ ] **Step 5: Verify ThingsBoard**
  Run: `docker compose -f infra/docker-compose.yml --profile local-tb up -d`; wait until `curl -s -o /dev/null -w "%{http_code}" http://localhost:9090/login` returns `200` (first start can take ~3 min); log in via REST `POST /api/auth/login` with the local tenant credentials.
  Expected: a JWT in the response. Save a screenshot of the TB login page to `docs/evidence/n07_tb_running.png` (N07 evidence starts here).
- [ ] **Step 6: Commit** `chore: scaffold repo and docker stack (mosquitto, thingsboard ce)`

### Task 2: Firmware project skeleton

**Files:**
- Create: `firmware/platformio.ini`, `firmware/include/{fw_config.h,pins_node_a.h,pins_node_b.h,secrets.example.h}`, `firmware/src/node_a/main.cpp`, `firmware/src/node_b/main.cpp`, `firmware/test/test_smoke/test_main.cpp`

**Interfaces:**
- Produces: envs `node_a` (board `esp32-s3-devkitc-1`, `board_upload.flash_size = 4MB`, `board_build.partitions = min_spiffs.csv`, flags `-DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=1`, `build_src_filter = +<node_a/>`), `node_b` (board `esp32dev`, `+<node_b/>`), `native` (`platform = native`, Unity). `framework = arduino` only in the two ESP envs. C++17 everywhere.
- `pins_node_a.h` (namespace `pins`): `I2C_SDA=11, I2C_SCL=12, LIGHT=1 (A0), SOIL=3 (A2), GROW_LED=6 (D3), FAN=8 (D5), PUMP=10 (D7), USB_CH2=17 (D8), IR_RX=18 (D9), STATUS_RGB=45`; `GROW_LED_COUNT=4`.
- `pins_node_b.h`: `US_TRIG=32 (P0), US_ECHO=33 (P1), PIR=27 (P2), SERVO=26 (P10), BUZZER=25, MATRIX=4, MATRIX_COUNT=25, BUTTON_A=35, BUTTON_B=14`.
- `fw_config.h`: `FW_TITLE`, `FW_VERSION`, intervals from Global Constraints (threshold defaults live only in `gl::Thresholds`, Task 4), calibration `SOIL_RAW_DRY=3000, SOIL_RAW_WET=1200, TANK_EMPTY_MM=150, TANK_FULL_MM=30` (bench values replace these in Task 6/9), `USB_SWITCH_ACTIVE_HIGH=1`, `LCD_ADDR=0x21`, `ULTRASONIC_SINGLE_PIN=0`.
- Header comments credit OhStem `variants/yolo_uno` and `variants/yolobit` (core 3.1.3) as the pin source.

- [ ] **Step 1:** Write `test_smoke` asserting `TEST_ASSERT_EQUAL_STRING("1.0.0", FW_VERSION)`.
- [ ] **Step 2:** Run `pio test -e native -d firmware` → FAIL (no fw_config.h).
- [ ] **Step 3:** Create the headers and two `main.cpp` that print `"<node> fw <FW_VERSION>"` every 2 s on Serial.
- [ ] **Step 4:** Run `pio test -e native -d firmware`, `pio run -e node_a -d firmware`, `pio run -e node_b -d firmware` → all succeed.
- [ ] **Step 5: Commit** `feat(firmware): platformio skeleton with pin maps and config`

### Task 3: ESP-NOW protocol library (T06)

**Files:**
- Create: `firmware/lib/garden_proto/garden_proto.h`, `garden_proto.cpp`
- Test: `firmware/test/test_proto/test_proto.cpp`

**Interfaces (namespace `gp`):**
- `constexpr uint8_t MAGIC = 0x5A, VERSION = 1; constexpr size_t MAX_FRAME = 250;`
- `enum class MsgType : uint8_t { HELLO = 1, HELLO_ACK = 2, TELEMETRY = 3, MOTION_EVENT = 4, COMMAND = 5, ACK = 6 };`
- Packed payloads: `HelloPayload{uint8_t role; uint8_t channel;}`, `TelemetryPayload{uint16_t tank_mm; uint8_t tank_valid; uint8_t motion; uint16_t motion_count; uint8_t shade_deg; uint32_t uptime_s;}`, `CommandPayload{uint16_t cmd_id; uint8_t op; int16_t arg;}` (op 1 = SET_SHADE, 2 = BUZZ), `AckPayload{uint16_t cmd_id; uint8_t result;}` (0 ok, 1 bad op, 2 bad arg).
- Frame layout: `magic, version, type, seq(LE u16), payload…, crc16(LE)`; CRC covers everything before it.
- `uint16_t crc16_ccitt(const uint8_t* data, size_t len);` (poly 0x1021, init 0xFFFF, no reflection)
- `size_t encode(MsgType t, uint16_t seq, const void* payload, size_t plen, uint8_t* out, size_t cap);` → frame length, 0 if `cap` too small.
- `enum class DecodeError { OK, TOO_SHORT, BAD_MAGIC, BAD_VERSION, BAD_CRC, BAD_LENGTH };` (`BAD_LENGTH` = payload size ≠ `sizeof` the type's payload)
- `struct Frame { MsgType type; uint16_t seq; const uint8_t* payload; size_t payload_len; };`
- `DecodeError decode(const uint8_t* buf, size_t len, Frame& out);`
- `class SeqTracker { void observe(uint16_t seq); uint32_t received() const; uint32_t lost() const; float loss_pct() const; void reset(); };` — with `d = (seq - last) mod 2^16`: `d == 0` duplicate (ignored); `0 < d < 1000` normal, `lost += d - 1`; otherwise a sender restart (no loss, continue from `seq`). `loss_pct = lost / (received + lost) * 100`.

- [ ] **Step 1: Write the failing tests**

```cpp
void test_crc_known_vector() { TEST_ASSERT_EQUAL_HEX16(0x29B1, gp::crc16_ccitt((const uint8_t*)"123456789", 9)); }
void test_roundtrip_telemetry() {
  gp::TelemetryPayload p{842, 1, 1, 7, 90, 3600}; uint8_t buf[gp::MAX_FRAME]; gp::Frame f;
  size_t n = gp::encode(gp::MsgType::TELEMETRY, 513, &p, sizeof p, buf, sizeof buf);
  TEST_ASSERT_EQUAL(7 + sizeof p, n);
  TEST_ASSERT_EQUAL(gp::DecodeError::OK, gp::decode(buf, n, f));
  TEST_ASSERT_EQUAL(513, f.seq); TEST_ASSERT_EQUAL(842, ((gp::TelemetryPayload*)f.payload)->tank_mm);
}
void test_flipped_bit_is_bad_crc();        // buf[5] ^= 1 → BAD_CRC
void test_wrong_magic_and_version();       // BAD_MAGIC, BAD_VERSION
void test_truncated_frame_too_short();     // len 6 → TOO_SHORT
void test_payload_size_mismatch();         // TELEMETRY frame carrying an AckPayload → BAD_LENGTH
void test_encode_refuses_small_buffer();   // cap 5 → 0
void test_seq_gap_counts_loss();           // 1,2,5 → received 3, lost 2, loss_pct 40.0
void test_seq_wraparound();                // 65534,65535,0,1 → lost 0
void test_seq_reset_is_restart_not_loss(); // 1..500 then 0,1,2 → lost 0, received 503
void test_seq_duplicate_ignored();         // 7,7,8 → received 2
```

- [ ] **Step 2:** `pio test -e native -d firmware -f test_proto` → FAIL (undefined symbols).
- [ ] **Step 3:** Implement in `garden_proto.cpp` (memcpy for unaligned fields; `static_assert` the payload sizes 2, 11, 5, 3).
- [ ] **Step 4:** Same command → all PASS.
- [ ] **Step 5: Commit** `feat(firmware): esp-now frame protocol with crc and loss tracking`

### Task 4: Garden logic library

**Files:**
- Create: `firmware/lib/garden_logic/garden_logic.h`, `garden_logic.cpp`
- Test: `firmware/test/test_logic/test_logic.cpp`

**Interfaces (namespace `gl`):**
- `uint8_t soil_percent(uint16_t raw, uint16_t raw_dry, uint16_t raw_wet);` linear, dry→0, wet→100, clamped.
- `uint8_t light_percent(uint16_t raw);` `raw*100/4095` rounded, clamped.
- `int16_t tank_percent(uint16_t distance_mm, uint16_t empty_mm, uint16_t full_mm);` clamped 0–100; `distance_mm == 0` → `-1` (unknown).
- `struct Thresholds { uint8_t soil_dry=35; float fan_on_c=30.0f; uint8_t light_low=30; uint8_t tank_block=10; uint16_t pump_max_s=30; uint16_t auto_min_interval_s=300; uint16_t nodeb_stale_s=60; };`
- `enum class PumpDeny : uint8_t { NONE, TANK_LOW, TANK_UNKNOWN, NODE_B_STALE, TOO_SOON };` and `const char* deny_name(PumpDeny);` → `"none","tank_low","tank_unknown","node_b_stale","too_soon"`.
- `class PumpInterlock { explicit PumpInterlock(const Thresholds&); PumpDeny request_on(uint32_t now_ms, uint16_t duration_s, bool automatic, int16_t tank_pct, uint32_t nodeb_age_ms); void request_off(); bool tick(uint32_t now_ms, int16_t tank_pct); bool is_on() const; bool ready(uint32_t now_ms, int16_t tank_pct, uint32_t nodeb_age_ms) const; void set_thresholds(const Thresholds&); };`
  Rules: duration clamped to `[1, pump_max_s]`; `tank_pct < 0` → TANK_UNKNOWN; `< tank_block` → TANK_LOW; `nodeb_age_ms > nodeb_stale_s*1000` → NODE_B_STALE; automatic requests within `auto_min_interval_s` of the previous automatic start → TOO_SOON (manual requests skip only this rule). `tick` turns the pump off at the deadline or when the tank becomes low/unknown. All time math uses unsigned subtraction. `ready()` = an automatic request would be accepted now (published as `pump_ready`).
- `struct Readings { float temp_c; bool temp_valid; uint8_t light_pct; uint8_t soil_pct; bool soil_valid; };`
- `struct AutoDecision { bool want_pump; uint8_t fan_level; bool grow_light; };`
- `AutoDecision local_auto(const Readings&, const Thresholds&, int local_hour);` — pump when `soil_valid && soil_pct < soil_dry`; fan 100 when `temp_valid && temp_c > fan_on_c` else 0; grow light when `light_pct < light_low && 6 <= hour < 18`.

- [ ] **Step 1: Write the failing tests**

```cpp
void test_soil_percent_maps_and_clamps() { TEST_ASSERT_EQUAL(0, gl::soil_percent(3000,3000,1200)); TEST_ASSERT_EQUAL(100, gl::soil_percent(1000,3000,1200)); TEST_ASSERT_EQUAL(50, gl::soil_percent(2100,3000,1200)); }
void test_tank_percent() { TEST_ASSERT_EQUAL(100, gl::tank_percent(30,150,30)); TEST_ASSERT_EQUAL(0, gl::tank_percent(200,150,30)); TEST_ASSERT_EQUAL(50, gl::tank_percent(90,150,30)); TEST_ASSERT_EQUAL(-1, gl::tank_percent(0,150,30)); }
void test_pump_duration_clamped();                 // request 120 s → off at 30 000 ms
void test_pump_stops_at_deadline_without_further_calls(); // on at t=0 for 15 s; tick(14999) on, tick(15000) off
void test_tank_low_denies_and_stops_running_pump(); // request with 8 → TANK_LOW; running pump + tick(…, 9) → off
void test_unknown_tank_blocks_pump();              // tank -1 → TANK_UNKNOWN
void test_stale_node_b_denies();                   // age 60 001 ms → NODE_B_STALE
void test_auto_min_interval();                     // auto at 0 ok; auto at 299 999 → TOO_SOON; manual at 299 999 ok; auto at 300 000 ok
void test_millis_wraparound();                     // on at 0xFFFFFF00 for 10 s; tick(0x00002000) still on, tick(0x00002610) off
void test_ready_matches_request_rules();
void test_local_auto_rules();                      // soil 20 → pump; temp 31 → fan 100; light 10 at hour 19 → no light, at hour 7 → light; invalid temp → fan 0
```

- [ ] **Step 2:** `pio test -e native -d firmware -f test_logic` → FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** Same command → PASS.
- [ ] **Step 5: Commit** `feat(firmware): pump interlock, conversions and local auto rules`

### Task 5: Message formats (the MQTT contract shared with the gateway)

**Files:**
- Create: `firmware/lib/garden_msgs/garden_msgs.h`, `garden_msgs.cpp`
- Test: `firmware/test/test_msgs/test_msgs.cpp`

**Interfaces (namespace `gm`, uses ArduinoJson 7 and `gl::Thresholds`):**
- `enum class Method { SET_PUMP, SET_FAN, SET_GROW_LIGHT, SET_MODE, SET_SHADE, BUZZ, GET_STATE };` wire names `setPump, setFan, setGrowLight, setMode, setShade, buzz, getState`.
- `struct Command { uint32_t id; Method method; bool on; int32_t value; uint32_t color; bool mode_auto; };` — `setPump{on, duration}` → on, value=duration (default 15); `setFan{level 0–100}`; `setGrowLight{on, color "#RRGGBB" default "#FF00FF"}`; `setMode{mode "auto"|"manual"}`; `setShade{angle 0–180}`; `buzz{ms 1–5000}`.
- `enum class ParseError { OK, BAD_JSON, NO_ID, UNKNOWN_METHOD, BAD_PARAMS };` `ParseError parse_command(const char* json, size_t len, Command& out, bool require_id = true);` and `const char* parse_error_name(ParseError);`
- `struct NodeAState { float temp_c; float humidity; bool climate_valid; uint8_t light_pct; uint8_t soil_pct; int16_t tank_pct; bool pump; bool pump_ready; uint8_t fan; bool grow_light; bool mode_auto; int8_t rssi; const char* last_deny; };`
- `struct NodeBState { uint16_t tank_mm; int16_t tank_pct; bool tank_valid; bool motion; uint16_t motion_count; uint8_t shade; float loss_pct; uint32_t rx; uint32_t lost; };`
- `size_t build_node_a_telemetry(const NodeAState&, uint64_t ts_ms, char* out, size_t cap);` keys: `ts, temperature (1 dp), humidity (0 dp), light, soil, tank_pct, pump, pump_ready, fan, grow_light, mode ("auto"/"manual"), rssi`, `last_deny` only when not `"none"`; when `!climate_valid` omit temperature/humidity and add `"sensor_error":"dht20"`; when `tank_pct < 0` omit tank_pct.
- `size_t build_node_b_telemetry(const NodeBState&, uint64_t ts_ms, char* out, size_t cap);` keys `ts, tank_pct, tank_cm (1 dp), motion, motion_count, shade, espnow_loss_pct (1 dp), espnow_rx, espnow_lost`; invalid tank → omit tank keys, `"sensor_error":"ultrasonic"`.
- `size_t build_cmd_response(uint32_t id, bool ok, const char* error, char* out, size_t cap);` → `{"id":17,"ok":true}` or `{"id":17,"ok":false,"error":"tank_low"}`.
- `bool apply_config(const char* json, size_t len, gl::Thresholds& thr, uint16_t& report_interval_s);` partial update; unknown keys ignored; out-of-range values rejected per key.

- [ ] **Step 1: Write the failing tests**

```cpp
void test_parse_set_pump() { gm::Command c; const char* j = R"({"id":17,"method":"setPump","params":{"on":true,"duration":15}})";
  TEST_ASSERT_EQUAL(gm::ParseError::OK, gm::parse_command(j, strlen(j), c)); TEST_ASSERT_EQUAL(17, c.id); TEST_ASSERT_TRUE(c.on); TEST_ASSERT_EQUAL(15, c.value); }
void test_parse_rejects();          // "not json" → BAD_JSON; no id → NO_ID; "fly" → UNKNOWN_METHOD; setFan level 150 → BAD_PARAMS; setShade -5 → BAD_PARAMS
void test_parse_web_command_without_id(); // require_id=false accepts {"method":"getState"}
void test_parse_grow_light_color();  // "#00FF00" → 0x00FF00; missing → 0xFF00FF
void test_node_a_telemetry_keys();   // parse output back with ArduinoJson; temperature 29.1, mode "auto", no last_deny when "none"
void test_invalid_climate_omits_keys(); // no "temperature", sensor_error == "dht20"
void test_node_b_invalid_tank();
void test_cmd_response_error();
void test_apply_config_partial();    // {"soil_dry":40} changes only soil_dry; {"soil_dry":140} rejected, value unchanged
```

- [ ] **Step 2:** `pio test -e native -d firmware -f test_msgs` → FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `pio test -e native -d firmware` → all suites PASS.
- [ ] **Step 5: Commit** `feat(firmware): json command parsing and telemetry builders`

### Task 6: Node A drivers and local UI (bench bring-up)

**Files:**
- Create: `firmware/src/node_a/{sensors.h,sensors.cpp,actuators.h,actuators.cpp,local_ui.h,local_ui.cpp,state.h}`; Modify: `firmware/src/node_a/main.cpp`, `firmware/include/fw_config.h` (calibration + IR codes)

**Interfaces:**
- `state.h`: global `struct NodeA { gm::NodeAState a; gm::NodeBState b; uint32_t nodeb_last_ms; gl::Thresholds thr; uint16_t report_interval_s; String ip; };` `extern NodeA g;`
- `sensors.h`: `void sensors_begin(); void sensors_poll(uint32_t now_ms);` (DHT20 every 2 s, ADC every 1 s with 8-sample average; fills `g.a`). At boot, logs an I2C scan (`I2C device at 0x..`).
- `actuators.h`: `void actuators_begin(); void set_pump(bool); void set_fan(uint8_t level); void set_grow_light(bool on, uint32_t rgb); void status_led(uint32_t rgb);`
- `local_ui.h`: `void local_ui_begin(); void local_ui_poll(uint32_t now_ms);` LCD pages rotate every 3 s (`T29.1C H70%` / `Soil41% Light55%`, `Tank72% B:ok` / `Pump OFF Fan 0`, `Mode AUTO` / IP); IR: `1` manual pump 10 s, `2` fan 0↔100, `3` grow light toggle, `0` mode toggle, `OK` next page. IR actions go through `handle_command` (Task 7) — until then, a local stub.
- Serial log line every 2 s: `A t=29.1 h=70 light=55 soil=41(raw 2010) pump=0 fan=0`.

- [ ] **Step 1:** Implement the three modules and the loop in `main.cpp` (non-blocking, `millis()` scheduling, interlock `tick` every loop).
- [ ] **Step 2:** `pio run -e node_a -d firmware` → builds.
- [ ] **Step 3: [You] Bench check** (Claude prepares the wiring table): plug modules into the ports in `pins_node_a.h`; `pio run -e node_a -t upload -d firmware` then `pio device monitor -d firmware -e node_a`. Report back: I2C scan addresses (expect `0x38` and the LCD at `0x21` or `0x27`), flash size (`pio pkg exec -p tool-esptoolpy -- esptool.py --port COMx flash_id`), raw soil value in air and in water, the IR codes printed for keys 0–3 and OK, whether the pump/fan/LEDs react to the self-test that runs once at boot (each actuator 2 s).
- [ ] **Step 4:** Put the measured values in `fw_config.h` (`LCD_ADDR`, `SOIL_RAW_DRY/WET`, IR codes, `USB_SWITCH_ACTIVE_HIGH`); if flash ≥ 8 MB, switch `node_a` to `default_8MB.csv` / `default_16MB.csv`. Re-flash, **[You]** confirm LCD pages and IR keys work.
- [ ] **Step 5:** Save a photo of the wired Node A and a serial log to `docs/evidence/`.
- [ ] **Step 6: Commit** `feat(node-a): sensors, actuators, lcd and ir remote`

### Task 7: Node A networking and command handling

**Files:**
- Create: `firmware/src/node_a/{net.h,net.cpp,commands.h,commands.cpp}`; Create `firmware/include/secrets.h` locally from the example (untracked)

**Interfaces:**
- `commands.h`: `enum class CmdSource { MQTT, WEB, IR, AUTO };` `struct CmdResult { bool ok; bool pending; const char* error; };` `CmdResult handle_command(const gm::Command&, CmdSource);` — pump via `PumpInterlock` (deny → `ok=false, error=deny_name`); `setMode` switches `g.a.mode_auto`; `setShade`/`buzz` hand off to the ESP-NOW hub (Task 10; until then `ok=false, error="node_b_unavailable"`); `getState` ok.
- `net.h`: `void net_begin(); void net_poll(uint32_t now_ms); bool net_publish(const char* topic, const char* payload, bool retained=false); bool net_online();`
  Wi-Fi STA with reconnect back-off (1→30 s); NTP via `configTzTime("ICT-7", "pool.ntp.org")`; PubSubClient (buffer 1024, client id `sg-node-a`, LWT `garden/node-a/status` retained `{"online":false}`); on connect publish retained status `{"online":true,"fw":"1.0.0","fw_title":"garden-node-a","ip":"…"}` and subscribe `garden/node-a/cmd`, `garden/node-b/cmd`, `garden/node-a/config`, `garden/node-a/ota`. Telemetry every `report_interval_s` to `garden/node-a/telemetry`; command replies to `garden/<node>/cmd/resp`; interlock denials also as `garden/node-a/event` `{"type":"interlock","reason":"tank_low"}`.
- Local fallback: in AUTO, if MQTT has been down > 60 s, apply `gl::local_auto` every report interval.

- [ ] **Step 1:** Implement; wire IR actions to `handle_command(…, CmdSource::IR)`.
- [ ] **Step 2:** `pio run -e node_a -d firmware` → builds.
- [ ] **Step 3: [You]** Allow inbound TCP 1885 on the Windows firewall for the private network (Claude gives the exact command; you run it as admin). Put the PC's LAN IP in `secrets.h` (`MQTT_HOST`, `MQTT_PORT 1885`), flash.
- [ ] **Step 4: Verify against the broker**
  Run: `docker exec <mosquitto> mosquitto_sub -v -t 'garden/#'` while sending `mosquitto_pub -t garden/node-a/cmd -m '{"id":1,"method":"setFan","params":{"level":60}}'`
  Expected: telemetry every 10 s with the keys of Task 5; `garden/node-a/cmd/resp {"id":1,"ok":true}`; the fan spins. A `setPump` with the tank unknown returns `{"id":2,"ok":false,"error":"tank_unknown"}` (Node B not running yet). Pulling the router plug shows `{"online":false}` on the status topic within ~15 s (keep-alive).
- [ ] **Step 5: Commit** `feat(node-a): wifi, ntp, mqtt and command dispatch`

### Task 8: Node A web server (T07)

**Files:**
- Create: `firmware/src/node_a/{web_ui.h,web_ui.cpp,web_page.h}`

**Interfaces:**
- `void web_begin(); void web_poll();` — `WebServer` on port 80 + mDNS `smart-garden.local`.
- `GET /` → `web_page.h` (`const char INDEX_HTML[] PROGMEM`, one self-contained HTML/CSS/JS page, no external URLs: values for both nodes, buttons for pump 15 s / fan 0-50-100 / grow light / mode / shade 0-90-180 / buzz, FW version, refresh every 2 s).
- `GET /api/state` → `{"node_a":{…telemetry keys…},"node_b":{…},"thresholds":{…},"fw":"1.0.0","uptime_s":…}`.
- `POST /api/cmd` body = command JSON (`id` optional) → `200 {"ok":true}`, `202 {"pending":true}` for Node B commands, `400 {"ok":false,"error":"<parse error name>"}`, `409 {"ok":false,"error":"<deny>"}`.

- [ ] **Step 1:** Implement.
- [ ] **Step 2:** Build, flash. **Verify:** `curl http://smart-garden.local/api/state` (or the IP) returns JSON; `curl -X POST -d '{"method":"setFan","params":{"level":100}}' http://<ip>/api/cmd` → `{"ok":true}` and the fan spins; `-d 'x'` → 400.
- [ ] **Step 3: [You]** Open the page on a phone on the same Wi-Fi, press each button; screenshot to `docs/evidence/t07_web.png`.
- [ ] **Step 4: Commit** `feat(node-a): on-device web page and json api`

### Task 9: Node B firmware (T06 sender side)

> **Changed 01/12 (bench):** Node B gained a flame sensor and an MQ-135 (`src/node_b/safety.*`,
> `gl::FlameDetector`, `gl::AirBaseline`, ESP-NOW protocol v2, node-b keys `flame`, `flame_raw`,
> `air_mv`, `air_ratio`, alarms *Fire detected* and *Poor air*). While the kit was missing it ran
> on a borrowed YoloUNO; the **final Node B is the Yolo:Bit again**, so the firmware must be ported
> back (pins, 5x5 matrix, button A): see `docs/handoff/2026-12-01-laptop-bench.md` §6 and
> `docs/hardware/wiring.md`.

**Files:**
- Create: `firmware/src/node_b/{main.cpp,tank.h,tank.cpp,motion.h,motion.cpp,shade.h,shade.cpp,feedback.h,feedback.cpp,espnow_link.h,espnow_link.cpp}`

**Interfaces:**
- `tank.h`: `uint16_t tank_read_mm();` median of 5 pings, 30 ms timeout per ping, 0 on no echo (single-pin mode when `ULTRASONIC_SINGLE_PIN`).
- `motion.h`: `void motion_begin(); bool motion_poll(uint32_t now_ms);` returns true on a rising edge (2 s debounce); `bool motion_active(); uint16_t motion_count();`
- `shade.h`: `void shade_begin(); bool shade_set(int16_t deg);` LEDC 50 Hz, 500–2400 µs, rejects outside 0–180.
- `feedback.h`: `void buzz(uint16_t ms);` (2 kHz, non-blocking) and `void matrix_show(bool linked, int16_t tank_pct);` (corner dot green/red, bottom rows = tank level bar).
- `espnow_link.h`: `void link_begin(); void link_poll(uint32_t now_ms); bool link_up(); void link_send_telemetry(const gp::TelemetryPayload&); void link_send_motion(); void set_command_handler(uint8_t (*fn)(const gp::CommandPayload&));`
  Pairing: scan for `WIFI_SSID` to find the channel (fallback: HELLO on channels 1–13, 200 ms each); broadcast HELLO; store Node A's MAC from HELLO_ACK; save channel+MAC in `Preferences`; 10 consecutive send failures → re-pair. Commands: run the handler, reply ACK with the same `cmd_id` (duplicate `cmd_id` → re-ACK without re-executing).
- Burst test mode: Button A held at boot → send 1 000 telemetry frames at 20 Hz, then normal (for Task 21).

- [ ] **Step 1:** Implement.
- [ ] **Step 2:** `pio run -e node_b -d firmware` → builds.
- [ ] **Step 3: [You] Bench check:** wire ultrasonic (P0/P1), PIR (P2), servo (P10); flash; serial shows `B tank_mm=… motion=… linked=0`, servo sweeps once at boot, buzzer beeps once. Measure distance to the water surface with the tank empty and full → Claude updates `TANK_EMPTY_MM`, `TANK_FULL_MM`.
- [ ] **Step 4: Commit** `feat(node-b): tank, motion, shade and esp-now link`

### Task 10: Node A ESP-NOW hub (T06 receiver side)

**Files:**
- Create: `firmware/src/node_a/{espnow_hub.h,espnow_hub.cpp}`; Modify: `commands.cpp` (Node B methods), `main.cpp`

**Interfaces:**
- `void hub_begin(); void hub_poll(uint32_t now_ms); bool hub_send_command(uint32_t mqtt_id, uint8_t op, int16_t arg);`
- RX callback copies frames into a FreeRTOS queue (depth 16); `hub_poll` decodes: HELLO → add peer, reply HELLO_ACK with the current Wi-Fi channel; TELEMETRY → update `g.b`, `g.nodeb_last_ms`, `SeqTracker`, publish `garden/node-b/telemetry` immediately; MOTION_EVENT → publish `garden/node-b/event {"type":"motion"}` and telemetry with `motion:true`; ACK → publish `garden/node-b/cmd/resp`.
- Commands: `cmd_id` = low 16 bits of the MQTT id; resend every 300 ms up to 3 retries; no ACK → `{"id":…, "ok":false, "error":"node_b_unreachable"}`.
- Node A publishes retained `garden/node-b/status` `{"online":true|false}` when Node B's link state changes (stale after 60 s).

- [ ] **Step 1:** Implement.
- [ ] **Step 2:** Build and flash both nodes.
- [ ] **Step 3: Verify:** `mosquitto_sub -v -t 'garden/#'` shows `garden/node-b/telemetry` every 5 s with `espnow_loss_pct`; waving at the PIR produces a motion event within 1 s; `mosquitto_pub -t garden/node-b/cmd -m '{"id":5,"method":"setShade","params":{"angle":0}}'` moves the servo and returns `{"id":5,"ok":true}`; with Node B unplugged, the same command returns `node_b_unreachable` within ~1.5 s and `garden/node-b/status` turns `false` after 60 s. A `setPump` now succeeds when the tank has water.
- [ ] **Step 4:** Save logs to `docs/evidence/t06_espnow.log`.
- [ ] **Step 5: Commit** `feat(node-a): esp-now hub relaying node b telemetry and commands`

### Task 11: Gateway package, config and protocol helpers

**Files:**
- Create: `gateway/pyproject.toml` (package `smart_gateway`, Python ≥ 3.12, deps above, `[project.optional-dependencies] dev = [pytest, respx]`), `gateway/config.yaml`, `gateway/.env.example`, `gateway/smart_gateway/{__init__.py,config.py,tb_api.py,local_api.py}`
- Test: `gateway/tests/{test_config.py,test_tb_api.py,test_local_api.py}`

**Interfaces:**
- `config.py`: frozen dataclasses `NodeSpec(device_name: str, device_type: str)`, `CloudTarget(name: str, host: str, mqtt_port: int, http_base: str, gateway_token: str, node_a_token: str | None)`, `GatewayConfig(cloud: CloudTarget, local_host: str, local_port: int, http_port: int, public_host: str | None, nodes: dict[str, NodeSpec], buffer_path: Path, fw_dir: Path, rpc_timeout_s: float = 10, stats_interval_s: float = 10, node_offline_s: float = 30)`; `class ConfigError(Exception)`; `def load_config(yaml_path: Path, env: Mapping[str, str], target: str | None = None) -> GatewayConfig` — `config.yaml` holds `targets.coreiot` / `targets.local` with `token_env` / `node_a_token_env` names (`COREIOT_GATEWAY_TOKEN`, `COREIOT_NODE_A_TOKEN`, `LOCAL_GATEWAY_TOKEN`, `LOCAL_NODE_A_TOKEN`); missing gateway token → `ConfigError` naming the variable.
- `tb_api.py`: `class Msg(NamedTuple): topic: str; payload: bytes`; topic constants `GW_CONNECT, GW_DISCONNECT, GW_TELEMETRY, GW_ATTRIBUTES, GW_ATTR_REQUEST, GW_ATTR_RESPONSE, GW_RPC, ME_TELEMETRY, ME_ATTRIBUTES, ME_RPC_REQUEST = "v1/devices/me/rpc/request/+"`; builders `connect(device, device_type)`, `disconnect(device)`, `telemetry(points: Mapping[str, Sequence[tuple[int, Mapping]]])`, `attributes(device, values)`, `attr_request(req_id, device, keys)`, `rpc_reply(device, rpc_id, data)`, `me_telemetry(values)`, `me_attributes(values)`, `me_rpc_response(request_id: str, data)`; parsers `parse_rpc(payload) -> GwRpc(device, id, method, params)`, `parse_attr_update(payload) -> AttrUpdate(device, values)`, `parse_attr_response(payload) -> AttrResponse(req_id, device, values)` (accepts TB's `"value"` and `"values"` forms); `class ProtocolError(ValueError)`.
- `local_api.py`: `parse_topic(topic) -> tuple[str, str] | None` → (node, kind) for kinds `telemetry, event, status, cmd/resp, fw_state`; builders `cmd(node, cmd_id, method, params) -> Msg`, `config(values) -> Msg` (retained, topic `garden/node-a/config`), `ota(url, version, md5) -> Msg`.

- [ ] **Step 1: Write the failing tests**

```python
def test_telemetry_groups_points_by_device():
    m = tb_api.telemetry({"SG-NodeA-Controller": [(1700000000000, {"temperature": 29.1})]})
    assert m.topic == "v1/gateway/telemetry"
    assert json.loads(m.payload) == {"SG-NodeA-Controller": [{"ts": 1700000000000, "values": {"temperature": 29.1}}]}

def test_parse_rpc():
    r = tb_api.parse_rpc(b'{"device":"SG-NodeA-Controller","data":{"id":5,"method":"setPump","params":{"on":true,"duration":15}}}')
    assert (r.device, r.id, r.method, r.params) == ("SG-NodeA-Controller", 5, "setPump", {"on": True, "duration": 15})

def test_parse_rpc_rejects_garbage():        # b"{}" and b"nope" raise ProtocolError
def test_rpc_reply_shape():                  # {"device":…, "id":5, "data":{"ok":true}}
def test_attr_response_single_and_multi():   # {"id":1,"device":"X","value":3} and {"id":1,"device":"X","values":{"a":1}}
def test_local_parse_topic():                # "garden/node-b/cmd/resp" → ("node-b","cmd/resp"); "other/x" → None
def test_local_config_is_retained():
def test_load_config_local_target(tmp_path): # env LOCAL_GATEWAY_TOKEN set → cloud.mqtt_port == 1884
def test_load_config_missing_token(tmp_path):# ConfigError mentions "COREIOT_GATEWAY_TOKEN"
```

- [ ] **Step 2:** `cd gateway && uv venv -p 3.12 && uv pip install -e .[dev] && pytest -q` → FAIL (imports).
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `pytest -q` → PASS.
- [ ] **Step 5: Commit** `feat(gateway): config loader and thingsboard/local protocol helpers`

### Task 12: Store-and-forward buffer and event log

**Files:**
- Create: `gateway/smart_gateway/store.py`; Test: `gateway/tests/test_store.py`

**Interfaces:**
- `BufferedPoint(id: int, device: str, ts_ms: int, values: dict)`; `class TelemetryBuffer: __init__(path: Path | str)` (SQLite, `":memory:"` allowed, thread-safe with a lock), `push(device, ts_ms, values) -> None`, `peek(limit=100) -> list[BufferedPoint]` (insertion order), `ack(ids: Iterable[int]) -> None`, `__len__`.
- `Event(ts_ms: int, kind: str, device: str, message: str)`; `class EventLog: __init__(path)`, `add(kind, device, message, ts_ms) -> None`, `recent(limit=50) -> list[Event]` (newest first), keeps the newest 5 000 rows.

- [ ] **Step 1: Write the failing tests** — `test_peek_returns_oldest_first`, `test_ack_removes_only_given_ids`, `test_survives_reopen(tmp_path)` (push, close, reopen → len 1), `test_event_log_newest_first_and_capped` (5 010 adds → 5 000 kept).
- [ ] **Step 2:** `pytest tests/test_store.py -q` → FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** PASS.
- [ ] **Step 5: Commit** `feat(gateway): sqlite telemetry buffer and event log`

### Task 13: Router — the gateway's core logic (T08, T15)

**Files:**
- Create: `gateway/smart_gateway/router.py`; Test: `gateway/tests/test_router.py` (fake publishers record `(topic, payload, retain)`; fake clock)

**Interfaces:**
- `class Publisher(Protocol): def publish(self, topic: str, payload: bytes, qos: int = 1, retain: bool = False) -> bool`
- `class Router: __init__(self, cfg: GatewayConfig, local: Publisher, cloud: Publisher, buffer: TelemetryBuffer, events: EventLog, clock: Callable[[], float] = time.time)`
  - `on_local_message(topic: str, payload: bytes) -> None`
  - `on_cloud_message(topic: str, payload: bytes) -> None`
  - `on_cloud_connected() -> None` / `on_cloud_disconnected() -> None`; property `cloud_connected: bool`
  - `tick() -> None`
  - `send_local_command(node: str, method: str, params: dict) -> int` (local UI path, same id space)
  - `report_device_telemetry(device: str, values: dict) -> None` (used by OTA)
  - `snapshot() -> dict` → `{"cloud_connected", "target", "nodes": {node: {"device", "online", "last_seen_ms", "telemetry", "status"}}, "stats": {"msgs_up", "msgs_down", "buffer_len", "uptime_s"}, "pending_rpcs"}`
  - `add_listener(fn: Callable[[dict], None]) -> None` (called with `snapshot()` after any change)
  - hook attributes (all default `None`): `ota_hook(device: str, fw_attrs: dict)`, `node_status_hook(node: str, status: dict)`, `fw_state_hook(node: str, payload: dict)` — the last one receives every `garden/<node>/fw_state` message
- Behaviour (each line is a test):
  - Telemetry from a known node: first message (or after offline) → `connect(device, type)` + event `online`; point `ts` = payload `ts` if present else now; published as gateway telemetry when connected and the buffer is empty, otherwise pushed to the buffer.
  - `tick()` while connected flushes up to 100 buffered points per call in one message, acks only if publish returned True.
  - Status `{"online":false}` or 30 s of silence → `disconnect(device)` + event `offline`; node status `fw`/`fw_title` → device telemetry `current_fw_version`/`current_fw_title`.
  - Cloud RPC → new local id (monotonic from 1) → `garden/<node>/cmd`; reply `{"ok":…, "error"?, "result"?}` relayed with the original RPC id; offline node → immediate `{"ok":false,"error":"node offline"}`; no reply in 10 s → `{"ok":false,"error":"timeout"}` + event; late or duplicate replies ignored.
  - Gateway RPC on `v1/devices/me/rpc/request/<n>`: `listDevices` → `{"devices":[…names…]}`, `resyncConfig` → re-sends attribute requests; reply on `v1/devices/me/rpc/response/<n>`.
  - Shared attribute updates for `SG-NodeA-Controller` with threshold keys → merged into the node config and published retained on `garden/node-a/config`; keys starting `fw_` → `ota_hook(device, values)`; gateway shared attribute `report_interval_s` → merged into the same config.
  - `on_cloud_connected()` → `connect` for every online node, `attr_request` for Node A threshold keys, `me_attributes({"devices": […], "target": name, "gateway_version": "1.0.0"})`.
  - Every 10 s while connected → `me_telemetry({"nodes_online", "msgs_up", "msgs_down", "buffer_len", "uptime_s"})`.
  - Malformed local payload → event `bad_payload`, no exception.

- [ ] **Step 1: Write the failing tests** (names mirror the bullets): `test_first_telemetry_connects_device`, `test_telemetry_published_when_online`, `test_telemetry_buffered_when_offline`, `test_flush_after_reconnect_oldest_first`, `test_live_points_queue_behind_buffer`, `test_flush_keeps_points_when_publish_fails`, `test_lwt_disconnects_device`, `test_silence_marks_node_offline`, `test_rpc_routed_to_node_and_reply_relayed`, `test_rpc_to_offline_node_fails_fast`, `test_rpc_timeout_replies_error`, `test_duplicate_reply_ignored`, `test_gateway_rpc_list_devices`, `test_threshold_update_pushed_retained`, `test_fw_attributes_go_to_ota_hook`, `test_connect_requests_shared_attributes`, `test_stats_every_interval`, `test_bad_payload_logged_not_raised`. Example:

```python
def test_rpc_timeout_replies_error(router, cloud, clock):
    feed_node_a_telemetry(router)
    router.on_cloud_message("v1/gateway/rpc", b'{"device":"SG-NodeA-Controller","data":{"id":9,"method":"getState","params":{}}}')
    clock.advance(10.1); router.tick()
    reply = json.loads(cloud.last("v1/gateway/rpc").payload)
    assert reply == {"device": "SG-NodeA-Controller", "id": 9, "data": {"ok": False, "error": "timeout"}}
```

- [ ] **Step 2:** `pytest tests/test_router.py -q` → FAIL.
- [ ] **Step 3:** Implement (one `threading.RLock` around all public methods; paho callbacks arrive on other threads).
- [ ] **Step 4:** PASS, and `pytest -q` overall PASS.
- [ ] **Step 5: Commit** `feat(gateway): router bridging local mqtt and thingsboard gateway api`

### Task 14: MQTT links, entry point, simulator and end-to-end test on local ThingsBoard

**Files:**
- Create: `gateway/smart_gateway/{links.py,__main__.py}`, `tools/sim_nodes.py`, `coreiot/provision.py` (first part: devices only), `gateway/tests/integration/test_local_stack.py`

**Interfaces:**
- `links.py`: `class MqttLink: __init__(name, host, port, client_id, username: str | None, subscriptions: list[str], on_message, on_connect, on_disconnect)`, `start()`, `stop()`, `publish(...) -> bool` (paho `CallbackAPIVersion.VERSION2`, `reconnect_delay_set(1, 30)`, `loop_start`). Cloud link: username = gateway token, subscriptions `GW_RPC`, `GW_ATTRIBUTES`, `GW_ATTR_RESPONSE`, `ME_ATTRIBUTES`, `ME_RPC_REQUEST`. Local link: `garden/+/telemetry`, `garden/+/event`, `garden/+/status`, `garden/+/cmd/resp`, `garden/+/fw_state`.
- `__main__.py`: `python -m smart_gateway --config config.yaml [--target coreiot|local] [--env-file .env]`; starts links, Router, `tick()` every 0.5 s, web app (Task 15) on `http_port`; Ctrl-C stops cleanly.
- `tools/sim_nodes.py --host localhost`: publishes Node A/B telemetry like the firmware (random walk) and answers commands — lets the gateway/dashboard work without hardware.
- `coreiot/provision.py` (argparse + `httpx`; env `TB_URL`, `TB_USER`, `TB_PASSWORD`): `ensure_device_profile(name)`, `ensure_device(name, profile, is_gateway=False) -> (id, token)`, `set_attributes(device_id, scope, values)`; prints tokens. Pre-creates the three devices, sets Node A shared defaults (thresholds), server attribute `inactivityTimeout=120000` on both nodes.

- [ ] **Step 1:** Write `test_local_stack.py` (marked `@pytest.mark.integration`, skipped unless `RUN_INTEGRATION=1`): run provision against local TB, start the gateway in a thread with target `local`, start `sim_nodes`, then via TB REST assert (a) `SG-NodeA-Controller` and `SG-NodeB-Tank` have `temperature` / `tank_pct` latest values within 30 s, (b) `POST /api/plugins/rpc/twoway/{nodeAId}` `{"method":"getState","params":{}}` returns `{"ok": true, …}` within 5 s, (c) `SG-Gateway` has telemetry `nodes_online == 2`.
- [ ] **Step 2:** `RUN_INTEGRATION=1 pytest tests/integration -q` → FAIL.
- [ ] **Step 3:** Implement links, entry point, simulator, provisioning.
- [ ] **Step 4:** Same command → PASS. Screenshot local TB device list with the gateway and its children → `docs/evidence/n07_t15_local.png`.
- [ ] **Step 5: [You]** In `coreiot/.env`, put your CoreIOT login (Claude never sees it) and run `python coreiot/provision.py` → copy the printed tokens into `gateway/.env`. Then `python -m smart_gateway --target coreiot` with the real nodes powered.
- [ ] **Step 6: Verify on CoreIOT:** devices online, latest telemetry updating every 10 s, gateway device shows `nodes_online = 2`; a two-way RPC from the device page (`setFan`) spins the fan. Screenshots → `docs/evidence/t08_t15_coreiot_*.png`.
- [ ] **Step 7: Commit** `feat(gateway): mqtt links, entry point, simulator and provisioning`

### Task 15: Gateway local UI (T10)

**Files:**
- Create: `gateway/smart_gateway/web.py`, `gateway/smart_gateway/static/index.html`; Test: `gateway/tests/test_web.py` (FastAPI `TestClient` with a stub router)

**Interfaces:**
- `def create_app(router: Router, events: EventLog, fw_dir: Path) -> FastAPI`
- `GET /` → `index.html` (self-contained; cards per node with live values and online badges, CoreIOT link badge, controls, event table, OTA status line); `GET /api/state` → `router.snapshot()`; `GET /api/events?limit=50`; `POST /api/cmd` `{"node":"node-a","method":"setFan","params":{"level":60}}` → `{"id": <int>}` (unknown node → 404); `GET /api/stream` → SSE `data: <snapshot json>` on every change, keep-alive comment every 15 s; `GET /fw/{name}` → file from `fw_dir` with header `x-MD5`, names must match `^[A-Za-z0-9._-]+\.bin$` (else 404).

- [ ] **Step 1: Write the failing tests** — `test_state_returns_snapshot`, `test_cmd_calls_router`, `test_cmd_unknown_node_404`, `test_events_limit`, `test_fw_served_with_md5_header`, `test_fw_rejects_traversal` (`/fw/..%2Fconfig.yaml` → 404).
- [ ] **Step 2:** `pytest tests/test_web.py -q` → FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** PASS. **[You]** allow inbound TCP 8080 (same way as 1885). Open `http://<pc-ip>:8080` from a phone, unplug the Internet, show values still update and buttons still work; screenshots → `docs/evidence/t10_*.png`.
- [ ] **Step 5: Commit** `feat(gateway): local monitoring and control page`

### Task 16: Device profiles and alarm rules (T13 part 1)

**Files:**
- Modify: `coreiot/provision.py`; Create: `coreiot/profiles.py`; Test: `coreiot/tests/test_profiles.py`

**Interfaces:**
- `def alarm_rule(alarm_type: str, key: str, op: str, value: float, clear_op: str, clear_value: float, severity: str = "MAJOR", schedule: dict | None = None) -> dict` → one ThingsBoard `DeviceProfileAlarm` JSON (`createRules.<severity>.condition.condition[0]` with `key.type = "TIME_SERIES"`, `valueType = "NUMERIC"` or `"BOOLEAN"`).
- `def controller_profile_data() -> dict`, `def tank_profile_data() -> dict` → `profileData.alarms` with: `High temperature` on the controller (temperature > 35, clear < 33, MAJOR); `Tank low` on the tank (tank_pct < 15, clear ≥ 20, CRITICAL). (The night-motion alarm needs an overnight time window, so it lives in the rule chain, Task 17.)
- provision applies them with `ensure_device_profile(name, profile_data)` (create or update).

- [ ] **Step 1: Write the failing tests** — `test_alarm_rule_shape` (assert the nested keys and values for `High temperature`), `test_tank_low_rule_values` (threshold 15, clear 20, severity CRITICAL), `test_profiles_have_one_alarm_each`.
- [ ] **Step 2:** FAIL → **Step 3:** implement → **Step 4:** PASS.
- [ ] **Step 5: Verify on local TB:** run provision; `sim_nodes.py --temp 36` → an active `High temperature` alarm on Node A within 15 s; `--temp 32` clears it.
- [ ] **Step 6: [You]** Re-run provision against CoreIOT. In CoreIOT Notification center create rule "Garden alarms": trigger *Alarm*, device profiles `garden-controller`, `garden-tank` (and offline alarms from Task 17), delivery *Email* to yourself. Trigger a high temperature (warm the DHT20 with your hand or `sim_nodes`) and confirm the email arrives; screenshot alarm + email → `docs/evidence/t13_*.png`. If no email arrives in 5 min, tell Claude: the fallback is the rule-chain `send email` node with your own SMTP (added in Task 17).
- [ ] **Step 7: Commit** `feat(coreiot): device profiles with alarm rules`

### Task 17: Rule chain automation (T12)

**Files:**
- Create: `coreiot/rule_chains/garden_automation.json`; Modify: `coreiot/provision.py` (import chain, set as default rule chain of `garden-controller` and `garden-tank`); Test: `gateway/tests/integration/test_rule_chain.py`

**Interfaces / content (TBEL scripts):**
- Input → *Device Profile* node → *Message Type Switch*: `Post telemetry` → *Save Timeseries* → (Success) → *Originator attributes* (shared: `soil_dry, fan_on_c, light_low, tank_block`) → three filter→transform→*RPC call request* branches, each only when `msg.mode == "auto"`:
  - Water: `msg.soil < metadata.shared_soil_dry && msg.pump_ready == true && msg.pump == false` → `{"method":"setPump","params":{"on":true,"duration":15}}`
  - Fan: `desired = msg.temperature > metadata.shared_fan_on_c ? 100 : 0; desired != msg.fan` → `setFan{level: desired}`
  - Light: `h = (Math.floor(metadata.ts / 3600000) + 7) % 24; desired = msg.light < metadata.shared_light_low && h >= 6 && h < 18; desired != msg.grow_light` → `setGrowLight{on: desired}`
  - Night motion (tank profile, any mode): `msg.motion == true` and `h >= 22 || h < 5` → *Create alarm* `Night motion` (WARNING) and RPC `buzz{ms:2000}` to the originator (Node B).
  - `Post attributes` → *Save attributes*; `Inactivity Event` → *Create alarm* `Node offline` (CRITICAL); `Activity Event` → *Clear alarm* `Node offline`; `RPC Request from Device` → *Log*. Every RPC branch also goes to a *Log* node (decision trace for the report).
- Scripts written so missing keys evaluate to "no action" (e.g. `msg.soil == null` → false).

- [ ] **Step 1:** Write `test_rule_chain.py` (integration, local TB + gateway + `sim_nodes`): mode auto, soil 20 → the simulator receives `setPump` within 20 s; mode manual → no `setPump` in 30 s; temperature 31 with fan 0 → `setFan{level:100}`; Node B motion with `ts` at 23:00 local → `Night motion` alarm + `buzz` received, at 14:00 → neither; stopping the Node B simulator → `Node offline` alarm on Node B within ~150 s (inactivity 120 s).
- [ ] **Step 2:** Run → FAIL (no chain).
- [ ] **Step 3:** Author the chain JSON and the provision import.
- [ ] **Step 4:** Run → PASS.
- [ ] **Step 5: [You]** Re-run provision against CoreIOT (or import the JSON in the Rule chains page and set it on the two profiles). Real test: pull the soil sensor out of the pot in AUTO mode → pump runs 15 s; screenshot of the rule chain and its debug events → `docs/evidence/t12_*.png`.
- [ ] **Step 6: Commit** `feat(coreiot): automation rule chain`

### Task 18: Dashboard (T11) and N07 parity

**Files:**
- Create: `coreiot/dashboards/smart_garden.json`, `coreiot/README.md` (import/setup guide, also report §3.6)

**Content:**
- Entity aliases by device profile (`garden-controller`, `garden-tank`, `garden-gateway`) so the dashboard is a template for any garden.
- States: *Overview* (gauges temperature/humidity/soil/light/tank, motion card, pump/fan/light/mode switches as RPC control widgets, shade slider, threshold inputs writing Node A shared attributes); *History* (time-series charts, 24 h); *Gateway* (nodes_online, buffer_len, msgs counters, devices attribute, `current_fw_version` / `fw_state`); *Alarms* (alarm table, all three profiles).

- [ ] **Step 1:** Claude builds the dashboard on local TB through the browser pane (local test tenant), checks every control against `sim_nodes`, exports the JSON.
- [ ] **Step 2: [You]** Import the JSON into CoreIOT (Dashboards → Import). If the import fails because of a version difference, build it in CoreIOT following `coreiot/README.md` and export it over the file.
- [ ] **Step 3: Verify on CoreIOT with real hardware:** every widget shows live values; each switch moves its actuator; changing `soil_dry` on the dashboard reaches Node A (`garden/node-a/config` and the web page show the new value). Make the dashboard public if allowed, put the link in the report's submission table. Screenshots → `docs/evidence/t11_*.png`.
- [ ] **Step 4:** N07 evidence: run the gateway with `--target local` against the real nodes; same dashboard working on `localhost:9090` → `docs/evidence/n07_*.png`.
- [ ] **Step 5: Commit** `feat(coreiot): smart garden dashboard and setup guide`

**Go/no-go 12/12:** if `docs/evidence/evidence.md` lists proof for T06, T07, T08, T10, T11, T12, T13, T15 and N07, do Tasks 19–20; otherwise skip to 21.

### Task 19: Gateway OTA manager (T14, buffer)

**Files:**
- Create: `gateway/smart_gateway/ota.py`; Modify: `__main__.py` (wire hooks); Test: `gateway/tests/test_ota.py` (`httpx.MockTransport`)

**Interfaces:**
- `def verify_checksum(data: bytes, algorithm: str, expected: str) -> bool` — `SHA256`, `SHA384`, `SHA512`, `MD5`, `CRC32` (hex, case-insensitive); unknown algorithm → False.
- `class OtaManager: __init__(self, cfg: GatewayConfig, router: Router, http: httpx.Client, publish_local: Callable[[Msg], bool], node_base_url: str, clock=time.time)`; `on_fw_attributes(device: str, attrs: dict) -> None`; `on_node_status(node: str, status: dict) -> None`; `on_node_fw_state(node: str, payload: dict) -> None`; `tick() -> None`; `state() -> dict`.
- Flow: new `fw_title`/`fw_version` different from the node's current version → `fw_state=DOWNLOADING` (via `router.report_device_telemetry`) → download `GET {http_base}/api/v1/{node_a_token}/firmware?title=…&version=…&size=65536&chunk=<i>` until `fw_size` bytes → `DOWNLOADED` → verify → `VERIFIED` (or `FAILED` with `fw_error="checksum mismatch"`) → save `fw_dir/garden-node-a-<version>.bin` → publish `local_api.ota(url, version, md5)` → wait for the node: `fw_state` messages from the node are forwarded; node status with the new `fw` → `UPDATED`; nothing in 180 s → `FAILED` `fw_error="timeout"`. Missing `node_a_token` → `FAILED` `"no device token configured"`.

- [ ] **Step 1: Write the failing tests** — `test_verify_checksum_algorithms`, `test_happy_path_states_in_order` (DOWNLOADING, DOWNLOADED, VERIFIED, then local ota message with correct md5, then UPDATED after status), `test_checksum_mismatch_fails`, `test_same_version_ignored`, `test_node_timeout_fails`, `test_missing_token_fails`.
- [ ] **Step 2:** FAIL → **Step 3:** implement → **Step 4:** PASS.
- [ ] **Step 5: Verify the chunked download** against local TB: upload a dummy `.bin` as an OTA package, run the download function, compare size and SHA256.
- [ ] **Step 6: Commit** `feat(gateway): ota manager for gateway child devices`

### Task 20: Node A OTA client and end-to-end OTA (T14)

**Files:**
- Create: `firmware/src/node_a/{ota_client.h,ota_client.cpp}`; Modify: `net.cpp` (subscribe handler), `fw_config.h` (version bump for the demo build only)

**Interfaces:**
- `void ota_handle(const char* json, size_t len);` — ignores the same version; turns the pump off first; publishes `garden/node-a/fw_state {"fw_state":"UPDATING"}`; `httpUpdate.rebootOnUpdate(false)`; `httpUpdate.update(client, url)` (the gateway's `x-MD5` header makes the core verify the image); OK → reboot; error → `{"fw_state":"FAILED","fw_error":"<httpUpdate.getLastErrorString()>"}`.

- [ ] **Step 1:** Implement; build `1.0.0`, flash by USB.
- [ ] **Step 2:** Build `1.1.0` (visible change: LCD splash shows the version); **[You]** CoreIOT → OTA updates → add package `garden-node-a` / `1.1.0` (checksum SHA256), assign to `SG-NodeA-Controller`.
- [ ] **Step 3: Verify:** dashboard shows `DOWNLOADING → DOWNLOADED → VERIFIED → UPDATING → UPDATED`, LCD shows `1.1.0`, `current_fw_version = 1.1.0`. Also test a failure: assign a package with a wrong checksum → `FAILED`. Screenshots/logs → `docs/evidence/t14_*`.
- [ ] **Step 4: Commit** `feat(node-a): ota update via gateway`

### Task 21: Measurements (report Chapter 4)

**Files:**
- Create: `tools/measure_e2e.py`, `tools/measure_rpc.py`, `tools/measure_outage.py`, `docs/evidence/measurements.md`

**Interfaces:**
- `measure_e2e.py --tb-url --device SG-NodeA-Controller --samples 30` — TB WebSocket telemetry subscription (`/api/ws`), latency = arrival time − point `ts` (both clocks NTP-synced); prints `n, mean, min, max` in ms.
- `measure_rpc.py --tb-url --device … --samples 20` — two-way `getState` round trips.
- `measure_outage.py --tb-url --device … --from --to --interval 10` — expected vs stored points.
- All read `TB_URL/TB_USER/TB_PASSWORD` from env; the student runs them for CoreIOT.

- [ ] **Step 1:** Implement the three scripts (no unit tests; each prints a one-line summary).
- [ ] **Step 2: [You + Claude]** Run every metric in the design's §10 table (ESP-NOW loss with Node B burst mode at 1 m / 5 m / 10 m, outage test with the router's WAN cable unplugged 5 min, alert latency by stopwatch on 10 triggers, OTA timing from `fw_state` timestamps if Task 20 was done); record raw numbers and the summary table in `measurements.md`.
- [ ] **Step 3: Commit** `docs: measurement tools and results`

### Task 22: README, report and demo video

**Files:**
- Modify: `README.md` (= report Chapter 6: structure, requirements, install, configure, build/flash/run, verify); Create: `docs/report/` sources, `docs/demo_script.md`

- [ ] **Step 1:** README: directory tree, requirements (PlatformIO 6.1, Python 3.12, Docker), setup of `secrets.h`/`.env`, firewall ports, provisioning, power-on order (broker → gateway → Node A → Node B), check steps; `config.example`/`.env.example` names exactly as in the repo.
- [ ] **Step 2: [You]** Give Claude: class code, group code, full name, student ID, email, GitHub repo URL (Claude creates the repo with `gh` only after you say so).
- [ ] **Step 3:** Fill `IoTReport_Template.docx` (anthropic-skills:docx) with all chapters from the design, evidence and measurements; ≥ 5 IEEE references (Espressif ESP-NOW guide, ThingsBoard gateway API docs, ThingsBoard OTA docs, MQTT 3.1.1 spec, a smart-irrigation paper, FAO/agriculture water statistics); self-assessment table (Table A/B with evidence links and video timestamps); task table (100 %); AI-use declaration in the appendix. Export `[ClassCode]_[GroupCode]_IoTReport.pdf`.
- [ ] **Step 4:** `docs/demo_script.md`: 8-minute shot list, one segment per claimed code (T06…T15, N07) with what to show; **[You]** record and upload, put the link in the report.
- [ ] **Step 5: Commit** `docs: readme, report and demo script`; **[You]** push to GitHub and submit on LMS by 18/12.
