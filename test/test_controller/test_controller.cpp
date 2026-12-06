#include <unity.h>

#include "CecDevice.h"
#include "CecOpcodes.h"
#include "TvController.h"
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

// A started device (LA 4) on a fake bus, with the startup traffic cleared.
struct Rig {
    FakeLink link;
    CecDevice device;
    TvController tv;

    explicit Rig(bool activeSource = false) : device(link, testConfig()), tv(device, activeSource) {
        link.script = {TxResult::Nack};  // claim LA 4
        device.start();
        link.sent.clear();
    }

    void reportPower(uint8_t status) {
        const uint8_t p[] = {OP_REPORT_POWER_STATUS, status};
        CecFrame f;
        TEST_ASSERT_TRUE(cecBuildFrame(&f, LA_TV, LA_PLAYBACK_1, p, 2));
        link.rx.push_back(f);
        tickAll();  // like loop(): device, then controller
    }

    void tickAll() {
        device.tick();
        tv.tick();
    }
};

}  // namespace

void setUp() {}
void tearDown() {}

void test_turn_on_sends_image_view_on_to_tv() {
    Rig rig;
    TEST_ASSERT_EQUAL(TxResult::Ack, rig.tv.turnOn());
    TEST_ASSERT_EQUAL(1, rig.link.countSent(LA_TV, OP_IMAGE_VIEW_ON));
    TEST_ASSERT_EQUAL(0, rig.link.countSent(LA_BROADCAST, OP_ACTIVE_SOURCE));
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_1, rig.link.sent[0].initiator);
}

void test_turn_on_broadcasts_active_source_when_enabled() {
    Rig rig(/*activeSource=*/true);
    rig.tv.turnOn();
    TEST_ASSERT_EQUAL(1, rig.link.countSent(LA_BROADCAST, OP_ACTIVE_SOURCE));
    const CecFrame& f = rig.link.sent.back();
    const uint8_t expect[] = {0x10, 0x00};
    TEST_ASSERT_EQUAL_UINT8(2, f.operandCount());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expect, f.operands(), 2);
}

void test_no_active_source_when_tv_nacks() {
    Rig rig(/*activeSource=*/true);
    rig.link.script = {TxResult::Nack};
    TEST_ASSERT_EQUAL(TxResult::Nack, rig.tv.turnOn());
    TEST_ASSERT_EQUAL(0, rig.link.countSent(LA_BROADCAST, OP_ACTIVE_SOURCE));
}

void test_turn_on_resends_once_if_tv_not_on_after_10s() {
    Rig rig;
    rig.tv.turnOn();
    // Tick only the controller here: the device's re-polls wait for replies,
    // which moves the fake clock and would blur the 10 s boundary.
    rig.link.now += 9999;
    rig.tv.tick();
    TEST_ASSERT_EQUAL(1, rig.link.countSent(LA_TV, OP_IMAGE_VIEW_ON));

    rig.link.now += 1;
    rig.tv.tick();
    TEST_ASSERT_EQUAL(2, rig.link.countSent(LA_TV, OP_IMAGE_VIEW_ON));

    // Only once: much later, still no third Image View On.
    rig.link.now += 60000;
    rig.tickAll();
    TEST_ASSERT_EQUAL(2, rig.link.countSent(LA_TV, OP_IMAGE_VIEW_ON));
}

void test_no_resend_when_tv_reports_on() {
    Rig rig;
    rig.tv.turnOn();
    rig.reportPower(POWER_ON);
    TEST_ASSERT_EQUAL(TvState::On, rig.device.tvState());

    rig.link.now += 10000;
    rig.tickAll();
    TEST_ASSERT_EQUAL(1, rig.link.countSent(LA_TV, OP_IMAGE_VIEW_ON));
}

void test_turn_off_sends_standby_to_tv_only() {
    Rig rig;
    TEST_ASSERT_EQUAL(TxResult::Ack, rig.tv.turnOff());
    TEST_ASSERT_EQUAL(1, rig.link.countSent(LA_TV, OP_STANDBY));
    TEST_ASSERT_EQUAL(0, rig.link.countSent(LA_BROADCAST, OP_STANDBY));
}

void test_turn_off_cancels_pending_resend() {
    Rig rig;
    rig.tv.turnOn();
    rig.tv.turnOff();
    rig.link.now += 10000;
    rig.tickAll();
    TEST_ASSERT_EQUAL(1, rig.link.countSent(LA_TV, OP_IMAGE_VIEW_ON));
}

void test_toggle_turns_on_when_unknown() {
    Rig rig;
    TEST_ASSERT_EQUAL(TvState::Unknown, rig.device.tvState());
    rig.tv.toggle();
    TEST_ASSERT_EQUAL(1, rig.link.countSent(LA_TV, OP_IMAGE_VIEW_ON));
}

void test_toggle_turns_off_when_on() {
    Rig rig;
    rig.reportPower(POWER_ON);
    rig.link.sent.clear();
    rig.tv.toggle();
    TEST_ASSERT_EQUAL(1, rig.link.countSent(LA_TV, OP_STANDBY));
    TEST_ASSERT_EQUAL(0, rig.link.countSent(LA_TV, OP_IMAGE_VIEW_ON));
}

void test_toggle_turns_on_when_standby() {
    Rig rig;
    rig.reportPower(POWER_STANDBY);
    rig.link.sent.clear();
    rig.tv.toggle();
    TEST_ASSERT_EQUAL(1, rig.link.countSent(LA_TV, OP_IMAGE_VIEW_ON));
}

void test_toggle_turns_on_when_unreachable() {
    Rig rig;
    // Next poll is NACKed by the TV.
    rig.link.script = {TxResult::Nack};
    rig.link.now += 30000;
    rig.tickAll();
    TEST_ASSERT_EQUAL(TvState::Unreachable, rig.device.tvState());
    rig.link.sent.clear();
    rig.tv.toggle();
    TEST_ASSERT_EQUAL(1, rig.link.countSent(LA_TV, OP_IMAGE_VIEW_ON));
}

void test_send_raw_validates_input() {
    Rig rig;
    uint8_t bytes[CEC_MAX_PAYLOAD + 1] = {OP_GIVE_DEVICE_POWER_STATUS};
    TEST_ASSERT_EQUAL(TxResult::Invalid, rig.tv.sendRaw(16, bytes, 1));
    TEST_ASSERT_EQUAL(TxResult::Invalid, rig.tv.sendRaw(0, bytes, CEC_MAX_PAYLOAD + 1));
    TEST_ASSERT_EQUAL(TxResult::Invalid, rig.tv.sendRaw(0, nullptr, 1));
    TEST_ASSERT_EQUAL(0u, rig.link.sent.size());

    TEST_ASSERT_EQUAL(TxResult::Ack, rig.tv.sendRaw(0, bytes, 1));
    TEST_ASSERT_EQUAL(1, rig.link.countSent(LA_TV, OP_GIVE_DEVICE_POWER_STATUS));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_turn_on_sends_image_view_on_to_tv);
    RUN_TEST(test_turn_on_broadcasts_active_source_when_enabled);
    RUN_TEST(test_no_active_source_when_tv_nacks);
    RUN_TEST(test_turn_on_resends_once_if_tv_not_on_after_10s);
    RUN_TEST(test_no_resend_when_tv_reports_on);
    RUN_TEST(test_turn_off_sends_standby_to_tv_only);
    RUN_TEST(test_turn_off_cancels_pending_resend);
    RUN_TEST(test_toggle_turns_on_when_unknown);
    RUN_TEST(test_toggle_turns_off_when_on);
    RUN_TEST(test_toggle_turns_on_when_standby);
    RUN_TEST(test_toggle_turns_on_when_unreachable);
    RUN_TEST(test_send_raw_validates_input);
    return UNITY_END();
}
