// CEC frame model, bit-level encode/decode and helpers. PURE: no hardware
// includes, so it is testable natively (CLAUDE.md sections 4.2 and 6.4).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "CecIram.h"

namespace cec {

// A frame is 1..16 blocks. Block 0 is the header; the remaining blocks are
// the payload (opcode first, then operands). So at most 15 payload bytes.
constexpr size_t CEC_MAX_PAYLOAD = 15;
constexpr size_t CEC_MAX_BLOCKS = 16;
// Each block is 8 data bits + EOM + ACK.
constexpr size_t CEC_BITS_PER_BLOCK = 10;
constexpr size_t CEC_MAX_BITS = CEC_MAX_BLOCKS * CEC_BITS_PER_BLOCK;

struct CecFrame {
    uint8_t initiator = 0;
    uint8_t destination = 0;
    // Payload bytes after the header. 0 means a polling message (header only).
    uint8_t length = 0;
    // payload[0] is the opcode whenever length > 0.
    uint8_t payload[CEC_MAX_PAYLOAD] = {};
    // Set by the receiver: true if the frame was acknowledged by our side.
    bool ack = false;
    uint32_t timestampMs = 0;

    bool isPoll() const { return length == 0; }
    bool isBroadcast() const { return destination == 0xF; }
    bool hasOpcode() const { return length > 0; }
    uint8_t opcode() const { return length > 0 ? payload[0] : 0; }
    // Operand bytes (after the opcode). Empty when there is no opcode.
    const uint8_t* operands() const { return length > 1 ? &payload[1] : payload; }
    uint8_t operandCount() const { return length > 1 ? static_cast<uint8_t>(length - 1) : 0; }
    const char* opcodeName() const;
};

// Build a frame, validating addresses and payload size. Returns false if
// initiator/destination exceed 0xF or payloadLen exceeds CEC_MAX_PAYLOAD.
bool cecBuildFrame(CecFrame* out, uint8_t initiator, uint8_t destination,
                   const uint8_t* payload, size_t payloadLen);

// Encode to one bit per entry (value 0 or 1), MSB first within each byte.
// Each block contributes 8 data bits, then EOM, then ACK. The ACK bit is
// written as 1 (released). Returns the bit count, or 0 on invalid input or
// when `cap` is too small.
size_t cecEncodeBits(const CecFrame& frame, uint8_t* bits, size_t cap);

// Decode a bit array (one bit per entry) produced by cecEncodeBits or by a
// receiver. The ACK bits are ignored here; the caller sets `ack` itself.
// Returns false if the bit count is not a whole number of blocks, the EOM
// bits are malformed, or the frame has too many blocks.
bool cecDecodeBits(const uint8_t* bits, size_t nbits, CecFrame* out);

// Interpret the ACK bit for a block. Directed frames are ACKed by pulling
// the line low (bit 0). Broadcast frames are rejected by pulling it low, so
// a high line (bit 1) means accepted. Returns true if the block was ACKed.
bool cecIsAcked(uint8_t destination, uint8_t ackBit);  // IRAM on the ESP32

// Name of an opcode, or "UNKNOWN" for opcodes not in the table.
const char* cecOpcodeName(uint8_t opcode);

// Parse a hex string such as "8f" or "0A1B" (no separators, even length)
// into bytes. Returns false on bad characters, odd length, or overflow.
bool cecHexToBytes(const char* hex, uint8_t* out, size_t cap, size_t* outLen);

// Write bytes as lowercase hex into `out` (needs 2*len+1 bytes).
void cecBytesToHex(const uint8_t* bytes, size_t len, char* out, size_t outCap);

}  // namespace cec
