#include "SerialCli.h"

#include "../cec/CecOpcodes.h"
#include "CliParse.h"

namespace {

// Standard CEC 1.4 logical address roles, for the scan output.
const char* const kAddressNames[16] = {
    "TV",          "Recording 1", "Recording 2", "Tuner 1",    "Playback 1",   "Audio system",
    "Tuner 2",     "Tuner 3",     "Playback 2",  "Recording 3", "Tuner 4",     "Playback 3",
    "Reserved",    "Reserved",    "Specific use", "Broadcast",
};

}  // namespace

SerialCli::SerialCli(Stream& io, cec::CecDevice& device, TvController& tv,
                     const cec::CecLogView& log, const char* version)
    : io_(io), device_(device), tv_(tv), log_(log), version_(version) {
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

void SerialCli::printFrame(const cec::CecLogEntry& entry) {
    char text[96];
    cec::cecFormatLogEntry(entry, text, sizeof(text));
    io_.println(text);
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
            printResult("on", tv_.turnOn());
            return;
        case CliCommand::Off:
            printResult("off", tv_.turnOff());
            return;
        case CliCommand::Toggle:
            printResult("toggle", tv_.toggle());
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
    io_.println("  status                device and TV status");
    io_.println("  on | off | toggle     TV power");
    io_.println("  send <dest> <hex>     raw frame, e.g. 'send 0 8f' (dest 0-15)");
    io_.println("  scan                  poll addresses 0-14, list devices that answer");
    io_.println("  mon on|off            live decoded bus traffic");
    io_.println("  log                   last frames from the log buffer");
    io_.println("  reboot                restart the ESP32");
}

void SerialCli::cmdStatus() {
    const uint16_t pa = device_.physicalAddress();
    const cec::CecDeviceCounters& c = device_.counters();
    io_.printf("Kawoosh %s, uptime %lu s\n", version_, static_cast<unsigned long>(millis() / 1000));
    io_.printf("CEC logical address %u (%s), physical address %u.%u.%u.%u\n",
               device_.logicalAddress(), kAddressNames[device_.logicalAddress() & 0xF],
               (pa >> 12) & 0xF, (pa >> 8) & 0xF, (pa >> 4) & 0xF, pa & 0xF);
    io_.printf("TV %s\n", cec::tvStateName(device_.tvState()));
    io_.printf("RX frames %lu | TX ack %lu, nack %lu, arbitration lost %lu, busy %lu, line error %lu\n",
               static_cast<unsigned long>(c.rxFrames), static_cast<unsigned long>(c.txAck),
               static_cast<unsigned long>(c.txNack), static_cast<unsigned long>(c.txArbLost),
               static_cast<unsigned long>(c.txBusyTimeout),
               static_cast<unsigned long>(c.txLineError));
}

void SerialCli::cmdSend(const char* args) {
    uint8_t dest = 0;
    uint8_t bytes[cec::CEC_MAX_PAYLOAD];
    size_t len = 0;
    if (!cliParseSendArgs(args, &dest, bytes, sizeof(bytes), &len)) {
        io_.println("usage: send <dest 0-15> <hexbytes>, e.g. 'send 0 8f' or 'send 15 82 10 00'");
        return;
    }
    printResult("send", tv_.sendRaw(dest, bytes, len));
}

void SerialCli::cmdScan() {
    const uint8_t self = device_.logicalAddress();
    io_.println("scanning logical addresses 0-14...");
    int found = 0;
    for (uint8_t addr = 0; addr < 0xF; ++addr) {
        if (addr == self) {
            io_.printf("  %X  %-13s (this device)\n", addr, kAddressNames[addr]);
            continue;
        }
        const cec::TxResult r = device_.poll(addr);
        if (r == cec::TxResult::Ack) {
            io_.printf("  %X  %-13s present\n", addr, kAddressNames[addr]);
            ++found;
        } else if (r != cec::TxResult::Nack) {
            io_.printf("  %X  %-13s %s\n", addr, kAddressNames[addr], cec::txResultName(r));
        }
    }
    io_.printf("%d device(s) answered\n", found);
    if (found == 0) {
        io_.println("hint: no ACK from the TV (0) usually means SimpLink/CEC is off on the TV,");
        io_.println("      or the CEC wire (HDMI pin 13) or ground (pin 17) is not connected.");
    }
}

void SerialCli::cmdMonitor(const char* args) {
    bool on = false;
    if (!cliParseOnOff(args, &on)) {
        io_.printf("monitor is %s. usage: mon on|off\n", monitor_ ? "on" : "off");
        return;
    }
    monitor_ = on;
    io_.printf("monitor %s\n", on ? "on" : "off");
}

void SerialCli::cmdLog() {
    const size_t n = log_.size();
    if (n == 0) {
        io_.println("log is empty");
        return;
    }
    for (size_t i = 0; i < n; ++i) {
        printFrame(log_.at(i));
    }
}

void SerialCli::printResult(const char* action, cec::TxResult result) {
    io_.printf("%s: %s\n", action, cec::txResultName(result));
    if (result == cec::TxResult::LineError) {
        io_.println("LINE_ERROR: the CEC line stayed low. Check the wiring, and that no");
        io_.println("unpowered device on the HDMI chain is pulling the line down.");
    } else if (result == cec::TxResult::Nack && device_.tvState() == cec::TvState::Unreachable) {
        io_.println("hint: the TV did not ACK. Is SimpLink (CEC) enabled on the TV?");
    }
}
