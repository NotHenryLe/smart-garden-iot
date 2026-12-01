// Node A — OhStem YoloUNO (ESP32-S3). Values are ESP32-S3 GPIO numbers.
// Source: OhStem Arduino core 3.1.3, variants/yolo_uno/pins_arduino.h
// (https://github.com/AITT-VN/ohstem_arduino_board). Arduino names in comments.
// Analog inputs use ADC1 pins only: ADC2 is unavailable while Wi-Fi is on.
#pragma once

#include <stdint.h>

namespace pins {

constexpr uint8_t I2C_SDA = 11;     // A4 / SDA — DHT20, LCD 1602
constexpr uint8_t I2C_SCL = 12;     // A5 / SCL
constexpr uint8_t LIGHT = 1;        // A0 — light sensor (ADC1_CH0)
constexpr uint8_t SOIL = 3;         // A2 — soil moisture sensor (ADC1_CH2)
constexpr uint8_t GROW_LED = 6;     // D3 — 4x RGB LED module (NeoPixel)
constexpr uint8_t FAN = 8;          // D5 — mini fan, PWM
constexpr uint8_t FAN_B = 9;        // D6 — second wire of the fan port, held LOW
constexpr uint8_t PUMP = 10;        // D7 — USB switch channel 1 (pump)
constexpr uint8_t USB_CH2 = 17;     // D8 — USB switch channel 2 (spare)
constexpr uint8_t IR_RX = 18;       // D9 — IR receiver
constexpr uint8_t STATUS_RGB = 45;  // on-board RGB LED

constexpr uint8_t GROW_LED_COUNT = 4;

}  // namespace pins
