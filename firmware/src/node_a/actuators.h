#pragma once

#include <stdint.h>

void actuators_begin();
void set_pump(bool on);
void set_fan(uint8_t level);  // 0-100 %
void set_grow_light(bool on, uint32_t rgb);
void status_led(uint32_t rgb);
// Bench test: drives every actuator for 2 s in turn, bypassing the interlock.
void actuators_self_test();
// Bench test for the fan module: drives D5/D6 in the four LOW/HIGH combinations,
// 4 s each, so the student can see which one stops the fan.
void fan_port_test();
