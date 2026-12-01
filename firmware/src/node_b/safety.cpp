#include "safety.h"

#include <Arduino.h>

#include "fw_config.h"
#include "garden_logic.h"
#include "pins_node_b.h"

namespace {

constexpr int AIR_SAMPLES = 8;  // averaged per reading

gl::FlameDetector flame(cfg::FLAME_ON_BELOW, cfg::FLAME_OFF_ABOVE);
gl::AirBaseline baseline(cfg::AIR_WARMUP_SAMPLES);
uint16_t last_flame_raw = 4095;
uint16_t last_air_mv = 0;
uint32_t last_flame_ms = 0;
uint32_t last_air_ms = 0;

uint16_t read_air_mv() {
    uint32_t sum = 0;
    for (int i = 0; i < AIR_SAMPLES; i++) sum += analogReadMilliVolts(pins::AIR);
    return static_cast<uint16_t>(sum / AIR_SAMPLES);
}

}  // namespace

void safety_begin() {
    analogReadResolution(12);
    analogSetPinAttenuation(pins::FLAME, ADC_11db);  // full range: it idles at the top
    // The MQ-135 output is small (~45 mV in room air on the bench), and the
    // 11 dB range is inaccurate below ~100 mV; 6 dB covers 0..~1.75 V.
    if (NODE_B_HAS_AIR_SENSOR) analogSetPinAttenuation(pins::AIR, ADC_6db);
    last_flame_raw = analogRead(pins::FLAME);
    flame.update(last_flame_raw);
}

bool safety_poll(uint32_t now_ms) {
    bool changed = false;
    if (now_ms - last_flame_ms >= cfg::FLAME_SAMPLE_MS) {
        last_flame_ms = now_ms;
        last_flame_raw = analogRead(pins::FLAME);
        const bool was = flame.active();
        changed = flame.update(last_flame_raw) != was;
    }
    // Without the MQ-135 the pin floats: report 0 mV and no baseline (air_valid = false).
    if (NODE_B_HAS_AIR_SENSOR && now_ms - last_air_ms >= cfg::AIR_SAMPLE_MS) {
        last_air_ms = now_ms;
        last_air_mv = read_air_mv();
        baseline.add(last_air_mv);
    }
    return changed;
}

bool flame_active() {
    return flame.active();
}

uint16_t flame_raw() {
    return last_flame_raw;
}

uint16_t air_mv() {
    return last_air_mv;
}

uint16_t air_base_mv() {
    return baseline.baseline_mv();
}
