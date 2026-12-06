#include <string.h>
#include <unity.h>

#include "CecOpcodes.h"
#include "CecProtocol.h"

using namespace cec;

namespace {

const CecIdentity kId = {
    LA_PLAYBACK_1,      // logicalAddress
    0x1000,             // physicalAddress
    DEVICE_TYPE_PLAYBACK,
    "Kawoosh",
    0x000000,
    CEC_VERSION_1_4,
};

CecFrame frameFrom(uint8_t initiator, uint8_t destination, const uint8_t* payload, size_t len) {
    CecFrame f;
    TEST_ASSERT_TRUE(cecBuildFrame(&f, initiator, destination, payload, len));
    return f;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_give_physical_address_replies_broadcast() {
    const uint8_t p[] = {OP_GIVE_PHYSICAL_ADDRESS};
    CecFrame in = frameFrom(LA_TV, LA_BROADCAST, p, 1);
    CecFrame out;
    TEST_ASSERT_TRUE(cecAutoResponse(kId, in, &out));
    TEST_ASSERT_EQUAL_UINT8(LA_PLAYBACK_1, out.initiator);
    TEST_ASSERT_EQUAL_UINT8(LA_BROADCAST, out.destination);
    const uint8_t expect[] = {OP_REPORT_PHYSICAL_ADDRESS, 0x10, 0x00, DEVICE_TYPE_PLAYBACK};
    TEST_ASSERT_EQUAL_UINT8(sizeof(expect), out.length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expect, out.payload, sizeof(expect));
}

void test_give_physical_address_directed_also_replies_broadcast() {
    const uint8_t p[] = {OP_GIVE_PHYSICAL_ADDRESS};
    CecFrame in = frameFrom(LA_TV, LA_PLAYBACK_1, p, 1);
    CecFrame out;
    TEST_ASSERT_TRUE(cecAutoResponse(kId, in, &out));
    TEST_ASSERT_EQUAL_UINT8(LA_BROADCAST, out.destination);
}

void test_vendor_id_replies_broadcast() {
    const uint8_t p[] = {OP_GIVE_DEVICE_VENDOR_ID};
    CecFrame in = frameFrom(LA_TV, LA_BROADCAST, p, 1);
    CecIdentity id = kId;
    id.vendorId = 0x00904A;
    CecFrame out;
    TEST_ASSERT_TRUE(cecAutoResponse(id, in, &out));
    const uint8_t expect[] = {OP_DEVICE_VENDOR_ID, 0x00, 0x90, 0x4A};
    TEST_ASSERT_EQUAL_UINT8(LA_BROADCAST, out.destination);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expect, out.payload, sizeof(expect));
}

void test_give_osd_name_replies_to_requester() {
    const uint8_t p[] = {OP_GIVE_OSD_NAME};
    CecFrame in = frameFrom(LA_TV, LA_PLAYBACK_1, p, 1);
    CecFrame out;
    TEST_ASSERT_TRUE(cecAutoResponse(kId, in, &out));
    TEST_ASSERT_EQUAL_UINT8(LA_TV, out.destination);
    TEST_ASSERT_EQUAL_UINT8(OP_SET_OSD_NAME, out.opcode());
    TEST_ASSERT_EQUAL_UINT8(7, out.operandCount());
    TEST_ASSERT_EQUAL_UINT8_ARRAY("Kawoosh", out.operands(), 7);
}

void test_give_osd_name_truncates_to_14_chars() {
    CecIdentity id = kId;
    id.osdName = "ThisNameIsWayTooLong";
    const uint8_t p[] = {OP_GIVE_OSD_NAME};
    CecFrame in = frameFrom(LA_TV, LA_PLAYBACK_1, p, 1);
    CecFrame out;
    TEST_ASSERT_TRUE(cecAutoResponse(id, in, &out));
    TEST_ASSERT_EQUAL_UINT8(14, out.operandCount());
}

void test_give_osd_name_ignored_when_broadcast() {
    const uint8_t p[] = {OP_GIVE_OSD_NAME};
    CecFrame in = frameFrom(LA_TV, LA_BROADCAST, p, 1);
    CecFrame out;
    TEST_ASSERT_FALSE(cecAutoResponse(kId, in, &out));
}

void test_cec_version_reply() {
    const uint8_t p[] = {OP_GET_CEC_VERSION};
    CecFrame in = frameFrom(LA_TV, LA_PLAYBACK_1, p, 1);
    CecFrame out;
    TEST_ASSERT_TRUE(cecAutoResponse(kId, in, &out));
    const uint8_t expect[] = {OP_CEC_VERSION, 0x05};
    TEST_ASSERT_EQUAL_UINT8(LA_TV, out.destination);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expect, out.payload, sizeof(expect));
}

void test_power_status_reply_is_on() {
    const uint8_t p[] = {OP_GIVE_DEVICE_POWER_STATUS};
    CecFrame in = frameFrom(LA_TV, LA_PLAYBACK_1, p, 1);
    CecFrame out;
    TEST_ASSERT_TRUE(cecAutoResponse(kId, in, &out));
    const uint8_t expect[] = {OP_REPORT_POWER_STATUS, POWER_ON};
    TEST_ASSERT_EQUAL_UINT8(LA_TV, out.destination);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expect, out.payload, sizeof(expect));
}

void test_menu_language_is_ignored() {
    const uint8_t p[] = {OP_GET_MENU_LANGUAGE};
    CecFrame in = frameFrom(LA_TV, LA_PLAYBACK_1, p, 1);
    CecFrame out;
    TEST_ASSERT_FALSE(cecAutoResponse(kId, in, &out));
}

void test_abort_is_refused() {
    const uint8_t p[] = {OP_ABORT};
    CecFrame in = frameFrom(LA_TV, LA_PLAYBACK_1, p, 1);
    CecFrame out;
    TEST_ASSERT_TRUE(cecAutoResponse(kId, in, &out));
    const uint8_t expect[] = {OP_FEATURE_ABORT, OP_ABORT, ABORT_REFUSED};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expect, out.payload, sizeof(expect));
}

void test_unknown_directed_opcode_feature_aborts() {
    const uint8_t p[] = {0x77, 0x01};
    CecFrame in = frameFrom(LA_TV, LA_PLAYBACK_1, p, 2);
    CecFrame out;
    TEST_ASSERT_TRUE(cecAutoResponse(kId, in, &out));
    const uint8_t expect[] = {OP_FEATURE_ABORT, 0x77, ABORT_UNRECOGNIZED};
    TEST_ASSERT_EQUAL_UINT8(LA_TV, out.destination);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expect, out.payload, sizeof(expect));
}

void test_unknown_broadcast_opcode_is_not_aborted() {
    const uint8_t p[] = {OP_STANDBY};  // broadcast Standby from the TV
    CecFrame in = frameFrom(LA_TV, LA_BROADCAST, p, 1);
    CecFrame out;
    TEST_ASSERT_FALSE(cecAutoResponse(kId, in, &out));
}

void test_feature_abort_is_never_answered() {
    const uint8_t p[] = {OP_FEATURE_ABORT, 0x77, 0x00};
    CecFrame in = frameFrom(LA_TV, LA_PLAYBACK_1, p, 3);
    CecFrame out;
    TEST_ASSERT_FALSE(cecAutoResponse(kId, in, &out));
}

void test_polls_are_never_answered() {
    CecFrame in = frameFrom(LA_TV, LA_PLAYBACK_1, nullptr, 0);
    CecFrame out;
    TEST_ASSERT_FALSE(cecAutoResponse(kId, in, &out));
}

void test_directed_report_is_not_aborted() {
    const uint8_t p[] = {OP_REPORT_POWER_STATUS, POWER_ON};
    CecFrame in = frameFrom(LA_TV, LA_PLAYBACK_1, p, 2);
    CecFrame out;
    TEST_ASSERT_FALSE(cecAutoResponse(kId, in, &out));
}

void test_frames_for_other_devices_are_ignored() {
    const uint8_t p[] = {OP_GET_CEC_VERSION};
    CecFrame in = frameFrom(LA_TV, LA_PLAYBACK_2, p, 1);
    CecFrame out;
    TEST_ASSERT_FALSE(cecAutoResponse(kId, in, &out));
}

void test_own_frames_are_ignored() {
    const uint8_t p[] = {OP_GET_CEC_VERSION};
    CecFrame in = frameFrom(LA_PLAYBACK_1, LA_TV, p, 1);
    CecFrame out;
    TEST_ASSERT_FALSE(cecAutoResponse(kId, in, &out));
}

void test_frames_from_unregistered_are_ignored() {
    const uint8_t p[] = {OP_GET_CEC_VERSION};
    CecFrame in = frameFrom(LA_UNREGISTERED, LA_PLAYBACK_1, p, 1);
    CecFrame out;
    TEST_ASSERT_FALSE(cecAutoResponse(kId, in, &out));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_give_physical_address_replies_broadcast);
    RUN_TEST(test_give_physical_address_directed_also_replies_broadcast);
    RUN_TEST(test_vendor_id_replies_broadcast);
    RUN_TEST(test_give_osd_name_replies_to_requester);
    RUN_TEST(test_give_osd_name_truncates_to_14_chars);
    RUN_TEST(test_give_osd_name_ignored_when_broadcast);
    RUN_TEST(test_cec_version_reply);
    RUN_TEST(test_power_status_reply_is_on);
    RUN_TEST(test_menu_language_is_ignored);
    RUN_TEST(test_abort_is_refused);
    RUN_TEST(test_unknown_directed_opcode_feature_aborts);
    RUN_TEST(test_unknown_broadcast_opcode_is_not_aborted);
    RUN_TEST(test_feature_abort_is_never_answered);
    RUN_TEST(test_polls_are_never_answered);
    RUN_TEST(test_directed_report_is_not_aborted);
    RUN_TEST(test_frames_for_other_devices_are_ignored);
    RUN_TEST(test_own_frames_are_ignored);
    RUN_TEST(test_frames_from_unregistered_are_ignored);
    return UNITY_END();
}
