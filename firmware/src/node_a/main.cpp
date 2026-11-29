// Node A — garden controller (YoloUNO, ESP32-S3).
// Cooperative loop: every module is polled with millis() scheduling; nothing blocks,
// so the pump interlock is evaluated on every pass even when the network is down.
#include <Arduino.h>

#include "actuators.h"
#include "local_ui.h"
#include "sensors.h"
#include "state.h"

NodeA g;
gl::PumpInterlock pump{gl::Thresholds{}};

uint32_t nodeb_age_ms(uint32_t now_ms) {
    return g.nodeb_seen ? now_ms - g.nodeb_last_ms : UINT32_MAX;
}

int16_t trusted_tank_pct(uint32_t now_ms) {
    if (!g.nodeb_seen || !g.b.tank_valid) return -1;
    if (nodeb_age_ms(now_ms) > static_cast<uint32_t>(g.thr.nodeb_stale_s) * 1000u) return -1;
    return g.b.tank_pct;
}

namespace {

constexpr uint32_t LOG_MS = 2000;
constexpr uint16_t IR_PUMP_S = 10;
uint32_t last_log_ms = 0;

// Temporary IR actions for bench bring-up; Task 7 routes them through handle_command().
void on_ir_key(IrKey key, uint32_t now_ms) {
    switch (key) {
        case IrKey::K1: {
            gl::PumpDeny d = pump.request_on(now_ms, IR_PUMP_S, false, g.a.tank_pct, nodeb_age_ms(now_ms));
            g.a.last_deny = gl::deny_name(d);
            Serial.printf("IR pump request: %s\n", g.a.last_deny);
            break;
        }
        case IrKey::K2: set_fan(g.a.fan ? 0 : 100); break;
        case IrKey::K3: set_grow_light(!g.a.grow_light, g.grow_color); break;
        case IrKey::K0: g.a.mode_auto = !g.a.mode_auto; break;
        case IrKey::OK: local_ui_next_page(); break;
        case IrKey::NONE: break;
    }
}

// Bench helpers on the serial monitor.
void handle_serial() {
    if (!Serial.available()) return;
    switch (Serial.read()) {
        case 't': actuators_self_test(); break;
        case 's': i2c_scan(); break;
        case 'f': set_fan(g.a.fan ? 0 : 100); break;
        case 'l': set_grow_light(!g.a.grow_light, g.grow_color); break;
        default: break;
    }
}

void log_line() {
    Serial.printf("A t=%.1f h=%.0f%s light=%u(raw %u) soil=%u(raw %u) tank=%d pump=%d fan=%u light_on=%d mode=%s\n",
                  g.a.temp_c, g.a.humidity, g.a.climate_valid ? "" : "(invalid)", g.a.light_pct, g.light_raw,
                  g.a.soil_pct, g.soil_raw, g.a.tank_pct, g.a.pump, g.a.fan, g.a.grow_light,
                  g.a.mode_auto ? "auto" : "manual");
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
    actuators_begin();
    sensors_begin();
    local_ui_begin();
    Serial.println("serial: t=self-test s=i2c-scan f=fan l=grow-light");
}

void loop() {
    const uint32_t now = millis();
    sensors_poll(now);
    g.a.tank_pct = trusted_tank_pct(now);
    const bool on = pump.tick(now, g.a.tank_pct);
    if (on != g.a.pump) set_pump(on);
    g.a.pump_ready = pump.ready(now, g.a.tank_pct, nodeb_age_ms(now));
    on_ir_key(local_ui_poll(now), now);
    handle_serial();
    if (now - last_log_ms >= LOG_MS) {
        last_log_ms = now;
        log_line();
    }
}
