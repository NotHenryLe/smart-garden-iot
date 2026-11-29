#include "espnow_link.h"

#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#include "secrets.h"

namespace {

enum class State { IDLE, PROBING, LINKED };

constexpr uint8_t BROADCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
constexpr uint32_t PROBE_WAIT_MS = 200;
constexpr uint32_t RETRY_PAIR_MS = 5000;
constexpr int MAX_SEND_FAILS = 10;
constexpr int MAX_CANDIDATES = 16;

struct RxFrame {
    uint8_t mac[6];
    uint8_t len;
    uint8_t data[gp::MAX_FRAME];
};

QueueHandle_t rx_queue;
Preferences prefs;
State state = State::IDLE;
uint8_t peer[6];
uint8_t channel = 1;
uint8_t candidates[MAX_CANDIDATES];
int n_candidates = 0;
int cand_idx = 0;
uint32_t probe_sent_ms = 0;
uint32_t next_pair_ms = 0;
uint16_t data_seq = 0;  // telemetry + motion frames (Node A measures loss on these)
uint16_t ctrl_seq = 0;  // HELLO and ACK frames
volatile int send_fails = 0;
uint8_t (*handler)(const gp::CommandPayload&) = nullptr;
bool has_last_cmd = false;
uint16_t last_cmd_id = 0;
uint8_t last_result = 0;

void on_recv(const uint8_t* mac, const uint8_t* data, int len) {
    if (len <= 0 || len > static_cast<int>(gp::MAX_FRAME)) return;
    RxFrame f;
    memcpy(f.mac, mac, 6);
    f.len = static_cast<uint8_t>(len);
    memcpy(f.data, data, len);
    xQueueSend(rx_queue, &f, 0);
}

void on_sent(const uint8_t* mac, esp_now_send_status_t status) {
    if (memcmp(mac, BROADCAST, 6) == 0) return;
    if (status == ESP_NOW_SEND_SUCCESS) send_fails = 0;
    else send_fails++;
}

bool add_peer(const uint8_t* mac) {
    if (esp_now_is_peer_exist(mac)) return true;
    esp_now_peer_info_t p{};
    memcpy(p.peer_addr, mac, 6);
    p.channel = 0;  // current channel
    p.encrypt = false;
    p.ifidx = WIFI_IF_STA;
    return esp_now_add_peer(&p) == ESP_OK;
}

void send_frame(const uint8_t* mac, gp::MsgType t, uint16_t seq, const void* payload, size_t len) {
    uint8_t buf[gp::MAX_FRAME];
    const size_t n = gp::encode(t, seq, payload, len, buf, sizeof buf);
    if (n > 0) esp_now_send(mac, buf, n);
}

void set_channel(uint8_t ch) {
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous(false);
}

void add_candidate(uint8_t ch) {
    if (ch < 1 || ch > 13 || n_candidates >= MAX_CANDIDATES) return;
    for (int i = 0; i < n_candidates; i++) {
        if (candidates[i] == ch) return;
    }
    candidates[n_candidates++] = ch;
}

// Channel order: last known, the router's (from a scan), then every channel.
void start_pairing() {
    n_candidates = 0;
    cand_idx = 0;
    add_candidate(prefs.getUChar("channel", 0));
    const int found = WiFi.scanNetworks();
    for (int i = 0; i < found; i++) {
        if (WiFi.SSID(i) == WIFI_SSID) add_candidate(static_cast<uint8_t>(WiFi.channel(i)));
    }
    WiFi.scanDelete();
    for (uint8_t ch = 1; ch <= 13; ch++) add_candidate(ch);
    state = State::PROBING;
    probe_sent_ms = 0;
    Serial.printf("ESP-NOW pairing, first channel %u\n", candidates[0]);
}

void probe_next(uint32_t now_ms) {
    if (cand_idx >= n_candidates) {
        state = State::IDLE;
        next_pair_ms = now_ms + RETRY_PAIR_MS;
        Serial.println("ESP-NOW: Node A not found, retrying");
        return;
    }
    channel = candidates[cand_idx++];
    set_channel(channel);
    const gp::HelloPayload hello{static_cast<uint8_t>(gp::Role::NODE_B), channel};
    send_frame(BROADCAST, gp::MsgType::HELLO, ctrl_seq++, &hello, sizeof hello);
    probe_sent_ms = now_ms;
}

void on_hello_ack(const uint8_t* mac) {
    if (state == State::LINKED) return;
    memcpy(peer, mac, 6);
    add_peer(peer);
    send_fails = 0;
    state = State::LINKED;
    prefs.putUChar("channel", channel);
    Serial.printf("ESP-NOW linked to %02X:%02X:%02X:%02X:%02X:%02X on channel %u\n", mac[0], mac[1], mac[2], mac[3],
                  mac[4], mac[5], channel);
}

void on_command(const uint8_t* mac, const gp::Frame& f) {
    if (state != State::LINKED || memcmp(mac, peer, 6) != 0) return;
    gp::CommandPayload cmd;
    memcpy(&cmd, f.payload, sizeof cmd);
    if (!(has_last_cmd && cmd.cmd_id == last_cmd_id)) {  // a retry re-ACKs without executing again
        last_result = handler ? handler(cmd) : static_cast<uint8_t>(gp::AckResult::BAD_OP);
        last_cmd_id = cmd.cmd_id;
        has_last_cmd = true;
    }
    const gp::AckPayload ack{cmd.cmd_id, last_result};
    send_frame(peer, gp::MsgType::ACK, ctrl_seq++, &ack, sizeof ack);
}

}  // namespace

void link_begin() {
    rx_queue = xQueueCreate(8, sizeof(RxFrame));
    prefs.begin("espnow", false);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    if (esp_now_init() != ESP_OK) {
        Serial.println("ESP-NOW init failed");
        return;
    }
    esp_now_register_recv_cb(on_recv);
    esp_now_register_send_cb(on_sent);
    add_peer(BROADCAST);
    next_pair_ms = 0;
}

void link_poll(uint32_t now_ms) {
    RxFrame rx;
    while (xQueueReceive(rx_queue, &rx, 0) == pdTRUE) {
        gp::Frame f;
        if (gp::decode(rx.data, rx.len, f) != gp::DecodeError::OK) continue;
        if (f.type == gp::MsgType::HELLO_ACK) on_hello_ack(rx.mac);
        else if (f.type == gp::MsgType::COMMAND) on_command(rx.mac, f);
    }
    switch (state) {
        case State::IDLE:
            if (now_ms >= next_pair_ms) start_pairing();
            break;
        case State::PROBING:
            if (probe_sent_ms == 0 || now_ms - probe_sent_ms >= PROBE_WAIT_MS) probe_next(now_ms);
            break;
        case State::LINKED:
            if (send_fails >= MAX_SEND_FAILS) {
                Serial.println("ESP-NOW: Node A unreachable, re-pairing");
                state = State::IDLE;
                next_pair_ms = now_ms;
            }
            break;
    }
}

bool link_up() {
    return state == State::LINKED;
}

uint8_t link_channel() {
    return channel;
}

void link_send_telemetry(const gp::TelemetryPayload& p) {
    if (state == State::LINKED) send_frame(peer, gp::MsgType::TELEMETRY, data_seq++, &p, sizeof p);
}

void link_send_motion(const gp::TelemetryPayload& p) {
    if (state == State::LINKED) send_frame(peer, gp::MsgType::MOTION_EVENT, data_seq++, &p, sizeof p);
}

void set_command_handler(uint8_t (*fn)(const gp::CommandPayload&)) {
    handler = fn;
}
