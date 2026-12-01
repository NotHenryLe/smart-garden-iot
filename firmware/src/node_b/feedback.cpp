#include "feedback.h"

#include <Adafruit_NeoPixel.h>
#include <Arduino.h>

#include "pins_node_b.h"

namespace {

constexpr uint8_t BUZZER_CH = 4;
constexpr uint32_t TONE_HZ = 2000;
constexpr uint32_t BLINK_MS = 250;

Adafruit_NeoPixel status(1, pins::STATUS_RGB, NEO_GRB + NEO_KHZ800);
bool buzzing = false;
uint32_t buzz_start_ms = 0;
uint32_t buzz_len_ms = 0;

}  // namespace

void feedback_begin() {
    ledcSetup(BUZZER_CH, TONE_HZ, 8);
    ledcAttachPin(pins::BUZZER, BUZZER_CH);
    ledcWrite(BUZZER_CH, 0);
    status.begin();
    status.setBrightness(30);
    status.clear();
    status.show();
}

void buzz(uint16_t ms) {
    ledcWriteTone(BUZZER_CH, TONE_HZ);
    buzzing = true;
    buzz_start_ms = millis();
    buzz_len_ms = ms;
}

void feedback_poll(uint32_t now_ms) {
    if (buzzing && now_ms - buzz_start_ms >= buzz_len_ms) {
        ledcWrite(BUZZER_CH, 0);
        buzzing = false;
    }
}

void status_show(bool linked, bool alarm, uint32_t now_ms) {
    uint32_t color = linked ? status.Color(0, 160, 0) : status.Color(160, 0, 0);
    if (alarm && (now_ms / BLINK_MS) % 2 == 0) color = status.Color(200, 80, 0);
    status.setPixelColor(0, color);
    status.show();
}
