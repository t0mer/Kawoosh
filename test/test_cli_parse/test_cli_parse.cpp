#include <unity.h>

#include "CliParse.h"

void setUp() {}
void tearDown() {}

void test_commands_are_recognized_case_insensitively() {
    const char* args = nullptr;
    TEST_ASSERT_EQUAL(CliCommand::Help, cliParseCommand("help", &args));
    TEST_ASSERT_EQUAL(CliCommand::Status, cliParseCommand("STATUS", &args));
    TEST_ASSERT_EQUAL(CliCommand::On, cliParseCommand("  on  ", &args));
    TEST_ASSERT_EQUAL(CliCommand::Off, cliParseCommand("Off", &args));
    TEST_ASSERT_EQUAL(CliCommand::Toggle, cliParseCommand("toggle", &args));
    TEST_ASSERT_EQUAL(CliCommand::Scan, cliParseCommand("scan", &args));
    TEST_ASSERT_EQUAL(CliCommand::Log, cliParseCommand("log", &args));
    TEST_ASSERT_EQUAL(CliCommand::Reboot, cliParseCommand("reboot", &args));
    TEST_ASSERT_EQUAL(CliCommand::Line, cliParseCommand("LINE", &args));
}

void test_line_verdict_thresholds() {
    TEST_ASSERT_EQUAL(LineVerdict::PulledUp, cliLineVerdict(1000, 1000));
    TEST_ASSERT_EQUAL(LineVerdict::PulledUp, cliLineVerdict(900, 1000));   // 90%: busy bus
    TEST_ASSERT_EQUAL(LineVerdict::Floating, cliLineVerdict(899, 1000));
    TEST_ASSERT_EQUAL(LineVerdict::Floating, cliLineVerdict(500, 1000));
    TEST_ASSERT_EQUAL(LineVerdict::Floating, cliLineVerdict(100, 1000));   // 10%
    TEST_ASSERT_EQUAL(LineVerdict::StuckLow, cliLineVerdict(99, 1000));
    TEST_ASSERT_EQUAL(LineVerdict::StuckLow, cliLineVerdict(0, 1000));
}

void test_line_verdict_bad_input() {
    TEST_ASSERT_EQUAL(LineVerdict::StuckLow, cliLineVerdict(0, 0));
    TEST_ASSERT_EQUAL(LineVerdict::StuckLow, cliLineVerdict(5, 4));
}

void test_args_point_past_the_command() {
    const char* args = nullptr;
    TEST_ASSERT_EQUAL(CliCommand::Send, cliParseCommand("send   0 8f", &args));
    TEST_ASSERT_EQUAL_STRING("0 8f", args);
    TEST_ASSERT_EQUAL(CliCommand::Monitor, cliParseCommand("mon on", &args));
    TEST_ASSERT_EQUAL_STRING("on", args);
    TEST_ASSERT_EQUAL(CliCommand::Status, cliParseCommand("status", &args));
    TEST_ASSERT_EQUAL_STRING("", args);
}

void test_empty_and_unknown_lines() {
    const char* args = nullptr;
    TEST_ASSERT_EQUAL(CliCommand::None, cliParseCommand("", &args));
    TEST_ASSERT_EQUAL(CliCommand::None, cliParseCommand("   \r", &args));
    TEST_ASSERT_EQUAL(CliCommand::Unknown, cliParseCommand("power", &args));
    TEST_ASSERT_EQUAL(CliCommand::Unknown, cliParseCommand("o", &args));      // prefix of "on"
    TEST_ASSERT_EQUAL(CliCommand::Unknown, cliParseCommand("onn", &args));    // longer than "on"
}

void test_send_args_basic() {
    uint8_t dest = 0xFF;
    uint8_t bytes[15];
    size_t len = 0;
    TEST_ASSERT_TRUE(cliParseSendArgs("0 8f", &dest, bytes, sizeof(bytes), &len));
    TEST_ASSERT_EQUAL_UINT8(0, dest);
    TEST_ASSERT_EQUAL_UINT32(1, len);
    TEST_ASSERT_EQUAL_UINT8(0x8F, bytes[0]);
}

void test_send_args_spaced_bytes_and_dest_forms() {
    uint8_t dest = 0;
    uint8_t bytes[15];
    size_t len = 0;
    TEST_ASSERT_TRUE(cliParseSendArgs("15 82 10 00", &dest, bytes, sizeof(bytes), &len));
    TEST_ASSERT_EQUAL_UINT8(15, dest);
    TEST_ASSERT_EQUAL_UINT32(3, len);
    const uint8_t expect[] = {0x82, 0x10, 0x00};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expect, bytes, 3);

    TEST_ASSERT_TRUE(cliParseSendArgs("f 36", &dest, bytes, sizeof(bytes), &len));
    TEST_ASSERT_EQUAL_UINT8(15, dest);
    TEST_ASSERT_TRUE(cliParseSendArgs("0xB 04", &dest, bytes, sizeof(bytes), &len));
    TEST_ASSERT_EQUAL_UINT8(11, dest);
}

void test_send_args_without_bytes_is_a_poll() {
    uint8_t dest = 0xFF;
    uint8_t bytes[15];
    size_t len = 99;
    TEST_ASSERT_TRUE(cliParseSendArgs("4", &dest, bytes, sizeof(bytes), &len));
    TEST_ASSERT_EQUAL_UINT8(4, dest);
    TEST_ASSERT_EQUAL_UINT32(0, len);
}

void test_send_args_rejects_bad_input() {
    uint8_t dest = 0;
    uint8_t bytes[15];
    size_t len = 0;
    TEST_ASSERT_FALSE(cliParseSendArgs("", &dest, bytes, sizeof(bytes), &len));         // no dest
    TEST_ASSERT_FALSE(cliParseSendArgs("16 04", &dest, bytes, sizeof(bytes), &len));     // dest > 15
    TEST_ASSERT_FALSE(cliParseSendArgs("0x10 04", &dest, bytes, sizeof(bytes), &len));   // dest > 15
    TEST_ASSERT_FALSE(cliParseSendArgs("tv 04", &dest, bytes, sizeof(bytes), &len));     // not a number
    TEST_ASSERT_FALSE(cliParseSendArgs("0 8", &dest, bytes, sizeof(bytes), &len));       // odd digits
    TEST_ASSERT_FALSE(cliParseSendArgs("0 zz", &dest, bytes, sizeof(bytes), &len));      // not hex
    // 16 bytes: one more than a frame can carry.
    TEST_ASSERT_FALSE(cliParseSendArgs("0 00112233445566778899aabbccddeeff", &dest, bytes,
                                       sizeof(bytes), &len));
}

void test_on_off_args() {
    bool on = false;
    TEST_ASSERT_TRUE(cliParseOnOff("on", &on));
    TEST_ASSERT_TRUE(on);
    TEST_ASSERT_TRUE(cliParseOnOff(" OFF ", &on));
    TEST_ASSERT_FALSE(on);
    TEST_ASSERT_FALSE(cliParseOnOff("", &on));
    TEST_ASSERT_FALSE(cliParseOnOff("maybe", &on));
    TEST_ASSERT_FALSE(cliParseOnOff("on now", &on));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_commands_are_recognized_case_insensitively);
    RUN_TEST(test_args_point_past_the_command);
    RUN_TEST(test_empty_and_unknown_lines);
    RUN_TEST(test_send_args_basic);
    RUN_TEST(test_send_args_spaced_bytes_and_dest_forms);
    RUN_TEST(test_send_args_without_bytes_is_a_poll);
    RUN_TEST(test_send_args_rejects_bad_input);
    RUN_TEST(test_on_off_args);
    RUN_TEST(test_line_verdict_thresholds);
    RUN_TEST(test_line_verdict_bad_input);
    return UNITY_END();
}
