#include "espnow_hub.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>

#include "garden_proto.h"
#include "net.h"
#include "state.h"

namespace {

constexpr uint32_t RETRY_MS = 300;
constexpr uint8_t MAX_RETRIES = 3;
constexpr int MAX_PENDING = 4;

struct RxFrame {
    uint8_t mac[6];
    uint8_t len;
    uint8_t data[gp::MAX_FRAME];
};

struct Pending {
    bool used;
    uint32_t mqtt_id;
    gp::CommandPayload cmd;
    uint8_t retries;
    uint32_t sent_ms;
};

QueueHandle_t rx_queue;
uint8_t node_b[6];
bool node_b_known = false;
uint16_t ctrl_seq = 0;
gp::SeqTracker tracker;
Pending pending[MAX_PENDING];
int published_online = -1;  // last retained garden/node-b/status value (-1 = none yet)

void on_recv(const uint8_t* mac, const uint8_t* data, int len) {
    if (len <= 0 || len > static_cast<int>(gp::MAX_FRAME)) return;
    RxFrame f;
    memcpy(f.mac, mac, 6);
    f.len = static_cast<uint8_t>(len);
    memcpy(f.data, data, len);
    xQueueSend(rx_queue, &f, 0);
}

void learn_peer(const uint8_t* mac) {
    if (node_b_known && memcmp(mac, node_b, 6) == 0) return;
    if (node_b_known) esp_now_del_peer(node_b);
    memcpy(node_b, mac, 6);
    esp_now_peer_info_t p{};
    memcpy(p.peer_addr, mac, 6);
    p.channel = 0;
    p.encrypt = false;
    p.ifidx = WIFI_IF_STA;
    node_b_known = esp_now_add_peer(&p) == ESP_OK;
    Serial.printf("ESP-NOW: Node B %02X:%02X:%02X:%02X:%02X:%02X\n", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

void send_frame(gp::MsgType t, uint16_t seq, const void* payload, size_t len) {
    uint8_t buf[gp::MAX_FRAME];
    const size_t n = gp::encode(t, seq, payload, len, buf, sizeof buf);
    if (n > 0 && node_b_known) esp_now_send(node_b, buf, n);
}

void publish_node_b() {
    char body[384];
    if (gm::build_node_b_telemetry(g.b, epoch_ms(), body, sizeof body) > 0) {
        net_publish("garden/node-b/telemetry", body);
    }
}

void on_data(const gp::Frame& f, uint32_t now_ms, bool motion_event) {
    gp::TelemetryPayload p;
    memcpy(&p, f.payload, sizeof p);
    tracker.observe(f.seq);
    g.b.tank_mm = p.tank_mm;
    g.b.tank_valid = p.tank_valid != 0;
    g.b.tank_pct = g.b.tank_valid ? gl::tank_percent(p.tank_mm, cfg::TANK_EMPTY_MM, cfg::TANK_FULL_MM) : -1;
    g.b.motion = p.motion != 0 || motion_event;
    g.b.motion_count = p.motion_count;
    g.b.shade = p.shade_deg;
    g.b.loss_pct = tracker.loss_pct();
    g.b.rx = tracker.received();
    g.b.lost = tracker.lost();
    const bool flame_was = g.b.flame;
    g.b.flame = p.flame != 0;
    g.b.flame_raw = p.flame_raw;
    g.b.air_mv = p.air_mv;
    g.b.air_valid = p.air_base_mv > 0;
    g.b.air_ratio = gl::air_ratio(p.air_mv, p.air_base_mv);
    sim_apply_node_b();
    g.nodeb_last_ms = now_ms;
    g.nodeb_seen = true;
    if (motion_event) net_publish("garden/node-b/event", "{\"type\":\"motion\"}");
    if (g.b.flame && !flame_was) net_publish("garden/node-b/event", "{\"type\":\"flame\"}");
    publish_node_b();
}

const char* ack_error(uint8_t result) {
    switch (static_cast<gp::AckResult>(result)) {
        case gp::AckResult::OK: return nullptr;
        case gp::AckResult::BAD_ARG: return "bad_params";
        case gp::AckResult::BAD_OP: return "bad_method";
    }
    return "failed";
}

void reply(uint32_t mqtt_id, bool ok, const char* error) {
    char body[96];
    gm::build_cmd_response(mqtt_id, ok, error, body, sizeof body);
    net_publish("garden/node-b/cmd/resp", body);
}

void on_ack(const gp::Frame& f) {
    gp::AckPayload a;
    memcpy(&a, f.payload, sizeof a);
    for (auto& p : pending) {
        if (p.used && p.cmd.cmd_id == a.cmd_id) {
            p.used = false;
            reply(p.mqtt_id, a.result == static_cast<uint8_t>(gp::AckResult::OK), ack_error(a.result));
        }
    }
}

void retry_pending(uint32_t now_ms) {
    for (auto& p : pending) {
        if (!p.used || now_ms - p.sent_ms < RETRY_MS) continue;
        if (p.retries >= MAX_RETRIES) {
            p.used = false;
            reply(p.mqtt_id, false, "node_b_unreachable");
            continue;
        }
        p.retries++;
        p.sent_ms = now_ms;
        send_frame(gp::MsgType::COMMAND, ctrl_seq++, &p.cmd, sizeof p.cmd);
    }
}

void publish_link_state(uint32_t now_ms) {
    const int online = g.nodeb_seen && nodeb_age_ms(now_ms) <= cfg::NODE_B_STALE_MS ? 1 : 0;
    if (online == published_online || !net_online()) return;
    if (net_publish("garden/node-b/status", online ? "{\"online\":true}" : "{\"online\":false}", true)) {
        published_online = online;
    }
}

}  // namespace

void hub_begin() {
    rx_queue = xQueueCreate(16, sizeof(RxFrame));
    if (esp_now_init() != ESP_OK) {
        Serial.println("ESP-NOW init failed");
        return;
    }
    esp_now_register_recv_cb(on_recv);
}

void hub_poll(uint32_t now_ms) {
    RxFrame rx;
    while (xQueueReceive(rx_queue, &rx, 0) == pdTRUE) {
        gp::Frame f;
        if (gp::decode(rx.data, rx.len, f) != gp::DecodeError::OK) continue;
        switch (f.type) {
            case gp::MsgType::HELLO: {
                learn_peer(rx.mac);
                const gp::HelloPayload ack{static_cast<uint8_t>(gp::Role::NODE_A), static_cast<uint8_t>(WiFi.channel())};
                send_frame(gp::MsgType::HELLO_ACK, ctrl_seq++, &ack, sizeof ack);
                break;
            }
            case gp::MsgType::TELEMETRY:
                learn_peer(rx.mac);
                on_data(f, now_ms, false);
                break;
            case gp::MsgType::MOTION_EVENT:
                learn_peer(rx.mac);
                on_data(f, now_ms, true);
                break;
            case gp::MsgType::ACK:
                on_ack(f);
                break;
            default:
                break;
        }
    }
    retry_pending(now_ms);
    publish_link_state(now_ms);
}

bool hub_send_command(uint32_t mqtt_id, uint8_t op, int16_t arg) {
    if (!node_b_known) return false;
    for (auto& p : pending) {
        if (p.used) continue;
        p = {true, mqtt_id, {static_cast<uint16_t>(mqtt_id & 0xFFFF), op, arg}, 0, millis()};
        send_frame(gp::MsgType::COMMAND, ctrl_seq++, &p.cmd, sizeof p.cmd);
        return true;
    }
    return false;
}
