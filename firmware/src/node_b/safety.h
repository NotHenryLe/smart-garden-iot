// Safety sensors on Node B: flame sensor and MQ-135 air-quality sensor (pins_node_b.h).
#pragma once

#include <stdint.h>

void safety_begin();
// Samples the flame sensor every FLAME_SAMPLE_MS and the MQ-135 every
// AIR_SAMPLE_MS. Returns true when the flame state has just changed, so the
// caller can send telemetry at once instead of waiting for the next period.
bool safety_poll(uint32_t now_ms);
bool flame_active();
uint16_t flame_raw();
uint16_t air_mv();
uint16_t air_base_mv();  // 0 while the clean-air baseline is still being learned
