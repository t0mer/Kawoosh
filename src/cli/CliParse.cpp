#include "CliParse.h"

#include "../cec/CecFrame.h"

namespace {

char lower(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

const char* skipSpaces(const char* p) {
    while (*p != '\0' && isSpace(*p)) {
        ++p;
    }
    return p;
}

// True if the word [start, start+len) equals `word`, ignoring case.
bool wordEquals(const char* start, size_t len, const char* word) {
    size_t i = 0;
    for (; i < len; ++i) {
        if (word[i] == '\0' || lower(start[i]) != word[i]) {
            return false;
        }
    }
    return word[i] == '\0';
}

int hexValue(char c) {
    c = lower(c);
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

struct CommandName {
    const char* word;
    CliCommand cmd;
};

constexpr CommandName kCommands[] = {
    {"help", CliCommand::Help},     {"status", CliCommand::Status}, {"on", CliCommand::On},
    {"off", CliCommand::Off},       {"toggle", CliCommand::Toggle}, {"send", CliCommand::Send},
    {"scan", CliCommand::Scan},     {"mon", CliCommand::Monitor},   {"log", CliCommand::Log},
    {"reboot", CliCommand::Reboot}, {"line", CliCommand::Line},
};

}  // namespace

CliCommand cliParseCommand(const char* line, const char** args) {
    static const char kEmpty[] = "";
    if (args != nullptr) {
        *args = kEmpty;
    }
    if (line == nullptr) {
        return CliCommand::None;
    }
    const char* start = skipSpaces(line);
    if (*start == '\0') {
        return CliCommand::None;
    }
    const char* end = start;
    while (*end != '\0' && !isSpace(*end)) {
        ++end;
    }
    if (args != nullptr) {
        *args = skipSpaces(end);
    }
    const size_t len = static_cast<size_t>(end - start);
    for (const auto& c : kCommands) {
        if (wordEquals(start, len, c.word)) {
            return c.cmd;
        }
    }
    return CliCommand::Unknown;
}

bool cliParseSendArgs(const char* args, uint8_t* dest, uint8_t* bytes, size_t cap, size_t* len) {
    if (args == nullptr || dest == nullptr || len == nullptr) {
        return false;
    }
    const char* p = skipSpaces(args);
    const char* tokEnd = p;
    while (*tokEnd != '\0' && !isSpace(*tokEnd)) {
        ++tokEnd;
    }
    const size_t tokLen = static_cast<size_t>(tokEnd - p);
    if (tokLen == 0) {
        return false;
    }

    // Destination: "0x.." hex, all-decimal, or a single hex digit.
    unsigned value = 0;
    if (tokLen > 2 && p[0] == '0' && lower(p[1]) == 'x') {
        for (const char* q = p + 2; q < tokEnd; ++q) {
            const int v = hexValue(*q);
            if (v < 0) return false;
            value = value * 16 + static_cast<unsigned>(v);
            if (value > 0xF) return false;
        }
    } else {
        bool allDecimal = true;
        for (const char* q = p; q < tokEnd; ++q) {
            if (*q < '0' || *q > '9') {
                allDecimal = false;
                break;
            }
        }
        if (allDecimal) {
            for (const char* q = p; q < tokEnd; ++q) {
                value = value * 10 + static_cast<unsigned>(*q - '0');
                if (value > 0xF) return false;
            }
        } else if (tokLen == 1 && hexValue(*p) >= 0) {
            value = static_cast<unsigned>(hexValue(*p));
        } else {
            return false;
        }
    }

    // Bytes: gather hex digits, ignoring spaces, then convert.
    char digits[2 * cec::CEC_MAX_PAYLOAD + 1];
    size_t n = 0;
    for (const char* q = tokEnd; *q != '\0'; ++q) {
        if (isSpace(*q)) {
            continue;
        }
        if (hexValue(*q) < 0 || n + 1 >= sizeof(digits)) {
            return false;
        }
        digits[n++] = *q;
    }
    digits[n] = '\0';

    size_t count = 0;
    if (n > 0) {
        if (bytes == nullptr || !cec::cecHexToBytes(digits, bytes, cap, &count)) {
            return false;
        }
    }
    *dest = static_cast<uint8_t>(value);
    *len = count;
    return true;
}

LineVerdict cliLineVerdict(uint32_t high, uint32_t total) {
    if (total == 0 || high > total) {
        return LineVerdict::StuckLow;
    }
    // Normal traffic keeps the line high well over 90% of the time: a frame
    // is about 40 ms, and its bits are low for at most 1.5 ms of each 2.4 ms.
    const uint64_t pct = static_cast<uint64_t>(high) * 100 / total;
    if (pct >= 90) {
        return LineVerdict::PulledUp;
    }
    if (pct < 10) {
        return LineVerdict::StuckLow;
    }
    return LineVerdict::Floating;
}

bool cliParseOnOff(const char* args, bool* on) {
    if (args == nullptr || on == nullptr) {
        return false;
    }
    const char* p = skipSpaces(args);
    const char* end = p;
    while (*end != '\0' && !isSpace(*end)) {
        ++end;
    }
    if (*skipSpaces(end) != '\0') {
        return false;  // trailing junk
    }
    const size_t len = static_cast<size_t>(end - p);
    if (wordEquals(p, len, "on")) {
        *on = true;
        return true;
    }
    if (wordEquals(p, len, "off")) {
        *on = false;
        return true;
    }
    return false;
}
