#include "ota_client.h"

#include <HTTPUpdate.h>
#include <WiFi.h>
#include <esp_ota_ops.h>

#include "actuators.h"
#include "local_ui.h"
#include "net.h"
#include "state.h"

namespace {

constexpr const char* T_FW_STATE = "garden/node-a/fw_state";
constexpr uint32_t OTA_LED = 0x0000FF;  // blue while updating
constexpr uint32_t PROBATION_MS = 120000;  // a new image must reach the broker within 2 min

gm::OtaRequest pending{};
bool has_pending = false;
int last_percent = -1;
bool on_probation = false;

void publish_state(const char* state, const char* error) {
    char body[192];
    if (gm::build_fw_state(state, error, body, sizeof body) > 0) net_publish(T_FW_STATE, body);
}

// The download blocks loop(), so nothing would stop a running pump on time.
void safe_outputs() {
    pump.request_off();
    set_pump(false);
    g.a.pump = false;
    set_fan(0);
    g.a.fan = 0;
    set_grow_light(false, g.grow_color);
    g.a.grow_light = false;
}

void on_progress(int done, int total) {
    if (total <= 0) return;
    const int percent = static_cast<int>(100LL * done / total);
    if (percent / 10 == last_percent / 10) return;
    last_percent = percent;
    char line[24];  // print_line() keeps the first 16 characters
    snprintf(line, sizeof line, "OTA %.10s %d%%", pending.version, percent);
    local_ui_show(line, "do not unplug");
    Serial.printf("OTA: %d%%\n", percent);
}

}  // namespace

// The Arduino core marks a new image valid before setup() unless this returns true;
// Node A confirms it itself in ota_poll().
extern "C" bool verifyRollbackLater() {
    return true;
}

void ota_begin() {
    esp_ota_img_states_t state;
    on_probation = esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
                   state == ESP_OTA_IMG_PENDING_VERIFY;
    if (on_probation) {
        Serial.printf("OTA: %s on probation, rollback in %u s unless the broker is reached\n", FW_VERSION,
                      PROBATION_MS / 1000);
    }
}

void ota_request(const char* json, size_t len) {
    gm::OtaRequest r{};
    if (!gm::parse_ota_request(json, len, r)) {
        Serial.println("OTA: invalid order ignored");
        return;
    }
    if (strcmp(r.version, FW_VERSION) == 0) {
        Serial.printf("OTA: already on %s\n", FW_VERSION);
        return;
    }
    pending = r;
    has_pending = true;
}

void ota_poll(uint32_t now_ms) {
    if (on_probation) {
        switch (gl::ota_probation(true, net_online(), now_ms, PROBATION_MS)) {
            case gl::OtaCheck::CONFIRM:
                esp_ota_mark_app_valid_cancel_rollback();
                on_probation = false;
                Serial.printf("OTA: %s confirmed\n", FW_VERSION);
                break;
            case gl::OtaCheck::ROLLBACK:
                Serial.println("OTA: broker not reached, rolling back to the previous firmware");
                local_ui_show("OTA rollback", "restarting");
                delay(300);
                esp_ota_mark_app_invalid_rollback_and_reboot();
                break;
            case gl::OtaCheck::NONE:
                break;
        }
    }
    if (!has_pending) return;
    has_pending = false;
    if (!net_online()) return;  // the gateway sends the order again when Node A is back
    Serial.printf("OTA: %s -> %s from %s\n", FW_VERSION, pending.version, pending.url);
    safe_outputs();
    status_led(OTA_LED);
    local_ui_show("OTA starting", pending.version);
    publish_state("UPDATING", nullptr);

    WiFiClient client;
    last_percent = -1;
    httpUpdate.rebootOnUpdate(false);
    httpUpdate.onProgress(on_progress);
    const t_httpUpdate_return ret = httpUpdate.update(client, pending.url, FW_VERSION);
    if (ret == HTTP_UPDATE_OK) {
        Serial.println("OTA: written and verified, restarting");
        local_ui_show("OTA done", "restarting");
        delay(300);
        ESP.restart();
    }
    char error[96];
    if (ret == HTTP_UPDATE_NO_UPDATES) snprintf(error, sizeof error, "server reported no update");
    else snprintf(error, sizeof error, "%s", httpUpdate.getLastErrorString().c_str());
    Serial.printf("OTA: failed (%d) %s\n", httpUpdate.getLastError(), error);
    local_ui_show("OTA failed", "still on " FW_VERSION);
    publish_state("FAILED", error);
}
