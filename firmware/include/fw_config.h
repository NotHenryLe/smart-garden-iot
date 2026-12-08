// Build-time configuration shared by both nodes and the native tests.
// Threshold defaults are not here: they live in gl::Thresholds (lib/garden_logic).
#pragma once

#include <stdint.h>

// Firmware identity. FW_TITLE must equal the title of the OTA package on CoreIOT.
// FW_VERSION can be overridden from platformio.ini (env node_a_next builds the
// OTA demo package one version up without touching this file).
#define FW_TITLE "garden-node-a"
#ifndef FW_VERSION
#define FW_VERSION "1.1.0"
#endif

// Hardware variants, confirmed on the bench.
#define USB_SWITCH_ACTIVE_HIGH 1  // USB switch channel turns on with a HIGH level
#define ULTRASONIC_SINGLE_PIN 0   // 1 = trigger and echo share US_TRIG
#define FAN_ACTIVE_LOW 0          // 1 = the fan module runs when its signal is LOW
#define NODE_B_HAS_AIR_SENSOR 0   // MQ-135 unplugged on 01/12 (its cable went to the ultrasonic)

namespace cfg {

// Timing (milliseconds).
constexpr uint32_t NODE_A_REPORT_MS = 10000;  // Node A telemetry period
constexpr uint32_t NODE_B_TANK_MS = 5000;     // Node B tank measurement + telemetry period
constexpr uint32_t MOTION_DEBOUNCE_MS = 2000; // minimum gap between two motion events
constexpr uint32_t NODE_B_STALE_MS = 60000;   // Node A treats Node B as gone after this

// I2C addresses.
constexpr uint8_t LCD_ADDR = 0x21;    // OhStem LCD 1602 example uses 0x21 (often 0x27 elsewhere)
constexpr uint8_t DHT20_ADDR = 0x38;

// Soil sensor raw ADC readings (12-bit) in dry air and in water.
constexpr uint16_t SOIL_RAW_DRY = 3000;
constexpr uint16_t SOIL_RAW_WET = 1200;

// Ultrasonic distance from the sensor to the water surface (millimetres).
constexpr uint16_t TANK_EMPTY_MM = 150;
constexpr uint16_t TANK_FULL_MM = 30;

// Light sensor: true if the raw value goes down when it gets brighter.
constexpr bool LIGHT_INVERTED = false;

// Flame sensor (Node B, raw ADC 0..4095): idles at 4095 on the bench (01/12).
// Flame when the value drops below ON, cleared again above OFF (hysteresis).
constexpr uint16_t FLAME_ON_BELOW = 2000;
constexpr uint16_t FLAME_OFF_ABOVE = 3000;
constexpr uint32_t FLAME_SAMPLE_MS = 100;

// Node B buzzer, kept quiet on request (02/12): no beep at boot and every sound
// (flame alarm, night-motion "buzz" RPC, Beep button) cut to BUZZER_MAX_MS. 0 = muted.
constexpr bool BOOT_BEEP = false;
constexpr uint16_t BUZZER_MAX_MS = 200;

// MQ-135 (Node B): read in millivolts once per second; the clean-air baseline
// is the median of the first AIR_WARMUP_SAMPLES readings. Bench 01/12: ~45 mV
// in room air, ~100 mV on breath / hand sanitizer.
constexpr uint32_t AIR_SAMPLE_MS = 1000;
constexpr uint8_t AIR_WARMUP_SAMPLES = 30;

// Sensors simulated from boot (gs::Sensor bits: 1 soil, 2 light, 4 tank, 8 flame,
// 16 air). Bench 01/12: no soil for the probe, MQ-135 unplugged -> soil + air.
// Change at run time with "sim ..." on the serial monitor or the Node A page.
constexpr uint8_t SIM_DEFAULT_MASK = 1 | 16;

// IR remote (NEC) command codes of the kit's remote (keys 0-9, A-F, arrows with a
// gear key in the middle), read on the desktop bench 01/12. The gear key acts as OK.
constexpr uint16_t IR_KEY_0 = 0x16;
constexpr uint16_t IR_KEY_1 = 0x0C;
constexpr uint16_t IR_KEY_2 = 0x18;
constexpr uint16_t IR_KEY_3 = 0x5E;
constexpr uint16_t IR_KEY_OK = 0x15;

}  // namespace cfg
