#include <string.h>
#include <unity.h>

#include "CecFrame.h"
#include "CecOpcodes.h"
#include "CecRxDecoder.h"
#include "CecTiming.h"

using namespace cec;

namespace {

// Plays a frame onto the decoder the way a real initiator drives the line.
// A follower that the decoder asks to ACK holds the line low for 1.5 ms.
struct Sim {
    CecRxDecoder dec;
    uint32_t t = 10000;
    int ackPulls = 0;
    bool done = false;
    CecFrame out;
};

void playFrame(Sim& s, uint8_t la, const CecFrame& f, bool txActive = false) {
    uint8_t bits[CEC_MAX_BITS];
    const size_t n = cecEncodeBits(f, bits, sizeof(bits));
    TEST_ASSERT_TRUE(n > 0);

    // Start bit: 3.7 ms low, then high until the next bit period.
    s.dec.onFall(s.t, la, txActive);
    s.t += START_LOW_NOM_US;
    s.dec.onRise(s.t, txActive);
    s.t += START_TOTAL_US - START_LOW_NOM_US;

    for (size_t pos = 0; pos < n; ++pos) {
        const bool drive = s.dec.onFall(s.t, la, txActive);
        if (drive) {
            s.ackPulls++;
        }
        uint32_t low;
        if (pos % 10 == 9) {
            // ACK bit: the initiator sends 1 (0.6 ms). A follower pulls it to 0.
            low = drive ? ACK_LOW_HOLD_US : ONE_LOW_NOM_US;
        } else {
            low = bits[pos] ? ONE_LOW_NOM_US : ZERO_LOW_NOM_US;
        }
        s.t += low;
        if (s.dec.onRise(s.t, txActive)) {
            s.done = true;
            s.out = s.dec.frame();
        }
        s.t += BIT_PERIOD_US - low;
    }
}

CecFrame make(uint8_t init, uint8_t dest, const uint8_t* payload, size_t len) {
    CecFrame f;
    TEST_ASSERT_TRUE(cecBuildFrame(&f, init, dest, payload, len));
    return f;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_poll_addressed_to_us_is_acked() {
    Sim s;
    playFrame(s, LA_PLAYBACK_1, make(LA_TV, LA_PLAYBACK_1, nullptr, 0));
    TEST_ASSERT_TRUE(s.done);
    TEST_ASSERT_EQUAL_INT(1, s.ackPulls);
    TEST_ASSERT_TRUE(s.out.isPoll());
    TEST_ASSERT_TRUE(s.out.ack);
    TEST_ASSERT_EQUAL_UINT8(LA_TV, s.out.initiator);
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_1, s.out.destination);
}

void test_directed_frame_with_payload_decodes_and_is_acked() {
    const uint8_t p[] = {OP_GIVE_OSD_NAME};
    Sim s;
    playFrame(s, LA_PLAYBACK_1, make(LA_TV, LA_PLAYBACK_1, p, 1));
    TEST_ASSERT_TRUE(s.done);
    // Two blocks (header + opcode), both addressed to us: ACK each one.
    TEST_ASSERT_EQUAL_INT(2, s.ackPulls);
    TEST_ASSERT_TRUE(s.out.ack);
    TEST_ASSERT_EQUAL_UINT8(1, s.out.length);
    TEST_ASSERT_EQUAL_UINT8(OP_GIVE_OSD_NAME, s.out.opcode());
}

void test_frame_for_other_device_is_not_acked() {
    const uint8_t p[] = {OP_GET_CEC_VERSION};
    Sim s;
    playFrame(s, LA_PLAYBACK_1, make(LA_TV, LA_PLAYBACK_2, p, 1));
    TEST_ASSERT_TRUE(s.done);
    TEST_ASSERT_EQUAL_INT(0, s.ackPulls);
    TEST_ASSERT_FALSE(s.out.ack);
    TEST_ASSERT_EQUAL_UINT8(OP_GET_CEC_VERSION, s.out.opcode());
}

void test_broadcast_is_accepted_and_never_acked_by_us() {
    const uint8_t p[] = {OP_STANDBY};
    Sim s;
    playFrame(s, LA_PLAYBACK_1, make(LA_TV, LA_BROADCAST, p, 1));
    TEST_ASSERT_TRUE(s.done);
    TEST_ASSERT_EQUAL_INT(0, s.ackPulls);
    TEST_ASSERT_TRUE(s.out.ack);  // line stayed high, so accepted
    TEST_ASSERT_TRUE(s.out.isBroadcast());
}

void test_long_payload_round_trips() {
    uint8_t p[CEC_MAX_PAYLOAD];
    for (size_t i = 0; i < CEC_MAX_PAYLOAD; ++i) {
        p[i] = static_cast<uint8_t>(0xA0 + i);
    }
    Sim s;
    playFrame(s, LA_PLAYBACK_1, make(LA_TV, LA_PLAYBACK_1, p, CEC_MAX_PAYLOAD));
    TEST_ASSERT_TRUE(s.done);
    TEST_ASSERT_EQUAL_UINT8(CEC_MAX_PAYLOAD, s.out.length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(p, s.out.payload, CEC_MAX_PAYLOAD);
}

void test_own_transmission_is_ignored() {
    const uint8_t p[] = {OP_STANDBY};
    Sim s;
    playFrame(s, LA_PLAYBACK_1, make(LA_PLAYBACK_1, LA_TV, p, 1), /*txActive=*/true);
    TEST_ASSERT_FALSE(s.done);
    TEST_ASSERT_EQUAL_INT(0, s.ackPulls);
}

void test_invalid_pulse_aborts_then_next_frame_decodes() {
    Sim s;
    // Start bit, then a 1 ms low pulse that is in no accepted range.
    s.dec.onFall(s.t, LA_PLAYBACK_1, false);
    s.t += START_LOW_NOM_US;
    s.dec.onRise(s.t, false);
    s.t += 500;
    s.dec.onFall(s.t, LA_PLAYBACK_1, false);
    s.t += 1000;
    TEST_ASSERT_FALSE(s.dec.onRise(s.t, false));

    // A clean frame after the bad one must still decode.
    s.t += 5000;
    playFrame(s, LA_PLAYBACK_1, make(LA_TV, LA_PLAYBACK_1, nullptr, 0));
    TEST_ASSERT_TRUE(s.done);
    TEST_ASSERT_TRUE(s.out.isPoll());
}

void test_idle_timeout_drops_partial_frame() {
    Sim s;
    s.dec.onFall(s.t, LA_PLAYBACK_1, false);
    s.t += START_LOW_NOM_US;
    s.dec.onRise(s.t, false);
    s.t += START_TOTAL_US - START_LOW_NOM_US;
    // One data bit, then the bus goes quiet for longer than the timeout.
    s.dec.onFall(s.t, LA_PLAYBACK_1, false);
    s.t += ONE_LOW_NOM_US;
    s.dec.onRise(s.t, false);
    s.t += RX_IDLE_TIMEOUT_US + 1000;

    // This falling edge arrives while idle, so the partial frame is gone.
    s.dec.onFall(s.t, LA_PLAYBACK_1, false);
    s.t += 10;  // a stray, too-short pulse in idle is ignored
    s.dec.onRise(s.t, false);

    playFrame(s, LA_PLAYBACK_1, make(LA_TV, LA_PLAYBACK_1, nullptr, 0));
    TEST_ASSERT_TRUE(s.done);
    TEST_ASSERT_TRUE(s.out.isPoll());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_poll_addressed_to_us_is_acked);
    RUN_TEST(test_directed_frame_with_payload_decodes_and_is_acked);
    RUN_TEST(test_frame_for_other_device_is_not_acked);
    RUN_TEST(test_broadcast_is_accepted_and_never_acked_by_us);
    RUN_TEST(test_long_payload_round_trips);
    RUN_TEST(test_own_transmission_is_ignored);
    RUN_TEST(test_invalid_pulse_aborts_then_next_frame_decodes);
    RUN_TEST(test_idle_timeout_drops_partial_frame);
    return UNITY_END();
}
