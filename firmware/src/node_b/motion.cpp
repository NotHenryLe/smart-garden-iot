#include "motion.h"

#include <Arduino.h>

#include "fw_config.h"
#include "pins_node_b.h"

namespace {

bool last_level = false;
bool has_event = false;
uint32_t last_event_ms = 0;
uint16_t count = 0;

}  // namespace

void motion_begin() {
    pinMode(pins::PIR, INPUT);
}

bool motion_poll(uint32_t now_ms) {
    const bool level = digitalRead(pins::PIR) == HIGH;
    const bool rising = level && !last_level;
    last_level = level;
    if (!rising || (has_event && now_ms - last_event_ms < cfg::MOTION_DEBOUNCE_MS)) return false;
    has_event = true;
    last_event_ms = now_ms;
    count++;
    return true;
}

bool motion_active() {
    return last_level;
}

uint16_t motion_count() {
    return count;
}
