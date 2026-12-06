// Fixed-size ring buffer of recent CEC frames and the one-line log format
// (CLAUDE.md section 6.4). PURE: no hardware, no allocation.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "CecFrame.h"
#include "CecLink.h"

namespace cec {

struct CecLogEntry {
    CecFrame frame;
    bool tx = false;
    TxResult result = TxResult::Ack;  // meaningful for tx entries only
};

// Read-only view of a log, so readers do not depend on its capacity.
class CecLogView {
public:
    virtual ~CecLogView() = default;
    virtual size_t size() const = 0;
    // i = 0 is the oldest entry still held.
    virtual const CecLogEntry& at(size_t i) const = 0;
};

// Keeps the most recent N entries; the oldest is overwritten when full.
template <size_t N>
class CecLog : public CecLogView {
public:
    void add(const CecFrame& frame, bool tx, TxResult result) {
        CecLogEntry& e = entries_[head_];
        e.frame = frame;
        e.tx = tx;
        e.result = result;
        head_ = (head_ + 1) % N;
        if (count_ < N) {
            ++count_;
        }
    }

    size_t size() const override { return count_; }
    static constexpr size_t capacity() { return N; }

    const CecLogEntry& at(size_t i) const override {
        const size_t oldest = (head_ + N - count_) % N;
        return entries_[(oldest + i) % N];
    }

private:
    CecLogEntry entries_[N];
    size_t head_ = 0;
    size_t count_ = 0;
};

// Format one entry, e.g. "12345 RX 0->F 0x90 REPORT_POWER_STATUS [01] ack".
// Polls print "POLL" in place of the opcode. TX entries end with the TX
// result in lowercase. Always NUL-terminates; returns the length written.
size_t cecFormatLogEntry(const CecLogEntry& entry, char* out, size_t cap);

}  // namespace cec
