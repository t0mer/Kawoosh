// Serial CLI parsing (CLAUDE.md section 6.3). PURE: no Serial, so it is tested
// on the host. SerialCli does the I/O and runs the commands.
#pragma once

#include <stddef.h>
#include <stdint.h>

enum class CliCommand : uint8_t {
    None,  // empty line
    Help,
    Status,
    On,
    Off,
    Toggle,
    Send,
    Scan,
    Monitor,
    Log,
    Reboot,
    Line,
    Unknown,
};

// What the 'line' wiring probe concludes from sampling the CEC pin.
enum class LineVerdict : uint8_t {
    PulledUp,  // high almost all the time: wired to a live CEC line
    StuckLow,  // low almost all the time: wrong pin, short, or no pull-up
    Floating,  // mixed: a floating or noisy pin (no pull-up, or no ground)
};

// Classify `high` high readings out of `total` samples. Bad input (total == 0
// or high > total) counts as StuckLow.
LineVerdict cliLineVerdict(uint32_t high, uint32_t total);

// Identify the command word (case-insensitive) of `line`. `*args` is set to
// the rest of the line with leading spaces skipped (never null).
CliCommand cliParseCommand(const char* line, const char** args);

// Parse "send" arguments: "<dest> <hexbytes>". dest is 0..15 as decimal,
// "0x"-prefixed hex, or a single hex digit (so "f" is broadcast). Bytes are
// hex, with optional spaces between them ("8f", "82 10 00"). No bytes means
// a polling message. Returns false on any malformed or out-of-range input.
bool cliParseSendArgs(const char* args, uint8_t* dest, uint8_t* bytes, size_t cap, size_t* len);

// Parse "on" / "off" (case-insensitive).
bool cliParseOnOff(const char* args, bool* on);
