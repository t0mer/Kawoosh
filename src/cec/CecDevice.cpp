#include "CecDevice.h"

#include "CecOpcodes.h"

namespace cec {

namespace {

constexpr uint32_t kPowerReplyTimeoutMs = 1000;
constexpr uint32_t kRepollAfterCommandMs = 3000;
constexpr uint32_t kSecondRepollAfterCommandMs = 10000;
// Consecutive unanswered polls after a Standby before we assume standby.
constexpr uint8_t kUnknownsBeforeStandby = 2;
constexpr uint8_t kPollCandidates[] = {LA_PLAYBACK_1, LA_PLAYBACK_2, LA_PLAYBACK_3};

// True if `now` has reached `at`, allowing for uint32 wraparound.
bool due(uint32_t now, uint32_t at) {
    return static_cast<int32_t>(now - at) >= 0;
}

TvState stateFromPowerOperand(uint8_t operand) {
    switch (operand) {
        case POWER_ON: return TvState::On;
        case POWER_STANDBY: return TvState::Standby;
        case POWER_TO_ON: return TvState::ToOn;
        case POWER_TO_STANDBY: return TvState::ToStandby;
        default: return TvState::Unknown;
    }
}

}  // namespace

CecDevice::CecDevice(CecLink& link, const CecDeviceConfig& cfg) : link_(link), cfg_(cfg) {
    identity_.logicalAddress = la_;
    identity_.physicalAddress = cfg_.physicalAddress;
    identity_.deviceType = cfg_.deviceType;
    identity_.osdName = cfg_.osdName;
    identity_.vendorId = cfg_.vendorId;
    identity_.cecVersion = cfg_.cecVersion;
}

void CecDevice::onStateChange(StateCallback cb, void* ctx) {
    cb_ = cb;
    cbCtx_ = ctx;
}

void CecDevice::onFrame(FrameCallback cb, void* ctx) {
    frameCb_ = cb;
    frameCbCtx_ = ctx;
}

uint8_t CecDevice::start() {
    allocateAddress();

    const uint32_t now = link_.nowMs();
    pollTv();
    nextPoll_ = now + cfg_.tvPollIntervalMs;
    return la_;
}

void CecDevice::allocateAddress() {
    // Stop answering for the old address while we look for a new one.
    la_ = LA_UNREGISTERED;
    identity_.logicalAddress = la_;
    link_.setLogicalAddress(la_);

    // Address allocation: a poll with initiator == destination. An ACK means
    // someone already owns the address; a NACK means it is free to claim.
    uint8_t chosen = LA_UNREGISTERED;
    for (uint8_t candidate : kPollCandidates) {
        CecFrame poll;
        if (!cecBuildFrame(&poll, candidate, candidate, nullptr, 0)) {
            continue;
        }
        if (transmit(poll) == TxResult::Nack) {
            chosen = candidate;
            break;
        }
    }

    la_ = chosen;
    identity_.logicalAddress = la_;
    link_.setLogicalAddress(la_);

    const uint8_t report[] = {
        OP_REPORT_PHYSICAL_ADDRESS,
        static_cast<uint8_t>(cfg_.physicalAddress >> 8),
        static_cast<uint8_t>(cfg_.physicalAddress & 0xFF),
        cfg_.deviceType,
    };
    transmit(LA_BROADCAST, report, sizeof(report));
}

void CecDevice::tick() {
    CecFrame f;
    while (link_.receive(&f, 0)) {
        ++counters_.rxFrames;
        handleFrame(f);
    }

    if (conflictPending_) {
        conflictPending_ = false;
        ++counters_.addressConflicts;
        allocateAddress();
    }

    const uint32_t now = link_.nowMs();
    if (repoll3_.armed && due(now, repoll3_.at)) {
        repoll3_.armed = false;
        pollTv();
    }
    if (repoll10_.armed && due(now, repoll10_.at)) {
        repoll10_.armed = false;
        pollTv();
    }
    if (due(now, nextPoll_)) {
        nextPoll_ = now + cfg_.tvPollIntervalMs;
        pollTv();
    }
}

TxResult CecDevice::send(uint8_t dest, const uint8_t* payload, size_t len) {
    const TxResult result = transmit(dest, payload, len);
    if (result == TxResult::Ack) {
        noteOutgoing(dest, payload, len);
    }
    return result;
}

void CecDevice::handleFrame(const CecFrame& f) {
    if (frameCb_ != nullptr) {
        frameCb_(frameCbCtx_, f, false, TxResult::Ack);
    }
    // Our own transmissions never reach the receive path, so a frame from our
    // address means another device claimed it too. Re-allocate from tick(),
    // outside the receive loop. Address 15 is shared by design.
    if (la_ != LA_UNREGISTERED && f.initiator == la_) {
        conflictPending_ = true;
        return;
    }
    if (f.hasOpcode()) {
        const bool fromTv = f.initiator == LA_TV;
        switch (f.opcode()) {
            case OP_REPORT_POWER_STATUS:
                if (fromTv && f.length >= 2) {
                    gotPowerReply_ = true;
                    unknownStreak_ = 0;
                    setState(stateFromPowerOperand(f.payload[1]));
                }
                break;
            case OP_STANDBY:
                if (fromTv || f.isBroadcast()) {
                    setState(TvState::Standby);
                }
                break;
            case OP_IMAGE_VIEW_ON:
            case OP_TEXT_VIEW_ON:
                if (f.destination == LA_TV) {
                    setState(TvState::ToOn);
                }
                break;
            case OP_ACTIVE_SOURCE:
            case OP_SET_STREAM_PATH:
                if (fromTv) {
                    setState(TvState::On);
                }
                break;
            default:
                break;
        }
    }

    // Replies are sent from here, in the CEC task, never from the ISR.
    identity_.logicalAddress = la_;
    CecFrame reply;
    if (cecAutoResponse(identity_, f, &reply)) {
        transmit(reply);
    }
}

void CecDevice::pollTv() {
    gotPowerReply_ = false;
    const uint8_t query[] = {OP_GIVE_DEVICE_POWER_STATUS};
    const TxResult r = transmit(LA_TV, query, sizeof(query));

    if (r == TxResult::Nack) {
        unknownStreak_ = 0;
        setState(TvState::Unreachable);
        return;
    }
    if (r != TxResult::Ack) {
        // Bus trouble, not a TV answer. Keep the last known state.
        return;
    }

    awaitPowerReply(kPowerReplyTimeoutMs);
    if (gotPowerReply_) {
        return;  // handleFrame already applied the reported state
    }

    if (unknownStreak_ < 0xFF) {
        ++unknownStreak_;
    }
    if (lastCommandStandby_) {
        // Many LG sets ignore power queries in standby. After a Standby
        // command, two unanswered polls mean it really is in standby.
        if (unknownStreak_ >= kUnknownsBeforeStandby) {
            setState(TvState::Standby);
        }
        // Before that, keep the current state so it does not flicker.
    } else {
        setState(TvState::Unknown);
    }
}

void CecDevice::awaitPowerReply(uint32_t timeoutMs) {
    const uint32_t deadline = link_.nowMs() + timeoutMs;
    while (!gotPowerReply_) {
        const int32_t remaining = static_cast<int32_t>(deadline - link_.nowMs());
        if (remaining <= 0) {
            break;
        }
        CecFrame f;
        if (!link_.receive(&f, static_cast<uint32_t>(remaining))) {
            break;
        }
        ++counters_.rxFrames;
        handleFrame(f);
    }
}

void CecDevice::setState(TvState next) {
    if (next == state_) {
        return;
    }
    const TvState prev = state_;
    state_ = next;
    if (cb_ != nullptr) {
        cb_(cbCtx_, prev, next);
    }
}

void CecDevice::noteOutgoing(uint8_t dest, const uint8_t* payload, size_t len) {
    if (dest != LA_TV || len == 0) {
        return;
    }
    const uint32_t now = link_.nowMs();
    switch (payload[0]) {
        case OP_IMAGE_VIEW_ON:
        case OP_TEXT_VIEW_ON:
            lastCommandStandby_ = false;
            setState(TvState::ToOn);
            scheduleRepolls(now);
            break;
        case OP_STANDBY:
            lastCommandStandby_ = true;
            unknownStreak_ = 0;
            setState(TvState::ToStandby);
            scheduleRepolls(now);
            break;
        default:
            break;
    }
}

void CecDevice::scheduleRepolls(uint32_t now) {
    repoll3_ = Timer{true, now + kRepollAfterCommandMs};
    repoll10_ = Timer{true, now + kSecondRepollAfterCommandMs};
}

TxResult CecDevice::transmit(const CecFrame& frame) {
    const TxResult r = link_.transmit(frame);
    if (frameCb_ != nullptr) {
        CecFrame logged = frame;
        logged.ack = (r == TxResult::Ack);
        logged.timestampMs = link_.nowMs();
        frameCb_(frameCbCtx_, logged, true, r);
    }
    switch (r) {
        case TxResult::Ack: ++counters_.txAck; break;
        case TxResult::Nack: ++counters_.txNack; break;
        case TxResult::ArbitrationLost: ++counters_.txArbLost; break;
        case TxResult::BusBusyTimeout: ++counters_.txBusyTimeout; break;
        case TxResult::LineError: ++counters_.txLineError; break;
        case TxResult::Invalid: break;
    }
    return r;
}

TxResult CecDevice::transmit(uint8_t dest, const uint8_t* payload, size_t len) {
    CecFrame frame;
    if (!cecBuildFrame(&frame, la_, dest, payload, len)) {
        return TxResult::Invalid;
    }
    return transmit(frame);
}

}  // namespace cec
