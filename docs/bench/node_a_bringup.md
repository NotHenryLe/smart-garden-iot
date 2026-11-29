# Node A bench bring-up (Task 6)

Goal: confirm the wiring, read the values the firmware needs (I2C addresses,
soil calibration, IR codes, flash size) and check every actuator once.

## 1. Wiring (YoloUNO Grove ports)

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

Plug the mini pump into USB output **1** of the USB switch.
If a port label on your board does not match, tell Claude which port you used.

## 2. Flash and open the serial monitor

Connect the YoloUNO by USB-C, then from the repository folder:

```bash
~/.platformio/penv/Scripts/pio.exe run -e node_a -t upload -d firmware
```

```bash
~/.platformio/penv/Scripts/pio.exe device monitor -e node_a -d firmware
```

If the upload cannot find the board, hold **BOOT**, press **RESET**, release
**BOOT**, and upload again.

## 3. Checks — report the results to Claude

In the serial monitor:

1. **I2C scan** at boot: lines `I2C device at 0x..`. Expected `0x38` (DHT20) and
   the LCD (`0x21` or `0x27`). Type `s` to scan again.
2. **Log line every 2 s**: `A t=... h=... light=..(raw ...) soil=..(raw ...)`.
   - Soil raw value with the probe **in dry air**, then **in a glass of water**.
   - Light raw value **covered by your hand**, then **under a lamp/phone torch**.
3. **IR codes**: press keys **0, 1, 2, 3, OK** on the remote; copy the
   `IR protocol=... command=0x..` line for each key.
4. **Self-test**: type `t` — the pump, the fan, the RGB module and the on-board
   LED should each run for 2 s, one after another. Note any that do not react.
5. **LCD**: does it show the rotating pages (temperature, soil/light, tank, mode)?
6. **Flash size** (close the monitor first; replace COM5 with your port):

```bash
~/.platformio/penv/Scripts/pio.exe pkg exec -p tool-esptoolpy -- esptool.py --port COM5 flash_id
```

   Copy the `Detected flash size:` line.

Also take a photo of the wired board for the report (`docs/evidence/`).
