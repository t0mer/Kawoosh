#include <unity.h>

#include "CecTiming.h"

using namespace cec;

void setUp() {}
void tearDown() {}

void test_start_boundaries() {
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(START_LOW_MIN_US - 1));
    TEST_ASSERT_EQUAL(PulseKind::Start, classifyLow(START_LOW_MIN_US));
    TEST_ASSERT_EQUAL(PulseKind::Start, classifyLow(START_LOW_NOM_US));
    TEST_ASSERT_EQUAL(PulseKind::Start, classifyLow(START_LOW_MAX_US));
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(START_LOW_MAX_US + 1));
}

void test_zero_boundaries() {
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(ZERO_LOW_MIN_US - 1));
    TEST_ASSERT_EQUAL(PulseKind::Zero, classifyLow(ZERO_LOW_MIN_US));
    TEST_ASSERT_EQUAL(PulseKind::Zero, classifyLow(ZERO_LOW_NOM_US));
    TEST_ASSERT_EQUAL(PulseKind::Zero, classifyLow(ZERO_LOW_MAX_US));
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(ZERO_LOW_MAX_US + 1));
}

void test_one_boundaries() {
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(ONE_LOW_MIN_US - 1));
    TEST_ASSERT_EQUAL(PulseKind::One, classifyLow(ONE_LOW_MIN_US));
    TEST_ASSERT_EQUAL(PulseKind::One, classifyLow(ONE_LOW_NOM_US));
    TEST_ASSERT_EQUAL(PulseKind::One, classifyLow(ONE_LOW_MAX_US));
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(ONE_LOW_MAX_US + 1));
}

void test_gaps_are_invalid() {
    // Between one and zero, and between zero and start.
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(900));
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(1000));
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(1200));
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(2000));
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(3400));
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(0));
    TEST_ASSERT_EQUAL(PulseKind::Invalid, classifyLow(10000));
}

void test_sample_window() {
    TEST_ASSERT_FALSE(inSampleWindow(SAMPLE_POINT_MIN_US - 1));
    TEST_ASSERT_TRUE(inSampleWindow(SAMPLE_POINT_MIN_US));
    TEST_ASSERT_TRUE(inSampleWindow(SAMPLE_POINT_US));
    TEST_ASSERT_TRUE(inSampleWindow(SAMPLE_POINT_MAX_US));
    TEST_ASSERT_FALSE(inSampleWindow(SAMPLE_POINT_MAX_US + 1));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_start_boundaries);
    RUN_TEST(test_zero_boundaries);
    RUN_TEST(test_one_boundaries);
    RUN_TEST(test_gaps_are_invalid);
    RUN_TEST(test_sample_window);
    return UNITY_END();
}
