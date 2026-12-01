# Hardware bring-up and CoreIOT setup

Work through the parts in order; send Claude the items marked **Report**.
Commands run from the repository folder (`D:\IoT_Assignment` on the desktop,
`D:\Smart_Garden_IoT\smart-garden-iot` on the laptop).

Three YoloUNO boards are told apart by MAC (COM numbers change):
board 1 `10:20:ba:73:6e:98` = Node A, board 2 `a4:cb:8f:f1:31:d4` = Node B,
board 3 `a4:cb:8f:eb:2b:0c` = spare. Always pass `--upload-port` / `--port`.
To see what a port reads before flashing a node, flash the `probe` env and run
`tools/serial_watch.py` (see their headers). Firmware unit tests run in Docker:
`tools/test_native.ps1`.

## Part 1 — Node A on the bench (Task 6)

### Wiring (YoloUNO Grove ports)

| Module | YoloUNO port (silkscreen) | Signal pin | GPIO |
|---|---|---|---|
| DHT20 temperature/humidity | any I2C port | SDA/SCL | 11/12 |
| LCD 1602 (I2C) | another I2C port | SDA/SCL | 11/12 |
| Light sensor | analog port starting with **A0** | A0 | 1 |
| Soil moisture sensor | analog port starting with **A2** | A2 | 3 |
| 4-LED RGB module | digital port **D3** (D3-D4) | D3 | 6 |
| Mini fan | digital port **D5** (D5-D6) | D5 | 8 |
| USB switch (2 channels) | digital port **D7** (D7-D8) | D7 = ch1 (pump), D8 = ch2 | 10 / 17 |
| IR receiver | digital port **D9** (D9-D10) | D9 | 18 |

Plug the mini pump into USB output **1** of the USB switch. If a port label on
your board does not match, tell Claude which port you used.

### Wi-Fi settings

Copy `firmware/include/secrets.example.h` to `firmware/include/secrets.h`
(already created with placeholders; it is git-ignored) and fill in your Wi-Fi
name/password and the PC's LAN IP (`ipconfig` → IPv4 address). Keep
`MQTT_PORT 1885`. Use a home router or a phone hotspot: campus Wi-Fi often
blocks traffic between devices.

### Flash and open the serial monitor

```bash
~/.platformio/penv/Scripts/pio.exe run -e node_a -t upload -d firmware
```

```bash
~/.platformio/penv/Scripts/pio.exe device monitor -e node_a -d firmware
```

If the upload cannot find the board, hold **BOOT**, press **RESET**, release
**BOOT**, and upload again.

### Report

1. Boot lines `I2C device at 0x..` (expected `0x38` and the LCD at `0x21` or `0x27`).
   Type `s` to scan again.
2. From the log line every 2 s: soil raw value with the probe **in dry air**
   and **in a glass of water**; light raw value **covered** and **under a lamp**.
3. Press keys **0, 1, 2, 3, OK** on the remote; copy each `IR protocol=... command=0x..` line.
4. Type `t` (self-test): do the pump, fan, RGB module and on-board LED each run 2 s?
5. Does the LCD show the rotating pages?
6. `Wi-Fi connected, IP ...` line, and whether `MQTT connected` appears (needs Part 3).
7. Flash size (close the monitor first; replace COM5 with your port):

```bash
~/.platformio/penv/Scripts/pio.exe pkg exec -p tool-esptoolpy -- esptool.py --port COM5 flash_id
```

8. A photo of the wired board for the report.

## Part 2 — Node B (YoloUNO, board 2) on the bench (Task 9)

Since 01/12 Node B is a second YoloUNO (the Yolo:Bit kit was not available)
and also carries a flame sensor and an MQ-135. Analog modules only use their
yellow wire; keep ports **A2-A1** and **A4-A3** empty (overlapping pins, A4 = SDA).

| Module | YoloUNO port | GPIO |
|---|---|---|
| Flame sensor | **A1-A0** | 1 |
| MQ-135 air quality | **A3-A2** | 3 |
| Ultrasonic (trigger/echo) | **D4-D3** (D3 trig, D4 echo) | 6 / 7 |
| PIR | **D6-D5** | 8 |
| Servo MG90 | **D8-D7** | 10 |
| Buzzer module (optional) | **D10-D9** | 18 |

The on-board RGB LED replaces the Yolo:Bit 5x5 matrix: green = linked to
Node A, red = not linked, blinking orange = flame. The ESP-NOW loss test
(Task 21) starts with a **BOOT press after boot** or by typing `b` (holding
BOOT at reset enters the bootloader on the ESP32-S3).

```bash
~/.platformio/penv/Scripts/pio.exe run -e node_b -t upload --upload-port COM6 -d firmware
```

```bash
~/.platformio/penv/Scripts/pio.exe device monitor -e node_b --port COM6 -d firmware
```

### Report

1. Log line `B ... flame=0(raw ...) air=..mV base=..mV`: after ~30 s `base` is set
   (clean-air baseline). Hold a lighter flame 15-20 cm away: `B flame DETECTED`?
   Breath / hand sanitizer near the MQ-135: how high does `air` go?
2. With Node A on Wi-Fi: `ESP-NOW linked to ...` and the LED turns green?
   (Bench 01/12: linked on channel 6, 0 frames lost.)
3. Later, with the kit: log `B tank_mm=...` with the tank **empty** and **full**;
   wave at the PIR (`count=` goes up); servo at 90° after boot; single SIG pin
   or separate TRIG/ECHO on the ultrasonic module?

## Part 3 — PC side (Tasks 7, 14, 15)

1. Allow the ports through the Windows firewall (PowerShell **as Administrator**):

```powershell
New-NetFirewallRule -DisplayName "Smart Garden MQTT" -Direction Inbound -Protocol TCP -LocalPort 1885 -Action Allow -Profile Private
```

```powershell
New-NetFirewallRule -DisplayName "Smart Garden gateway UI" -Direction Inbound -Protocol TCP -LocalPort 8080 -Action Allow -Profile Private
```

2. Start the broker (Docker Desktop must be running):

```bash
docker compose -f infra/docker-compose.yml up -d mosquitto
```

## Part 4 — CoreIOT (Tasks 14, 16, 17)

1. **Report** the ThingsBoard version CoreIOT runs (Help/About, page footer or
   profile menu). The rule chain and dashboard files must match it.
2. Create `coreiot/.env` (git-ignored; Claude never reads it):

```
TB_URL=https://app.coreiot.io
TB_USER=your CoreIOT login email
TB_PASSWORD=your CoreIOT password
```

3. Provision CoreIOT (creates the profiles with alarm rules, the rule chain,
   the gateway and both node devices; writes the tokens into `gateway/.env`):

```bash
gateway/.venv/Scripts/python.exe coreiot/provision.py --env-prefix COREIOT
```

4. Run the gateway against CoreIOT (keep it running):

```bash
gateway/.venv/Scripts/python.exe -m smart_gateway --target coreiot
```

   Without hardware you can try everything with the simulator in a second terminal:

```bash
gateway/.venv/Scripts/python.exe tools/sim_nodes.py
```

5. Open `http://localhost:8080` (the gateway page) and the CoreIOT device list:
   `SG-NodeA-Controller` and `SG-NodeB-Tank` should be active with fresh telemetry.
6. In CoreIOT **Notification center → Rules**, add a rule "Garden alarms":
   trigger *Alarm*, alarm types *High temperature, Tank low, Fire detected,
   Poor air, Night motion, Node offline*, delivery method *Email* to yourself.
   **Report** whether an email arrives when an alarm is raised
   (`sim_nodes.py --temp 36` raises *High temperature* within ~15 s;
   `--flame` raises *Fire detected*, `--air-ratio 2.2` raises *Poor air*).
