# Wiring

The system uses one OhStem **YoloUNO** as Node A and the AIoT kit's **Yolo:Bit** on its
expansion board as Node B, with the kit's modules and an extra flame sensor. GPIO numbers
come from OhStem's Arduino board package
(https://github.com/AITT-VN/ohstem_arduino_board, `variants/yolo_uno` and
`variants/yolobit`) and, for the ESP32-S3 Yolo:Bit, from the board's own MicroPython
`pins` module. The firmware reads them from `firmware/include/pins_node_a.h` and
`firmware/include/pins_node_b.h`.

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
  B <-->|ESP-NOW| A
  A <-->|Wi-Fi, MQTT :1885| PC[PC gateway] <-->|MQTT| C[(CoreIOT)]
```

## Node A — YoloUNO (ESP32-S3)

| Module | YoloUNO port | Signal pin | GPIO | Notes |
|---|---|---|---|---|
| DHT20 temperature/humidity | I2C1 | SDA/SCL | 11 / 12 | address 0x38 |
| LCD 1602 (I2C) | I2C2 | SDA/SCL | 11 / 12 | address 0x21 |
| Light sensor | A1-A0 | A0 | 1 | ADC1 |
| Soil moisture | A3-A2 | A2 | 3 | ADC1; dry/wet raw points in `fw_config.h` |
| 4× RGB LED module | D4-D3 | D3 | 6 | NeoPixel |
| Mini fan | D6-D5 | D5 | 8 | PWM; D6 (GPIO 9) is held LOW |
| USB switch, 2 channels | D8-D7 | D7 = channel 1 (pump) | 10 | the pump is plugged into USB output 1 |
| IR receiver | D10-D9 | D9 | 18 | remote: 1 = pump 10 s, 2 = fan, 3 = grow light, 0 = AUTO/MANUAL, gear key = next LCD page |
| Status LED | on-board RGB LED | — | 45 | green = gateway online, amber = Wi-Fi only, red = no network |

YoloUNO port rules:
- A single-signal module uses the lower-numbered pin of its port ("A1-A0" → A0,
  "D4-D3" → D3).
- Analog modules go on A1-A0 and A3-A2 only: the analog ports overlap and "A4-A3"
  contains SDA. Analog inputs must be ADC1 pins (GPIO 1–10) because ADC2 does not work
  while Wi-Fi runs.
- Holding BOOT while pressing RESET enters the bootloader if an upload fails.

## Node B — Yolo:Bit on the AIoT expansion board (ESP32-S3)

| Module | Expansion-board port | Signal pin | GPIO | Notes |
|---|---|---|---|---|
| Flame sensor | P0 | P0 | 1 | ADC1; idles at 4095, drops when it sees a flame |
| PIR motion | P2 | P2 | 4 | digital |
| Ultrasonic (trigger/echo) | P14.P15 | P14 / P15 | 21 / 10 | tank level; empty/full distances in `fw_config.h` |
| Servo MG90 | P10 servo header | P10 | 16 | brown wire to black (GND), orange to yellow (signal) |
| Buzzer | on-board speaker | — | 48 | limited to 200 ms per beep |
| 5×5 RGB matrix | on-board | — | 45 | top-left dot = ESP-NOW link, bottom rows = tank level, orange flash = flame |
| Button A | on-board | — | 47 | held at power-up: sends 1 000 telemetry frames at 20 Hz for a packet-loss test |

Yolo:Bit rules:
- With the radio running, only ADC1 (GPIO 1–10) can read analog values, so the flame
  sensor stays on P0 and the ultrasonic uses the digital port P14.P15.
- GPIO 0 (button B) and GPIO 3 (P13) are strapping pins and are left unused.
- The board uses the ESP32-S3's native USB ("USB Serial Device", VID 303A). Under the
  factory MicroPython firmware it cannot be reset by esptool: enter the bootloader with
  `machine.bootloader()` in the REPL, or hold B while plugging the cable in. Once our
  firmware runs, uploads work normally.
- An older Yolo:Bit with a classic ESP32 uses other GPIOs: build the `node_b_esp32`
  environment for it.

## Power

The pump and the fan draw their current from Node A's USB supply. If the YoloUNO resets
when the pump starts, give the USB switch its own 5 V supply.

## Network

The PC and Node A must be on the same **2.4 GHz** network without client isolation (a
home router or a phone hotspot). Node B does not join Wi-Fi: it finds the router's
channel by scanning for `WIFI_SSID` and pairs with Node A over ESP-NOW. The PC's LAN
address must match `MQTT_HOST` in `secrets.h`; a DHCP reservation on the router keeps it
from changing.
