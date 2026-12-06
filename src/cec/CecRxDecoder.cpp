#include "CecRxDecoder.h"

#include "CecTiming.h"

namespace cec {

CEC_IRAM void CecRxDecoder::reset() {
    state_ = State::Idle;
    bitIdx_ = 0;
    acc_ = 0;
    accBits_ = 0;
    eom_ = false;
}

CEC_IRAM bool CecRxDecoder::onFall(uint32_t nowUs, uint8_t ourLa, bool txActive) {
    // A gap longer than the idle timeout means the frame was abandoned.
    if (state_ == State::InFrame && static_cast<uint32_t>(nowUs - lastEdgeUs_) > RX_IDLE_TIMEOUT_US) {
        reset();
    }
    lastEdgeUs_ = nowUs;
    fallUs_ = nowUs;

    if (txActive) {
        reset();
        return false;
    }
    if (state_ != State::InFrame) {
        return false;
    }
    // Only the ACK bit (position 9 of a block) can need a pull-down.
    if (bitIdx_ % 10 != 9) {
        return false;
    }
    // Address 15 is broadcast: we never ACK it. Our own address is 0..14.
    if (ourLa >= 0xF) {
        return false;
    }
    return frame_.destination == ourLa;
}

CEC_IRAM bool CecRxDecoder::onRise(uint32_t nowUs, bool txActive) {
    const uint32_t lowUs = nowUs - fallUs_;
    lastEdgeUs_ = nowUs;

    if (txActive) {
        reset();
        return false;
    }

    const PulseKind kind = classifyLow(lowUs);

    if (state_ == State::Idle) {
        if (kind == PulseKind::Start) {
            state_ = State::InFrame;
            bitIdx_ = 0;
            acc_ = 0;
            accBits_ = 0;
            eom_ = false;
            startUs_ = fallUs_;
            frame_ = CecFrame{};
        }
        return false;
    }

    const uint16_t pos = bitIdx_ % 10;
    const uint8_t block = static_cast<uint8_t>(bitIdx_ / 10);

    if (pos < 8 || pos == 8) {
        if (kind != PulseKind::Zero && kind != PulseKind::One) {
            reset();
            return false;
        }
        const uint8_t bit = (kind == PulseKind::One) ? 1 : 0;
        if (pos < 8) {
            acc_ = static_cast<uint8_t>((acc_ << 1) | bit);
            if (++accBits_ == 8) {
                const bool ok = storeByte(block, acc_);
                accBits_ = 0;
                acc_ = 0;
                if (!ok) {
                    reset();
                    return false;
                }
            }
        } else {
            eom_ = (bit == 1);
        }
        ++bitIdx_;
        return false;
    }

    // Position 9: ACK bit. A follower that ACKs holds the line low for its
    // full window, so a long low means 0 (ACK). A short low means 1.
    const uint8_t ackBit = (lowUs >= ZERO_LOW_MIN_US) ? 0 : 1;
    const bool acked = cecIsAcked(frame_.destination, ackBit);

    if (!eom_) {
        if (static_cast<size_t>(block) + 1 >= CEC_MAX_BLOCKS) {
            reset();
            return false;
        }
        ++bitIdx_;
        return false;
    }

    frame_.length = block;
    frame_.ack = acked;
    frame_.timestampMs = startUs_ / 1000;
    state_ = State::Idle;
    return true;
}

CEC_IRAM bool CecRxDecoder::storeByte(uint8_t block, uint8_t byte) {
    if (block == 0) {
        frame_.initiator = static_cast<uint8_t>(byte >> 4);
        frame_.destination = static_cast<uint8_t>(byte & 0x0F);
        return true;
    }
    if (static_cast<size_t>(block) - 1 >= CEC_MAX_PAYLOAD) {  // block >= 1 here
        return false;
    }
    frame_.payload[block - 1] = byte;
    frame_.length = block;
    return true;
}

}  // namespace cec
