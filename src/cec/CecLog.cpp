#include "CecLog.h"

#include <stdio.h>

namespace cec {

namespace {

// Appends to a fixed buffer, tracking position and never overflowing.
struct Writer {
    char* out;
    size_t cap;
    size_t pos;

    void put(const char* text) {
        while (*text != '\0' && pos + 1 < cap) {
            out[pos++] = *text++;
        }
        out[pos] = '\0';
    }

    void putLower(const char* text) {
        while (*text != '\0' && pos + 1 < cap) {
            const char c = *text++;
            out[pos++] = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        }
        out[pos] = '\0';
    }

    void putf(const char* fmt, unsigned long a, unsigned long b = 0) {
        char tmp[24];
        snprintf(tmp, sizeof(tmp), fmt, a, b);
        put(tmp);
    }
};

}  // namespace

size_t cecFormatLogEntry(const CecLogEntry& entry, char* out, size_t cap) {
    if (out == nullptr || cap == 0) {
        return 0;
    }
    Writer w{out, cap, 0};
    out[0] = '\0';

    const CecFrame& f = entry.frame;
    w.putf("%lu ", static_cast<unsigned long>(f.timestampMs));
    w.put(entry.tx ? "TX " : "RX ");
    w.putf("%lX->%lX ", f.initiator, f.destination);

    if (f.hasOpcode()) {
        w.putf("0x%02lX ", f.opcode());
        w.put(f.opcodeName());
    } else {
        w.put("POLL");
    }

    w.put(" [");
    for (uint8_t i = 0; i < f.operandCount(); ++i) {
        w.putf(i == 0 ? "%02lx" : " %02lx", f.operands()[i]);
    }
    w.put("] ");

    if (entry.tx) {
        w.putLower(txResultName(entry.result));
    } else {
        w.put(f.ack ? "ack" : "nack");
    }
    return w.pos;
}

}  // namespace cec
