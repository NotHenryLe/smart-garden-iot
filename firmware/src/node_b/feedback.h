#pragma once

#include <stdint.h>

void feedback_begin();
void feedback_poll(uint32_t now_ms);  // stops the buzzer when its time is up
void buzz(uint16_t ms);               // 2 kHz, non-blocking, capped at cfg::BUZZER_MAX_MS
// First LED (top-left dot of the Yolo:Bit 5x5 matrix, or the YoloUNO's only LED):
// green = linked to Node A, red = not linked, blinking orange while `alarm` (flame).
// On the 5x5 matrix the bottom two rows show the tank level (orange below 15 %).
void status_show(bool linked, bool alarm, int16_t tank_pct, uint32_t now_ms);
