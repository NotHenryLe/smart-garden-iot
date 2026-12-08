#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "garden_msgs.h"

#define ASSERT_PARSE(expected, actual) \
    TEST_ASSERT_EQUAL_STRING(gm::parse_error_name(expected), gm::parse_error_name(actual))

void setUp() {}
void tearDown() {}

static gm::ParseError parse(const char* j, gm::Command& c, bool require_id = true) {
    return gm::parse_command(j, strlen(j), c, require_id);
}

static gm::NodeAState sample_a() {
    gm::NodeAState a{};
    a.temp_c = 29.14f;
    a.humidity = 70.4f;
    a.climate_valid = true;
    a.light_pct = 55;
    a.soil_pct = 41;
    a.tank_pct = 72;
    a.pump = false;
    a.pump_ready = true;
    a.fan = 0;
    a.grow_light = false;
    a.mode_auto = true;
    a.rssi = -61;
    a.last_deny = "none";
    return a;
}

static gm::NodeBState sample_b() {
    gm::NodeBState b{};
    b.tank_mm = 84;
    b.tank_pct = 55;
    b.tank_valid = true;
    b.motion = true;
    b.motion_count = 3;
    b.shade = 90;
    b.loss_pct = 0.44f;
    b.rx = 900;
    b.lost = 4;
    b.flame = false;
    b.flame_raw = 4095;
    b.air_mv = 96;
    b.air_ratio = 2.133f;
    b.air_valid = true;
    return b;
}

void test_parse_set_pump() {
    gm::Command c;
    ASSERT_PARSE(gm::ParseError::OK, parse(R"({"id":17,"method":"setPump","params":{"on":true,"duration":15}})", c));
    TEST_ASSERT_EQUAL(17, c.id);
    TEST_ASSERT_EQUAL_INT((int)gm::Method::SET_PUMP, (int)c.method);
    TEST_ASSERT_TRUE(c.on);
    TEST_ASSERT_EQUAL(15, c.value);
}

void test_parse_set_pump_auto_flag() {
    gm::Command c;
    ASSERT_PARSE(gm::ParseError::OK, parse(R"({"id":9,"method":"setPump","params":{"on":true,"duration":15,"auto":true}})", c));
    TEST_ASSERT_TRUE(c.automatic);
    ASSERT_PARSE(gm::ParseError::OK, parse(R"({"id":10,"method":"setPump","params":{"on":true,"duration":15}})", c));
    TEST_ASSERT_FALSE(c.automatic);
    ASSERT_PARSE(gm::ParseError::OK, parse(R"({"id":11,"method":"setPump","params":true})", c));
    TEST_ASSERT_FALSE(c.automatic);
    ASSERT_PARSE(gm::ParseError::BAD_PARAMS, parse(R"({"id":12,"method":"setPump","params":{"on":true,"auto":"yes"}})", c));
}

void test_parse_set_pump_default_duration() {
    gm::Command c;
    ASSERT_PARSE(gm::ParseError::OK, parse(R"({"id":1,"method":"setPump","params":{"on":true}})", c));
    TEST_ASSERT_EQUAL(15, c.value);
}

void test_parse_rejects() {
    gm::Command c;
    ASSERT_PARSE(gm::ParseError::BAD_JSON, parse("not json", c));
    ASSERT_PARSE(gm::ParseError::NO_ID, parse(R"({"method":"getState"})", c));
    ASSERT_PARSE(gm::ParseError::UNKNOWN_METHOD, parse(R"({"id":1,"method":"fly"})", c));
    ASSERT_PARSE(gm::ParseError::BAD_PARAMS, parse(R"({"id":1,"method":"setFan","params":{"level":150}})", c));
    ASSERT_PARSE(gm::ParseError::BAD_PARAMS, parse(R"({"id":1,"method":"setShade","params":{"angle":-5}})", c));
    ASSERT_PARSE(gm::ParseError::BAD_PARAMS, parse(R"({"id":1,"method":"setPump","params":{}})", c));
    ASSERT_PARSE(gm::ParseError::BAD_PARAMS, parse(R"({"id":1,"method":"setMode","params":{"mode":"turbo"}})", c));
    ASSERT_PARSE(gm::ParseError::BAD_PARAMS, parse(R"({"id":1,"method":"buzz","params":{"ms":0}})", c));
}

void test_parse_keeps_id_on_method_or_param_errors() {
    gm::Command c{};
    ASSERT_PARSE(gm::ParseError::UNKNOWN_METHOD, parse(R"({"id":31,"method":"fly"})", c));
    TEST_ASSERT_EQUAL(31, c.id);
    ASSERT_PARSE(gm::ParseError::BAD_PARAMS, parse(R"({"id":32,"method":"setFan","params":{"level":150}})", c));
    TEST_ASSERT_EQUAL(32, c.id);
}

void test_parse_web_command_without_id() {
    gm::Command c;
    ASSERT_PARSE(gm::ParseError::OK, parse(R"({"method":"getState"})", c, false));
    TEST_ASSERT_EQUAL(0, c.id);
    TEST_ASSERT_EQUAL_INT((int)gm::Method::GET_STATE, (int)c.method);
}

void test_parse_grow_light_color() {
    gm::Command c;
    ASSERT_PARSE(gm::ParseError::OK,
                 parse(R"({"id":2,"method":"setGrowLight","params":{"on":true,"color":"#00FF00"}})", c));
    TEST_ASSERT_EQUAL_HEX32(0x00FF00, c.color);
    ASSERT_PARSE(gm::ParseError::OK, parse(R"({"id":3,"method":"setGrowLight","params":{"on":true}})", c));
    TEST_ASSERT_EQUAL_HEX32(0xFF00FF, c.color);
    ASSERT_PARSE(gm::ParseError::BAD_PARAMS,
                 parse(R"({"id":4,"method":"setGrowLight","params":{"on":true,"color":"green"}})", c));
}

void test_parse_scalar_params_from_dashboard_widgets() {
    gm::Command c;
    ASSERT_PARSE(gm::ParseError::OK, parse(R"({"id":5,"method":"setPump","params":true})", c));
    TEST_ASSERT_TRUE(c.on);
    TEST_ASSERT_EQUAL(15, c.value);
    ASSERT_PARSE(gm::ParseError::OK, parse(R"({"id":6,"method":"setFan","params":60})", c));
    TEST_ASSERT_EQUAL(60, c.value);
    ASSERT_PARSE(gm::ParseError::OK, parse(R"({"id":7,"method":"setMode","params":"manual"})", c));
    TEST_ASSERT_FALSE(c.mode_auto);
    ASSERT_PARSE(gm::ParseError::OK, parse(R"({"id":8,"method":"setShade","params":120})", c));
    TEST_ASSERT_EQUAL(120, c.value);
}

void test_node_a_telemetry_keys() {
    char buf[512];
    size_t n = gm::build_node_a_telemetry(sample_a(), 1764400000000ULL, buf, sizeof buf);
    TEST_ASSERT_GREATER_THAN(0, n);
    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, buf));
    TEST_ASSERT_TRUE(doc["ts"].as<uint64_t>() == 1764400000000ULL);
    TEST_ASSERT_FLOAT_WITHIN(0.0001, 29.1, doc["temperature"].as<double>());
    TEST_ASSERT_EQUAL(70, doc["humidity"].as<int>());
    TEST_ASSERT_EQUAL(55, doc["light"].as<int>());
    TEST_ASSERT_EQUAL(41, doc["soil"].as<int>());
    TEST_ASSERT_EQUAL(72, doc["tank_pct"].as<int>());
    TEST_ASSERT_FALSE(doc["pump"].as<bool>());
    TEST_ASSERT_TRUE(doc["pump_ready"].as<bool>());
    TEST_ASSERT_EQUAL(0, doc["fan"].as<int>());
    TEST_ASSERT_FALSE(doc["grow_light"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("auto", doc["mode"].as<const char*>());
    TEST_ASSERT_EQUAL(-61, doc["rssi"].as<int>());
    TEST_ASSERT_FALSE(doc["last_deny"].is<const char*>());
    TEST_ASSERT_FALSE(doc["sensor_error"].is<const char*>());
}

void test_node_a_telemetry_optional_keys() {
    gm::NodeAState a = sample_a();
    a.last_deny = "tank_low";
    a.tank_pct = -1;
    a.mode_auto = false;
    char buf[512];
    gm::build_node_a_telemetry(a, 0, buf, sizeof buf);
    JsonDocument doc;
    deserializeJson(doc, buf);
    TEST_ASSERT_EQUAL_STRING("tank_low", doc["last_deny"].as<const char*>());
    TEST_ASSERT_FALSE(doc["tank_pct"].is<int>());
    TEST_ASSERT_EQUAL_STRING("manual", doc["mode"].as<const char*>());
    TEST_ASSERT_FALSE(doc["ts"].is<uint64_t>());  // clock not synced yet: gateway stamps it
}

void test_invalid_climate_omits_keys() {
    gm::NodeAState a = sample_a();
    a.climate_valid = false;
    char buf[512];
    gm::build_node_a_telemetry(a, 1, buf, sizeof buf);
    JsonDocument doc;
    deserializeJson(doc, buf);
    TEST_ASSERT_FALSE(doc["temperature"].is<double>());
    TEST_ASSERT_FALSE(doc["humidity"].is<double>());
    TEST_ASSERT_EQUAL_STRING("dht20", doc["sensor_error"].as<const char*>());
}

void test_node_b_telemetry_keys() {
    char buf[512];
    gm::build_node_b_telemetry(sample_b(), 1764400000000ULL, buf, sizeof buf);
    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, buf));
    TEST_ASSERT_EQUAL(55, doc["tank_pct"].as<int>());
    TEST_ASSERT_FLOAT_WITHIN(0.0001, 8.4, doc["tank_cm"].as<double>());
    TEST_ASSERT_TRUE(doc["motion"].as<bool>());
    TEST_ASSERT_EQUAL(3, doc["motion_count"].as<int>());
    TEST_ASSERT_EQUAL(90, doc["shade"].as<int>());
    TEST_ASSERT_FLOAT_WITHIN(0.0001, 0.4, doc["espnow_loss_pct"].as<double>());
    TEST_ASSERT_EQUAL(900, doc["espnow_rx"].as<int>());
    TEST_ASSERT_EQUAL(4, doc["espnow_lost"].as<int>());
}

void test_node_b_invalid_tank() {
    gm::NodeBState b = sample_b();
    b.tank_valid = false;
    b.tank_pct = -1;
    char buf[512];
    gm::build_node_b_telemetry(b, 1, buf, sizeof buf);
    JsonDocument doc;
    deserializeJson(doc, buf);
    TEST_ASSERT_FALSE(doc["tank_pct"].is<int>());
    TEST_ASSERT_FALSE(doc["tank_cm"].is<double>());
    TEST_ASSERT_EQUAL_STRING("ultrasonic", doc["sensor_error"].as<const char*>());
}

void test_node_b_safety_keys() {
    gm::NodeBState b = sample_b();
    b.flame = true;
    b.flame_raw = 812;
    char buf[512];
    gm::build_node_b_telemetry(b, 1, buf, sizeof buf);
    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, buf));
    TEST_ASSERT_TRUE(doc["flame"].as<bool>());
    TEST_ASSERT_EQUAL(812, doc["flame_raw"].as<int>());
    TEST_ASSERT_EQUAL(96, doc["air_mv"].as<int>());
    TEST_ASSERT_FLOAT_WITHIN(0.0001, 2.13, doc["air_ratio"].as<double>());
}

// While the MQ-135 baseline is still being learned there is no ratio to report.
void test_node_b_air_ratio_omitted_while_learning() {
    gm::NodeBState b = sample_b();
    b.air_valid = false;
    char buf[512];
    gm::build_node_b_telemetry(b, 1, buf, sizeof buf);
    JsonDocument doc;
    deserializeJson(doc, buf);
    TEST_ASSERT_EQUAL(96, doc["air_mv"].as<int>());
    TEST_ASSERT_FALSE(doc["air_ratio"].is<double>());
}

// Simulated sensors are named in "sim" so the dashboard and the report can tell them apart.
// The key is always sent (empty = all real): CoreIOT keeps the latest value of a key,
// so leaving it out would keep showing sensors that are no longer simulated.
void test_sim_key_names_simulated_sensors() {
    gm::NodeAState a = sample_a();
    char buf[512];
    JsonDocument doc;
    gm::build_node_a_telemetry(a, 1, buf, sizeof buf);
    deserializeJson(doc, buf);
    TEST_ASSERT_EQUAL_STRING("", doc["sim"].as<const char*>());  // nothing simulated
    a.sim = "soil,light";
    gm::build_node_a_telemetry(a, 1, buf, sizeof buf);
    deserializeJson(doc, buf);
    TEST_ASSERT_EQUAL_STRING("soil,light", doc["sim"].as<const char*>());

    gm::NodeBState b = sample_b();
    b.sim = "tank,air";
    gm::build_node_b_telemetry(b, 1, buf, sizeof buf);
    deserializeJson(doc, buf);
    TEST_ASSERT_EQUAL_STRING("tank,air", doc["sim"].as<const char*>());
}

// A simulated tank level has no measured distance behind it.
void test_node_b_tank_without_distance() {
    gm::NodeBState b = sample_b();
    b.tank_mm = 0;
    b.tank_pct = 64;
    char buf[512];
    gm::build_node_b_telemetry(b, 1, buf, sizeof buf);
    JsonDocument doc;
    deserializeJson(doc, buf);
    TEST_ASSERT_EQUAL(64, doc["tank_pct"].as<int>());
    TEST_ASSERT_FALSE(doc["tank_cm"].is<double>());
    TEST_ASSERT_FALSE(doc["sensor_error"].is<const char*>());
}

void test_builders_report_small_buffer() {
    char buf[16];
    TEST_ASSERT_EQUAL(0, gm::build_node_a_telemetry(sample_a(), 1, buf, sizeof buf));
}

void test_cmd_response_error() {
    char buf[128];
    gm::build_cmd_response(17, true, nullptr, buf, sizeof buf);
    TEST_ASSERT_EQUAL_STRING(R"({"id":17,"ok":true})", buf);
    gm::build_cmd_response(17, false, "tank_low", buf, sizeof buf);
    TEST_ASSERT_EQUAL_STRING(R"({"id":17,"ok":false,"error":"tank_low"})", buf);
}

void test_apply_config_partial() {
    gl::Thresholds t;
    uint16_t interval = 10;
    const char* j = R"({"soil_dry":40,"unknown_key":1})";
    TEST_ASSERT_TRUE(gm::apply_config(j, strlen(j), t, interval));
    TEST_ASSERT_EQUAL(40, t.soil_dry);
    TEST_ASSERT_EQUAL(30, t.light_low);
    TEST_ASSERT_EQUAL(10, interval);

    j = R"({"soil_dry":140,"fan_on_c":28.5,"report_interval_s":20})";
    TEST_ASSERT_TRUE(gm::apply_config(j, strlen(j), t, interval));
    TEST_ASSERT_EQUAL(40, t.soil_dry);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 28.5, t.fan_on_c);
    TEST_ASSERT_EQUAL(20, interval);

    TEST_ASSERT_FALSE(gm::apply_config("{bad", 4, t, interval));
}

void test_apply_config_fan_steps_and_light_hours() {
    gl::Thresholds t;
    uint16_t interval = 10;
    TEST_ASSERT_FLOAT_WITHIN(0.001, 33.0, t.fan_on_c);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 35.0, t.fan_full_c);
    const char* j = R"({"fan_full_c":36.5,"light_from_h":0,"light_to_h":24})";
    TEST_ASSERT_TRUE(gm::apply_config(j, strlen(j), t, interval));
    TEST_ASSERT_FLOAT_WITHIN(0.001, 36.5, t.fan_full_c);
    TEST_ASSERT_EQUAL(0, t.light_from_h);
    TEST_ASSERT_EQUAL(24, t.light_to_h);
    // Out of range: ignored.
    j = R"({"fan_full_c":99,"light_from_h":24,"light_to_h":25})";
    TEST_ASSERT_TRUE(gm::apply_config(j, strlen(j), t, interval));
    TEST_ASSERT_FLOAT_WITHIN(0.001, 36.5, t.fan_full_c);
    TEST_ASSERT_EQUAL(0, t.light_from_h);
    TEST_ASSERT_EQUAL(24, t.light_to_h);
}

static bool parse_ota(const char* j, gm::OtaRequest& r) { return gm::parse_ota_request(j, strlen(j), r); }

void test_parse_ota_request() {
    gm::OtaRequest r{};
    const char* j = R"({"url":"http://192.168.1.66:8080/fw/garden-node-a-1.2.0.bin","version":"1.2.0",)"
                    R"("md5":"0123456789abcdef0123456789ABCDEF"})";
    TEST_ASSERT_TRUE(parse_ota(j, r));
    TEST_ASSERT_EQUAL_STRING("http://192.168.1.66:8080/fw/garden-node-a-1.2.0.bin", r.url);
    TEST_ASSERT_EQUAL_STRING("1.2.0", r.version);
    TEST_ASSERT_EQUAL_STRING("0123456789abcdef0123456789ABCDEF", r.md5);
}

void test_parse_ota_request_rejects_bad_fields() {
    gm::OtaRequest r{};
    const char* md5 = "0123456789abcdef0123456789abcdef";
    char j[400];
    // Only plain HTTP from the gateway's file server is accepted.
    snprintf(j, sizeof j, R"({"url":"https://x/fw/a.bin","version":"1.2.0","md5":"%s"})", md5);
    TEST_ASSERT_FALSE(parse_ota(j, r));
    snprintf(j, sizeof j, R"({"version":"1.2.0","md5":"%s"})", md5);
    TEST_ASSERT_FALSE(parse_ota(j, r));
    snprintf(j, sizeof j, R"({"url":"http://x/fw/a.bin","version":"","md5":"%s"})", md5);
    TEST_ASSERT_FALSE(parse_ota(j, r));
    TEST_ASSERT_FALSE(parse_ota(R"({"url":"http://x/fw/a.bin","version":"1.2.0","md5":"0123"})", r));
    TEST_ASSERT_FALSE(parse_ota(R"({"url":"http://x/fw/a.bin","version":"1.2.0","md5":"0123456789abcdef0123456789abcdeg"})", r));
    // Too long for the buffers.
    char longurl[260];
    memset(longurl, 'a', sizeof longurl - 1);
    longurl[sizeof longurl - 1] = '\0';
    snprintf(j, sizeof j, R"({"url":"http://%s","version":"1.2.0","md5":"%s"})", longurl, md5);
    TEST_ASSERT_FALSE(parse_ota(j, r));
    TEST_ASSERT_FALSE(parse_ota("{bad", r));
}

void test_build_fw_state() {
    char out[128];
    size_t n = gm::build_fw_state("UPDATING", nullptr, out, sizeof out);
    TEST_ASSERT_EQUAL_STRING(R"({"fw_state":"UPDATING"})", out);
    TEST_ASSERT_EQUAL(strlen(out), n);
    gm::build_fw_state("FAILED", "Wrong \"MD5\"", out, sizeof out);
    TEST_ASSERT_EQUAL_STRING(R"({"fw_state":"FAILED","fw_error":"Wrong \"MD5\""})", out);
    TEST_ASSERT_EQUAL(0, gm::build_fw_state("FAILED", "x", out, 8));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_parse_set_pump);
    RUN_TEST(test_parse_set_pump_default_duration);
    RUN_TEST(test_parse_set_pump_auto_flag);
    RUN_TEST(test_parse_rejects);
    RUN_TEST(test_parse_keeps_id_on_method_or_param_errors);
    RUN_TEST(test_parse_web_command_without_id);
    RUN_TEST(test_parse_grow_light_color);
    RUN_TEST(test_parse_scalar_params_from_dashboard_widgets);
    RUN_TEST(test_node_a_telemetry_keys);
    RUN_TEST(test_node_a_telemetry_optional_keys);
    RUN_TEST(test_invalid_climate_omits_keys);
    RUN_TEST(test_node_b_telemetry_keys);
    RUN_TEST(test_node_b_invalid_tank);
    RUN_TEST(test_node_b_safety_keys);
    RUN_TEST(test_node_b_air_ratio_omitted_while_learning);
    RUN_TEST(test_sim_key_names_simulated_sensors);
    RUN_TEST(test_node_b_tank_without_distance);
    RUN_TEST(test_builders_report_small_buffer);
    RUN_TEST(test_cmd_response_error);
    RUN_TEST(test_apply_config_partial);
    RUN_TEST(test_apply_config_fan_steps_and_light_hours);
    RUN_TEST(test_parse_ota_request);
    RUN_TEST(test_parse_ota_request_rejects_bad_fields);
    RUN_TEST(test_build_fw_state);
    return UNITY_END();
}
