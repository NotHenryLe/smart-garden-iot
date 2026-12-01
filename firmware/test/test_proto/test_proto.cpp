#include <string.h>
#include <unity.h>

#include "garden_proto.h"

#define ASSERT_DECODE(expected, actual) TEST_ASSERT_EQUAL_INT((int)(expected), (int)(actual))

void setUp() {}
void tearDown() {}

static gp::TelemetryPayload sample_telemetry() {
    // tank_mm, tank_valid, motion, motion_count, shade_deg, uptime_s,
    // flame_raw, flame, air_mv, air_base_mv
    return gp::TelemetryPayload{842, 1, 1, 7, 90, 3600, 1234, 1, 96, 45};
}

static size_t make_telemetry(uint8_t* buf, uint16_t seq = 513) {
    gp::TelemetryPayload p = sample_telemetry();
    return gp::encode(gp::MsgType::TELEMETRY, seq, &p, sizeof p, buf, gp::MAX_FRAME);
}

void test_crc_known_vector() {
    TEST_ASSERT_EQUAL_HEX16(0x29B1, gp::crc16_ccitt((const uint8_t*)"123456789", 9));
}

void test_roundtrip_telemetry() {
    gp::TelemetryPayload p = sample_telemetry();
    uint8_t buf[gp::MAX_FRAME];
    gp::Frame f;
    size_t n = gp::encode(gp::MsgType::TELEMETRY, 513, &p, sizeof p, buf, sizeof buf);
    TEST_ASSERT_EQUAL(7 + sizeof p, n);
    ASSERT_DECODE(gp::DecodeError::OK, gp::decode(buf, n, f));
    TEST_ASSERT_EQUAL_INT((int)gp::MsgType::TELEMETRY, (int)f.type);
    TEST_ASSERT_EQUAL(513, f.seq);
    TEST_ASSERT_EQUAL(sizeof p, f.payload_len);
    gp::TelemetryPayload out;
    memcpy(&out, f.payload, sizeof out);
    TEST_ASSERT_EQUAL(842, out.tank_mm);
    TEST_ASSERT_EQUAL(7, out.motion_count);
    TEST_ASSERT_EQUAL(3600, out.uptime_s);
}

// v2 (01/12): Node B on a YoloUNO also reports the flame sensor and the MQ-135.
void test_telemetry_v2_carries_safety_sensors() {
    TEST_ASSERT_EQUAL(2, gp::VERSION);
    TEST_ASSERT_EQUAL(18, sizeof(gp::TelemetryPayload));
    gp::TelemetryPayload p = sample_telemetry();
    uint8_t buf[gp::MAX_FRAME];
    gp::Frame f;
    size_t n = gp::encode(gp::MsgType::TELEMETRY, 1, &p, sizeof p, buf, sizeof buf);
    ASSERT_DECODE(gp::DecodeError::OK, gp::decode(buf, n, f));
    gp::TelemetryPayload out;
    memcpy(&out, f.payload, sizeof out);
    TEST_ASSERT_EQUAL(1234, out.flame_raw);
    TEST_ASSERT_EQUAL(1, out.flame);
    TEST_ASSERT_EQUAL(96, out.air_mv);
    TEST_ASSERT_EQUAL(45, out.air_base_mv);
}

// A node still running v1 firmware must be rejected, not misread.
void test_v1_frame_rejected() {
    uint8_t buf[gp::MAX_FRAME];
    gp::Frame f;
    size_t n = make_telemetry(buf);
    buf[1] = 1;
    ASSERT_DECODE(gp::DecodeError::BAD_VERSION, gp::decode(buf, n, f));
}

void test_roundtrip_command() {
    gp::CommandPayload c{4242, 1, -1};
    uint8_t buf[gp::MAX_FRAME];
    gp::Frame f;
    size_t n = gp::encode(gp::MsgType::COMMAND, 9, &c, sizeof c, buf, sizeof buf);
    ASSERT_DECODE(gp::DecodeError::OK, gp::decode(buf, n, f));
    gp::CommandPayload out;
    memcpy(&out, f.payload, sizeof out);
    TEST_ASSERT_EQUAL(4242, out.cmd_id);
    TEST_ASSERT_EQUAL(-1, out.arg);
}

void test_flipped_bit_is_bad_crc() {
    uint8_t buf[gp::MAX_FRAME];
    gp::Frame f;
    size_t n = make_telemetry(buf);
    buf[5] ^= 1;
    ASSERT_DECODE(gp::DecodeError::BAD_CRC, gp::decode(buf, n, f));
}

void test_wrong_magic_and_version() {
    uint8_t buf[gp::MAX_FRAME];
    gp::Frame f;
    size_t n = make_telemetry(buf);
    buf[0] = 0x00;
    ASSERT_DECODE(gp::DecodeError::BAD_MAGIC, gp::decode(buf, n, f));
    n = make_telemetry(buf);
    buf[1] = gp::VERSION + 1;
    ASSERT_DECODE(gp::DecodeError::BAD_VERSION, gp::decode(buf, n, f));
}

void test_truncated_frame_too_short() {
    uint8_t buf[gp::MAX_FRAME];
    gp::Frame f;
    make_telemetry(buf);
    ASSERT_DECODE(gp::DecodeError::TOO_SHORT, gp::decode(buf, 6, f));
}

void test_payload_size_mismatch() {
    gp::AckPayload a{1, 0};
    uint8_t buf[gp::MAX_FRAME];
    gp::Frame f;
    size_t n = gp::encode(gp::MsgType::TELEMETRY, 1, &a, sizeof a, buf, sizeof buf);
    ASSERT_DECODE(gp::DecodeError::BAD_LENGTH, gp::decode(buf, n, f));
}

void test_unknown_type_rejected() {
    gp::AckPayload a{1, 0};
    uint8_t buf[gp::MAX_FRAME];
    gp::Frame f;
    size_t n = gp::encode(static_cast<gp::MsgType>(99), 1, &a, sizeof a, buf, sizeof buf);
    ASSERT_DECODE(gp::DecodeError::BAD_LENGTH, gp::decode(buf, n, f));
}

void test_encode_refuses_small_buffer() {
    gp::TelemetryPayload p{};
    uint8_t buf[gp::MAX_FRAME];
    TEST_ASSERT_EQUAL(0, gp::encode(gp::MsgType::TELEMETRY, 1, &p, sizeof p, buf, 5));
}

static void observe_all(gp::SeqTracker& t, const uint16_t* seqs, size_t n) {
    for (size_t i = 0; i < n; i++) t.observe(seqs[i]);
}

void test_seq_gap_counts_loss() {
    gp::SeqTracker t;
    const uint16_t s[] = {1, 2, 5};
    observe_all(t, s, 3);
    TEST_ASSERT_EQUAL(3, t.received());
    TEST_ASSERT_EQUAL(2, t.lost());
    TEST_ASSERT_FLOAT_WITHIN(0.01, 40.0, t.loss_pct());
}

void test_seq_wraparound() {
    gp::SeqTracker t;
    const uint16_t s[] = {65534, 65535, 0, 1};
    observe_all(t, s, 4);
    TEST_ASSERT_EQUAL(4, t.received());
    TEST_ASSERT_EQUAL(0, t.lost());
}

void test_seq_reset_is_restart_not_loss() {
    gp::SeqTracker t;
    for (uint16_t s = 1; s <= 500; s++) t.observe(s);
    const uint16_t after[] = {0, 1, 2};
    observe_all(t, after, 3);
    TEST_ASSERT_EQUAL(503, t.received());
    TEST_ASSERT_EQUAL(0, t.lost());
}

void test_seq_duplicate_ignored() {
    gp::SeqTracker t;
    const uint16_t s[] = {7, 7, 8};
    observe_all(t, s, 3);
    TEST_ASSERT_EQUAL(2, t.received());
    TEST_ASSERT_EQUAL(0, t.lost());
}

void test_seq_empty_and_reset() {
    gp::SeqTracker t;
    TEST_ASSERT_FLOAT_WITHIN(0.01, 0.0, t.loss_pct());
    const uint16_t s[] = {1, 4};
    observe_all(t, s, 2);
    t.reset();
    TEST_ASSERT_EQUAL(0, t.received());
    TEST_ASSERT_EQUAL(0, t.lost());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_crc_known_vector);
    RUN_TEST(test_roundtrip_telemetry);
    RUN_TEST(test_telemetry_v2_carries_safety_sensors);
    RUN_TEST(test_v1_frame_rejected);
    RUN_TEST(test_roundtrip_command);
    RUN_TEST(test_flipped_bit_is_bad_crc);
    RUN_TEST(test_wrong_magic_and_version);
    RUN_TEST(test_truncated_frame_too_short);
    RUN_TEST(test_payload_size_mismatch);
    RUN_TEST(test_unknown_type_rejected);
    RUN_TEST(test_encode_refuses_small_buffer);
    RUN_TEST(test_seq_gap_counts_loss);
    RUN_TEST(test_seq_wraparound);
    RUN_TEST(test_seq_reset_is_restart_not_loss);
    RUN_TEST(test_seq_duplicate_ignored);
    RUN_TEST(test_seq_empty_and_reset);
    return UNITY_END();
}
