#include <string.h>
#include <unity.h>

#include "garden_logic.h"

#define ASSERT_DENY(expected, actual) TEST_ASSERT_EQUAL_STRING(gl::deny_name(expected), gl::deny_name(actual))

void setUp() {}
void tearDown() {}

static const int16_t TANK_OK = 80;

void test_soil_percent_maps_and_clamps() {
    TEST_ASSERT_EQUAL(0, gl::soil_percent(3000, 3000, 1200));
    TEST_ASSERT_EQUAL(100, gl::soil_percent(1000, 3000, 1200));
    TEST_ASSERT_EQUAL(50, gl::soil_percent(2100, 3000, 1200));
    TEST_ASSERT_EQUAL(0, gl::soil_percent(3500, 3000, 1200));
}

void test_light_percent() {
    TEST_ASSERT_EQUAL(0, gl::light_percent(0));
    TEST_ASSERT_EQUAL(100, gl::light_percent(4095));
    TEST_ASSERT_EQUAL(50, gl::light_percent(2048));
    TEST_ASSERT_EQUAL(100, gl::light_percent(5000));
}

void test_tank_percent() {
    TEST_ASSERT_EQUAL(100, gl::tank_percent(30, 150, 30));
    TEST_ASSERT_EQUAL(0, gl::tank_percent(200, 150, 30));
    TEST_ASSERT_EQUAL(50, gl::tank_percent(90, 150, 30));
    TEST_ASSERT_EQUAL(100, gl::tank_percent(10, 150, 30));
    TEST_ASSERT_EQUAL(-1, gl::tank_percent(0, 150, 30));
}

void test_deny_names() {
    TEST_ASSERT_EQUAL_STRING("none", gl::deny_name(gl::PumpDeny::NONE));
    TEST_ASSERT_EQUAL_STRING("tank_low", gl::deny_name(gl::PumpDeny::TANK_LOW));
    TEST_ASSERT_EQUAL_STRING("tank_unknown", gl::deny_name(gl::PumpDeny::TANK_UNKNOWN));
    TEST_ASSERT_EQUAL_STRING("node_b_stale", gl::deny_name(gl::PumpDeny::NODE_B_STALE));
    TEST_ASSERT_EQUAL_STRING("too_soon", gl::deny_name(gl::PumpDeny::TOO_SOON));
}

void test_pump_duration_clamped() {
    gl::PumpInterlock p{gl::Thresholds{}};
    ASSERT_DENY(gl::PumpDeny::NONE, p.request_on(0, 120, false, TANK_OK, 0));
    TEST_ASSERT_TRUE(p.tick(29999, TANK_OK));
    TEST_ASSERT_FALSE(p.tick(30000, TANK_OK));
}

void test_pump_stops_at_deadline_without_further_calls() {
    gl::PumpInterlock p{gl::Thresholds{}};
    ASSERT_DENY(gl::PumpDeny::NONE, p.request_on(0, 15, false, TANK_OK, 0));
    TEST_ASSERT_TRUE(p.is_on());
    TEST_ASSERT_TRUE(p.tick(14999, TANK_OK));
    TEST_ASSERT_FALSE(p.tick(15000, TANK_OK));
    TEST_ASSERT_FALSE(p.is_on());
}

void test_request_off_stops_pump() {
    gl::PumpInterlock p{gl::Thresholds{}};
    p.request_on(0, 15, false, TANK_OK, 0);
    p.request_off();
    TEST_ASSERT_FALSE(p.is_on());
    TEST_ASSERT_FALSE(p.tick(100, TANK_OK));
}

void test_tank_low_denies_and_stops_running_pump() {
    gl::PumpInterlock p{gl::Thresholds{}};
    ASSERT_DENY(gl::PumpDeny::TANK_LOW, p.request_on(0, 15, false, 8, 0));
    TEST_ASSERT_FALSE(p.is_on());
    ASSERT_DENY(gl::PumpDeny::NONE, p.request_on(0, 15, false, TANK_OK, 0));
    TEST_ASSERT_FALSE(p.tick(1000, 9));
}

void test_unknown_tank_blocks_pump() {
    gl::PumpInterlock p{gl::Thresholds{}};
    ASSERT_DENY(gl::PumpDeny::TANK_UNKNOWN, p.request_on(0, 15, false, -1, 0));
    ASSERT_DENY(gl::PumpDeny::NONE, p.request_on(0, 15, false, TANK_OK, 0));
    TEST_ASSERT_FALSE(p.tick(1000, -1));
}

void test_stale_node_b_denies() {
    gl::PumpInterlock p{gl::Thresholds{}};
    ASSERT_DENY(gl::PumpDeny::NODE_B_STALE, p.request_on(0, 15, false, TANK_OK, 60001));
    ASSERT_DENY(gl::PumpDeny::NONE, p.request_on(0, 15, false, TANK_OK, 60000));
}

void test_auto_min_interval() {
    gl::PumpInterlock p{gl::Thresholds{}};
    ASSERT_DENY(gl::PumpDeny::NONE, p.request_on(0, 15, true, TANK_OK, 0));
    ASSERT_DENY(gl::PumpDeny::TOO_SOON, p.request_on(299999, 15, true, TANK_OK, 0));
    ASSERT_DENY(gl::PumpDeny::NONE, p.request_on(299999, 15, false, TANK_OK, 0));
    ASSERT_DENY(gl::PumpDeny::NONE, p.request_on(300000, 15, true, TANK_OK, 0));
}

void test_millis_wraparound() {
    gl::PumpInterlock p{gl::Thresholds{}};
    ASSERT_DENY(gl::PumpDeny::NONE, p.request_on(0xFFFFFF00u, 10, false, TANK_OK, 0));
    TEST_ASSERT_TRUE(p.tick(0x00002000u, TANK_OK));
    TEST_ASSERT_FALSE(p.tick(0x00002610u, TANK_OK));
}

void test_ready_matches_request_rules() {
    gl::PumpInterlock p{gl::Thresholds{}};
    TEST_ASSERT_TRUE(p.ready(0, TANK_OK, 0));
    TEST_ASSERT_FALSE(p.ready(0, 5, 0));
    TEST_ASSERT_FALSE(p.ready(0, -1, 0));
    TEST_ASSERT_FALSE(p.ready(0, TANK_OK, 60001));
    p.request_on(1000, 15, true, TANK_OK, 0);
    TEST_ASSERT_FALSE(p.ready(2000, TANK_OK, 0));
    TEST_ASSERT_TRUE(p.ready(301000, TANK_OK, 0));
}

void test_set_thresholds_changes_rules() {
    gl::PumpInterlock p{gl::Thresholds{}};
    gl::Thresholds t;
    t.tank_block = 50;
    p.set_thresholds(t);
    ASSERT_DENY(gl::PumpDeny::TANK_LOW, p.request_on(0, 15, false, 40, 0));
}

void test_local_auto_rules() {
    gl::Thresholds t;
    gl::Readings r{25.0f, true, 80, 60, true};
    gl::AutoDecision d = gl::local_auto(r, t, 12);
    TEST_ASSERT_FALSE(d.want_pump);
    TEST_ASSERT_EQUAL(0, d.fan_level);
    TEST_ASSERT_FALSE(d.grow_light);

    r.soil_pct = 20;
    TEST_ASSERT_TRUE(gl::local_auto(r, t, 12).want_pump);
    r.soil_valid = false;
    TEST_ASSERT_FALSE(gl::local_auto(r, t, 12).want_pump);

    // Two fan steps: 50 % above fan_on_c (33 °C), 100 % above fan_full_c (35 °C).
    r.temp_c = 33.0f;
    TEST_ASSERT_EQUAL(0, gl::local_auto(r, t, 12).fan_level);
    r.temp_c = 34.0f;
    TEST_ASSERT_EQUAL(50, gl::local_auto(r, t, 12).fan_level);
    r.temp_c = 35.0f;
    TEST_ASSERT_EQUAL(50, gl::local_auto(r, t, 12).fan_level);
    r.temp_c = 35.5f;
    TEST_ASSERT_EQUAL(100, gl::local_auto(r, t, 12).fan_level);
    r.temp_valid = false;
    TEST_ASSERT_EQUAL(0, gl::local_auto(r, t, 12).fan_level);

    r.light_pct = 10;
    TEST_ASSERT_FALSE(gl::local_auto(r, t, 19).grow_light);
    TEST_ASSERT_TRUE(gl::local_auto(r, t, 7).grow_light);
    TEST_ASSERT_TRUE(gl::local_auto(r, t, 6).grow_light);
    TEST_ASSERT_FALSE(gl::local_auto(r, t, 18).grow_light);
}

// The grow-light hours come from the thresholds: [from, to), wrapping past midnight when from > to.
void test_grow_light_hours_configurable() {
    gl::Thresholds t;
    gl::Readings r{25.0f, true, 10, 60, true};
    TEST_ASSERT_EQUAL(6, t.light_from_h);
    TEST_ASSERT_EQUAL(18, t.light_to_h);
    t.light_from_h = 0;
    t.light_to_h = 24;  // all day
    TEST_ASSERT_TRUE(gl::local_auto(r, t, 0).grow_light);
    TEST_ASSERT_TRUE(gl::local_auto(r, t, 22).grow_light);
    TEST_ASSERT_TRUE(gl::local_auto(r, t, 23).grow_light);
    t.light_from_h = 18;
    t.light_to_h = 6;   // evening and night
    TEST_ASSERT_TRUE(gl::local_auto(r, t, 20).grow_light);
    TEST_ASSERT_TRUE(gl::local_auto(r, t, 5).grow_light);
    TEST_ASSERT_FALSE(gl::local_auto(r, t, 6).grow_light);
    TEST_ASSERT_FALSE(gl::local_auto(r, t, 12).grow_light);
    r.light_pct = 50;   // bright: never on
    TEST_ASSERT_FALSE(gl::local_auto(r, t, 20).grow_light);
}

// Flame sensor: raw ADC idles at 4095 and drops when it sees a flame.
void test_flame_detector_with_hysteresis() {
    gl::FlameDetector d(2000, 3000);  // on below 2000, off above 3000
    TEST_ASSERT_FALSE(d.update(4095));
    TEST_ASSERT_FALSE(d.update(2500));  // in the band: stays off
    TEST_ASSERT_TRUE(d.update(1500));
    TEST_ASSERT_TRUE(d.update(2500));   // in the band: stays on, no flicker
    TEST_ASSERT_TRUE(d.active());
    TEST_ASSERT_FALSE(d.update(3500));
    TEST_ASSERT_FALSE(d.active());
}

// MQ-135: the clean-air level is learned from the first samples (median),
// then may only go down; the ratio to it says how much worse the air is.
void test_air_baseline_learns_then_tracks_down() {
    gl::AirBaseline b(5);
    const uint16_t warmup[] = {60, 45, 50, 300, 47};  // one spike while warming up
    for (int i = 0; i < 4; i++) {
        b.add(warmup[i]);
        TEST_ASSERT_FALSE(b.ready());
        TEST_ASSERT_EQUAL(0, b.baseline_mv());
    }
    b.add(warmup[4]);
    TEST_ASSERT_TRUE(b.ready());
    TEST_ASSERT_EQUAL(50, b.baseline_mv());  // median ignores the spike
    b.add(120);                              // bad air does not raise it
    TEST_ASSERT_EQUAL(50, b.baseline_mv());
    b.add(40);                               // cleaner air lowers it
    TEST_ASSERT_EQUAL(40, b.baseline_mv());
}

void test_air_ratio() {
    TEST_ASSERT_FLOAT_WITHIN(0.001, 2.0, gl::air_ratio(100, 50));
    TEST_ASSERT_FLOAT_WITHIN(0.001, 1.0, gl::air_ratio(50, 50));
    TEST_ASSERT_FLOAT_WITHIN(0.001, 0.0, gl::air_ratio(100, 0));  // no baseline yet
}

void test_ota_probation() {
    using gl::OtaCheck;
    const uint32_t limit = 120000;
    TEST_ASSERT_TRUE(OtaCheck::NONE == gl::ota_probation(false, false, 500000, limit));  // not after an OTA
    TEST_ASSERT_TRUE(OtaCheck::NONE == gl::ota_probation(false, true, 1000, limit));
    TEST_ASSERT_TRUE(OtaCheck::NONE == gl::ota_probation(true, false, 1000, limit));     // still connecting
    TEST_ASSERT_TRUE(OtaCheck::CONFIRM == gl::ota_probation(true, true, 9000, limit));   // reached the gateway
    TEST_ASSERT_TRUE(OtaCheck::NONE == gl::ota_probation(true, false, limit - 1, limit));
    TEST_ASSERT_TRUE(OtaCheck::ROLLBACK == gl::ota_probation(true, false, limit, limit));
    TEST_ASSERT_TRUE(OtaCheck::CONFIRM == gl::ota_probation(true, true, limit + 5, limit));  // online wins
}

void test_buzz_duration_capped() {
    TEST_ASSERT_EQUAL(0, gl::clamp_buzz_ms(0, 200));
    TEST_ASSERT_EQUAL(0, gl::clamp_buzz_ms(-5, 200));
    TEST_ASSERT_EQUAL(150, gl::clamp_buzz_ms(150, 200));
    TEST_ASSERT_EQUAL(200, gl::clamp_buzz_ms(1500, 200));
    TEST_ASSERT_EQUAL(0, gl::clamp_buzz_ms(500, 0));  // cap 0 = buzzer muted
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_soil_percent_maps_and_clamps);
    RUN_TEST(test_light_percent);
    RUN_TEST(test_tank_percent);
    RUN_TEST(test_deny_names);
    RUN_TEST(test_pump_duration_clamped);
    RUN_TEST(test_pump_stops_at_deadline_without_further_calls);
    RUN_TEST(test_request_off_stops_pump);
    RUN_TEST(test_tank_low_denies_and_stops_running_pump);
    RUN_TEST(test_unknown_tank_blocks_pump);
    RUN_TEST(test_stale_node_b_denies);
    RUN_TEST(test_auto_min_interval);
    RUN_TEST(test_millis_wraparound);
    RUN_TEST(test_ready_matches_request_rules);
    RUN_TEST(test_set_thresholds_changes_rules);
    RUN_TEST(test_local_auto_rules);
    RUN_TEST(test_grow_light_hours_configurable);
    RUN_TEST(test_flame_detector_with_hysteresis);
    RUN_TEST(test_air_baseline_learns_then_tracks_down);
    RUN_TEST(test_air_ratio);
    RUN_TEST(test_buzz_duration_capped);
    RUN_TEST(test_ota_probation);
    return UNITY_END();
}
