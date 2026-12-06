// HDMI-CEC 1.4 bit timing. PURE: no Arduino / ESP-IDF includes, so this
// compiles and runs in the host unit tests.
// All values are microseconds, measured from the falling edge.
#pragma once

#include <stdint.h>

#include "CecIram.h"

namespace cec {

// Nominal and accepted pulse widths (CLAUDE.md section 4.1).
constexpr uint32_t START_LOW_NOM_US = 3700;
constexpr uint32_t START_LOW_MIN_US = 3500;
constexpr uint32_t START_LOW_MAX_US = 3900;
constexpr uint32_t START_TOTAL_US = 4500;

constexpr uint32_t ZERO_LOW_NOM_US = 1500;
constexpr uint32_t ZERO_LOW_MIN_US = 1300;
constexpr uint32_t ZERO_LOW_MAX_US = 1700;

constexpr uint32_t ONE_LOW_NOM_US = 600;
constexpr uint32_t ONE_LOW_MIN_US = 400;
constexpr uint32_t ONE_LOW_MAX_US = 800;

// Every data bit occupies one nominal 2.4 ms period.
constexpr uint32_t BIT_PERIOD_US = 2400;

// Sample point inside a data bit, measured from its falling edge.
constexpr uint32_t SAMPLE_POINT_US = 1050;
constexpr uint32_t SAMPLE_POINT_MIN_US = 850;
constexpr uint32_t SAMPLE_POINT_MAX_US = 1250;

// Our ACK pull-down is held for this long after its falling edge.
constexpr uint32_t ACK_LOW_HOLD_US = 1500;

// The ESP32 releases the ACK from a timer callback that runs in a task, which
// adds latency. Fire this much early so the low time lands near 1.5 ms and
// stays inside the 1.3-1.7 ms window for a logical 0.
constexpr uint32_t ACK_RELEASE_LEAD_US = 100;

// Idle timeout inside a frame: no edge for this long resets the receiver.
constexpr uint32_t RX_IDLE_TIMEOUT_US = 2750;

// Signal-free time before we may start a transmission, in bit periods
// (CLAUDE.md section 4.5).
constexpr uint32_t SIGNAL_FREE_NEW_BITS = 7;
constexpr uint32_t SIGNAL_FREE_LAST_INITIATOR_BITS = 5;
constexpr uint32_t SIGNAL_FREE_RETRY_BITS = 3;

// Give up waiting for a free bus after this long.
constexpr uint32_t TX_BUSY_TIMEOUT_MS = 500;

// After releasing the line, it must be high again within this window.
// HDMI-CEC 1.4 allows a rise time of up to 250 us on a loaded bus, so the
// 200 us in CLAUDE.md section 4.5 is too strict. 300 us leaves some margin.
constexpr uint32_t LINE_RELEASE_MAX_US = 300;

enum class PulseKind : uint8_t {
    Start,
    Zero,
    One,
    Invalid,
};

// Classify a low pulse duration (falling edge to rising edge) in microseconds.
// Boundaries are inclusive. Gaps between the accepted ranges are Invalid.
PulseKind classifyLow(uint32_t lowUs);  // IRAM on the ESP32

// True if `sampleUs` (time since the falling edge) falls in the sample window.
bool inSampleWindow(uint32_t sampleUs);  // IRAM on the ESP32

}  // namespace cec
