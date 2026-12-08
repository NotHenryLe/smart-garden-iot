#include "net.h"

#include <PubSubClient.h>
#include <WiFi.h>
#include <sys/time.h>
#include <time.h>

#include "actuators.h"
#include "commands.h"
#include "ota_client.h"
#include "secrets.h"
#include "state.h"

namespace {

constexpr const char* CLIENT_ID = "sg-node-a";
constexpr const char* T_STATUS = "garden/node-a/status";
constexpr const char* T_TELEMETRY = "garden/node-a/telemetry";
constexpr const char* T_CMD_A = "garden/node-a/cmd";
constexpr const char* T_CMD_B = "garden/node-b/cmd";
constexpr const char* T_CONFIG = "garden/node-a/config";
constexpr const char* T_OTA = "garden/node-a/ota";
constexpr uint32_t BACKOFF_MIN_MS = 1000;
constexpr uint32_t BACKOFF_MAX_MS = 30000;

WiFiClient wifi_client;
PubSubClient mqtt(wifi_client);
uint32_t next_wifi_try_ms = 0;
uint32_t wifi_backoff_ms = BACKOFF_MIN_MS;
uint32_t next_mqtt_try_ms = 0;
uint32_t mqtt_backoff_ms = BACKOFF_MIN_MS;
uint32_t last_telemetry_ms = 0;
uint32_t mqtt_down_since_ms = 0;
bool ntp_started = false;

void reply(const char* node, uint32_t id, const CmdResult& r) {
    char topic[40], body[96];
    snprintf(topic, sizeof topic, "garden/%s/cmd/resp", node);
    gm::build_cmd_response(id, r.ok, r.error, body, sizeof body);
    net_publish(topic, body);
}

void on_message(char* topic, byte* payload, unsigned int len) {
    const char* json = reinterpret_cast<const char*>(payload);
    if (strcmp(topic, T_CONFIG) == 0) {
        if (gm::apply_config(json, len, g.thr, g.report_interval_s)) pump.set_thresholds(g.thr);
        return;
    }
    if (strcmp(topic, T_OTA) == 0) {
        ota_request(json, len);
        return;
    }
    const bool for_b = strcmp(topic, T_CMD_B) == 0;
    if (!for_b && strcmp(topic, T_CMD_A) != 0) return;
    gm::Command cmd{};
    const gm::ParseError err = gm::parse_command(json, len, cmd);
    if (err != gm::ParseError::OK) {
        if (err != gm::ParseError::BAD_JSON && err != gm::ParseError::NO_ID) {
            reply(for_b ? "node-b" : "node-a", cmd.id, {false, false, gm::parse_error_name(err)});
        }
        return;
    }
    const bool b_method = cmd.method == gm::Method::SET_SHADE || cmd.method == gm::Method::BUZZ;
    if (for_b != b_method && cmd.method != gm::Method::GET_STATE) {
        reply(for_b ? "node-b" : "node-a", cmd.id, {false, false, "wrong_node"});
        return;
    }
    const CmdResult r = handle_command(cmd, CmdSource::MQTT);
    if (!r.pending) reply(for_b ? "node-b" : "node-a", cmd.id, r);
}

void publish_status() {
    char body[160];
    snprintf(body, sizeof body, "{\"online\":true,\"fw\":\"%s\",\"fw_title\":\"%s\",\"ip\":\"%s\"}", FW_VERSION,
             FW_TITLE, g.ip.c_str());
    net_publish(T_STATUS, body, true);
}

void poll_wifi(uint32_t now) {
    if (WiFi.status() == WL_CONNECTED) {
        wifi_backoff_ms = BACKOFF_MIN_MS;
        if (g.ip.isEmpty()) {
            g.ip = WiFi.localIP().toString();
            Serial.printf("Wi-Fi connected, IP %s, channel %d\n", g.ip.c_str(), WiFi.channel());
        }
        if (!ntp_started) {
            configTzTime("ICT-7", "pool.ntp.org", "time.google.com");
            ntp_started = true;
        }
        return;
    }
    g.ip = "";
    if (now < next_wifi_try_ms) return;
    Serial.println("Wi-Fi connecting...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    next_wifi_try_ms = now + wifi_backoff_ms;
    wifi_backoff_ms = min(wifi_backoff_ms * 2, BACKOFF_MAX_MS);
}

void poll_mqtt(uint32_t now) {
    if (mqtt.connected()) {
        mqtt.loop();
        return;
    }
    if (mqtt_down_since_ms == 0) mqtt_down_since_ms = now ? now : 1;
    // Wait until poll_wifi() has recorded the IP: Wi-Fi can come up between the two
    // calls, and the retained status would then carry an empty "ip" (seen 02/12).
    if (WiFi.status() != WL_CONNECTED || g.ip.isEmpty() || now < next_mqtt_try_ms) return;
    if (mqtt.connect(CLIENT_ID, nullptr, nullptr, T_STATUS, 1, true, "{\"online\":false}")) {
        Serial.printf("MQTT connected to %s:%d\n", MQTT_HOST, MQTT_PORT);
        mqtt_backoff_ms = BACKOFF_MIN_MS;
        mqtt_down_since_ms = 0;
        for (const char* t : {T_CMD_A, T_CMD_B, T_CONFIG, T_OTA}) mqtt.subscribe(t, 1);
        publish_status();
        last_telemetry_ms = 0;  // report right away
    } else {
        Serial.printf("MQTT connect failed (state %d)\n", mqtt.state());
        next_mqtt_try_ms = now + mqtt_backoff_ms;
        mqtt_backoff_ms = min(mqtt_backoff_ms * 2, BACKOFF_MAX_MS);
    }
}

}  // namespace

void net_begin() {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);          // keep the radio awake so ESP-NOW frames are not missed
    WiFi.setAutoReconnect(false);  // reconnects are paced by poll_wifi()
    mqtt.setServer(MQTT_HOST, MQTT_PORT);
    mqtt.setBufferSize(1024);
    mqtt.setCallback(on_message);
}

void net_poll(uint32_t now_ms) {
    poll_wifi(now_ms);
    poll_mqtt(now_ms);
    if (mqtt.connected() && (last_telemetry_ms == 0 || now_ms - last_telemetry_ms >= g.report_interval_s * 1000u)) {
        last_telemetry_ms = now_ms;
        g.a.rssi = static_cast<int8_t>(WiFi.RSSI());
        char body[512];
        if (gm::build_node_a_telemetry(g.a, epoch_ms(), body, sizeof body) > 0) net_publish(T_TELEMETRY, body);
    }
}

bool net_publish(const char* topic, const char* payload, bool retained) {
    return mqtt.connected() && mqtt.publish(topic, payload, retained);
}

bool net_online() {
    return mqtt.connected();
}

uint32_t net_offline_ms(uint32_t now_ms) {
    return mqtt_down_since_ms == 0 ? 0 : now_ms - mqtt_down_since_ms;
}

uint64_t epoch_ms() {
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    if (tv.tv_sec < 1700000000) return 0;  // NTP not synced yet
    return static_cast<uint64_t>(tv.tv_sec) * 1000ULL + tv.tv_usec / 1000;
}

int local_hour() {
    if (epoch_ms() == 0) return -1;
    time_t t = time(nullptr);
    struct tm lt;
    localtime_r(&t, &lt);
    return lt.tm_hour;
}
