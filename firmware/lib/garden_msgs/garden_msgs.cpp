#include "garden_msgs.h"

#include <ArduinoJson.h>
#include <math.h>
#include <string.h>

namespace gm {

namespace {

struct MethodName {
    Method method;
    const char* name;
};

const MethodName METHODS[] = {
    {Method::SET_PUMP, "setPump"},   {Method::SET_FAN, "setFan"},     {Method::SET_GROW_LIGHT, "setGrowLight"},
    {Method::SET_MODE, "setMode"},   {Method::SET_SHADE, "setShade"}, {Method::BUZZ, "buzz"},
    {Method::GET_STATE, "getState"},
};

constexpr int32_t DEFAULT_PUMP_S = 15;
constexpr int32_t MAX_PUMP_REQUEST_S = 600;
constexpr uint32_t DEFAULT_GROW_COLOR = 0xFF00FF;

double round1(double v) {
    return round(v * 10.0) / 10.0;
}

double round2(double v) {
    return round(v * 100.0) / 100.0;
}

bool int_in_range(JsonVariantConst v, int32_t lo, int32_t hi, int32_t& out) {
    if (!v.is<long>()) return false;
    const long x = v.as<long>();
    if (x < lo || x > hi) return false;
    out = static_cast<int32_t>(x);
    return true;
}

bool parse_hex_color(const char* s, uint32_t& out) {
    if (s == nullptr || strlen(s) != 7 || s[0] != '#') return false;
    uint32_t v = 0;
    for (int i = 1; i < 7; i++) {
        const char c = s[i];
        uint32_t d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return false;
        v = (v << 4) | d;
    }
    out = v;
    return true;
}

// Reads one integer parameter given either as a bare value or as params[key].
bool int_param(JsonVariantConst p, const char* key, int32_t lo, int32_t hi, int32_t& out) {
    if (p.is<JsonObjectConst>()) return int_in_range(p[key], lo, hi, out);
    return int_in_range(p, lo, hi, out);
}

bool parse_params(Method m, JsonVariantConst p, Command& c) {
    switch (m) {
        case Method::SET_PUMP:
            c.value = DEFAULT_PUMP_S;
            if (p.is<bool>()) {
                c.on = p.as<bool>();
                return true;
            }
            if (!p.is<JsonObjectConst>() || !p["on"].is<bool>()) return false;
            c.on = p["on"].as<bool>();
            if (!p["auto"].isNull()) {
                if (!p["auto"].is<bool>()) return false;
                c.automatic = p["auto"].as<bool>();
            }
            if (!p["duration"].isNull()) return int_in_range(p["duration"], 1, MAX_PUMP_REQUEST_S, c.value);
            return true;
        case Method::SET_FAN:
            return int_param(p, "level", 0, 100, c.value);
        case Method::SET_GROW_LIGHT:
            c.color = DEFAULT_GROW_COLOR;
            if (p.is<bool>()) {
                c.on = p.as<bool>();
                return true;
            }
            if (!p.is<JsonObjectConst>() || !p["on"].is<bool>()) return false;
            c.on = p["on"].as<bool>();
            if (!p["color"].isNull()) return parse_hex_color(p["color"].as<const char*>(), c.color);
            return true;
        case Method::SET_MODE: {
            const char* mode = p.is<JsonObjectConst>() ? p["mode"].as<const char*>() : p.as<const char*>();
            if (mode == nullptr) return false;
            if (strcmp(mode, "auto") == 0) c.mode_auto = true;
            else if (strcmp(mode, "manual") == 0) c.mode_auto = false;
            else return false;
            return true;
        }
        case Method::SET_SHADE:
            return int_param(p, "angle", 0, 180, c.value);
        case Method::BUZZ:
            return int_param(p, "ms", 1, 5000, c.value);
        case Method::GET_STATE:
            return true;
    }
    return false;
}

size_t finish(const JsonDocument& doc, char* out, size_t cap) {
    if (measureJson(doc) + 1 > cap) return 0;
    return serializeJson(doc, out, cap);
}

}  // namespace

const char* method_name(Method m) {
    for (const auto& entry : METHODS) {
        if (entry.method == m) return entry.name;
    }
    return "unknown";
}

const char* parse_error_name(ParseError e) {
    switch (e) {
        case ParseError::OK: return "ok";
        case ParseError::BAD_JSON: return "bad_json";
        case ParseError::NO_ID: return "no_id";
        case ParseError::UNKNOWN_METHOD: return "unknown_method";
        case ParseError::BAD_PARAMS: return "bad_params";
    }
    return "unknown";
}

ParseError parse_command(const char* json, size_t len, Command& out, bool require_id) {
    JsonDocument doc;
    if (deserializeJson(doc, json, len) || !doc.is<JsonObjectConst>()) return ParseError::BAD_JSON;

    Command c{};
    JsonVariantConst id = doc["id"];
    if (id.is<unsigned long>()) {
        c.id = static_cast<uint32_t>(id.as<unsigned long>());
        out.id = c.id;  // kept on later errors so the caller can still reply
    } else if (require_id) {
        return ParseError::NO_ID;
    }

    const char* name = doc["method"].as<const char*>();
    bool found = false;
    for (const auto& entry : METHODS) {
        if (name != nullptr && strcmp(name, entry.name) == 0) {
            c.method = entry.method;
            found = true;
            break;
        }
    }
    if (!found) return ParseError::UNKNOWN_METHOD;
    if (!parse_params(c.method, doc["params"], c)) return ParseError::BAD_PARAMS;

    out = c;
    return ParseError::OK;
}

size_t build_node_a_telemetry(const NodeAState& a, uint64_t ts_ms, char* out, size_t cap) {
    JsonDocument doc;
    if (ts_ms != 0) doc["ts"] = ts_ms;
    if (a.climate_valid) {
        doc["temperature"] = round1(a.temp_c);
        doc["humidity"] = lround(a.humidity);
    } else {
        doc["sensor_error"] = "dht20";
    }
    doc["light"] = a.light_pct;
    doc["soil"] = a.soil_pct;
    if (a.tank_pct >= 0) doc["tank_pct"] = a.tank_pct;
    doc["pump"] = a.pump;
    doc["pump_ready"] = a.pump_ready;
    doc["fan"] = a.fan;
    doc["grow_light"] = a.grow_light;
    doc["mode"] = a.mode_auto ? "auto" : "manual";
    doc["rssi"] = a.rssi;
    if (a.last_deny != nullptr && strcmp(a.last_deny, "none") != 0) doc["last_deny"] = a.last_deny;
    doc["sim"] = a.sim != nullptr ? a.sim : "";  // always sent, so clearing it reaches CoreIOT
    return finish(doc, out, cap);
}

size_t build_node_b_telemetry(const NodeBState& b, uint64_t ts_ms, char* out, size_t cap) {
    JsonDocument doc;
    if (ts_ms != 0) doc["ts"] = ts_ms;
    if (b.tank_valid && b.tank_pct >= 0) {
        doc["tank_pct"] = b.tank_pct;
        if (b.tank_mm > 0) doc["tank_cm"] = round1(b.tank_mm / 10.0);  // 0 = simulated level
    } else {
        doc["sensor_error"] = "ultrasonic";
    }
    doc["motion"] = b.motion;
    doc["motion_count"] = b.motion_count;
    doc["shade"] = b.shade;
    doc["espnow_loss_pct"] = round1(b.loss_pct);
    doc["espnow_rx"] = b.rx;
    doc["espnow_lost"] = b.lost;
    doc["flame"] = b.flame;
    doc["flame_raw"] = b.flame_raw;
    doc["air_mv"] = b.air_mv;
    if (b.air_valid) doc["air_ratio"] = round2(b.air_ratio);
    doc["sim"] = b.sim != nullptr ? b.sim : "";
    return finish(doc, out, cap);
}

size_t build_cmd_response(uint32_t id, bool ok, const char* error, char* out, size_t cap) {
    JsonDocument doc;
    doc["id"] = id;
    doc["ok"] = ok;
    if (!ok && error != nullptr) doc["error"] = error;
    return finish(doc, out, cap);
}

bool apply_config(const char* json, size_t len, gl::Thresholds& thr, uint16_t& report_interval_s) {
    JsonDocument doc;
    if (deserializeJson(doc, json, len) || !doc.is<JsonObjectConst>()) return false;
    int32_t v;
    if (int_in_range(doc["soil_dry"], 0, 100, v)) thr.soil_dry = static_cast<uint8_t>(v);
    if (int_in_range(doc["light_low"], 0, 100, v)) thr.light_low = static_cast<uint8_t>(v);
    if (int_in_range(doc["tank_block"], 0, 100, v)) thr.tank_block = static_cast<uint8_t>(v);
    if (int_in_range(doc["pump_max_s"], 1, 300, v)) thr.pump_max_s = static_cast<uint16_t>(v);
    if (int_in_range(doc["auto_min_interval_s"], 0, 3600, v)) thr.auto_min_interval_s = static_cast<uint16_t>(v);
    if (int_in_range(doc["report_interval_s"], 2, 3600, v)) report_interval_s = static_cast<uint16_t>(v);
    if (int_in_range(doc["light_from_h"], 0, 23, v)) thr.light_from_h = static_cast<uint8_t>(v);
    if (int_in_range(doc["light_to_h"], 0, 24, v)) thr.light_to_h = static_cast<uint8_t>(v);
    JsonVariantConst fan = doc["fan_on_c"];
    if (fan.is<double>() && fan.as<double>() >= 0.0 && fan.as<double>() <= 60.0) thr.fan_on_c = fan.as<float>();
    JsonVariantConst full = doc["fan_full_c"];
    if (full.is<double>() && full.as<double>() >= 0.0 && full.as<double>() <= 60.0) thr.fan_full_c = full.as<float>();
    return true;
}

namespace {

// Copies a non-empty string field that fits in `cap` (with its terminator).
bool copy_field(JsonVariantConst v, char* out, size_t cap) {
    const char* s = v.as<const char*>();
    if (s == nullptr) return false;
    const size_t n = strlen(s);
    if (n == 0 || n >= cap) return false;
    memcpy(out, s, n + 1);
    return true;
}

bool is_md5(const char* s) {
    if (strlen(s) != 32) return false;
    for (const char* p = s; *p; ++p) {
        const char c = *p;
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

}  // namespace

bool parse_ota_request(const char* json, size_t len, OtaRequest& out) {
    JsonDocument doc;
    if (deserializeJson(doc, json, len) || !doc.is<JsonObjectConst>()) return false;
    OtaRequest r{};
    if (!copy_field(doc["url"], r.url, sizeof r.url) || strncmp(r.url, "http://", 7) != 0) return false;
    if (!copy_field(doc["version"], r.version, sizeof r.version)) return false;
    if (!copy_field(doc["md5"], r.md5, sizeof r.md5) || !is_md5(r.md5)) return false;
    out = r;
    return true;
}

size_t build_fw_state(const char* state, const char* error, char* out, size_t cap) {
    JsonDocument doc;
    doc["fw_state"] = state;
    if (error != nullptr) doc["fw_error"] = error;
    return finish(doc, out, cap);
}

}  // namespace gm
