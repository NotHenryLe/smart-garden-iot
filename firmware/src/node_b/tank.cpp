#include "tank.h"

#include <Arduino.h>

#include "fw_config.h"
#include "pins_node_b.h"

namespace {

constexpr int PINGS = 5;
constexpr uint32_t ECHO_TIMEOUT_US = 30000;  // ~5 m round trip

uint16_t ping_mm() {
    const uint8_t echo = ULTRASONIC_SINGLE_PIN ? pins::US_TRIG : pins::US_ECHO;
    pinMode(pins::US_TRIG, OUTPUT);
    digitalWrite(pins::US_TRIG, LOW);
    delayMicroseconds(2);
    digitalWrite(pins::US_TRIG, HIGH);
    delayMicroseconds(10);
    digitalWrite(pins::US_TRIG, LOW);
    if (ULTRASONIC_SINGLE_PIN) pinMode(echo, INPUT);
    const unsigned long us = pulseIn(echo, HIGH, ECHO_TIMEOUT_US);
    return static_cast<uint16_t>(us * 343UL / 2000UL);  // speed of sound 343 m/s
}

}  // namespace

void tank_begin() {
    pinMode(pins::US_TRIG, OUTPUT);
    if (!ULTRASONIC_SINGLE_PIN) pinMode(pins::US_ECHO, INPUT);
}

uint16_t tank_read_mm() {
    uint16_t v[PINGS];
    int valid = 0;
    for (int i = 0; i < PINGS; i++) {
        const uint16_t mm = ping_mm();
        if (mm > 0) v[valid++] = mm;
        delay(10);  // let echoes die out
    }
    if (valid * 2 <= PINGS) return 0;
    for (int i = 1; i < valid; i++) {  // insertion sort, then median
        const uint16_t x = v[i];
        int j = i - 1;
        while (j >= 0 && v[j] > x) {
            v[j + 1] = v[j];
            j--;
        }
        v[j + 1] = x;
    }
    return v[valid / 2];
}
