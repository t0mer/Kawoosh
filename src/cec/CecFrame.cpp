#include "CecFrame.h"

#include "CecOpcodes.h"

namespace cec {

namespace {

struct OpcodeName {
    uint8_t opcode;
    const char* name;
};

constexpr OpcodeName kOpcodeNames[] = {
    {OP_FEATURE_ABORT, "FEATURE_ABORT"},
    {OP_IMAGE_VIEW_ON, "IMAGE_VIEW_ON"},
    {OP_TEXT_VIEW_ON, "TEXT_VIEW_ON"},
    {OP_STANDBY, "STANDBY"},
    {OP_GIVE_OSD_NAME, "GIVE_OSD_NAME"},
    {OP_SET_OSD_NAME, "SET_OSD_NAME"},
    {OP_ACTIVE_SOURCE, "ACTIVE_SOURCE"},
    {OP_GIVE_PHYSICAL_ADDRESS, "GIVE_PHYSICAL_ADDRESS"},
    {OP_REPORT_PHYSICAL_ADDRESS, "REPORT_PHYSICAL_ADDRESS"},
    {OP_SET_STREAM_PATH, "SET_STREAM_PATH"},
    {OP_DEVICE_VENDOR_ID, "DEVICE_VENDOR_ID"},
    {OP_GIVE_DEVICE_VENDOR_ID, "GIVE_DEVICE_VENDOR_ID"},
    {OP_GIVE_DEVICE_POWER_STATUS, "GIVE_DEVICE_POWER_STATUS"},
    {OP_REPORT_POWER_STATUS, "REPORT_POWER_STATUS"},
    {OP_GET_MENU_LANGUAGE, "GET_MENU_LANGUAGE"},
    {OP_CEC_VERSION, "CEC_VERSION"},
    {OP_GET_CEC_VERSION, "GET_CEC_VERSION"},
    {OP_ABORT, "ABORT"},
};

int hexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

}  // namespace

const char* CecFrame::opcodeName() const {
    if (!hasOpcode()) {
        return "POLL";
    }
    return cecOpcodeName(opcode());
}

const char* cecOpcodeName(uint8_t opcode) {
    for (const auto& entry : kOpcodeNames) {
        if (entry.opcode == opcode) {
            return entry.name;
        }
    }
    return "UNKNOWN";
}

bool cecBuildFrame(CecFrame* out, uint8_t initiator, uint8_t destination,
                   const uint8_t* payload, size_t payloadLen) {
    if (out == nullptr || initiator > 0xF || destination > 0xF) {
        return false;
    }
    if (payloadLen > CEC_MAX_PAYLOAD || (payloadLen > 0 && payload == nullptr)) {
        return false;
    }
    *out = CecFrame{};
    out->initiator = initiator;
    out->destination = destination;
    out->length = static_cast<uint8_t>(payloadLen);
    for (size_t i = 0; i < payloadLen; ++i) {
        out->payload[i] = payload[i];
    }
    return true;
}

size_t cecEncodeBits(const CecFrame& frame, uint8_t* bits, size_t cap) {
    if (bits == nullptr || frame.initiator > 0xF || frame.destination > 0xF ||
        frame.length > CEC_MAX_PAYLOAD) {
        return 0;
    }
    const size_t blocks = 1 + frame.length;
    const size_t nbits = blocks * CEC_BITS_PER_BLOCK;
    if (nbits > cap) {
        return 0;
    }

    size_t pos = 0;
    for (size_t block = 0; block < blocks; ++block) {
        uint8_t byte;
        if (block == 0) {
            byte = static_cast<uint8_t>((frame.initiator << 4) | frame.destination);
        } else {
            byte = frame.payload[block - 1];
        }
        for (int bit = 7; bit >= 0; --bit) {
            bits[pos++] = (byte >> bit) & 0x1;
        }
        // EOM marks the last block.
        bits[pos++] = (block == blocks - 1) ? 1 : 0;
        // ACK bit is released (1); the addressed follower drives it low.
        bits[pos++] = 1;
    }
    return pos;
}

bool cecDecodeBits(const uint8_t* bits, size_t nbits, CecFrame* out) {
    if (bits == nullptr || out == nullptr) {
        return false;
    }
    if (nbits == 0 || nbits % CEC_BITS_PER_BLOCK != 0 || nbits > CEC_MAX_BITS) {
        return false;
    }
    const size_t blocks = nbits / CEC_BITS_PER_BLOCK;

    uint8_t bytes[CEC_MAX_BLOCKS] = {};
    for (size_t block = 0; block < blocks; ++block) {
        const size_t base = block * CEC_BITS_PER_BLOCK;
        uint8_t byte = 0;
        for (size_t bit = 0; bit < 8; ++bit) {
            byte = static_cast<uint8_t>((byte << 1) | (bits[base + bit] & 0x1));
        }
        bytes[block] = byte;

        const uint8_t eom = bits[base + 8] & 0x1;
        const bool last = (block == blocks - 1);
        if (eom != (last ? 1 : 0)) {
            return false;
        }
    }

    CecFrame frame{};
    frame.initiator = static_cast<uint8_t>(bytes[0] >> 4);
    frame.destination = static_cast<uint8_t>(bytes[0] & 0x0F);
    frame.length = static_cast<uint8_t>(blocks - 1);
    for (size_t i = 1; i < blocks; ++i) {
        frame.payload[i - 1] = bytes[i];
    }
    *out = frame;
    return true;
}

CEC_IRAM bool cecIsAcked(uint8_t destination, uint8_t ackBit) {
    if (destination == LA_BROADCAST) {
        return (ackBit & 0x1) == 1;
    }
    return (ackBit & 0x1) == 0;
}

bool cecHexToBytes(const char* hex, uint8_t* out, size_t cap, size_t* outLen) {
    if (hex == nullptr || out == nullptr || outLen == nullptr) {
        return false;
    }
    size_t digits = 0;
    while (hex[digits] != '\0') {
        ++digits;
    }
    if (digits % 2 != 0 || digits / 2 > cap) {
        return false;
    }
    for (size_t i = 0; i < digits; i += 2) {
        const int hi = hexNibble(hex[i]);
        const int lo = hexNibble(hex[i + 1]);
        if (hi < 0 || lo < 0) {
            return false;
        }
        out[i / 2] = static_cast<uint8_t>((hi << 4) | lo);
    }
    *outLen = digits / 2;
    return true;
}

void cecBytesToHex(const uint8_t* bytes, size_t len, char* out, size_t outCap) {
    static const char kDigits[] = "0123456789abcdef";
    if (out == nullptr || outCap == 0) {
        return;
    }
    size_t pos = 0;
    for (size_t i = 0; i < len && pos + 2 < outCap; ++i) {
        out[pos++] = kDigits[(bytes[i] >> 4) & 0xF];
        out[pos++] = kDigits[bytes[i] & 0xF];
    }
    out[pos] = '\0';
}

}  // namespace cec
