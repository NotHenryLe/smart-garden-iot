// JSON messages exchanged between Node A and the PC gateway over local MQTT
// (topics garden/<node>/...). This is the contract the gateway and the
// CoreIOT rule chain rely on. Pure C++ + ArduinoJson, unit-tested natively.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "garden_logic.h"

namespace gm {

enum class Method { SET_PUMP, SET_FAN, SET_GROW_LIGHT, SET_MODE, SET_SHADE, BUZZ, GET_STATE };

// Parsed command. Which fields matter depends on the method:
//   setPump{on, duration=15, auto=false} -> on, value = duration (s), automatic
//                             (auto: sent by the RuleChain; the interlock's minimum
//                             interval between automatic runs applies)
//   setFan{level 0-100}       -> value
//   setGrowLight{on, color}   -> on, color (0xRRGGBB, default 0xFF00FF)
//   setMode{mode}             -> mode_auto
//   setShade{angle 0-180}     -> value
//   buzz{ms 1-5000}           -> value
// Dashboard widgets may send a bare value as params (e.g. "params":true).
struct Command {
    uint32_t id;
    Method method;
    bool on;
    int32_t value;
    uint32_t color;
    bool mode_auto;
    bool automatic;  // setPump requested by automation (RuleChain), not by a person
};

enum class ParseError { OK, BAD_JSON, NO_ID, UNKNOWN_METHOD, BAD_PARAMS };

// On OK fills `out`. On UNKNOWN_METHOD / BAD_PARAMS only out.id is set, so the caller can reply.
ParseError parse_command(const char* json, size_t len, Command& out, bool require_id = true);
const char* parse_error_name(ParseError e);
const char* method_name(Method m);

struct NodeAState {
    float temp_c;
    float humidity;
    bool climate_valid;
    uint8_t light_pct;
    uint8_t soil_pct;
    int16_t tank_pct;  // -1 = unknown
    bool pump;
    bool pump_ready;
    uint8_t fan;
    bool grow_light;
    bool mode_auto;
    int8_t rssi;
    const char* last_deny;  // gl::deny_name() of the last refused pump request
    const char* sim;        // simulated sensors, e.g. "soil,light"; null/empty = none
};

struct NodeBState {
    uint16_t tank_mm;
    int16_t tank_pct;
    bool tank_valid;
    bool motion;
    uint16_t motion_count;
    uint8_t shade;
    float loss_pct;
    uint32_t rx;
    uint32_t lost;
    bool flame;          // flame detected
    uint16_t flame_raw;  // flame sensor ADC, lower = more infrared
    uint16_t air_mv;     // MQ-135 output
    float air_ratio;     // air_mv / clean-air baseline
    bool air_valid;      // false while the baseline is still being learned
    const char* sim;     // simulated sensors, e.g. "tank,air"; null/empty = none
};

// Builders return the JSON length, or 0 if `cap` is too small.
// ts_ms == 0 (clock not synced yet) omits "ts" so the gateway stamps the point.
size_t build_node_a_telemetry(const NodeAState& a, uint64_t ts_ms, char* out, size_t cap);
size_t build_node_b_telemetry(const NodeBState& b, uint64_t ts_ms, char* out, size_t cap);
size_t build_cmd_response(uint32_t id, bool ok, const char* error, char* out, size_t cap);

// Applies a partial config update (garden/node-a/config). Unknown keys are ignored,
// out-of-range values are skipped key by key. Returns false only for invalid JSON.
bool apply_config(const char* json, size_t len, gl::Thresholds& thr, uint16_t& report_interval_s);

// OTA order from the gateway (garden/node-a/ota):
//   {"url":"http://<pc>:8080/fw/<file>.bin","version":"1.2.0","md5":"<32 hex digits>"}
// The gateway has already downloaded the package from CoreIOT and verified its checksum;
// its file server also sends the MD5 in an x-MD5 header, which HTTPUpdate checks.
struct OtaRequest {
    char url[192];
    char version[24];
    char md5[33];
};

// Returns false for invalid JSON, a URL that is not plain http://, an empty version,
// a malformed MD5 or a field too long for its buffer.
bool parse_ota_request(const char* json, size_t len, OtaRequest& out);

// garden/node-a/fw_state: {"fw_state":"UPDATING"} or {"fw_state":"FAILED","fw_error":"..."}.
// Returns the JSON length, or 0 if `cap` is too small.
size_t build_fw_state(const char* state, const char* error, char* out, size_t cap);

}  // namespace gm
