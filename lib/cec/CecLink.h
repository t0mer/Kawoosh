// Abstract CEC bus seen by the protocol layer. CecBus implements it on the
// ESP32; tests implement it with a scripted fake. PURE: no hardware includes.
#pragma once

#include <stdint.h>

#include "CecFrame.h"

namespace cec {

enum class TxResult : uint8_t {
    Ack,              // acknowledged (directed) or accepted (broadcast)
    Nack,             // rejected by the addressed device
    ArbitrationLost,  // another initiator won the bus
    BusBusyTimeout,   // bus stayed busy past TX_BUSY_TIMEOUT_MS
    LineError,        // line stuck low after release: likely wiring or an unpowered device
    Invalid,          // frame failed validation; nothing was sent
};

inline const char* txResultName(TxResult r) {
    switch (r) {
        case TxResult::Ack: return "ACK";
        case TxResult::Nack: return "NACK";
        case TxResult::ArbitrationLost: return "ARBITRATION_LOST";
        case TxResult::BusBusyTimeout: return "BUS_BUSY_TIMEOUT";
        case TxResult::LineError: return "LINE_ERROR";
        case TxResult::Invalid: return "INVALID";
    }
    return "UNKNOWN";
}

class CecLink {
public:
    virtual ~CecLink() = default;

    // Blocking transmit. Returns once the frame has been sent or has failed.
    virtual TxResult transmit(const CecFrame& frame) = 0;

    // Pop the next received frame, waiting up to timeoutMs (0 = do not wait).
    // Returns false on timeout. Implementations should return false rather
    // than block past the timeout.
    virtual bool receive(CecFrame* out, uint32_t timeoutMs) = 0;

    // Set the logical address we ACK for on the receive path.
    virtual void setLogicalAddress(uint8_t la) = 0;

    // Monotonic milliseconds.
    virtual uint32_t nowMs() const = 0;
};

}  // namespace cec
