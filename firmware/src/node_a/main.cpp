// Node A — garden controller (YoloUNO, ESP32-S3).
// Cooperative loop: every module is polled with millis() scheduling; nothing blocks,
// so the pump interlock is evaluated on every pass even when the network is down.
#include <Arduino.h>

#include "actuators.h"
#include "commands.h"
#include "espnow_hub.h"
#include "local_ui.h"
#include "net.h"
#include "ota_client.h"
#include "sensors.h"
#include "state.h"
#include "web_ui.h"

NodeA g;
gl::PumpInterlock pump{gl::Thresholds{}};

uint32_t nodeb_age_ms(uint32_t now_ms) {
    return g.nodeb_seen ? now_ms - g.nodeb_last_ms : UINT32_MAX;
}

int16_t trusted_tank_pct(uint32_t now_ms) {
    // A simulated level replaces only the measurement: Node B must still be alive.
    if (!g.nodeb_seen || nodeb_age_ms(now_ms) > static_cast<uint32_t>(g.thr.nodeb_stale_s) * 1000u) return -1;
    if (g.sim.active(gs::TANK)) return g.sim.tank_pct();
    if (!g.b.tank_valid) return -1;
    return g.b.tank_pct;
}

void sim_update_names() {
    gs::mask_names(g.sim.mask() & (gs::SOIL | gs::LIGHT), g.sim_a, sizeof g.sim_a);
    gs::mask_names(g.sim.mask() & (gs::TANK | gs::FLAME | gs::AIR), g.sim_b, sizeof g.sim_b);
    g.a.sim = g.sim_a;
    g.b.sim = g.sim_b;
}

void sim_apply_node_b() {
    if (g.sim.active(gs::TANK)) {
        g.b.tank_pct = g.sim.tank_pct();
        g.b.tank_valid = true;
        g.b.tank_mm = 0;  // no measured distance behind a simulated level
    }
    if (g.sim.active(gs::FLAME)) g.b.flame = g.sim.flame();
    if (g.sim.active(gs::AIR)) {
        g.b.air_ratio = g.sim.air_ratio();
        g.b.air_valid = true;
        g.b.air_mv = 0;
    }
}

bool sim_command(const char* line, char* reply, size_t cap) {
    const bool ok = gs::apply_text(g.sim, line, reply, cap);
    sim_update_names();
    return ok;
}

namespace {

constexpr uint32_t LOG_MS = 2000;
constexpr uint32_t FALLBACK_AFTER_MS = 60000;
constexpr int32_t IR_PUMP_S = 10;
constexpr int32_t AUTO_PUMP_S = 15;
constexpr const char* HELP =
    "serial (end with Enter): t=self-test s=i2c-scan f=fan l=grow-light F=fan-port-test\n"
    "  sim | sim off | sim all on | sim <soil|light|tank|flame|air> <on|off|value> | sim tank refill";
uint32_t last_log_ms = 0;
uint32_t last_fallback_ms = 0;

gm::Command make(gm::Method m) {
    gm::Command c{};
    c.method = m;
    return c;
}

void on_ir_key(IrKey key) {
    gm::Command c{};
    switch (key) {
        case IrKey::K1:
            c = make(gm::Method::SET_PUMP);
            c.on = !g.a.pump;
            c.value = IR_PUMP_S;
            break;
        case IrKey::K2:
            c = make(gm::Method::SET_FAN);
            c.value = g.a.fan ? 0 : 100;
            break;
        case IrKey::K3:
            c = make(gm::Method::SET_GROW_LIGHT);
            c.on = !g.a.grow_light;
            c.color = g.grow_color;
            break;
        case IrKey::K0:
            c = make(gm::Method::SET_MODE);
            c.mode_auto = !g.a.mode_auto;
            break;
        case IrKey::OK:
            local_ui_next_page();
            return;
        case IrKey::NONE:
            return;
    }
    const CmdResult r = handle_command(c, CmdSource::IR);
    Serial.printf("IR %s: %s\n", gm::method_name(c.method), r.ok ? "ok" : r.error);
}

// Simple version of the cloud rule chain, used only when the gateway is unreachable.
void local_fallback(uint32_t now) {
    if (!g.a.mode_auto || net_offline_ms(now) < FALLBACK_AFTER_MS) return;
    if (now - last_fallback_ms < g.report_interval_s * 1000u) return;
    last_fallback_ms = now;
    const gl::Readings r{g.a.temp_c, g.a.climate_valid, g.a.light_pct, g.a.soil_pct, true};
    const gl::AutoDecision d = gl::local_auto(r, g.thr, local_hour());
    if (d.want_pump && !g.a.pump) {
        gm::Command c = make(gm::Method::SET_PUMP);
        c.on = true;
        c.value = AUTO_PUMP_S;
        handle_command(c, CmdSource::AUTO);
    }
    if (d.fan_level != g.a.fan) set_fan(d.fan_level);
    if (d.grow_light != g.a.grow_light) set_grow_light(d.grow_light, g.grow_color);
}

void update_status_led() {
    static uint32_t shown = 1;
    const uint32_t color = net_online() ? 0x003000 : (g.ip.length() ? 0x302000 : 0x300000);
    if (color != shown) status_led(color);
    shown = color;
}

// Bench helpers on the serial monitor, one command per line (press Enter).
void run_serial_line(const char* line) {
    if (strncmp(line, "sim", 3) == 0) {
        char reply[112];
        sim_command(line, reply, sizeof reply);
        Serial.println(reply);
        return;
    }
    if (strcmp(line, "t") == 0) actuators_self_test();
    else if (strcmp(line, "s") == 0) i2c_scan();
    else if (strcmp(line, "f") == 0) set_fan(g.a.fan ? 0 : 100);
    else if (strcmp(line, "F") == 0) fan_port_test();
    else if (strcmp(line, "l") == 0) set_grow_light(!g.a.grow_light, g.grow_color);
    else if (line[0] != '\0') Serial.println(HELP);
}

void handle_serial() {
    static char line[64];
    static size_t len = 0;
    while (Serial.available()) {
        const char c = static_cast<char>(Serial.read());
        if (c == '\r' || c == '\n') {
            line[len] = '\0';
            run_serial_line(line);
            len = 0;
        } else if (len < sizeof line - 1) {
            line[len++] = c;
        }
    }
}

void log_line() {
    Serial.printf("A t=%.1f h=%.0f%s light=%u(raw %u) soil=%u(raw %u) tank=%d pump=%d fan=%u light_on=%d mode=%s net=%d "
                  "sim=%s|%s\n",
                  g.a.temp_c, g.a.humidity, g.a.climate_valid ? "" : "(invalid)", g.a.light_pct, g.light_raw,
                  g.a.soil_pct, g.soil_raw, g.a.tank_pct, g.a.pump, g.a.fan, g.a.grow_light,
                  g.a.mode_auto ? "auto" : "manual", net_online(), g.sim_a[0] ? g.sim_a : "-", g.sim_b[0] ? g.sim_b : "-");
}

}  // namespace

void setup() {
    Serial.begin(115200);
    const uint32_t t0 = millis();
    while (!Serial && millis() - t0 < 2000) delay(10);
    Serial.printf("\nnode-a %s fw %s\n", FW_TITLE, FW_VERSION);
    g.a.mode_auto = true;
    g.a.tank_pct = -1;
    g.a.last_deny = "none";
    g.sim.set_mask(cfg::SIM_DEFAULT_MASK);
    sim_update_names();
    actuators_begin();
    sensors_begin();
    local_ui_begin();
    net_begin();
    ota_begin();
    hub_begin();
    web_begin();
    Serial.println(HELP);
}

void loop() {
    const uint32_t now = millis();
    g.sim.step(now, g.a.pump);
    sensors_poll(now);
    g.a.tank_pct = trusted_tank_pct(now);
    const bool on = pump.tick(now, g.a.tank_pct);
    if (on != g.a.pump) set_pump(on);
    g.a.pump_ready = pump.ready(now, g.a.tank_pct, nodeb_age_ms(now));
    on_ir_key(local_ui_poll(now));
#ifndef SIMULATE_BROKEN_RELEASE
    net_poll(now);
#endif
    ota_poll(now);
    hub_poll(now);
    web_poll();
    local_fallback(now);
    update_status_led();
    handle_serial();
    if (now - last_log_ms >= LOG_MS) {
        last_log_ms = now;
        log_line();
    }
}
