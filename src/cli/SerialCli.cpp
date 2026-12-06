#include "SerialCli.h"

#include "CliParse.h"

namespace {

// Standard CEC 1.4 logical address roles, for the scan and status output.
const char* const kAddressNames[16] = {
    "TV",          "Recording 1", "Recording 2", "Tuner 1",    "Playback 1",   "Audio system",
    "Tuner 2",     "Tuner 3",     "Playback 2",  "Recording 3", "Tuner 4",     "Playback 3",
    "Reserved",    "Reserved",    "Specific use", "Unregistered",
};

// Kept off the loop task's stack.
cec::CecLogEntry logCopy[CecService::kLogSize];

}  // namespace

SerialCli::SerialCli(Stream& io, CecService& cec, const char* version, StatusExtra extra)
    : io_(io), cec_(cec), version_(version), extra_(extra) {
    line_[0] = '\0';
}

void SerialCli::poll() {
    while (io_.available() > 0) {
        const int c = io_.read();
        if (c < 0) {
            return;
        }
        if (c == '\n' || c == '\r') {
            line_[lineLen_] = '\0';
            if (overflow_) {
                io_.println("error: line too long");
            } else {
                run(line_);
            }
            lineLen_ = 0;
            overflow_ = false;
            continue;
        }
        if (c == 8 || c == 127) {  // backspace / delete
            if (lineLen_ > 0) {
                --lineLen_;
            }
            continue;
        }
        if (lineLen_ + 1 < sizeof(line_)) {
            line_[lineLen_++] = static_cast<char>(c);
        } else {
            overflow_ = true;
        }
    }
}

void SerialCli::run(const char* line) {
    const char* args = nullptr;
    switch (cliParseCommand(line, &args)) {
        case CliCommand::None:
            return;
        case CliCommand::Help:
            cmdHelp();
            return;
        case CliCommand::Status:
            cmdStatus();
            return;
        case CliCommand::On:
            printResult("on", cec_.turnOn());
            return;
        case CliCommand::Off:
            printResult("off", cec_.turnOff());
            return;
        case CliCommand::Toggle:
            printResult("toggle", cec_.toggle());
            return;
        case CliCommand::Send:
            cmdSend(args);
            return;
        case CliCommand::Scan:
            cmdScan();
            return;
        case CliCommand::Monitor:
            cmdMonitor(args);
            return;
        case CliCommand::Log:
            cmdLog();
            return;
        case CliCommand::Line:
            cmdLine();
            return;
        case CliCommand::Reboot:
            io_.println("rebooting");
            io_.flush();
            delay(100);
            ESP.restart();
            return;
        case CliCommand::Unknown:
            io_.printf("unknown command: %s (type 'help')\n", line);
            return;
    }
}

void SerialCli::cmdHelp() {
    io_.println("Commands:");
    io_.println("  help                  this list");
    io_.println("  status                device, TV and network status");
    io_.println("  on | off | toggle     TV power");
    io_.println("  send <dest> <hex>     raw frame, e.g. 'send 0 8f' (dest 0-15)");
    io_.println("  scan                  poll addresses 0-14, list devices that answer");
    io_.println("  mon on|off            live decoded bus traffic");
    io_.println("  log                   last frames from the log buffer");
    io_.println("  line                  check the CEC wiring (samples the pin for 1 s)");
    io_.println("  reboot                restart the ESP32");
}

void SerialCli::cmdStatus() {
    const CecSnapshot s = cec_.snapshot();
    const uint16_t pa = s.physicalAddress;
    io_.printf("Kawoosh %s, uptime %lu s\n", version_, static_cast<unsigned long>(millis() / 1000));
    if (!s.started) {
        io_.println("CEC starting (allocating logical address)");
    } else {
        io_.printf("CEC logical address %u (%s), physical address %u.%u.%u.%u\n", s.logicalAddress,
                   kAddressNames[s.logicalAddress & 0xF], (pa >> 12) & 0xF, (pa >> 8) & 0xF,
                   (pa >> 4) & 0xF, pa & 0xF);
        io_.printf("TV %s\n", cec::tvStateName(s.tvState));
    }
    const cec::CecDeviceCounters& c = s.counters;
    io_.printf("RX frames %lu | TX ack %lu, nack %lu, arbitration lost %lu, busy %lu, line error %lu\n",
               static_cast<unsigned long>(c.rxFrames), static_cast<unsigned long>(c.txAck),
               static_cast<unsigned long>(c.txNack), static_cast<unsigned long>(c.txArbLost),
               static_cast<unsigned long>(c.txBusyTimeout),
               static_cast<unsigned long>(c.txLineError));
    if (extra_ != nullptr) {
        extra_(io_);
    }
}

void SerialCli::cmdSend(const char* args) {
    uint8_t dest = 0;
    uint8_t bytes[cec::CEC_MAX_PAYLOAD];
    size_t len = 0;
    if (!cliParseSendArgs(args, &dest, bytes, sizeof(bytes), &len)) {
        io_.println("usage: send <dest 0-15> <hexbytes>, e.g. 'send 0 8f' or 'send 15 82 10 00'");
        return;
    }
    printResult("send", cec_.sendRaw(dest, bytes, len));
}

void SerialCli::cmdScan() {
    io_.println("scanning logical addresses 0-14...");
    uint16_t present = 0;
    if (!cec_.scan(&present)) {
        io_.println("scan timed out (CEC task busy)");
        return;
    }
    const uint8_t self = cec_.snapshot().logicalAddress;
    int found = 0;
    for (uint8_t addr = 0; addr < 0xF; ++addr) {
        if (addr == self) {
            io_.printf("  %X  %-13s (this device)\n", addr, kAddressNames[addr]);
        } else if (present & (1u << addr)) {
            io_.printf("  %X  %-13s present\n", addr, kAddressNames[addr]);
            ++found;
        }
    }
    io_.printf("%d device(s) answered\n", found);
    if ((present & 1u) == 0) {
        io_.println("hint: no ACK from the TV (0) usually means SimpLink/CEC is off on the TV,");
        io_.println("      or the CEC wire (HDMI pin 13) or ground (pin 17) is not connected.");
    }
}

void SerialCli::cmdMonitor(const char* args) {
    bool on = false;
    if (!cliParseOnOff(args, &on)) {
        io_.printf("monitor is %s. usage: mon on|off\n", cec_.monitor() ? "on" : "off");
        return;
    }
    cec_.setMonitor(on);
    io_.printf("monitor %s\n", on ? "on" : "off");
}

void SerialCli::cmdLog() {
    const size_t n = cec_.copyLog(logCopy, CecService::kLogSize);
    if (n == 0) {
        io_.println("log is empty");
        return;
    }
    char line[96];
    for (size_t i = 0; i < n; ++i) {
        cec::cecFormatLogEntry(logCopy[i], line, sizeof(line));
        io_.println(line);
    }
}

void SerialCli::cmdLine() {
    // Blocks the loop task for about 1 s. Fine for a manual diagnostic; the
    // CEC task keeps running on its own.
    constexpr uint32_t kSamples = 1000;
    const cec::CecBus& bus = cec_.bus();
    const uint32_t edgesBefore = bus.edgeCount();
    uint32_t high = 0;
    for (uint32_t i = 0; i < kSamples; ++i) {
        if (bus.lineHigh()) {
            ++high;
        }
        delay(1);
    }
    const uint32_t edges = bus.edgeCount() - edgesBefore;
    io_.printf("GPIO%u: high in %lu of %lu samples, %lu edges in about 1 s\n", bus.gpio(),
               static_cast<unsigned long>(high), static_cast<unsigned long>(kSamples),
               static_cast<unsigned long>(edges));
    switch (cliLineVerdict(high, kSamples)) {
        case LineVerdict::PulledUp:
            io_.println(edges > 0 ? "OK: pulled up, with bus traffic."
                                  : "OK: pulled up and idle. The wiring looks right.");
            return;
        case LineVerdict::StuckLow:
            io_.println("STUCK LOW: no pull-up on this pin. Check that it goes to HDMI pin 13");
            io_.println("(not a ground or shield pin), that SimpLink is on, and that the TV is on.");
            return;
        case LineVerdict::Floating:
            io_.println("FLOATING: the level keeps changing with no real pull-up. Check that");
            io_.println("ground goes to HDMI pin 17 and the CEC wire to pin 13.");
            return;
    }
}

void SerialCli::printResult(const char* action, cec::TxResult result) {
    io_.printf("%s: %s\n", action, cec::txResultName(result));
    if (result == cec::TxResult::LineError) {
        io_.println("LINE_ERROR: the CEC line stayed low. Check the wiring, and that no");
        io_.println("unpowered device on the HDMI chain is pulling the line down.");
    } else if (result == cec::TxResult::Nack &&
               cec_.snapshot().tvState == cec::TvState::Unreachable) {
        io_.println("hint: the TV did not ACK. Is SimpLink (CEC) enabled on the TV?");
    }
}
