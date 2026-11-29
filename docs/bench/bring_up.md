# Hardware bring-up and CoreIOT setup

Work through the parts in order; send Claude the items marked **Report**.
Commands run from the repository folder (`D:\IoT_Assignment`).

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

## Part 2 — Node B (Yolo:Bit) on the bench (Task 9)

Wiring on the Yolo:Bit expansion board: ultrasonic sensor on **P0/P1**
(trigger P0, echo P1), PIR on **P2**, servo on **P10**. Mount the ultrasonic
sensor above the water tank, pointing down.

```bash
~/.platformio/penv/Scripts/pio.exe run -e node_b -t upload -d firmware
```

```bash
~/.platformio/penv/Scripts/pio.exe device monitor -e node_b -d firmware
```

### Report

1. At boot the servo moves to 90° and the buzzer beeps once?
2. Log line `B tank_mm=...`: the value with the tank **empty** and **full**.
3. Wave at the PIR: does `count=` go up?
4. With Node A running and on Wi-Fi: does Node B print `ESP-NOW linked to ...`
   and does the top-left LED of the 5x5 matrix turn green?
5. Does your ultrasonic module have separate TRIG/ECHO pins, or a single SIG pin?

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
   trigger *Alarm*, alarm types *High temperature, Tank low, Night motion,
   Node offline*, delivery method *Email* to yourself. **Report** whether an
   email arrives when an alarm is raised (`sim_nodes.py --temp 36` raises
   *High temperature* within ~15 s).
