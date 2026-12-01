// Node B — OhStem YoloUNO (ESP32-S3), tank & safety node. Values are ESP32-S3 GPIO numbers.
// Until 01/12/2026 Node B was a Yolo:Bit; it moved to a YoloUNO because the kit was
// not available, and gained a flame sensor and an MQ-135.
// Source: OhStem Arduino core 3.1.3, variants/yolo_uno/pins_arduino.h
// (https://github.com/AITT-VN/ohstem_arduino_board). Ports as printed on the board.
// Analog inputs use ADC1 pins only: ADC2 (incl. the I2C pins) is unusable while
// Wi-Fi/ESP-NOW runs. Ports A2-A1 and A4-A3 stay empty: analog ports overlap and
// A4 is SDA.
#pragma once

#include <stdint.h>

namespace pins {

constexpr uint8_t FLAME = 1;       // port A1-A0 -> A0 (ADC1_CH0), flame sensor (yellow wire)
constexpr uint8_t AIR = 3;         // port A3-A2 -> A2 (ADC1_CH2), MQ-135 (yellow wire)
constexpr uint8_t US_TRIG = 6;     // port D4-D3 -> D3, ultrasonic trigger
constexpr uint8_t US_ECHO = 7;     // port D4-D3 -> D4, ultrasonic echo
constexpr uint8_t PIR = 8;         // port D6-D5 -> D5, PIR motion sensor
constexpr uint8_t SERVO = 10;      // port D8-D7 -> D7, MG90 shade servo
constexpr uint8_t BUZZER = 18;     // port D10-D9 -> D9, buzzer module (optional)
constexpr uint8_t STATUS_RGB = 45; // on-board RGB LED (replaces the Yolo:Bit 5x5 matrix)
constexpr uint8_t BUTTON = 0;      // BOOT button; press it after boot to start the burst test

}  // namespace pins
