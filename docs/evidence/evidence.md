# Evidence index

One row per claimed element. Fill "Evidence" with file names in this folder,
log excerpts and the demo-video timestamp as each element is finished. The video is
filmed from [`docs/demo_script.md`](../demo_script.md) (one scene per element).

| Code | Element | Status | Evidence | Video |
|---|---|---|---|---|
| T06 | ESP-NOW | bench OK 01/12 between two YoloUNOs; 02/12 on the final hardware (YoloUNO Node A + ESP32-S3 Yolo:Bit Node B): linked on channel 1, Node B telemetry reaches Node A; loss test (Task 21) pending | `bench_2026-12-01_t06_espnow.log`, `bench_2026-12-01_desktop_node_b.log`, `bench_2026-12-01_desktop_node_a.log` | |
| T07 | On-device web server | 02/12: `GET /api/state` and `POST /api/sim` answered by Node A over the LAN; the page served by Node A (http://192.168.1.67/ after the router re-assigned addresses) with live garden and Node B values, pump/fan/light/mode/shade controls ("Sent to Node B") and the simulation panel | `bench_2026-12-02_e2e_sim_watering.log`, `t07_web_node_a_2026-12-02.png` | |
| T08 | PC gateway | 02/12: real Node A + Node B through Mosquitto to the gateway, then to the local ThingsBoard and to **CoreIOT 4.3.1** (both nodes online, RuleChain RPCs setFan / setPump delivered to Node A) | `bench_2026-12-02_gateway_local.log`, `bench_2026-12-02_gateway_coreiot.log`, `bench_2026-12-02_coreiot_rulechain.log` | |
| T10 | Gateway local UI | 02/12: http://localhost:8080 while connected to CoreIOT: both nodes online, per-node values and controls, gateway stats (messages up/down 619/97, buffer 0, last seen), live event log (Node B motion) | `t10_gateway_ui_2026-12-02.png`, `bench_2026-12-02_gateway_coreiot.log` | |
| T11 | Dashboard / templates | 02/12: *Smart Garden* imported by provision.py and rendering on **CoreIOT 4.3.1.9** with live data (sensor cards, flame status, AUTO switch on, fan 100 %, shade 90°, charts, thresholds, Tank low alarm, gateway cards: 2 nodes online, ESP-NOW loss 0 %, firmware 1.0.0, simulated: soil); controls tested end to end on the local ThingsBoard (grow light from the dashboard, Beep -> Node B ACK) | `t11_dashboard_coreiot_2026-12-02_top.png`, `t11_dashboard_coreiot_2026-12-02_bottom.png`, `t11_dashboard_local_2026-12-02.jpg`, `bench_2026-12-02_dashboard_controls.log` | |
| T12 | RuleChain automation | 02/12 on CoreIOT: AUTO mode, soil 15 % (simulated) and 32.2 °C -> CoreIOT sent setPump {auto:true} and setFan 100, real pump ran 15 s, soil 15 -> 32 %, no second watering within 5 min; same chain verified on the local ThingsBoard by integration tests | `bench_2026-12-02_coreiot_rulechain.log`, `coreiot_diagnose.json` | |
| T13 | Threshold alerts (email) | 02/12 on CoreIOT: Notification center rule "Garden alarms" (trigger Alarm, Web + Email); lighter at Node B's flame sensor -> *Fire detected* CRITICAL at 11:11:40, cleared *Tank low* raised again at 11:11:20; e-mails from Core IoT (sysadmin@coreiot.io) received at 11:12 | `t13_alarms_coreiot_2026-12-02.png`, `t13_email_coreiot_2026-12-02.png` | |
| T14 | OTA update | pending (buffer) | | |
| T15 | CoreIOT gateway sync | 02/12: `SG-Gateway` (Is gateway) on CoreIOT with its two child devices created by provision.py; gateway stats (nodes_online 2, msgs, buffer) as telemetry; Node A thresholds read back from CoreIOT shared attributes into the gateway config | `coreiot_diagnose.json`, `bench_2026-12-02_gateway_coreiot.log` | |
| N07 | Self-hosted ThingsBoard | 02/12: ThingsBoard CE 4.2.1 in Docker on the PC runs the whole stack with the real boards (profiles, alarms, rule chain, dashboard, gateway devices) | `t11_dashboard_local_2026-12-02.jpg`, `bench_2026-12-02_gateway_local.log` | |

## Bench log (hardware bring-up)

Rows dated 01/12 come from the laptop bench with three borrowed YoloUNO boards
("board 1/2/3"); the final hardware is one YoloUNO + the kit's Yolo:Bit
(`docs/hardware/wiring.md`).

| Date | What | Evidence |
|---|---|---|
| 01/12 | Three YoloUNO boards: ESP32-S3, 16 MB flash, 8 MB PSRAM → Node A uses `default_16MB.csv` (6.25 MB OTA slots) | `bench_2026-12-01_flash_id.log` |
| 01/12 | Node A firmware on a board without a DHT20: the loop stalled 1 s per read and flooded I2C errors; fixed by probing the sensor first | `bench_2026-12-01_node_a_no_dht20.log` |
| 01/12 | Port probe (`pio run -e probe`) identifies each module: DHT20 at 0x38 on board 1; flame and MQ-135 are analog modules (must use A ports, not I2C) | `bench_2026-12-01_probe.log` |
| 01/12 | Node A on board 1: DHT20 28.0 °C / 58 %, Wi-Fi on the phone hotspot, MQTT status + telemetry received by Mosquitto (Task 7 path) | `bench_2026-12-01_node_a_dht20_mqtt.log` |
| 01/12 | Node B moved to a YoloUNO (board 2) with flame + MQ-135; ESP-NOW v2 link to Node A, `flame` / `air_mv` / `air_ratio` reach MQTT (MQ-135 baseline 58 mV, ratio 1.05 in room air) | `bench_2026-12-01_t06_espnow.log` |
| 01/12 | Flame sensor (board 2, A0) idles at 4095; MQ-135 (board 3, A1) idles ~53 raw and rises to 121 on breath / sanitizer (weak, needs mV reading + baseline ratio). Flame response itself still to be logged | `bench_2026-12-01_flame_mq135.log` |
| 02/12 | Desktop bench, Node A (YoloUNO, COM7): I2C LCD 0x21 + DHT20 0x38 (31.2 °C / 61 %); light raw 0-180 covered, 4095 under a torch, ~2250 in the room (not inverted); self-test: pump (USB switch ch 1, active high), fan (active high, still at boot), RGB module, status LED; LCD pages readable; IR remote 0x16/0x0C/0x18/0x5E/gear 0x15; `sim [soil,air]` | `bench_2026-12-01_desktop_node_a.log` |
| 02/12 | The kit's Yolo:Bit is the ESP32-S3 revision (factory MicroPython: "Yolo:Bit with ESP32S3", 16 MB flash, 8 MB PSRAM); GPIO map read from its `pins` module; flashed after a USB soft-disconnect + `machine.bootloader()` (no working reset button) | `bench_2026-12-01_desktop_node_b.log`, `docs/hardware/wiring.md` |
| 02/12 | Node B (Yolo:Bit S3, COM5): ESP-NOW linked to Node A (ch 1), flame DETECTED at raw 162 with a lighter then cleared at 4095, PIR count rising on hand waves, ultrasonic 182-208 mm at ~15-20 cm and 25-38 mm at ~3 cm; buzzer capped at 200 ms, no boot beep | `bench_2026-12-01_desktop_node_b.log` |
| 02/12 | Network on the home router (2.4 GHz, channel 3; PC on Ethernet 192.168.1.55): Node A Wi-Fi + MQTT (RSSI -34 dBm), Node B re-paired by itself from channel 1 to 3, both nodes' telemetry with NTP timestamps on `garden/#`, ESP-NOW 0 lost | `bench_2026-12-02_network_node_a.log`, `bench_2026-12-02_network_node_b.log`, `bench_2026-12-02_mqtt_garden.log` |
| 02/12 | Node A retained status had an empty `ip` (MQTT connected in the same loop pass Wi-Fi came up); fixed by waiting for the IP, re-checked: `"ip":"192.168.1.56"` | `bench_2026-12-02_e2e_sim_watering.log` |
| 02/12 | End to end with simulation (local ThingsBoard, AUTO): fan turned on by the RuleChain at 31.9 °C; simulated tank 80 % + soil 20 % -> RuleChain `setPump` 15 s -> real pump ran (in water) -> simulated soil 20 -> 34 -> 42 %, tank 80 -> 65 %, pump off by itself, no second run | `bench_2026-12-02_e2e_sim_watering.log` |
| 02/12 | Watering interval: RuleChain `setPump` now carries `"auto": true`; dry simulated soil twice in a row -> one watering only (soil 20 -> 42 %), `pump_ready` false right after, the second dry reading 50 s later gets no command (5-minute minimum interval) | `bench_2026-12-02_pump_interval.log`, `bench_2026-12-02_gateway_local_interval.log` |
| 02/12 | CoreIOT (v4.3.1, tenant admin with e-mail 2FA): provision.py now completes the two-factor login (code typed by the student in the terminal); profiles + alarms, Garden automation chain, three devices and the Smart Garden dashboard created; read-only `coreiot/diagnose.py` report: Tank low alarm active on Node B, telemetry of all three devices, no rule-node errors | `coreiot_diagnose.json` |
| 02/12 | Evening: every gateway command timed out. The router had given the PC a new address (192.168.1.55 -> .66), so Node A could not reach the broker (`net=0` on its serial log); `MQTT_HOST` updated, both nodes re-flashed, `setMode` / `buzz` answered `ok` again. Node A is now at .67. Fix for the demo: DHCP reservations on the router | `bench_2026-12-02_gateway_coreiot.log` |
| 02/12 | Fan in two steps (50 % above 33 °C, 100 % above 35 °C) and grow-light hours as dashboard thresholds (`light_from_h` / `light_to_h`, default 6-18 h): TBEL checked on ThingsBoard's script engine (34 °C -> 50, 36 °C -> 100, 22 h with 0-24 -> light on); after re-provisioning CoreIOT, Node A reports `fan_on_c 33, fan_full_c 35, light 6-18` and keeps the fan off at 31.8 °C | commit `10a5b3c` |
