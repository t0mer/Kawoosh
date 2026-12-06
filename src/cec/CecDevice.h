// CEC device logic: address allocation, mandatory replies, and TV power
// tracking (CLAUDE.md sections 5.1 to 5.4). PURE: all bus access goes through
// CecLink, so it is tested natively with a fake bus.
//
// Single-threaded: call start() once, then tick() from the CEC task. Sending
// from another task is not supported; the TvController serializes commands.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "CecFrame.h"
#include "CecLink.h"
#include "CecOpcodes.h"
#include "CecProtocol.h"

namespace cec {

enum class TvState : uint8_t {
    On,
    Standby,
    ToOn,
    ToStandby,
    Unknown,
    Unreachable,
};

inline const char* tvStateName(TvState s) {
    switch (s) {
        case TvState::On: return "on";
        case TvState::Standby: return "standby";
        case TvState::ToOn: return "to_on";
        case TvState::ToStandby: return "to_standby";
        case TvState::Unknown: return "unknown";
        case TvState::Unreachable: return "unreachable";
    }
    return "unknown";
}

struct CecDeviceConfig {
    uint16_t physicalAddress;
    uint8_t deviceType;
    const char* osdName;
    uint32_t vendorId;
    uint8_t cecVersion;
    uint32_t tvPollIntervalMs;
};

struct CecDeviceCounters {
    uint32_t rxFrames = 0;
    uint32_t txAck = 0;
    uint32_t txNack = 0;
    uint32_t txArbLost = 0;
    uint32_t txBusyTimeout = 0;
    uint32_t txLineError = 0;
    uint32_t addressConflicts = 0;
};

class CecDevice {
public:
    using StateCallback = void (*)(void* ctx, TvState from, TvState to);
    // Called for every received frame (tx = false, result = Ack) and every
    // transmitted frame (tx = true, result = the TX outcome).
    using FrameCallback = void (*)(void* ctx, const CecFrame& frame, bool tx, TxResult result);

    CecDevice(CecLink& link, const CecDeviceConfig& cfg);

    // Called whenever the TV state changes. Optional.
    void onStateChange(StateCallback cb, void* ctx);

    // Observe all bus traffic (for the monitor and the frame log). Optional.
    void onFrame(FrameCallback cb, void* ctx);

    // Allocate a logical address, broadcast Report Physical Address, and do
    // the first TV power poll. Returns the chosen logical address (15 if
    // every candidate was taken).
    uint8_t start();

    // Drain received frames, send mandatory replies, and run periodic work
    // (TV polls, post-command re-polls). If another device sends from our
    // logical address, allocation runs again and Report Physical Address is
    // re-broadcast.
    void tick();

    // Send a frame from our logical address. On an ACK to the TV, the state
    // is moved to the expected transition and a re-poll is scheduled.
    TxResult send(uint8_t dest, const uint8_t* payload, size_t len);

    // Send a polling message (header only) to `dest`. ACK means a device is
    // present at that address.
    TxResult poll(uint8_t dest) { return send(dest, nullptr, 0); }

    TvState tvState() const { return state_; }
    uint16_t physicalAddress() const { return cfg_.physicalAddress; }
    uint32_t nowMs() const { return link_.nowMs(); }
    uint8_t logicalAddress() const { return la_; }
    const CecDeviceCounters& counters() const { return counters_; }

private:
    struct Timer {
        bool armed = false;
        uint32_t at = 0;
    };

    void allocateAddress();
    void handleFrame(const CecFrame& f);
    void pollTv();
    void awaitPowerReply(uint32_t timeoutMs);
    void setState(TvState next);
    void noteOutgoing(uint8_t dest, const uint8_t* payload, size_t len);
    void scheduleRepolls(uint32_t now);
    TxResult transmit(const CecFrame& frame);
    TxResult transmit(uint8_t dest, const uint8_t* payload, size_t len);

    CecLink& link_;
    CecDeviceConfig cfg_;
    CecIdentity identity_;
    uint8_t la_ = LA_UNREGISTERED;
    TvState state_ = TvState::Unknown;
    StateCallback cb_ = nullptr;
    void* cbCtx_ = nullptr;
    FrameCallback frameCb_ = nullptr;
    void* frameCbCtx_ = nullptr;

    bool conflictPending_ = false;
    bool gotPowerReply_ = false;
    uint8_t unknownStreak_ = 0;
    bool lastCommandStandby_ = false;
    uint32_t nextPoll_ = 0;
    Timer repoll3_;
    Timer repoll10_;
    CecDeviceCounters counters_;
};

}  // namespace cec
