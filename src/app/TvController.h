// TV on/off/toggle on top of CecDevice (CLAUDE.md section 5.5). PURE: no
// hardware, tested with a fake bus.
//
// Not thread-safe. Every caller (serial CLI now, HTTP and MQTT later) runs in
// the Arduino loop task, so calls are already serialized. If a caller ever
// moves to its own task, put a command queue in front of this class.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../cec/CecDevice.h"
#include "../cec/CecLink.h"

class TvController {
public:
    // sendActiveSource: also broadcast Active Source on turnOn(). Off by
    // default because it switches the TV input to our HDMI port.
    TvController(cec::CecDevice& device, bool sendActiveSource);

    // Image View On to the TV. If the TV is not ON within 10 s, it is sent
    // once more from tick().
    cec::TxResult turnOn();

    // Standby to the TV only. Never broadcast: that would put every device
    // on the bus to sleep.
    cec::TxResult turnOff();

    // On/ToOn -> off. Anything else (standby, unknown, unreachable) -> on.
    cec::TxResult toggle();

    // Send arbitrary bytes after the header. dest 0..15, at most 15 bytes.
    // Returns TxResult::Invalid without sending if either is out of range.
    cec::TxResult sendRaw(uint8_t dest, const uint8_t* bytes, size_t len);

    // Call regularly, after CecDevice::tick().
    void tick();

private:
    cec::TxResult sendImageViewOn();

    cec::CecDevice& device_;
    bool sendActiveSource_;
    bool resendArmed_ = false;
    uint32_t resendAt_ = 0;
};
