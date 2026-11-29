#include "garden_logic.h"

namespace gl {

namespace {

int32_t clamp_pct(int32_t v) {
    if (v < 0) return 0;
    if (v > 100) return 100;
    return v;
}

// Linear map of `value` from [at0, at100] to [0, 100], rounded and clamped.
int32_t linear_pct(int32_t value, int32_t at0, int32_t at100) {
    const int32_t span = at100 - at0;
    if (span == 0) return 0;
    const int32_t num = (value - at0) * 100;
    // Round half away from zero for either sign of the span.
    const int32_t rounded = (num >= 0) == (span > 0) ? (num + span / 2) / span : (num - span / 2) / span;
    return clamp_pct(rounded);
}

}  // namespace

uint8_t soil_percent(uint16_t raw, uint16_t raw_dry, uint16_t raw_wet) {
    return static_cast<uint8_t>(linear_pct(raw, raw_dry, raw_wet));
}

uint8_t light_percent(uint16_t raw) {
    return static_cast<uint8_t>(linear_pct(raw, 0, 4095));
}

int16_t tank_percent(uint16_t distance_mm, uint16_t empty_mm, uint16_t full_mm) {
    if (distance_mm == 0) return -1;
    return static_cast<int16_t>(linear_pct(distance_mm, empty_mm, full_mm));
}

const char* deny_name(PumpDeny d) {
    switch (d) {
        case PumpDeny::NONE: return "none";
        case PumpDeny::TANK_LOW: return "tank_low";
        case PumpDeny::TANK_UNKNOWN: return "tank_unknown";
        case PumpDeny::NODE_B_STALE: return "node_b_stale";
        case PumpDeny::TOO_SOON: return "too_soon";
    }
    return "unknown";
}

PumpInterlock::PumpInterlock(const Thresholds& t) : t_(t) {}

bool PumpInterlock::tank_ok(int16_t tank_pct) const {
    return tank_pct >= 0 && tank_pct >= t_.tank_block;
}

PumpDeny PumpInterlock::check(uint32_t now_ms, bool automatic, int16_t tank_pct, uint32_t nodeb_age_ms) const {
    if (tank_pct < 0) return PumpDeny::TANK_UNKNOWN;
    if (tank_pct < t_.tank_block) return PumpDeny::TANK_LOW;
    if (nodeb_age_ms > static_cast<uint32_t>(t_.nodeb_stale_s) * 1000u) return PumpDeny::NODE_B_STALE;
    if (automatic && has_auto_start_ &&
        now_ms - last_auto_start_ms_ < static_cast<uint32_t>(t_.auto_min_interval_s) * 1000u) {
        return PumpDeny::TOO_SOON;
    }
    return PumpDeny::NONE;
}

PumpDeny PumpInterlock::request_on(uint32_t now_ms, uint16_t duration_s, bool automatic, int16_t tank_pct,
                                   uint32_t nodeb_age_ms) {
    const PumpDeny deny = check(now_ms, automatic, tank_pct, nodeb_age_ms);
    if (deny != PumpDeny::NONE) return deny;
    if (duration_s < 1) duration_s = 1;
    if (duration_s > t_.pump_max_s) duration_s = t_.pump_max_s;
    on_ = true;
    start_ms_ = now_ms;
    duration_ms_ = static_cast<uint32_t>(duration_s) * 1000u;
    if (automatic) {
        has_auto_start_ = true;
        last_auto_start_ms_ = now_ms;
    }
    return PumpDeny::NONE;
}

void PumpInterlock::request_off() {
    on_ = false;
}

bool PumpInterlock::tick(uint32_t now_ms, int16_t tank_pct) {
    if (on_ && (now_ms - start_ms_ >= duration_ms_ || !tank_ok(tank_pct))) on_ = false;
    return on_;
}

bool PumpInterlock::ready(uint32_t now_ms, int16_t tank_pct, uint32_t nodeb_age_ms) const {
    return check(now_ms, true, tank_pct, nodeb_age_ms) == PumpDeny::NONE;
}

AutoDecision local_auto(const Readings& r, const Thresholds& t, int local_hour) {
    AutoDecision d{};
    d.want_pump = r.soil_valid && r.soil_pct < t.soil_dry;
    d.fan_level = (r.temp_valid && r.temp_c > t.fan_on_c) ? 100 : 0;
    d.grow_light = r.light_pct < t.light_low && local_hour >= 6 && local_hour < 18;
    return d;
}

}  // namespace gl
