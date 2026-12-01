#include "shade.h"

#include <Arduino.h>

#include "pins_node_b.h"

namespace {

constexpr uint8_t LEDC_CH = 2;
constexpr uint8_t RES_BITS = 14;       // ESP32-S3 LEDC tops out at 14 bits (16 failed silently)
constexpr uint32_t FULL_DUTY = (1UL << RES_BITS) - 1;
constexpr uint32_t PERIOD_US = 20000;  // 50 Hz
constexpr uint32_t MIN_US = 500;
constexpr uint32_t MAX_US = 2400;
uint8_t angle = 90;

}  // namespace

void shade_begin() {
    ledcSetup(LEDC_CH, 50, RES_BITS);
    ledcAttachPin(pins::SERVO, LEDC_CH);
    shade_set(angle);
}

bool shade_set(int16_t deg) {
    if (deg < 0 || deg > 180) return false;
    const uint32_t us = MIN_US + (MAX_US - MIN_US) * static_cast<uint32_t>(deg) / 180;
    ledcWrite(LEDC_CH, us * FULL_DUTY / PERIOD_US);
    angle = static_cast<uint8_t>(deg);
    return true;
}

uint8_t shade_angle() {
    return angle;
}
