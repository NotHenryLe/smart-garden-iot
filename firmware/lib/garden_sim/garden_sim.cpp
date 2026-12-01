#include "garden_sim.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace gs {

namespace {

struct Name {
    const char* name;
    Sensor sensor;
};
constexpr Name NAMES[] = {{"soil", SOIL}, {"light", LIGHT}, {"tank", TANK}, {"flame", FLAME}, {"air", AIR}};

float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

bool find_sensor(const char* word, Sensor& out) {
    for (const Name& n : NAMES) {
        if (strcmp(word, n.name) == 0) {
            out = n.sensor;
            return true;
        }
    }
    return false;
}

bool parse_number(const char* word, float& out) {
    char* end = nullptr;
    const double v = strtod(word, &end);
    if (end == word || *end != '\0') return false;
    out = static_cast<float>(v);
    return true;
}

// Splits `line` into at most `max` whitespace-separated words, in `buf`.
int split(const char* line, char* buf, size_t cap, char** words, int max) {
    strncpy(buf, line, cap - 1);
    buf[cap - 1] = '\0';
    int n = 0;
    char* p = buf;
    while (*p != '\0') {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') *p++ = '\0';
        if (*p == '\0') break;
        if (n == max) return max + 1;  // too many words
        words[n++] = p;
        while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
    }
    return n;
}

void status(const SimGarden& s, char* reply, size_t cap) {
    char names[48];
    mask_names(s.mask(), names, sizeof names);
    snprintf(reply, cap, "sim [%s] soil=%u light=%u tank=%d flame=%d air=%.2f", names[0] ? names : "none",
             s.soil_pct(), s.light_pct(), s.tank_pct(), s.flame() ? 1 : 0, static_cast<double>(s.air_ratio()));
}

bool set_value(SimGarden& s, Sensor sensor, float v) {
    switch (sensor) {
        case SOIL:
            if (v < 0 || v > 100) return false;
            s.set_soil(v);
            return true;
        case LIGHT:
            if (v < 0 || v > 100) return false;
            s.set_light(static_cast<int>(lroundf(v)));
            return true;
        case TANK:
            if (v < 0 || v > 100) return false;
            s.set_tank(v);
            return true;
        case FLAME:
            if (v != 0 && v != 1) return false;
            s.set_flame(v == 1);
            return true;
        case AIR:
            if (v < 0 || v > 10) return false;
            s.set_air_ratio(v);
            return true;
    }
    return false;
}

}  // namespace

SimGarden::SimGarden(const SimParams& p)
    : p_(p), soil_(p.soil_start), tank_(p.tank_start), light_(p.light_start), air_(p.air_start) {}

void SimGarden::step(uint32_t now_ms, bool pump_on) {
    if (!has_time_) {
        has_time_ = true;
        last_ms_ = now_ms;
        return;
    }
    const float dt_s = static_cast<float>(now_ms - last_ms_) / 1000.0f;  // unsigned: wraps correctly
    last_ms_ = now_ms;
    soil_ -= p_.soil_dry_pct_per_min * dt_s / 60.0f;
    if (pump_on) {
        soil_ += p_.soil_pct_per_pump_s * dt_s;
        tank_ -= p_.tank_pct_per_pump_s * dt_s;
    }
    soil_ = clampf(soil_, 0, 100);
    tank_ = clampf(tank_, 0, 100);
}

void SimGarden::set_soil(float pct) {
    soil_ = clampf(pct, 0, 100);
}

void SimGarden::set_light(int pct) {
    light_ = static_cast<uint8_t>(pct < 0 ? 0 : (pct > 100 ? 100 : pct));
}

void SimGarden::set_tank(float pct) {
    tank_ = clampf(pct, 0, 100);
}

void SimGarden::set_air_ratio(float r) {
    air_ = r < 0 ? 0 : r;
}

uint8_t SimGarden::soil_pct() const {
    return static_cast<uint8_t>(lroundf(soil_));
}

int16_t SimGarden::tank_pct() const {
    return static_cast<int16_t>(lroundf(tank_));
}

const char* mask_names(uint8_t mask, char* out, size_t cap) {
    if (cap == 0) return out;
    out[0] = '\0';
    size_t used = 0;
    for (const Name& n : NAMES) {
        if ((mask & n.sensor) == 0) continue;
        const int w = snprintf(out + used, cap - used, "%s%s", used ? "," : "", n.name);
        if (w < 0 || static_cast<size_t>(w) >= cap - used) break;
        used += static_cast<size_t>(w);
    }
    return out;
}

bool apply_text(SimGarden& s, const char* line, char* reply, size_t cap) {
    char buf[64];
    char* w[4];
    const int n = split(line, buf, sizeof buf, w, 3);
    if (n < 1 || n > 3 || strcmp(w[0], "sim") != 0) {
        snprintf(reply, cap, "usage: sim | sim off | sim all on | sim <soil|light|tank|flame|air> <on|off|value>");
        return false;
    }
    bool ok = true;
    if (n == 2 && strcmp(w[1], "off") == 0) {
        s.set_mask(0);
    } else if (n == 3 && strcmp(w[1], "all") == 0 && strcmp(w[2], "on") == 0) {
        s.set_mask(ALL);
    } else if (n == 3) {
        Sensor sensor;
        float v;
        if (!find_sensor(w[1], sensor)) {
            ok = false;
        } else if (strcmp(w[2], "on") == 0) {
            s.enable(sensor, true);
        } else if (strcmp(w[2], "off") == 0 || strcmp(w[2], "real") == 0) {
            s.enable(sensor, false);
        } else if (sensor == TANK && strcmp(w[2], "refill") == 0) {
            s.set_tank(100);
            s.enable(TANK, true);
        } else if (parse_number(w[2], v) && set_value(s, sensor, v)) {
            s.enable(sensor, true);
        } else {
            ok = false;
        }
    } else if (n != 1) {
        ok = false;
    }
    if (!ok) {
        snprintf(reply, cap, "bad sim command (soil/light/tank 0-100, flame 0|1, air 0-10)");
        return false;
    }
    status(s, reply, cap);
    return true;
}

}  // namespace gs
