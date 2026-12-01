#pragma once

#include <stdint.h>

void feedback_begin();
void feedback_poll(uint32_t now_ms);  // stops the buzzer when its time is up
void buzz(uint16_t ms);               // 2 kHz on the optional buzzer module, non-blocking
// On-board RGB LED (the YoloUNO has no 5x5 matrix): green = linked to Node A,
// red = not linked; blinks orange while `alarm` (flame) is set.
void status_show(bool linked, bool alarm, uint32_t now_ms);
