#include "ota_client.h"

#include <HTTPUpdate.h>
#include <WiFi.h>

#include "actuators.h"
#include "local_ui.h"
#include "net.h"
#include "state.h"

namespace {

constexpr const char* T_FW_STATE = "garden/node-a/fw_state";
constexpr uint32_t OTA_LED = 0x0000FF;  // blue while updating

gm::OtaRequest pending{};
bool has_pending = false;
int last_percent = -1;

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

void ota_poll() {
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
