#pragma once

#include <stdint.h>

void motion_begin();
// True on a new motion event (rising edge, at most one per debounce period).
bool motion_poll(uint32_t now_ms);
bool motion_active();
uint16_t motion_count();
