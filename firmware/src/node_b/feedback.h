#pragma once

#include <stdint.h>

void feedback_begin();
void feedback_poll(uint32_t now_ms);  // stops the buzzer when its time is up
void buzz(uint16_t ms);               // 2 kHz, non-blocking
// 5x5 matrix: top-left dot green (linked to Node A) or red; bottom two rows = tank level.
void matrix_show(bool linked, int16_t tank_pct);
