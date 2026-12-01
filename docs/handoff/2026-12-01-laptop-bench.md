# Handoff — laptop bench session (29/11 – 01/12/2026)

For the next Claude Code session on the **desktop PC**. Read this, then
`docs/hardware/wiring.md`, then `docs/bench/bring_up.md`. The design doc and plan
remain the reference; this file records what changed and what was decided on the bench.

## 1. Where things stand (01/12/2026)

- `main` is pushed and clean. Tests: firmware native **52/52** (run in Docker on the
  laptop), Python `pytest -q gateway coreiot/tests` **71 passed, 11 skipped**.
- Verified on real hardware (laptop bench, three borrowed YoloUNO boards):
  - Node A firmware: Wi-Fi on a phone hotspot, NTP, MQTT to Mosquitto (:1885),
    status + telemetry, DHT20 readings, `sensor_error` when the DHT20 is missing.
  - **T06 ESP-NOW** between two YoloUNOs with protocol v2: pairing on channel 6 in
    ~2 s, Node B telemetry every 5 s relayed to `garden/node-b/telemetry`, 0 frames
    lost in the capture, `setShade`/`buzz` ACKed, out-of-range angle rejected,
    `setPump` refused with `tank_unknown` (no ultrasonic yet) as designed.
  - Flame sensor and MQ-135 readings reach MQTT (`flame`, `flame_raw`, `air_mv`, `air_ratio`).
- **Not done yet:** the flame response itself (lighter test), any kit module except
  the DHT20 (no LCD, light, soil, IR, fan, pump, RGB, ultrasonic, PIR, servo tested),
  firewall rules, CoreIOT (Part 4: version, provisioning, gateway against CoreIOT,
  e-mail rule), Task 18 dashboard, Tasks 19-22.

## 2. Decisions locked (do not change without the student)

| Date | Decision | Why |
|---|---|---|
| 01/12 | **Final hardware: 1 YoloUNO = Node A, the AIoT kit's Yolo:Bit + expansion board = Node B** (the original design). Wiring in `docs/hardware/wiring.md`. | Kit now available; only one YoloUNO is kept. |
| 01/12 | Running Node B on a YoloUNO (commit `aa9b280`) was a **bench stopgap** while the kit was missing. The firmware currently still targets the YoloUNO for Node B: **porting it back to the Yolo:Bit is the next task** (section 6). | Superseded by the row above. |
| 01/12 | Node B also carries a **flame sensor (P0)** and an **MQ-135 (P1)** (design F17). Alarms on profile `garden-tank`: *Fire detected* (CRITICAL, `flame == true`), *Poor air* (WARNING, `air_ratio > 1.5`, clear `< 1.3`). Node B beeps and blinks locally on flame, without the network. | Student's choice; fits "tank & safety". |
| 01/12 | **ESP-NOW protocol v2**: `TelemetryPayload` 18 bytes (`flame_raw`, `flame`, `air_mv`, `air_base_mv` appended). Both nodes must run v2 (v1 frames decode as `BAD_VERSION`). | New sensors. |
| 01/12 | MQ-135 is read in **millivolts** and judged by **`air_ratio` = mV / clean-air baseline** (median of the first 30 samples, then it may only go down). | Output is tiny (~50 mV); a fixed raw threshold is meaningless. |
| 01/12 | **Network: a 2.4 GHz phone hotspot** for PC + Node A (+ Node B channel scan). Campus **HCMUT01 cannot be used** (WPA2-Enterprise, 5 GHz). | Measured on the laptop. |
| 01/12 | YoloUNO flash is **16 MB** (all three boards; ESP32-S3 rev 0.2, 8 MB PSRAM) -> `node_a` uses `default_16MB.csv` (6.25 MB OTA slots). | `esptool flash_id`. |
| earlier | MQTT on PC port **1885**; pump interlock (max 30 s, refuse < 10 % or unknown tank, `tank_unknown` without Node B); keep the RuleChain branch "RPC Request to Device" -> Send RPC; change `garden_msgs` and `local_api.py` together with tests; TDD; conventional commits as NotHenryLe; ask before pushing; evidence in `docs/evidence/`. | Brief from the student. |

## 3. Measured on the bench (01/12)

| What | Value |
|---|---|
| YoloUNO boards | ESP32-S3 (QFN56) rev v0.2, 16 MB flash, 8 MB PSRAM, native USB (VID 303A) |
| DHT20 | I2C 0x38; 28.0-29.1 °C, 58-60 %RH |
| Flame sensor (YoloUNO A0) | idles at raw 4095 (no flame); response not logged yet |
| MQ-135 (YoloUNO A1 / A2) | raw ~53 at 11 dB (~45 mV) in room air, peaks 121 on breath / sanitizer; read in mV at 6 dB: 56-62 mV, learned baseline 58 mV, `air_ratio` 1.05 |
| OhStem analog modules | only the yellow wire carries a signal (white wire floats) |
| YoloUNO I2C | on-board pull-ups on SDA/SCL |
| ESP-NOW | hotspot channel 6, paired in ~2 s, 0 lost, commands ACKed |
| Hotspot | 172.20.10.0/28 (laptop .3, Node A .2 by DHCP: `MQTT_HOST` must follow the PC's IP) |

Logs: `docs/evidence/bench_2026-12-01_*.log`, index in `docs/evidence/evidence.md`.

## 4. Problems found and fixed

1. **DHT20 missing -> main loop stalled** ~1 s every 2 s and the log flooded with I2C
   errors (`DHT20::read()` polls for its 1 s timeout). Fixed: `isConnected()` probe
   first (`6fc34b2`).
2. **Servo PWM at 16 bits** is invalid on the ESP32-S3 LEDC (max 14 bits): now 14 bits
   (`aa9b280`); 14 bits is also valid on the classic ESP32 of the Yolo:Bit.
3. Analog modules plugged into I2C ports cannot work (ADC2 is unusable with Wi-Fi, and
   the pull-ups distort the value): they belong on ADC1 pins.
4. Probe pitfalls on Arduino-ESP32 2.0.17 (`firmware/src/probe/main.cpp`): switching a
   pin from `analogRead` back to `Wire` hangs the bus; scanning while a module holds
   SCL low hangs.
5. `tools/check_env.ps1` (from the cloud session) ran only the gateway tests, flagged
   the VPN adapter as a Public network and missed 5 GHz Wi-Fi: fixed (`4a5a7be`).

## 5. Commits from this session (oldest first)

| Commit | What |
|---|---|
| `74e53c8`, `4a5a7be` | `tools/check_env.ps1` (cloud branch, merged) + fixes |
| `c645ba2` | Node A 16 MB partition table |
| `6fc34b2` | Node A: skip the DHT20 read when it does not answer |
| `1e6b052` | `probe` env: YoloUNO port probe firmware |
| `7576903` | `tools/serial_watch.py`: live multi-board serial view + log |
| `5730f99` | `tools/test_native.ps1` + `firmware/test/native.Dockerfile` (native tests in Docker) |
| `aa9b280` | ESP-NOW v2, `FlameDetector`, `AirBaseline`, node-b JSON keys, Node B on YoloUNO, Node A hub + page |
| `90f5f8a` | CoreIOT alarms *Fire detected* / *Poor air*, simulator `--flame` / `--air-ratio`, gateway page |
| `603c8c6` | Design doc F17, bring-up checklist, plan note, T06 evidence |
| (this commit) | this handoff + `docs/hardware/wiring.md`, docs switched to the final hardware |

## 6. Next steps on the desktop (in order)

1. `git pull`; run `pio test -e native -d firmware` (MSYS2 GCC on the desktop) -> 52/52,
   and `pytest -q gateway coreiot/tests` -> 71 passed, 11 skipped.
2. **Port Node B back to the Yolo:Bit** (rework of Task 9), test first where logic changes:
   - `platformio.ini`: `node_b` -> `board = esp32dev` (drop the S3 USB flags and the
     16 MB partition). Optionally keep the bench-tested YoloUNO build as `node_b_uno`
     behind a define, so both stay buildable.
   - `include/pins_node_b.h` (Yolo:Bit GPIOs, see wiring.md): FLAME 32 (P0), AIR 33 (P1),
     PIR 27 (P2), US_TRIG 19 / US_ECHO 23 (P14.P15, order to verify), SERVO 26 (P10),
     BUZZER 25, MATRIX 4 (25 px), BUTTON_A 35.
   - `src/node_b/feedback.*`: bring back the 5x5 matrix (`git show 5730f99:firmware/src/node_b/feedback.cpp`)
     and add the flame blink; burst test = hold button A at boot again (as before 01/12).
   - `src/node_b/safety.cpp`: attenuation for the classic ESP32; the MQ-135 may read ~0
     there (ADC floor ~100-150 mV) — follow the MQ-135 note in wiring.md.
   - `garden_proto/logic/msgs` stay as they are (covered by tests).
   - Build both nodes, flash, Part 2 bench: link + matrix, flame with a lighter, MQ-135 on
     breath, ultrasonic empty/full -> `TANK_EMPTY_MM`/`TANK_FULL_MM`, PIR, servo, buzzer.
     Save logs to `docs/evidence/`.
3. **Part 1 bench on the YoloUNO with the kit**: LCD address, soil dry/wet, light
   inversion, IR key codes, USB switch polarity, self-test `t` -> update `fw_config.h`.
4. Part 3 on the PC that runs the gateway: firewall rules for 1885 and 8080 (student
   runs them as admin), network profile Private, `secrets.h` with the hotspot and the
   PC's IP.
5. Part 4 CoreIOT: ask the student the ThingsBoard version of CoreIOT; the student fills
   `coreiot/.env` (never read it); `provision.py --env-prefix COREIOT`; gateway
   `--target coreiot`; Notification rule with alarm types incl. *Fire detected*, *Poor air*.
6. Task 18 dashboard: include flame / air quality on the Node B state.
7. 12/12: OTA go/no-go (only if Tasks 1-18 have evidence).

## 7. Environment notes

- Laptop (`D:\Smart_Garden_IoT\smart-garden-iot`): drive C: is almost full; Docker data
  moved to `D:\Docker_Image`; no host compiler, so native tests run with
  `tools/test_native.ps1`; PlatformIO core in `D:\.platformio`, CLI in
  `~/.platformio/penv` (6.2.0); Windows PowerShell 5.1 only; a native "Mosquitto
  Broker" service holds 127.0.0.1:1883 (unrelated); a HotspotShield VPN adapter is
  often up (turn it off if boards cannot reach the PC).
- Secrets are **not** in the repo: create `firmware/include/secrets.h` from the example
  (hotspot SSID/password, `MQTT_HOST` = this PC's IP, port 1885) and `coreiot/.env`
  (student) on the desktop.
- Bench tools: `pio run -e probe -t upload --upload-port COMx -d firmware` (YoloUNO port
  probe), `tools/serial_watch.py COMx ...` (live view + log, run with PlatformIO's Python).

## 8. Open questions for the student

- Does the Yolo:Bit expansion board give 3.3 V or 5 V on its ports (MQ-135 heater)?
- Is the kit's ultrasonic module TRIG/ECHO or a single SIG pin?
- Report: declare AI use — Claude Code (Claude Opus 5.5) was used for environment setup,
  firmware and gateway changes with tests, bench log analysis and documentation.
