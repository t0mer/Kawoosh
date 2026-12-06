// Edge-driven CEC receiver state machine. PURE: the ISR feeds it falling and
// rising edges with timestamps, so it can be tested with synthetic timelines.
//
// Every bit starts with a falling edge. The bit value is set by how long the
// line stays low: about 0.6 ms for a 1, about 1.5 ms for a 0. The ACK bit of
// each block is special: a follower that ACKs pulls the line low for its
// whole 1.5 ms window, which the decoder reads as a 0.
#pragma once

#include <stdint.h>

#include "CecFrame.h"
#include "CecIram.h"

namespace cec {

// All methods are placed in IRAM on the ESP32 (CEC_IRAM on the definitions),
// because the GPIO ISR calls them.
class CecRxDecoder {
public:
    // Drop any partial frame and return to idle.
    void reset();

    // Falling edge at nowUs. Returns true if the caller must pull the line
    // low now to ACK a frame addressed to ourLa. The caller releases it
    // ACK_LOW_HOLD_US later. Returns false while txActive is set, because
    // we do not ACK our own transmissions.
    bool onFall(uint32_t nowUs, uint8_t ourLa, bool txActive);

    // Rising edge at nowUs. Returns true when a complete frame is ready in
    // frame(). The frame's ack flag is set from the ACK bit of its last block.
    bool onRise(uint32_t nowUs, bool txActive);

    // Last completed frame. Valid only right after onRise() returned true.
    CEC_IRAM const CecFrame& frame() const { return frame_; }

private:
    enum class State : uint8_t { Idle, InFrame };

    bool storeByte(uint8_t block, uint8_t byte);

    State state_ = State::Idle;
    uint32_t fallUs_ = 0;
    uint32_t lastEdgeUs_ = 0;
    uint32_t startUs_ = 0;
    uint16_t bitIdx_ = 0;  // bits completed in the current frame
    uint8_t acc_ = 0;      // byte being assembled
    uint8_t accBits_ = 0;
    bool eom_ = false;
    CecFrame frame_;
};

}  // namespace cec
