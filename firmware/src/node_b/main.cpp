// Node B — tank & safety node: Yolo:Bit (ESP32-S3) on the AIoT expansion board; also
// builds for an older classic-ESP32 Yolo:Bit or a spare YoloUNO. Talks only ESP-NOW, to Node A.
#include <Arduino.h>

#include "espnow_link.h"
#include "feedback.h"
#include "fw_config.h"
#include "garden_logic.h"
#include "motion.h"
#include "pins_node_b.h"
#include "safety.h"
#include "shade.h"
#include "tank.h"

namespace {

constexpr uint32_t STATUS_MS = 250;  // fast enough for the alarm blink
constexpr uint32_t LOG_MS = 2000;
constexpr uint32_t BURST_PERIOD_MS = 50;  // 20 Hz
constexpr uint16_t BURST_FRAMES = 1000;
constexpr uint16_t FLAME_BUZZ_MS = 1500;

uint16_t tank_mm = 0;
uint32_t last_tank_ms = 0;
uint32_t last_status_ms = 0;
uint32_t last_log_ms = 0;
bool burst = false;
uint16_t burst_sent = 0;
uint32_t last_burst_ms = 0;

gp::TelemetryPayload snapshot() {
    gp::TelemetryPayload p{};
    p.tank_mm = tank_mm;
    p.tank_valid = tank_mm > 0;
    p.motion = motion_active();
    p.motion_count = motion_count();
    p.shade_deg = shade_angle();
    p.uptime_s = millis() / 1000;
    p.flame_raw = flame_raw();
    p.flame = flame_active();
    p.air_mv = air_mv();
    p.air_base_mv = air_base_mv();
    return p;
}

uint8_t on_command(const gp::CommandPayload& c) {
    switch (static_cast<gp::Op>(c.op)) {
        case gp::Op::SET_SHADE:
            return static_cast<uint8_t>(shade_set(c.arg) ? gp::AckResult::OK : gp::AckResult::BAD_ARG);
        case gp::Op::BUZZ:
            if (c.arg < 1 || c.arg > 5000) return static_cast<uint8_t>(gp::AckResult::BAD_ARG);
            buzz(static_cast<uint16_t>(c.arg));
            return static_cast<uint8_t>(gp::AckResult::OK);
    }
    return static_cast<uint8_t>(gp::AckResult::BAD_OP);
}

int16_t tank_pct() {
    return gl::tank_percent(tank_mm, cfg::TANK_EMPTY_MM, cfg::TANK_FULL_MM);
}

// ESP-NOW loss test: press the button (Yolo:Bit: A, held at boot or later;
// YoloUNO: BOOT after boot, since holding it at reset enters the bootloader) or send 'b'.
void check_burst_trigger() {
    const bool pressed = digitalRead(pins::BUTTON) == LOW;
    const bool key = Serial.available() > 0 && Serial.read() == 'b';
    if (!burst && (pressed || key)) {
        burst = true;
        burst_sent = 0;
        Serial.printf("burst mode: %u frames at 20 Hz once linked\n", BURST_FRAMES);
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.printf("\nnode-b fw %s (ESP-NOW v%u)\n", FW_VERSION, gp::VERSION);
    pinMode(pins::BUTTON, pins::BUTTON_PULLUP ? INPUT_PULLUP : INPUT);
    tank_begin();
    motion_begin();
    feedback_begin();
    shade_begin();
    safety_begin();
    if (cfg::BOOT_BEEP) buzz(100);
    link_begin();
    set_command_handler(on_command);
    tank_mm = tank_read_mm();
}

void loop() {
    const uint32_t now = millis();
    link_poll(now);
    feedback_poll(now);
    check_burst_trigger();
    if (safety_poll(now)) {
        // Local reaction first (works without the network), then report at once.
        if (flame_active()) buzz(FLAME_BUZZ_MS);
        Serial.printf("B flame %s (raw %u)\n", flame_active() ? "DETECTED" : "cleared", flame_raw());
        link_send_telemetry(snapshot());
    }
    if (motion_poll(now)) link_send_motion(snapshot());
    if (burst && link_up()) {
        if (now - last_burst_ms >= BURST_PERIOD_MS) {
            last_burst_ms = now;
            link_send_telemetry(snapshot());
            if (++burst_sent >= BURST_FRAMES) {
                burst = false;
                Serial.println("burst done");
            }
        }
    } else if (now - last_tank_ms >= cfg::NODE_B_TANK_MS) {
        last_tank_ms = now;
        tank_mm = tank_read_mm();
        link_send_telemetry(snapshot());
    }
    if (now - last_status_ms >= STATUS_MS) {
        last_status_ms = now;
        status_show(link_up(), flame_active(), tank_pct(), now);
    }
    if (now - last_log_ms >= LOG_MS) {
        last_log_ms = now;
        Serial.printf("B tank_mm=%u tank=%d%% motion=%d count=%u shade=%u flame=%d(raw %u) air=%umV base=%umV "
                      "linked=%d ch=%u\n",
                      tank_mm, tank_pct(), motion_active(), motion_count(), shade_angle(), flame_active(), flame_raw(),
                      air_mv(), air_base_mv(), link_up(), link_channel());
    }
}
