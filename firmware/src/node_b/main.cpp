// Node B — tank & security node (Yolo:Bit, ESP32). Talks only ESP-NOW, to Node A.
#include <Arduino.h>

#include "espnow_link.h"
#include "feedback.h"
#include "fw_config.h"
#include "garden_logic.h"
#include "motion.h"
#include "pins_node_b.h"
#include "shade.h"
#include "tank.h"

namespace {

constexpr uint32_t MATRIX_MS = 1000;
constexpr uint32_t LOG_MS = 2000;
constexpr uint32_t BURST_PERIOD_MS = 50;  // 20 Hz
constexpr uint16_t BURST_FRAMES = 1000;

uint16_t tank_mm = 0;
uint32_t last_tank_ms = 0;
uint32_t last_matrix_ms = 0;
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

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.printf("\nnode-b fw %s\n", FW_VERSION);
    pinMode(pins::BUTTON_A, INPUT);
    burst = digitalRead(pins::BUTTON_A) == LOW;  // hold A at boot for the loss test
    tank_begin();
    motion_begin();
    feedback_begin();
    shade_begin();
    buzz(100);
    link_begin();
    set_command_handler(on_command);
    tank_mm = tank_read_mm();
    if (burst) Serial.printf("burst mode: %u frames at 20 Hz once linked\n", BURST_FRAMES);
}

void loop() {
    const uint32_t now = millis();
    link_poll(now);
    feedback_poll(now);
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
    if (now - last_matrix_ms >= MATRIX_MS) {
        last_matrix_ms = now;
        matrix_show(link_up(), tank_pct());
    }
    if (now - last_log_ms >= LOG_MS) {
        last_log_ms = now;
        Serial.printf("B tank_mm=%u tank=%d%% motion=%d count=%u shade=%u linked=%d ch=%u\n", tank_mm, tank_pct(),
                      motion_active(), motion_count(), shade_angle(), link_up(), link_channel());
    }
}
