#include <string.h>
#include <unity.h>

#include "garden_sim.h"

void setUp() {}
void tearDown() {}

static gs::SimGarden fresh(uint8_t mask = 0) {
    gs::SimGarden s{gs::SimParams{}};
    s.set_mask(mask);
    return s;
}

void test_starts_with_nothing_simulated() {
    gs::SimGarden s = fresh();
    TEST_ASSERT_EQUAL_UINT8(0, s.mask());
    for (uint8_t bit = 1; bit <= gs::ALL; bit <<= 1) TEST_ASSERT_FALSE(s.active(static_cast<gs::Sensor>(bit)));
}

void test_mask_selects_sensors() {
    gs::SimGarden s = fresh(gs::SOIL | gs::AIR);
    TEST_ASSERT_TRUE(s.active(gs::SOIL));
    TEST_ASSERT_TRUE(s.active(gs::AIR));
    TEST_ASSERT_FALSE(s.active(gs::TANK));
    s.enable(gs::TANK, true);
    s.enable(gs::SOIL, false);
    TEST_ASSERT_EQUAL_UINT8(gs::AIR | gs::TANK, s.mask());
}

void test_soil_dries_over_time() {
    gs::SimParams p;
    p.soil_dry_pct_per_min = 2.0f;
    gs::SimGarden s{p};
    s.set_soil(50);
    s.step(0, false);
    s.step(60000, false);  // one minute
    TEST_ASSERT_EQUAL_UINT8(48, s.soil_pct());
    s.step(60000 + 30 * 60000, false);  // 30 more minutes: clamps at 0
    TEST_ASSERT_EQUAL_UINT8(0, s.soil_pct());
}

void test_pump_wets_soil_and_drains_tank() {
    gs::SimParams p;
    p.soil_dry_pct_per_min = 0.0f;
    p.soil_pct_per_pump_s = 1.5f;
    p.tank_pct_per_pump_s = 1.0f;
    gs::SimGarden s{p};
    s.set_soil(20);
    s.set_tank(80);
    s.step(1000, false);
    s.step(11000, true);  // 10 s of pumping
    TEST_ASSERT_EQUAL_UINT8(35, s.soil_pct());
    TEST_ASSERT_EQUAL_INT16(70, s.tank_pct());
    s.step(21000, false);  // pump off: nothing changes
    TEST_ASSERT_EQUAL_INT16(70, s.tank_pct());
}

void test_levels_clamp_at_limits() {
    gs::SimParams p;
    p.soil_pct_per_pump_s = 10.0f;
    p.tank_pct_per_pump_s = 10.0f;
    gs::SimGarden s{p};
    s.set_soil(95);
    s.set_tank(5);
    s.step(0, true);
    s.step(5000, true);
    TEST_ASSERT_EQUAL_UINT8(100, s.soil_pct());
    TEST_ASSERT_EQUAL_INT16(0, s.tank_pct());
}

void test_first_step_only_sets_the_clock() {
    gs::SimGarden s = fresh();
    s.set_tank(50);
    s.step(123456, true);  // no previous time: no jump
    TEST_ASSERT_EQUAL_INT16(50, s.tank_pct());
}

void test_millis_wraparound() {
    gs::SimParams p;
    p.tank_pct_per_pump_s = 1.0f;
    gs::SimGarden s{p};
    s.set_tank(50);
    s.step(0xFFFFF000u, true);
    s.step(0x00000000u + 0x0C18u, true);  // 0x1C18 ms = 7.2 s later
    TEST_ASSERT_EQUAL_INT16(43, s.tank_pct());
}

void test_setters_clamp() {
    gs::SimGarden s = fresh();
    s.set_soil(150);
    s.set_tank(-5);
    s.set_light(200);
    s.set_air_ratio(-1.0f);
    TEST_ASSERT_EQUAL_UINT8(100, s.soil_pct());
    TEST_ASSERT_EQUAL_INT16(0, s.tank_pct());
    TEST_ASSERT_EQUAL_UINT8(100, s.light_pct());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, s.air_ratio());
}

void test_names() {
    char buf[64];
    TEST_ASSERT_EQUAL_STRING("", gs::mask_names(0, buf, sizeof buf));
    TEST_ASSERT_EQUAL_STRING("soil,tank,air", gs::mask_names(gs::SOIL | gs::TANK | gs::AIR, buf, sizeof buf));
    TEST_ASSERT_EQUAL_STRING("soil,light,tank,flame,air", gs::mask_names(gs::ALL, buf, sizeof buf));
}

// ---- text commands (serial monitor and the Node A web page) ----

static bool run(gs::SimGarden& s, const char* line, char* reply) {
    return gs::apply_text(s, line, reply, 96);
}

void test_text_set_value_turns_sensor_on() {
    gs::SimGarden s = fresh();
    char r[96];
    TEST_ASSERT_TRUE(run(s, "sim soil 20", r));
    TEST_ASSERT_TRUE(s.active(gs::SOIL));
    TEST_ASSERT_EQUAL_UINT8(20, s.soil_pct());
    TEST_ASSERT_TRUE(run(s, "sim tank 5", r));
    TEST_ASSERT_EQUAL_INT16(5, s.tank_pct());
    TEST_ASSERT_TRUE(run(s, "sim air 2.2", r));
    TEST_ASSERT_EQUAL_FLOAT(2.2f, s.air_ratio());
    TEST_ASSERT_TRUE(run(s, "sim flame 1", r));
    TEST_ASSERT_TRUE(s.flame());
    TEST_ASSERT_TRUE(run(s, "sim light 10", r));
    TEST_ASSERT_EQUAL_UINT8(10, s.light_pct());
    TEST_ASSERT_EQUAL_UINT8(gs::ALL, s.mask());
}

void test_text_on_off_keeps_value() {
    gs::SimGarden s = fresh();
    char r[96];
    s.set_soil(33);
    TEST_ASSERT_TRUE(run(s, "sim soil on", r));
    TEST_ASSERT_TRUE(s.active(gs::SOIL));
    TEST_ASSERT_EQUAL_UINT8(33, s.soil_pct());
    TEST_ASSERT_TRUE(run(s, "sim soil real", r));
    TEST_ASSERT_FALSE(s.active(gs::SOIL));
    TEST_ASSERT_TRUE(run(s, "sim soil off", r));
    TEST_ASSERT_FALSE(s.active(gs::SOIL));
}

void test_text_all_and_status() {
    gs::SimGarden s = fresh();
    char r[96];
    TEST_ASSERT_TRUE(run(s, "sim all on", r));
    TEST_ASSERT_EQUAL_UINT8(gs::ALL, s.mask());
    TEST_ASSERT_TRUE(run(s, "sim off", r));
    TEST_ASSERT_EQUAL_UINT8(0, s.mask());
    s.set_mask(gs::SOIL);
    TEST_ASSERT_TRUE(run(s, "sim", r));
    TEST_ASSERT_NOT_NULL(strstr(r, "soil"));
    TEST_ASSERT_EQUAL_UINT8(gs::SOIL, s.mask());
}

void test_text_refill_tank() {
    gs::SimGarden s = fresh();
    char r[96];
    s.set_tank(3);
    TEST_ASSERT_TRUE(run(s, "sim tank refill", r));
    TEST_ASSERT_EQUAL_INT16(100, s.tank_pct());
    TEST_ASSERT_TRUE(s.active(gs::TANK));
}

void test_text_rejects_bad_input() {
    gs::SimGarden s = fresh(gs::SOIL);
    s.set_soil(40);
    char r[96];
    TEST_ASSERT_FALSE(run(s, "sim mud 3", r));
    TEST_ASSERT_FALSE(run(s, "sim soil abc", r));
    TEST_ASSERT_FALSE(run(s, "sim soil 101", r));
    TEST_ASSERT_FALSE(run(s, "sim air 99", r));
    TEST_ASSERT_FALSE(run(s, "hello", r));
    TEST_ASSERT_EQUAL_UINT8(40, s.soil_pct());
    TEST_ASSERT_EQUAL_UINT8(gs::SOIL, s.mask());
}

void test_text_tolerates_spaces_and_newline() {
    gs::SimGarden s = fresh();
    char r[96];
    TEST_ASSERT_TRUE(run(s, "  sim   soil  25 \r\n", r));
    TEST_ASSERT_EQUAL_UINT8(25, s.soil_pct());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_starts_with_nothing_simulated);
    RUN_TEST(test_mask_selects_sensors);
    RUN_TEST(test_soil_dries_over_time);
    RUN_TEST(test_pump_wets_soil_and_drains_tank);
    RUN_TEST(test_levels_clamp_at_limits);
    RUN_TEST(test_first_step_only_sets_the_clock);
    RUN_TEST(test_millis_wraparound);
    RUN_TEST(test_setters_clamp);
    RUN_TEST(test_names);
    RUN_TEST(test_text_set_value_turns_sensor_on);
    RUN_TEST(test_text_on_off_keeps_value);
    RUN_TEST(test_text_all_and_status);
    RUN_TEST(test_text_refill_tank);
    RUN_TEST(test_text_rejects_bad_input);
    RUN_TEST(test_text_tolerates_spaces_and_newline);
    return UNITY_END();
}
