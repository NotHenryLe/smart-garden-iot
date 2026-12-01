#include "feedback.h"

#include <Adafruit_NeoPixel.h>
#include <Arduino.h>

#include "fw_config.h"
#include "garden_logic.h"
#include "pins_node_b.h"

namespace {

constexpr uint8_t BUZZER_CH = 4;
constexpr uint32_t TONE_HZ = 2000;
constexpr uint32_t BLINK_MS = 250;
constexpr uint8_t BAR_FIRST = 15;  // rows 4 and 5 of the 5x5 matrix
constexpr uint8_t BAR_LEN = 10;

Adafruit_NeoPixel leds(pins::LED_COUNT, pins::LEDS, NEO_GRB + NEO_KHZ800);
bool buzzing = false;
uint32_t buzz_start_ms = 0;
uint32_t buzz_len_ms = 0;

}  // namespace

void feedback_begin() {
    ledcSetup(BUZZER_CH, TONE_HZ, 8);
    ledcAttachPin(pins::BUZZER, BUZZER_CH);
    ledcWrite(BUZZER_CH, 0);
    leds.begin();
    leds.setBrightness(pins::LED_COUNT > 1 ? 20 : 30);
    leds.clear();
    leds.show();
}

void buzz(uint16_t ms) {
    ms = gl::clamp_buzz_ms(ms, cfg::BUZZER_MAX_MS);
    if (ms == 0) return;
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

void status_show(bool linked, bool alarm, int16_t tank_pct, uint32_t now_ms) {
    leds.clear();
    uint32_t color = linked ? leds.Color(0, 160, 0) : leds.Color(160, 0, 0);
    if (alarm && (now_ms / BLINK_MS) % 2 == 0) color = leds.Color(200, 80, 0);
    leds.setPixelColor(0, color);
    if (pins::LED_COUNT >= BAR_FIRST + BAR_LEN && tank_pct >= 0) {
        const int lit = (tank_pct * BAR_LEN + 50) / 100;
        const uint32_t bar = tank_pct < 15 ? leds.Color(160, 60, 0) : leds.Color(0, 60, 160);
        for (int i = 0; i < lit; i++) leds.setPixelColor(BAR_FIRST + i, bar);
    }
    leds.show();
}
