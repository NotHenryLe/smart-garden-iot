// ESP-NOW frame protocol between Node B and Node A (both YoloUNO since 01/12).
// Frame: magic(1) version(1) type(1) seq(2, LE) payload(n) crc16(2, LE).
// Pure C++ (no Arduino), unit-tested in the native environment.
// Version 2 added the flame sensor and MQ-135 fields to TelemetryPayload;
// both nodes must run the same version (a mismatch decodes as BAD_VERSION).
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace gp {

constexpr uint8_t MAGIC = 0x5A;
constexpr uint8_t VERSION = 2;
constexpr size_t MAX_FRAME = 250;  // ESP-NOW payload limit
constexpr size_t HEADER_LEN = 5;
constexpr size_t CRC_LEN = 2;

enum class MsgType : uint8_t {
    HELLO = 1,         // Node B -> broadcast, HelloPayload
    HELLO_ACK = 2,     // Node A -> Node B, HelloPayload
    TELEMETRY = 3,     // Node B -> Node A, TelemetryPayload
    MOTION_EVENT = 4,  // Node B -> Node A, TelemetryPayload snapshot taken at the event
    COMMAND = 5,       // Node A -> Node B, CommandPayload
    ACK = 6,           // Node B -> Node A, AckPayload
};

enum class Role : uint8_t { NODE_A = 1, NODE_B = 2 };
enum class Op : uint8_t { SET_SHADE = 1, BUZZ = 2 };
enum class AckResult : uint8_t { OK = 0, BAD_OP = 1, BAD_ARG = 2 };

#pragma pack(push, 1)
struct HelloPayload {
    uint8_t role;
    uint8_t channel;
};
struct TelemetryPayload {
    uint16_t tank_mm;
    uint8_t tank_valid;
    uint8_t motion;
    uint16_t motion_count;
    uint8_t shade_deg;
    uint32_t uptime_s;
    // v2: safety sensors
    uint16_t flame_raw;    // flame sensor ADC 0..4095; lower = more infrared
    uint8_t flame;         // 1 = flame detected (Node B applies the hysteresis)
    uint16_t air_mv;       // MQ-135 output in millivolts
    uint16_t air_base_mv;  // clean-air baseline; 0 while still being learned
};
struct CommandPayload {
    uint16_t cmd_id;
    uint8_t op;
    int16_t arg;
};
struct AckPayload {
    uint16_t cmd_id;
    uint8_t result;
};
#pragma pack(pop)

static_assert(sizeof(HelloPayload) == 2, "HelloPayload size");
static_assert(sizeof(TelemetryPayload) == 18, "TelemetryPayload size");
static_assert(sizeof(CommandPayload) == 5, "CommandPayload size");
static_assert(sizeof(AckPayload) == 3, "AckPayload size");

// CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no final xor.
uint16_t crc16_ccitt(const uint8_t* data, size_t len);

// Builds a frame into `out`. Returns its length, or 0 if `cap` is too small.
size_t encode(MsgType t, uint16_t seq, const void* payload, size_t plen, uint8_t* out, size_t cap);

// BAD_LENGTH also covers unknown message types (no expected payload size).
enum class DecodeError { OK, TOO_SHORT, BAD_MAGIC, BAD_VERSION, BAD_CRC, BAD_LENGTH };

struct Frame {
    MsgType type;
    uint16_t seq;
    const uint8_t* payload;  // points into the decoded buffer; copy with memcpy
    size_t payload_len;
};

DecodeError decode(const uint8_t* buf, size_t len, Frame& out);

// Counts received and lost frames from their sequence numbers.
// A forward jump of 1..999 is normal (gaps are losses); a duplicate is ignored;
// anything else is treated as the sender restarting, not as loss.
class SeqTracker {
public:
    void observe(uint16_t seq);
    uint32_t received() const { return received_; }
    uint32_t lost() const { return lost_; }
    float loss_pct() const;
    void reset();

private:
    bool has_last_ = false;
    uint16_t last_ = 0;
    uint32_t received_ = 0;
    uint32_t lost_ = 0;
};

}  // namespace gp
