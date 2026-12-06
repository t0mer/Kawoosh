// Mandatory CEC auto-responses (CLAUDE.md section 5.3). PURE: frame in,
// optional reply frame out. No hardware, no state, so it runs natively.
#pragma once

#include <stdint.h>

#include "CecFrame.h"

namespace cec {

// Our identity as advertised on the bus.
struct CecIdentity {
    uint8_t logicalAddress;
    uint16_t physicalAddress;
    uint8_t deviceType;
    const char* osdName;  // ASCII, at most 14 characters are sent
    uint32_t vendorId;    // 24-bit
    uint8_t cecVersion;
};

// Decide whether `in` needs a mandatory reply. If it does, fill `*reply`
// and return true. Rules:
//  - Ignore polling messages and frames from ourselves or from address 15.
//  - Ignore frames not addressed to us, except broadcasts.
//  - Give Physical Address (0x83) and Give Device Vendor ID (0x8C) get
//    a broadcast reply, whether sent to us or to all.
//  - Other directed-only queries are ignored when broadcast.
//  - Never answer a Feature Abort (0x00).
//  - Never Feature Abort a broadcast.
//  - Get Menu Language (0x91) is ignored (we are not a TV).
//  - Unknown directed opcodes get Feature Abort, reason "unrecognized".
bool cecAutoResponse(const CecIdentity& id, const CecFrame& in, CecFrame* reply);

}  // namespace cec
