// Garden decision logic: sensor conversions, the pump safety interlock and the
// local fallback rules. Pure C++ (no Arduino), unit-tested in the native environment.
#pragma once

#include <stdint.h>

namespace gl {

// Soil moisture 0-100 % from a raw ADC value; dry -> 0, wet -> 100, clamped.
uint8_t soil_percent(uint16_t raw, uint16_t raw_dry, uint16_t raw_wet);

// Light level 0-100 % from a 12-bit ADC value.
uint8_t light_percent(uint16_t raw);

// Tank level 0-100 % from the distance to the water surface; -1 when unknown (no echo).
int16_t tank_percent(uint16_t distance_mm, uint16_t empty_mm, uint16_t full_mm);

struct Thresholds {
    uint8_t soil_dry = 35;               // % — water below this
    float fan_on_c = 33.0f;              // °C — fan at 50 % above this
    float fan_full_c = 35.0f;            // °C — fan at 100 % above this
    uint8_t light_low = 30;              // % — grow light below this, within the hours below
    uint8_t light_from_h = 6;            // grow-light hours [from, to), local time;
    uint8_t light_to_h = 18;             //   from > to wraps past midnight, 0-24 = all day
    uint8_t tank_block = 10;             // % — pump refused below this
    uint16_t pump_max_s = 30;            // longest single pump run
    uint16_t auto_min_interval_s = 300;  // minimum gap between automatic runs
    uint16_t nodeb_stale_s = 60;         // Node B silent longer than this -> tank unknown
};

enum class PumpDeny : uint8_t { NONE, TANK_LOW, TANK_UNKNOWN, NODE_B_STALE, TOO_SOON };

const char* deny_name(PumpDeny d);

// Every pump request goes through this class, whatever its source. It never
// depends on the network: tick() must be called from the main loop.
class PumpInterlock {
public:
    explicit PumpInterlock(const Thresholds& t);

    // Starts (or restarts) the pump for duration_s seconds, clamped to [1, pump_max_s].
    // tank_pct < 0 means unknown. Manual requests skip only the minimum-interval rule.
    PumpDeny request_on(uint32_t now_ms, uint16_t duration_s, bool automatic, int16_t tank_pct,
                        uint32_t nodeb_age_ms);
    void request_off();
    // Turns the pump off at its deadline or when the tank becomes low/unknown. Returns is_on().
    bool tick(uint32_t now_ms, int16_t tank_pct);
    bool is_on() const { return on_; }
    // True when an automatic request would be accepted now.
    bool ready(uint32_t now_ms, int16_t tank_pct, uint32_t nodeb_age_ms) const;
    void set_thresholds(const Thresholds& t) { t_ = t; }

private:
    PumpDeny check(uint32_t now_ms, bool automatic, int16_t tank_pct, uint32_t nodeb_age_ms) const;
    bool tank_ok(int16_t tank_pct) const;

    Thresholds t_;
    bool on_ = false;
    uint32_t start_ms_ = 0;
    uint32_t duration_ms_ = 0;
    bool has_auto_start_ = false;
    uint32_t last_auto_start_ms_ = 0;
};

struct Readings {
    float temp_c;
    bool temp_valid;
    uint8_t light_pct;
    uint8_t soil_pct;
    bool soil_valid;
};

struct AutoDecision {
    bool want_pump;
    uint8_t fan_level;  // 0-100 %
    bool grow_light;
};

// Rules Node A applies by itself when the gateway is unreachable in AUTO mode.
AutoDecision local_auto(const Readings& r, const Thresholds& t, int local_hour);

// Flame sensor (Node B): the raw ADC value idles high and drops when the
// sensor sees a flame. Two thresholds keep a flickering flame from toggling
// the state: it turns on below on_below and off only above off_above.
class FlameDetector {
public:
    FlameDetector(uint16_t on_below, uint16_t off_above) : on_below_(on_below), off_above_(off_above) {}
    bool update(uint16_t raw);  // returns active()
    bool active() const { return active_; }

private:
    uint16_t on_below_;
    uint16_t off_above_;
    bool active_ = false;
};

// MQ-135 clean-air baseline (Node B). The first `warmup_samples` readings are
// collected and their median becomes the baseline (one spike is ignored);
// afterwards a lower reading lowers it, a higher one never raises it.
class AirBaseline {
public:
    static constexpr uint8_t MAX_WARMUP = 32;
    explicit AirBaseline(uint8_t warmup_samples);
    void add(uint16_t mv);
    bool ready() const { return ready_; }
    uint16_t baseline_mv() const { return ready_ ? baseline_ : 0; }

private:
    uint8_t warmup_;
    uint8_t count_ = 0;
    uint16_t samples_[MAX_WARMUP] = {};
    bool ready_ = false;
    uint16_t baseline_ = 0;
};

// How many times worse the air is than the baseline; 0 when there is no baseline yet.
float air_ratio(uint16_t mv, uint16_t baseline_mv);

// Buzzer duration actually played: the request capped at max_ms (0 = buzzer muted).
uint16_t clamp_buzz_ms(int32_t requested_ms, uint16_t max_ms);

// After an OTA restart the new firmware is on probation (ESP-IDF app rollback):
// it is kept once it reaches the gateway, and rolled back to the previous slot if it
// has not done so within limit_ms of booting. `pending` = the running image still
// waits to be confirmed.
enum class OtaCheck { NONE, CONFIRM, ROLLBACK };
OtaCheck ota_probation(bool pending, bool online, uint32_t uptime_ms, uint32_t limit_ms);

}  // namespace gl
