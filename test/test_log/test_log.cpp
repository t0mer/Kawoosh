#include <string>

#include <unity.h>

#include "CecFrame.h"
#include "CecLog.h"
#include "CecOpcodes.h"

using namespace cec;

namespace {

CecFrame frame(uint8_t init, uint8_t dest, const uint8_t* payload, size_t len, uint32_t ts,
               bool ack) {
    CecFrame f;
    TEST_ASSERT_TRUE(cecBuildFrame(&f, init, dest, payload, len));
    f.timestampMs = ts;
    f.ack = ack;
    return f;
}

std::string format(const CecLogEntry& e) {
    char buf[96];
    cecFormatLogEntry(e, buf, sizeof(buf));
    return buf;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_format_matches_spec_example() {
    const uint8_t p[] = {OP_REPORT_POWER_STATUS, 0x01};
    CecLogEntry e;
    e.frame = frame(LA_TV, LA_BROADCAST, p, 2, 12345, true);
    TEST_ASSERT_EQUAL_STRING("12345 RX 0->F 0x90 REPORT_POWER_STATUS [01] ack", format(e).c_str());
}

void test_format_tx_shows_result_and_spaced_operands() {
    const uint8_t p[] = {OP_ACTIVE_SOURCE, 0x10, 0x00};
    CecLogEntry e;
    e.frame = frame(LA_PLAYBACK_1, LA_BROADCAST, p, 3, 7, true);
    e.tx = true;
    e.result = TxResult::ArbitrationLost;
    TEST_ASSERT_EQUAL_STRING("7 TX 4->F 0x82 ACTIVE_SOURCE [10 00] arbitration_lost",
                             format(e).c_str());
}

void test_format_poll_and_nack() {
    CecLogEntry e;
    e.frame = frame(LA_PLAYBACK_1, LA_PLAYBACK_1, nullptr, 0, 0, false);
    TEST_ASSERT_EQUAL_STRING("0 RX 4->4 POLL [] nack", format(e).c_str());
}

void test_format_truncates_safely() {
    const uint8_t p[] = {OP_REPORT_POWER_STATUS, 0x01};
    CecLogEntry e;
    e.frame = frame(LA_TV, LA_BROADCAST, p, 2, 12345, true);
    char tiny[8];
    const size_t n = cecFormatLogEntry(e, tiny, sizeof(tiny));
    TEST_ASSERT_EQUAL_UINT32(7, n);
    TEST_ASSERT_EQUAL_STRING("12345 R", tiny);
}

void test_ring_keeps_newest_entries_in_order() {
    CecLog<3> log;
    TEST_ASSERT_EQUAL_UINT32(0, log.size());
    for (uint32_t i = 1; i <= 5; ++i) {
        log.add(frame(LA_TV, LA_BROADCAST, nullptr, 0, i, true), false, TxResult::Ack);
    }
    TEST_ASSERT_EQUAL_UINT32(3, log.size());
    TEST_ASSERT_EQUAL_UINT32(3, log.at(0).frame.timestampMs);
    TEST_ASSERT_EQUAL_UINT32(4, log.at(1).frame.timestampMs);
    TEST_ASSERT_EQUAL_UINT32(5, log.at(2).frame.timestampMs);
}

void test_ring_before_wrap() {
    CecLog<4> log;
    log.add(frame(LA_TV, LA_BROADCAST, nullptr, 0, 10, true), false, TxResult::Ack);
    log.add(frame(LA_TV, LA_BROADCAST, nullptr, 0, 20, true), true, TxResult::Nack);
    const CecLogView& view = log;
    TEST_ASSERT_EQUAL_UINT32(2, view.size());
    TEST_ASSERT_EQUAL_UINT32(10, view.at(0).frame.timestampMs);
    TEST_ASSERT_TRUE(view.at(1).tx);
    TEST_ASSERT_EQUAL(TxResult::Nack, view.at(1).result);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_format_matches_spec_example);
    RUN_TEST(test_format_tx_shows_result_and_spaced_operands);
    RUN_TEST(test_format_poll_and_nack);
    RUN_TEST(test_format_truncates_safely);
    RUN_TEST(test_ring_keeps_newest_entries_in_order);
    RUN_TEST(test_ring_before_wrap);
    return UNITY_END();
}
