// Node B — tank & safety node. Two builds:
//   node_b      : OhStem Yolo:Bit (classic ESP32) on the AIoT expansion board — final hardware
//   node_b_uno  : OhStem YoloUNO (ESP32-S3), the bench stopgap of 01/12 (-DNODE_B_UNO)
// Values are GPIO numbers. Source: OhStem Arduino core 3.1.3, variants/yolobit and
// variants/yolo_uno pins_arduino.h (https://github.com/AITT-VN/ohstem_arduino_board).
// Analog inputs use ADC1 pins only: ADC2 is unusable while Wi-Fi/ESP-NOW runs.
// Wiring: docs/hardware/wiring.md.
#pragma once

#include <stdint.h>

namespace pins {

#if defined(NODE_B_UNO)
// YoloUNO ports as printed on the board; A2-A1 and A4-A3 stay empty (overlap, A4 = SDA).
constexpr uint8_t FLAME = 1;       // port A1-A0 -> A0 (ADC1_CH0), flame sensor (yellow wire)
constexpr uint8_t AIR = 3;         // port A3-A2 -> A2 (ADC1_CH2), MQ-135 (yellow wire)
constexpr uint8_t US_TRIG = 6;     // port D4-D3 -> D3, ultrasonic trigger
constexpr uint8_t US_ECHO = 7;     // port D4-D3 -> D4, ultrasonic echo
constexpr uint8_t PIR = 8;         // port D6-D5 -> D5, PIR motion sensor
constexpr uint8_t SERVO = 10;      // port D8-D7 -> D7, MG90 shade servo
constexpr uint8_t BUZZER = 18;     // port D10-D9 -> D9, buzzer module (optional)
constexpr uint8_t LEDS = 45;       // on-board RGB LED
constexpr uint8_t LED_COUNT = 1;
constexpr uint8_t BUTTON = 0;      // BOOT: press it after boot (holding it at reset enters the bootloader)
constexpr bool BUTTON_PULLUP = true;
#else
// Yolo:Bit on the expansion board. P3.P6 and P16.P12 stay free (GPIO 12, 5, 2 are strapping pins).
constexpr uint8_t FLAME = 32;      // P0 (ADC1_CH4), flame sensor
constexpr uint8_t AIR = 33;        // P1 (ADC1_CH5), MQ-135 — unplugged since 01/12 (NODE_B_HAS_AIR_SENSOR)
constexpr uint8_t PIR = 27;        // P2, PIR motion sensor
constexpr uint8_t US_TRIG = 19;    // P14 of port P14.P15, ultrasonic trigger (swap with ECHO if tank_mm stays 0)
constexpr uint8_t US_ECHO = 23;    // P15, ultrasonic echo
constexpr uint8_t SERVO = 26;      // P10 servo header, MG90 shade servo
constexpr uint8_t BUZZER = 25;     // on-board buzzer
constexpr uint8_t LEDS = 4;        // on-board 5x5 RGB matrix
constexpr uint8_t LED_COUNT = 25;
constexpr uint8_t BUTTON = 35;     // on-board button A (input only, pulled up on the board)
constexpr bool BUTTON_PULLUP = false;
#endif

}  // namespace pins
