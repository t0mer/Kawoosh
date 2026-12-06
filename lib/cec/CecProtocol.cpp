#include "CecProtocol.h"

#include <string.h>

#include "CecOpcodes.h"

namespace cec {

namespace {

// Report and set opcodes are state, not requests. Aborting them is noise.
bool isReportOpcode(uint8_t op) {
    switch (op) {
        case OP_SET_OSD_NAME:
        case OP_ACTIVE_SOURCE:
        case OP_REPORT_PHYSICAL_ADDRESS:
        case OP_DEVICE_VENDOR_ID:
        case OP_REPORT_POWER_STATUS:
        case OP_CEC_VERSION:
            return true;
        default:
            return false;
    }
}

bool buildReply(const CecIdentity& id, uint8_t destination, const uint8_t* payload,
                size_t len, CecFrame* reply) {
    return cecBuildFrame(reply, id.logicalAddress, destination, payload, len);
}

bool featureAbort(const CecIdentity& id, const CecFrame& in, uint8_t opcode, uint8_t reason,
                  CecFrame* reply) {
    const uint8_t payload[] = {OP_FEATURE_ABORT, opcode, reason};
    return buildReply(id, in.initiator, payload, sizeof(payload), reply);
}

}  // namespace

bool cecAutoResponse(const CecIdentity& id, const CecFrame& in, CecFrame* reply) {
    if (reply == nullptr) {
        return false;
    }
    // Polls carry no opcode. Ignore frames from ourselves or from the
    // unregistered address.
    if (!in.hasOpcode() || in.initiator == id.logicalAddress || in.initiator == LA_BROADCAST) {
        return false;
    }
    // Only frames addressed to us or broadcast concern us.
    if (in.destination != id.logicalAddress && !in.isBroadcast()) {
        return false;
    }

    const uint8_t op = in.opcode();
    const bool broadcast = in.isBroadcast();

    switch (op) {
        case OP_GIVE_PHYSICAL_ADDRESS: {
            const uint8_t payload[] = {
                OP_REPORT_PHYSICAL_ADDRESS,
                static_cast<uint8_t>(id.physicalAddress >> 8),
                static_cast<uint8_t>(id.physicalAddress & 0xFF),
                id.deviceType,
            };
            return buildReply(id, LA_BROADCAST, payload, sizeof(payload), reply);
        }

        case OP_GIVE_DEVICE_VENDOR_ID: {
            const uint8_t payload[] = {
                OP_DEVICE_VENDOR_ID,
                static_cast<uint8_t>((id.vendorId >> 16) & 0xFF),
                static_cast<uint8_t>((id.vendorId >> 8) & 0xFF),
                static_cast<uint8_t>(id.vendorId & 0xFF),
            };
            return buildReply(id, LA_BROADCAST, payload, sizeof(payload), reply);
        }

        case OP_GIVE_OSD_NAME: {
            if (broadcast) {
                return false;
            }
            uint8_t payload[1 + 14] = {};
            payload[0] = OP_SET_OSD_NAME;
            size_t n = 0;
            if (id.osdName != nullptr) {
                n = strnlen(id.osdName, 14);
                memcpy(&payload[1], id.osdName, n);
            }
            return buildReply(id, in.initiator, payload, 1 + n, reply);
        }

        case OP_GET_CEC_VERSION: {
            if (broadcast) {
                return false;
            }
            const uint8_t payload[] = {OP_CEC_VERSION, id.cecVersion};
            return buildReply(id, in.initiator, payload, sizeof(payload), reply);
        }

        case OP_GIVE_DEVICE_POWER_STATUS: {
            if (broadcast) {
                return false;
            }
            // We are always "on" from the bus's point of view.
            const uint8_t payload[] = {OP_REPORT_POWER_STATUS, POWER_ON};
            return buildReply(id, in.initiator, payload, sizeof(payload), reply);
        }

        case OP_GET_MENU_LANGUAGE:
            return false;

        case OP_FEATURE_ABORT:
            // Never answer a Feature Abort, or we get abort storms.
            return false;

        case OP_ABORT:
            if (broadcast) {
                return false;
            }
            return featureAbort(id, in, OP_ABORT, ABORT_REFUSED, reply);

        default:
            if (broadcast || isReportOpcode(op)) {
                return false;
            }
            return featureAbort(id, in, op, ABORT_UNRECOGNIZED, reply);
    }
}

}  // namespace cec
