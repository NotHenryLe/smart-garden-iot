#include "local_ui.h"

#include <IRremote.hpp>
#include <LiquidCrystal_I2C.h>

#include "pins_node_a.h"
#include "state.h"

namespace {

constexpr uint32_t PAGE_MS = 3000;
constexpr uint8_t PAGE_COUNT = 3;

LiquidCrystal_I2C lcd(cfg::LCD_ADDR, 16, 2);
uint8_t page = 0;
uint32_t last_page_ms = 0;

void print_line(uint8_t row, const char* text) {
    char padded[17];
    snprintf(padded, sizeof padded, "%-16s", text);
    lcd.setCursor(0, row);
    lcd.print(padded);
}

void render() {
    char l0[24], l1[24];
    switch (page) {
        case 0:
            if (g.a.climate_valid) snprintf(l0, sizeof l0, "T%.1fC H%.0f%%", g.a.temp_c, g.a.humidity);
            else snprintf(l0, sizeof l0, "DHT20 error");
            snprintf(l1, sizeof l1, "Soil%u%% Light%u%%", g.a.soil_pct, g.a.light_pct);
            break;
        case 1:
            if (g.a.tank_pct >= 0) snprintf(l0, sizeof l0, "Tank%d%% B:ok", g.a.tank_pct);
            else snprintf(l0, sizeof l0, "Tank ?  B:%s", g.nodeb_seen ? "lost" : "none");
            snprintf(l1, sizeof l1, "Pump %s Fan %u", g.a.pump ? "ON" : "OFF", g.a.fan);
            break;
        default:
            snprintf(l0, sizeof l0, "Mode %s", g.a.mode_auto ? "AUTO" : "MANUAL");
            snprintf(l1, sizeof l1, "%s", g.ip.length() ? g.ip.c_str() : "no network");
            break;
    }
    print_line(0, l0);
    print_line(1, l1);
}

IrKey map_key(uint16_t command) {
    if (command == cfg::IR_KEY_0) return IrKey::K0;
    if (command == cfg::IR_KEY_1) return IrKey::K1;
    if (command == cfg::IR_KEY_2) return IrKey::K2;
    if (command == cfg::IR_KEY_3) return IrKey::K3;
    if (command == cfg::IR_KEY_OK) return IrKey::OK;
    return IrKey::NONE;
}

}  // namespace

void local_ui_begin() {
    lcd.init();
    lcd.backlight();
    print_line(0, "Smart Garden");
    print_line(1, "fw " FW_VERSION);
    IrReceiver.begin(pins::IR_RX, DISABLE_LED_FEEDBACK);
}

void local_ui_show(const char* line0, const char* line1) {
    print_line(0, line0);
    print_line(1, line1);
}

void local_ui_next_page() {
    page = (page + 1) % PAGE_COUNT;
    render();
}

IrKey local_ui_poll(uint32_t now_ms) {
    if (now_ms - last_page_ms >= PAGE_MS) {
        last_page_ms = now_ms;
        local_ui_next_page();
    }
    if (!IrReceiver.decode()) return IrKey::NONE;
    const IRData& d = IrReceiver.decodedIRData;
    IrKey key = IrKey::NONE;
    if (!(d.flags & IRDATA_FLAGS_IS_REPEAT)) {
        Serial.printf("IR protocol=%s address=0x%04X command=0x%04X\n", getProtocolString(d.protocol), d.address,
                      d.command);
        key = map_key(d.command);
    }
    IrReceiver.resume();
    return key;
}
