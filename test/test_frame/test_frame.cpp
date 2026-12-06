#include <string.h>
#include <unity.h>

#include "CecFrame.h"
#include "CecOpcodes.h"

using namespace cec;

void setUp() {}
void tearDown() {}

void test_poll_round_trip() {
    CecFrame in;
    TEST_ASSERT_TRUE(cecBuildFrame(&in, LA_PLAYBACK_1, LA_TV, nullptr, 0));

    uint8_t bits[CEC_MAX_BITS];
    const size_t n = cecEncodeBits(in, bits, sizeof(bits));
    TEST_ASSERT_EQUAL_UINT32(10, n);  // one header block

    CecFrame out;
    TEST_ASSERT_TRUE(cecDecodeBits(bits, n, &out));
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_1, out.initiator);
    TEST_ASSERT_EQUAL_UINT8(LA_TV, out.destination);
    TEST_ASSERT_TRUE(out.isPoll());
}

void test_opcode_round_trip_with_operands() {
    const uint8_t payload[] = {OP_REPORT_PHYSICAL_ADDRESS, 0x10, 0x00, DEVICE_TYPE_PLAYBACK};
    CecFrame in;
    TEST_ASSERT_TRUE(cecBuildFrame(&in, LA_PLAYBACK_1, LA_BROADCAST, payload, sizeof(payload)));

    uint8_t bits[CEC_MAX_BITS];
    const size_t n = cecEncodeBits(in, bits, sizeof(bits));
    TEST_ASSERT_EQUAL_UINT32(5 * 10, n);

    CecFrame out;
    TEST_ASSERT_TRUE(cecDecodeBits(bits, n, &out));
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_1, out.initiator);
    TEST_ASSERT_EQUAL_UINT8(LA_BROADCAST, out.destination);
    TEST_ASSERT_TRUE(out.isBroadcast());
    TEST_ASSERT_EQUAL_UINT8(OP_REPORT_PHYSICAL_ADDRESS, out.opcode());
    TEST_ASSERT_EQUAL_UINT8(3, out.operandCount());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&payload[1], out.operands(), 3);
}

void test_max_length_round_trip() {
    uint8_t payload[CEC_MAX_PAYLOAD];
    for (size_t i = 0; i < CEC_MAX_PAYLOAD; ++i) {
        payload[i] = static_cast<uint8_t>(0x10 + i);
    }
    CecFrame in;
    TEST_ASSERT_TRUE(cecBuildFrame(&in, 0xE, 0x3, payload, CEC_MAX_PAYLOAD));

    uint8_t bits[CEC_MAX_BITS];
    const size_t n = cecEncodeBits(in, bits, sizeof(bits));
    TEST_ASSERT_EQUAL_UINT32(CEC_MAX_BITS, n);

    CecFrame out;
    TEST_ASSERT_TRUE(cecDecodeBits(bits, n, &out));
    TEST_ASSERT_EQUAL_UINT8(CEC_MAX_PAYLOAD, out.length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(payload, out.payload, CEC_MAX_PAYLOAD);
}

void test_build_rejects_bad_input() {
    CecFrame f;
    uint8_t payload[CEC_MAX_PAYLOAD + 1] = {};
    TEST_ASSERT_FALSE(cecBuildFrame(&f, 0x10, 0, nullptr, 0));  // initiator > 0xF
    TEST_ASSERT_FALSE(cecBuildFrame(&f, 0, 0x10, nullptr, 0));  // destination > 0xF
    TEST_ASSERT_FALSE(cecBuildFrame(&f, 0, 0, payload, CEC_MAX_PAYLOAD + 1));
    TEST_ASSERT_FALSE(cecBuildFrame(&f, 0, 0, nullptr, 1));
    TEST_ASSERT_TRUE(cecBuildFrame(&f, 0, 0, nullptr, 0));
}

void test_encode_respects_capacity() {
    CecFrame f;
    const uint8_t payload[] = {OP_STANDBY};
    TEST_ASSERT_TRUE(cecBuildFrame(&f, 0, LA_TV, payload, 1));
    uint8_t small[19];
    TEST_ASSERT_EQUAL_UINT32(0, cecEncodeBits(f, small, sizeof(small)));
    uint8_t big[20];
    TEST_ASSERT_EQUAL_UINT32(20, cecEncodeBits(f, big, sizeof(big)));
}

void test_decode_rejects_malformed_eom() {
    CecFrame f;
    const uint8_t payload[] = {OP_STANDBY};
    TEST_ASSERT_TRUE(cecBuildFrame(&f, 0x4, LA_TV, payload, 1));
    uint8_t bits[CEC_MAX_BITS];
    const size_t n = cecEncodeBits(f, bits, sizeof(bits));

    // Clear the EOM on the last block: no terminating block.
    uint8_t broken[CEC_MAX_BITS];
    memcpy(broken, bits, n);
    broken[n - 2] = 0;
    CecFrame out;
    TEST_ASSERT_FALSE(cecDecodeBits(broken, n, &out));

    // Set EOM early on the header block.
    memcpy(broken, bits, n);
    broken[8] = 1;
    TEST_ASSERT_FALSE(cecDecodeBits(broken, n, &out));
}

void test_decode_rejects_bad_lengths() {
    uint8_t bits[CEC_MAX_BITS] = {};
    CecFrame out;
    TEST_ASSERT_FALSE(cecDecodeBits(bits, 0, &out));
    TEST_ASSERT_FALSE(cecDecodeBits(bits, 15, &out));
    TEST_ASSERT_FALSE(cecDecodeBits(bits, CEC_MAX_BITS + 10, &out));
}

void test_ack_direct_vs_broadcast() {
    // Directed: low = ACK, high = NACK.
    TEST_ASSERT_TRUE(cecIsAcked(LA_TV, 0));
    TEST_ASSERT_FALSE(cecIsAcked(LA_TV, 1));
    // Broadcast: high = accepted, low = rejected.
    TEST_ASSERT_TRUE(cecIsAcked(LA_BROADCAST, 1));
    TEST_ASSERT_FALSE(cecIsAcked(LA_BROADCAST, 0));
}

void test_opcode_names() {
    TEST_ASSERT_EQUAL_STRING("STANDBY", cecOpcodeName(OP_STANDBY));
    TEST_ASSERT_EQUAL_STRING("REPORT_POWER_STATUS", cecOpcodeName(OP_REPORT_POWER_STATUS));
    TEST_ASSERT_EQUAL_STRING("UNKNOWN", cecOpcodeName(0x77));

    CecFrame poll;
    cecBuildFrame(&poll, 0, 0, nullptr, 0);
    TEST_ASSERT_EQUAL_STRING("POLL", poll.opcodeName());
}

void test_hex_helpers() {
    uint8_t out[4];
    size_t len = 0;
    TEST_ASSERT_TRUE(cecHexToBytes("8f", out, sizeof(out), &len));
    TEST_ASSERT_EQUAL_UINT32(1, len);
    TEST_ASSERT_EQUAL_UINT8(0x8F, out[0]);

    TEST_ASSERT_TRUE(cecHexToBytes("0A1bFF", out, sizeof(out), &len));
    TEST_ASSERT_EQUAL_UINT32(3, len);
    const uint8_t expected[] = {0x0A, 0x1B, 0xFF};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, out, 3);

    TEST_ASSERT_FALSE(cecHexToBytes("8", out, sizeof(out), &len));    // odd length
    TEST_ASSERT_FALSE(cecHexToBytes("zz", out, sizeof(out), &len));   // bad char
    TEST_ASSERT_FALSE(cecHexToBytes("0102030405", out, sizeof(out), &len));  // overflow

    char text[9];
    const uint8_t bytes[] = {0x04, 0xAB};
    cecBytesToHex(bytes, sizeof(bytes), text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("04ab", text);

    char tiny[3];
    cecBytesToHex(bytes, sizeof(bytes), tiny, sizeof(tiny));
    TEST_ASSERT_EQUAL_STRING("04", tiny);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_poll_round_trip);
    RUN_TEST(test_opcode_round_trip_with_operands);
    RUN_TEST(test_max_length_round_trip);
    RUN_TEST(test_build_rejects_bad_input);
    RUN_TEST(test_encode_respects_capacity);
    RUN_TEST(test_decode_rejects_malformed_eom);
    RUN_TEST(test_decode_rejects_bad_lengths);
    RUN_TEST(test_ack_direct_vs_broadcast);
    RUN_TEST(test_opcode_names);
    RUN_TEST(test_hex_helpers);
    return UNITY_END();
}
