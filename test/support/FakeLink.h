// Scripted CecLink for host tests: transmit results are consumed in order
// (default ACK), received frames come from `rx`, and time only moves when the
// test or a receive timeout moves it.
#pragma once

#include <deque>
#include <vector>

#include "CecFrame.h"
#include "CecLink.h"

namespace cec {

class FakeLink : public CecLink {
public:
    std::vector<CecFrame> sent;
    std::vector<TxResult> script;
    std::deque<CecFrame> rx;
    uint32_t now = 1000;
    uint8_t la = 0xFF;

    TxResult transmit(const CecFrame& frame) override {
        sent.push_back(frame);
        if (!script.empty()) {
            const TxResult r = script.front();
            script.erase(script.begin());
            return r;
        }
        return TxResult::Ack;
    }

    bool receive(CecFrame* out, uint32_t timeoutMs) override {
        if (!rx.empty()) {
            *out = rx.front();
            rx.pop_front();
            return true;
        }
        now += timeoutMs;
        return false;
    }

    void setLogicalAddress(uint8_t addr) override { la = addr; }
    uint32_t nowMs() const override { return now; }

    // Number of sent frames to `dest` whose opcode is `op`.
    int countSent(uint8_t dest, uint8_t op) const {
        int n = 0;
        for (const auto& f : sent) {
            if (f.destination == dest && f.hasOpcode() && f.opcode() == op) {
                ++n;
            }
        }
        return n;
    }
};

}  // namespace cec
