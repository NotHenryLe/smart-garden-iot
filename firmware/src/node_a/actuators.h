#pragma once

#include <stdint.h>

void actuators_begin();
void set_pump(bool on);
void set_fan(uint8_t level);  // 0-100 %
void set_grow_light(bool on, uint32_t rgb);
void status_led(uint32_t rgb);
// Bench test: drives every actuator for 2 s in turn, bypassing the interlock.
void actuators_self_test();
