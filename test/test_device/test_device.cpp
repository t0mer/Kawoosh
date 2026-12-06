#include <unity.h>

#include "CecDevice.h"
#include "CecFrame.h"
#include "CecLink.h"
#include "CecOpcodes.h"
#include "../support/FakeLink.h"

using namespace cec;

namespace {

CecDeviceConfig testConfig() {
    CecDeviceConfig cfg;
    cfg.physicalAddress = 0x1000;
    cfg.deviceType = DEVICE_TYPE_PLAYBACK;
    cfg.osdName = "Kawoosh";
    cfg.vendorId = 0;
    cfg.cecVersion = CEC_VERSION_1_4;
    cfg.tvPollIntervalMs = 30000;
    return cfg;
}

CecFrame fromTv(uint8_t dest, const uint8_t* payload, size_t len) {
    CecFrame f;
    TEST_ASSERT_TRUE(cecBuildFrame(&f, LA_TV, dest, payload, len));
    return f;
}

struct StateLog {
    int calls = 0;
    TvState lastFrom = TvState::Unknown;
    TvState lastTo = TvState::Unknown;
};

void recordState(void* ctx, TvState from, TvState to) {
    auto* log = static_cast<StateLog*>(ctx);
    ++log->calls;
    log->lastFrom = from;
    log->lastTo = to;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_start_claims_first_free_candidate() {
    FakeLink link;
    link.script = {TxResult::Ack, TxResult::Nack};  // 4 taken, 8 free
    CecDevice dev(link, testConfig());

    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_2, dev.start());
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_2, link.la);

    // Polls for 4 and 8 use initiator == destination and no payload.
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_1, link.sent[0].initiator);
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_1, link.sent[0].destination);
    TEST_ASSERT_TRUE(link.sent[0].isPoll());
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_2, link.sent[1].destination);
    TEST_ASSERT_TRUE(link.sent[1].isPoll());

    // Report Physical Address goes out as a broadcast.
    TEST_ASSERT_EQUAL(1, link.countSent(LA_BROADCAST, OP_REPORT_PHYSICAL_ADDRESS));
    const uint8_t expect[] = {0x10, 0x00, DEVICE_TYPE_PLAYBACK};
    for (const auto& f : link.sent) {
        if (f.hasOpcode() && f.opcode() == OP_REPORT_PHYSICAL_ADDRESS) {
            TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_2, f.initiator);
            TEST_ASSERT_EQUAL_UINT8_ARRAY(expect, f.operands(), 3);
        }
    }
    // Then the initial TV power poll.
    TEST_ASSERT_EQUAL(1, link.countSent(LA_TV, OP_GIVE_DEVICE_POWER_STATUS));
}

void test_start_falls_back_to_unregistered_when_all_taken() {
    FakeLink link;
    link.script = {TxResult::Ack, TxResult::Ack, TxResult::Ack};
    CecDevice dev(link, testConfig());
    TEST_ASSERT_EQUAL_UINT8(LA_UNREGISTERED, dev.start());
    TEST_ASSERT_EQUAL_UINT8(LA_UNREGISTERED, link.la);
}

void test_unreachable_tv_when_power_poll_is_nacked() {
    FakeLink link;
    link.script = {TxResult::Ack, TxResult::Ack, TxResult::Ack,  // all taken
                   TxResult::Ack,                                 // report PA
                   TxResult::Nack};                               // power poll
    CecDevice dev(link, testConfig());
    dev.start();
    TEST_ASSERT_EQUAL(TvState::Unreachable, dev.tvState());
}

void test_power_report_from_tv_sets_state() {
    FakeLink link;
    link.script = {TxResult::Ack, TxResult::Ack, TxResult::Ack};  // all taken -> 15
    const uint8_t report[] = {OP_REPORT_POWER_STATUS, POWER_STANDBY};
    link.rx.push_back(fromTv(LA_UNREGISTERED, report, sizeof(report)));

    CecDevice dev(link, testConfig());
    StateLog log;
    dev.onStateChange(recordState, &log);
    dev.start();

    TEST_ASSERT_EQUAL(TvState::Standby, dev.tvState());
    TEST_ASSERT_EQUAL(1, log.calls);
    TEST_ASSERT_EQUAL(TvState::Unknown, log.lastFrom);
    TEST_ASSERT_EQUAL(TvState::Standby, log.lastTo);
}

void test_give_osd_name_gets_reply() {
    FakeLink link;
    link.script = {TxResult::Nack};  // candidate 4 is free
    CecDevice dev(link, testConfig());
    dev.start();
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_1, link.la);

    const uint8_t query[] = {OP_GIVE_OSD_NAME};
    link.rx.push_back(fromTv(LA_PLAYBACK_1, query, sizeof(query)));
    const size_t before = link.sent.size();
    dev.tick();

    TEST_ASSERT_EQUAL(before + 1, link.sent.size());
    const CecFrame& reply = link.sent.back();
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_1, reply.initiator);
    TEST_ASSERT_EQUAL_UINT8(LA_TV, reply.destination);
    TEST_ASSERT_EQUAL_UINT8(OP_SET_OSD_NAME, reply.opcode());
}

void test_standby_broadcast_from_tv_sets_standby() {
    FakeLink link;
    CecDevice dev(link, testConfig());
    dev.start();

    StateLog log;
    dev.onStateChange(recordState, &log);
    const uint8_t standby[] = {OP_STANDBY};
    CecFrame f;
    TEST_ASSERT_TRUE(cecBuildFrame(&f, LA_TV, LA_BROADCAST, standby, 1));
    link.rx.push_back(f);
    dev.tick();

    TEST_ASSERT_EQUAL(TvState::Standby, dev.tvState());
    TEST_ASSERT_EQUAL(1, log.calls);
}

void test_image_view_on_to_tv_sets_to_on() {
    FakeLink link;
    CecDevice dev(link, testConfig());
    dev.start();

    const uint8_t on[] = {OP_IMAGE_VIEW_ON};
    CecFrame f;
    TEST_ASSERT_TRUE(cecBuildFrame(&f, LA_PLAYBACK_1, LA_TV, on, 1));
    link.rx.push_back(f);
    dev.tick();
    TEST_ASSERT_EQUAL(TvState::ToOn, dev.tvState());
}

void test_standby_command_needs_two_unknowns_to_settle() {
    FakeLink link;
    CecDevice dev(link, testConfig());
    dev.start();  // state Unknown, no reply to the poll

    const uint8_t standby[] = {OP_STANDBY};
    TEST_ASSERT_EQUAL(TxResult::Ack, dev.send(LA_TV, standby, 1));
    TEST_ASSERT_EQUAL(TvState::ToStandby, dev.tvState());

    // First re-poll (3 s) gets no answer: keep the transitional state.
    link.now += 3000;
    dev.tick();
    TEST_ASSERT_EQUAL(TvState::ToStandby, dev.tvState());

    // Second unanswered poll (the 10 s re-poll) means standby.
    link.now += 7000;
    dev.tick();
    TEST_ASSERT_EQUAL(TvState::Standby, dev.tvState());
}

void test_periodic_tv_poll_fires_on_interval() {
    FakeLink link;
    CecDevice dev(link, testConfig());
    dev.start();
    const int before = link.countSent(LA_TV, OP_GIVE_DEVICE_POWER_STATUS);

    link.now += 30000;
    dev.tick();
    TEST_ASSERT_EQUAL(before + 1, link.countSent(LA_TV, OP_GIVE_DEVICE_POWER_STATUS));
}

void test_command_schedules_repoll_at_three_seconds() {
    FakeLink link;
    CecDevice dev(link, testConfig());
    dev.start();
    const int before = link.countSent(LA_TV, OP_GIVE_DEVICE_POWER_STATUS);

    const uint8_t on[] = {OP_IMAGE_VIEW_ON};
    TEST_ASSERT_EQUAL(TxResult::Ack, dev.send(LA_TV, on, 1));
    TEST_ASSERT_EQUAL(TvState::ToOn, dev.tvState());

    link.now += 2999;
    dev.tick();
    TEST_ASSERT_EQUAL(before, link.countSent(LA_TV, OP_GIVE_DEVICE_POWER_STATUS));

    link.now += 1;
    dev.tick();
    TEST_ASSERT_EQUAL(before + 1, link.countSent(LA_TV, OP_GIVE_DEVICE_POWER_STATUS));
}

void test_nacked_command_does_not_change_state() {
    FakeLink link;
    CecDevice dev(link, testConfig());
    dev.start();
    const TvState before = dev.tvState();

    link.script = {TxResult::Nack};
    const uint8_t on[] = {OP_IMAGE_VIEW_ON};
    TEST_ASSERT_EQUAL(TxResult::Nack, dev.send(LA_TV, on, 1));
    TEST_ASSERT_EQUAL(before, dev.tvState());
}

void test_frames_not_for_us_are_ignored() {
    // A frame from our own address should never be answered.
    FakeLink link;
    CecDevice dev(link, testConfig());
    dev.start();

    const uint8_t query[] = {OP_GIVE_OSD_NAME};
    CecFrame f;
    TEST_ASSERT_TRUE(cecBuildFrame(&f, LA_PLAYBACK_1, LA_TV, query, 1));
    // Our LA is 15 after this start (all candidates taken by default ACK),
    // so this frame is not for us and must be ignored either way.
    link.rx.push_back(f);
    const size_t before = link.sent.size();
    dev.tick();
    TEST_ASSERT_EQUAL(before, link.sent.size());
}

void test_address_conflict_triggers_reallocation() {
    FakeLink link;
    link.script = {TxResult::Nack};  // claim 4
    CecDevice dev(link, testConfig());
    dev.start();
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_1, dev.logicalAddress());

    // Another device sends from 4. Its reply must not trigger our auto-replies.
    CecFrame intruder;
    const uint8_t active[] = {OP_ACTIVE_SOURCE, 0x20, 0x00};
    TEST_ASSERT_TRUE(cecBuildFrame(&intruder, LA_PLAYBACK_1, LA_BROADCAST, active, 3));
    link.rx.push_back(intruder);
    link.script = {TxResult::Ack, TxResult::Nack};  // 4 now taken, 8 free
    const size_t before = link.sent.size();
    dev.tick();

    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_2, dev.logicalAddress());
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_2, link.la);
    TEST_ASSERT_EQUAL_UINT32(1, dev.counters().addressConflicts);
    TEST_ASSERT_TRUE(link.sent[before].isPoll());
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_1, link.sent[before].destination);
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_2, link.sent[before + 1].destination);
    const CecFrame& report = link.sent[before + 2];
    TEST_ASSERT_EQUAL_UINT8(OP_REPORT_PHYSICAL_ADDRESS, report.opcode());
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_2, report.initiator);
}

void test_frames_from_unregistered_are_not_a_conflict() {
    FakeLink link;
    link.script = {TxResult::Ack, TxResult::Ack, TxResult::Ack};  // all taken -> 15
    CecDevice dev(link, testConfig());
    dev.start();
    TEST_ASSERT_EQUAL_UINT8(LA_UNREGISTERED, dev.logicalAddress());

    CecFrame other;
    const uint8_t ivo[] = {OP_IMAGE_VIEW_ON};
    TEST_ASSERT_TRUE(cecBuildFrame(&other, LA_UNREGISTERED, LA_TV, ivo, 1));
    link.rx.push_back(other);
    const size_t before = link.sent.size();
    dev.tick();
    TEST_ASSERT_EQUAL(before, link.sent.size());
    TEST_ASSERT_EQUAL_UINT32(0, dev.counters().addressConflicts);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_start_claims_first_free_candidate);
    RUN_TEST(test_start_falls_back_to_unregistered_when_all_taken);
    RUN_TEST(test_unreachable_tv_when_power_poll_is_nacked);
    RUN_TEST(test_power_report_from_tv_sets_state);
    RUN_TEST(test_give_osd_name_gets_reply);
    RUN_TEST(test_standby_broadcast_from_tv_sets_standby);
    RUN_TEST(test_image_view_on_to_tv_sets_to_on);
    RUN_TEST(test_standby_command_needs_two_unknowns_to_settle);
    RUN_TEST(test_periodic_tv_poll_fires_on_interval);
    RUN_TEST(test_command_schedules_repoll_at_three_seconds);
    RUN_TEST(test_nacked_command_does_not_change_state);
    RUN_TEST(test_frames_not_for_us_are_ignored);
    RUN_TEST(test_address_conflict_triggers_reallocation);
    RUN_TEST(test_frames_from_unregistered_are_not_a_conflict);
    return UNITY_END();
}
