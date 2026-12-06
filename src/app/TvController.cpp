#include "TvController.h"

#include "../cec/CecFrame.h"
#include "../cec/CecOpcodes.h"

namespace {

constexpr uint32_t kResendImageViewOnAfterMs = 10000;

bool due(uint32_t now, uint32_t at) {
    return static_cast<int32_t>(now - at) >= 0;
}

}  // namespace

TvController::TvController(cec::CecDevice& device, bool sendActiveSource)
    : device_(device), sendActiveSource_(sendActiveSource) {}

cec::TxResult TvController::turnOn() {
    const cec::TxResult result = sendImageViewOn();

    if (sendActiveSource_ && result == cec::TxResult::Ack) {
        const uint16_t pa = device_.physicalAddress();
        const uint8_t activeSource[] = {
            cec::OP_ACTIVE_SOURCE,
            static_cast<uint8_t>(pa >> 8),
            static_cast<uint8_t>(pa & 0xFF),
        };
        device_.send(cec::LA_BROADCAST, activeSource, sizeof(activeSource));
    }

    resendArmed_ = true;
    resendAt_ = device_.nowMs() + kResendImageViewOnAfterMs;
    return result;
}

cec::TxResult TvController::turnOff() {
    resendArmed_ = false;
    const uint8_t standby[] = {cec::OP_STANDBY};
    return device_.send(cec::LA_TV, standby, sizeof(standby));
}

cec::TxResult TvController::toggle() {
    switch (device_.tvState()) {
        case cec::TvState::On:
        case cec::TvState::ToOn:
            return turnOff();
        default:
            return turnOn();
    }
}

cec::TxResult TvController::sendRaw(uint8_t dest, const uint8_t* bytes, size_t len) {
    if (dest > 0xF || len > cec::CEC_MAX_PAYLOAD || (len > 0 && bytes == nullptr)) {
        return cec::TxResult::Invalid;
    }
    return device_.send(dest, bytes, len);
}

void TvController::tick() {
    if (!resendArmed_) {
        return;
    }
    if (device_.tvState() == cec::TvState::On) {
        resendArmed_ = false;
        return;
    }
    if (due(device_.nowMs(), resendAt_)) {
        resendArmed_ = false;  // resend once only
        sendImageViewOn();
    }
}

cec::TxResult TvController::sendImageViewOn() {
    const uint8_t imageViewOn[] = {cec::OP_IMAGE_VIEW_ON};
    return device_.send(cec::LA_TV, imageViewOn, sizeof(imageViewOn));
}
