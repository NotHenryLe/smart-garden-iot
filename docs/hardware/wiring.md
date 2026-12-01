# Wiring — final hardware (decided 01/12/2026)

Final hardware: **1 OhStem YoloUNO = Node A** and **the AIoT kit's Yolo:Bit on its
expansion board = Node B**, plus the kit modules and two extra modules (flame sensor,
MQ-135). This is the original design; the three-YoloUNO setup used on the laptop
bench on 01/12 was temporary (see `docs/handoff/2026-12-01-laptop-bench.md`).

GPIO numbers come from OhStem's Arduino core 3.1.3
(`ohstem_esp32-3.1.3/variants/yolo_uno` and `.../yolobit/pins_arduino.h`,
https://github.com/AITT-VN/ohstem_arduino_board) and are what the firmware uses.

```mermaid
graph LR
  subgraph NB["Node B - Yolo:Bit + expansion board (ESP32-S3)"]
    FL[Flame sensor] -->|P0| B((Yolo:Bit))
    PIR[PIR] -->|P2| B
    US[Ultrasonic] -->|P14.P15| B
    B -->|P10 servo header| SV[Servo MG90]
    B --- OB[on-board: buzzer, 5x5 RGB, button A]
  end
  subgraph NA["Node A - YoloUNO (ESP32-S3)"]
    DHT[DHT20] -->|I2C1| A((YoloUNO))
    LCD[LCD 1602] ---|I2C2| A
    LS[Light] -->|A1-A0| A
    SO[Soil] -->|A3-A2| A
    IR[IR receiver] -->|D10-D9| A
    A -->|D4-D3| RGB[4x RGB LED]
    A -->|D6-D5| FAN[Mini fan]
    A -->|D8-D7| USB[USB switch -> pump]
  end
  B <-->|ESP-NOW v2| A
  A <-->|Wi-Fi, MQTT :1885| PC[PC gateway] <-->|MQTT| C[(CoreIOT)]
```

## Node A — YoloUNO (ESP32-S3)

| Module | YoloUNO port | Signal pin used | GPIO | Notes |
|---|---|---|---|---|
| DHT20 temp/humidity | **I2C1** | SDA/SCL | 11 / 12 | address 0x38 (seen on the bench) |
| LCD 1602 (I2C) | **I2C2** | SDA/SCL | 11 / 12 | address 0x21 or 0x27, read from the boot scan |
| Light sensor | **A1-A0** | A0 | 1 | ADC1 |
| Soil moisture | **A3-A2** | A2 | 3 | ADC1, calibrate dry/wet |
| 4x RGB LED module | **D4-D3** | D3 | 6 | NeoPixel |
| Mini fan | **D6-D5** | D5 | 8 | PWM; D6 (GPIO 9) is held LOW (`F` on the serial monitor tests the port) |
| USB switch, 2 ch | **D8-D7** | D7 = ch 1 (pump), D8 = ch 2 | 10 / 17 | pump in USB output **1** |
| IR receiver | **D10-D9** | D9 | 18 | remote: 1 pump 10 s, 2 fan, 3 grow light, 0 AUTO/MANUAL, gear key (centre of the arrows) = next LCD page |
| (status) | on-board RGB LED | — | 45 | |
| (empty) | A2-A1, A4-A3 | — | — | keep empty (see rules) |

YoloUNO port rules, confirmed on the bench 01/12 with the `probe` firmware:
- A single-signal module drives the **lower-numbered** pin of a port: "A1-A0" -> A0,
  "D4-D3" -> D3. On the OhStem modules tested, only the yellow wire carries a signal.
- Analog ports overlap (A1 is in "A1-A0" and "A2-A1"), and "A4-A3" contains A4 = SDA.
  Use only A1-A0 and A3-A2 for analog modules.
- Analog inputs must be ADC1 (GPIO 1-10): ADC2, which includes the I2C pins, does not
  work while Wi-Fi runs. Never plug an analog module into an I2C port (the board also
  has pull-ups on SDA/SCL that distort the reading).
- Holding BOOT while pressing RESET enters the bootloader (use it if an upload fails).

## Node B — Yolo:Bit on the AIoT expansion board (ESP32-S3)

The kit's Yolo:Bit is the **ESP32-S3** revision (factory MicroPython 1.23 reports
"Yolo:Bit with ESP32S3", 16 MB flash, native USB). GPIOs below were read from its own
`pins` module on 01/12. Older Yolo:Bits use a classic ESP32 with other GPIOs: build
`node_b_esp32` for those (pins in `firmware/include/pins_node_b.h`).

| Module | Expansion-board port | Signal pin used | GPIO | Notes |
|---|---|---|---|---|
| Flame sensor | **P0** (left side) | P0 | 1 | ADC1; idles high (raw 4095), drops on flame |
| MQ-135 air quality | *unplugged* (was P1) | P1 | 2 | removed 01/12: its cable now connects the ultrasonic; air quality is simulated on Node A (`NODE_B_HAS_AIR_SENSOR 0`) |
| PIR motion | **P2** (left side) | P2 | 4 | digital |
| Ultrasonic (trig/echo) | **P14.P15** (right side), MQ-135's cable | P14 / P15 | 21 / 10 | which wire is trig must be checked: if `tank_mm` stays 0, swap `US_TRIG`/`US_ECHO` (or the module is single-pin: `ULTRASONIC_SINGLE_PIN 1`) |
| Servo MG90 | **P10 servo header** (3-pin row: yellow = signal, red = V, black = GND) | P10 | 16 | servo brown wire to black, orange to yellow |
| Buzzer | on-board | — | 48 | |
| 5x5 RGB matrix | on-board | — | 45 | top-left dot = ESP-NOW link, bottom rows = tank level |
| Button A | on-board | — | 47 | hold at boot = ESP-NOW burst/loss test (Task 21) |
| (free) | I2C (P19.P20) | — | 12 / 11 | spare (ADC2 pins: digital only) |
| (avoid) | P13 | — | 3 | GPIO 3 is a boot strapping pin; button B is GPIO 0 (BOOT) |

Full map of the ESP32-S3 Yolo:Bit (from its `pins` module): P0 1, P1 2, P2 4, P3 5,
P4 6, P5 7, P6 8, P7 9, P8 43, P9 44, P10 16, P11 17, P12 18, P13 3, P14 21, P15 10,
P16 15, P19 12 (SCL), P20 11 (SDA); light sensor 13, temperature 14, button A 47,
button B 0, speaker 48, RGB matrix 45.

Yolo:Bit rules:
- With ESP-NOW (Wi-Fi radio) running, only ADC1 (GPIO 1-10 on the ESP32-S3) can read
  analog: P0, P1, P2 and P3-P7, P13, P15. The flame sensor stays on P0 and the
  ultrasonic uses the digital port P14.P15.
- GPIO 0 (button B) and GPIO 3 (P13) are strapping pins: holding B at power-up enters
  the bootloader; do not use P13 for an input that may be pulled at boot.
- The board uses the ESP32-S3's own USB: it shows up as "USB Serial Device" (VID 303A),
  no extra driver. Under the factory MicroPython it is an "Espressif CDC Device" that
  esptool cannot reset; enter the bootloader with `machine.bootloader()` in the REPL,
  or hold B while plugging the USB cable in.

### MQ-135 note (only if it is plugged in again)
On the YoloUNO the MQ-135 output was only ~45-60 mV in room air and ~100 mV on breath
(its heater probably gets 3.3 V from the port, not the 5 V it is specified for). The
classic ESP32 ADC on the Yolo:Bit is poor below ~100-150 mV, so it may read ~0 there.
Check the `air=..mV` log on Node B:
1. If it reads a stable value that rises on breath / hand sanitizer: keep it on P1.
2. If it stays at ~0: try powering the expansion board from its DC jack, or move the
   MQ-135 to Node A port **A2-A1** (A1, GPIO 2; the S3 ADC reads low millivolts well)
   and report `air_*` from Node A instead.

## Power
- Pump and fan can brown-out Node A over USB: if the YoloUNO resets when the pump
  starts, give the USB switch its own 5 V supply.
- The MQ-135 heater draws ~150 mA; on Node B it is one more reason to power the
  expansion board from its DC jack during the demo.

## Network
Laptop/PC and Node A on the same **2.4 GHz** network without client isolation (phone
hotspot); Node B finds the channel by scanning for `WIFI_SSID`. Campus HCMUT01 cannot
be used (WPA2-Enterprise, 5 GHz). Keep the hotspot channel fixed for the demo.
