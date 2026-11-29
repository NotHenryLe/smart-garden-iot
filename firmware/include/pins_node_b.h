// Node B — OhStem Yolo:Bit (ESP32) on its expansion board. Values are ESP32 GPIO numbers.
// Source: OhStem Arduino core 3.1.3, variants/yolobit/pins_arduino.h
// (https://github.com/AITT-VN/ohstem_arduino_board). Yolo:Bit pin names in comments.
#pragma once

#include <stdint.h>

namespace pins {

constexpr uint8_t US_TRIG = 32;   // P0 — ultrasonic trigger
constexpr uint8_t US_ECHO = 33;   // P1 — ultrasonic echo
constexpr uint8_t PIR = 27;       // P2 — PIR motion sensor
constexpr uint8_t SERVO = 26;     // P10 — MG90 shade servo
constexpr uint8_t BUZZER = 25;    // on-board buzzer
constexpr uint8_t MATRIX = 4;     // on-board 5x5 RGB LED matrix
constexpr uint8_t BUTTON_A = 35;  // on-board button A (input only)
constexpr uint8_t BUTTON_B = 14;  // on-board button B

constexpr uint8_t MATRIX_COUNT = 25;

}  // namespace pins
