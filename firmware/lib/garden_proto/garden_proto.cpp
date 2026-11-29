#include "garden_proto.h"

#include <string.h>

namespace gp {

namespace {

constexpr uint16_t RESTART_GAP = 1000;

// Expected payload size per message type; 0 means "unknown type".
size_t expected_payload_len(uint8_t type) {
    switch (static_cast<MsgType>(type)) {
        case MsgType::HELLO:
        case MsgType::HELLO_ACK:
            return sizeof(HelloPayload);
        case MsgType::TELEMETRY:
        case MsgType::MOTION_EVENT:
            return sizeof(TelemetryPayload);
        case MsgType::COMMAND:
            return sizeof(CommandPayload);
        case MsgType::ACK:
            return sizeof(AckPayload);
    }
    return 0;
}

}  // namespace

uint16_t crc16_ccitt(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021) : static_cast<uint16_t>(crc << 1);
        }
    }
    return crc;
}

size_t encode(MsgType t, uint16_t seq, const void* payload, size_t plen, uint8_t* out, size_t cap) {
    const size_t total = HEADER_LEN + plen + CRC_LEN;
    if (total > cap || total > MAX_FRAME) return 0;
    out[0] = MAGIC;
    out[1] = VERSION;
    out[2] = static_cast<uint8_t>(t);
    out[3] = static_cast<uint8_t>(seq & 0xFF);
    out[4] = static_cast<uint8_t>(seq >> 8);
    if (plen > 0) memcpy(out + HEADER_LEN, payload, plen);
    const uint16_t crc = crc16_ccitt(out, HEADER_LEN + plen);
    out[HEADER_LEN + plen] = static_cast<uint8_t>(crc & 0xFF);
    out[HEADER_LEN + plen + 1] = static_cast<uint8_t>(crc >> 8);
    return total;
}

DecodeError decode(const uint8_t* buf, size_t len, Frame& out) {
    if (len < HEADER_LEN + CRC_LEN) return DecodeError::TOO_SHORT;
    if (buf[0] != MAGIC) return DecodeError::BAD_MAGIC;
    if (buf[1] != VERSION) return DecodeError::BAD_VERSION;
    const uint16_t crc = static_cast<uint16_t>(buf[len - 2] | (buf[len - 1] << 8));
    if (crc != crc16_ccitt(buf, len - CRC_LEN)) return DecodeError::BAD_CRC;
    const size_t plen = len - HEADER_LEN - CRC_LEN;
    const size_t expected = expected_payload_len(buf[2]);
    if (expected == 0 || plen != expected) return DecodeError::BAD_LENGTH;
    out.type = static_cast<MsgType>(buf[2]);
    out.seq = static_cast<uint16_t>(buf[3] | (buf[4] << 8));
    out.payload = buf + HEADER_LEN;
    out.payload_len = plen;
    return DecodeError::OK;
}

void SeqTracker::observe(uint16_t seq) {
    if (has_last_) {
        const uint16_t d = static_cast<uint16_t>(seq - last_);
        if (d == 0) return;  // duplicate
        if (d < RESTART_GAP) lost_ += d - 1u;
        // else: sender restarted; count nothing as lost
    }
    has_last_ = true;
    last_ = seq;
    received_++;
}

float SeqTracker::loss_pct() const {
    const uint32_t total = received_ + lost_;
    return total == 0 ? 0.0f : 100.0f * static_cast<float>(lost_) / static_cast<float>(total);
}

void SeqTracker::reset() {
    has_last_ = false;
    last_ = 0;
    received_ = 0;
    lost_ = 0;
}

}  // namespace gp
