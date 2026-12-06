// Serial command line (CLAUDE.md section 6.3), 115200 baud.
// Commands: help, status, on, off, toggle, send <dest> <hexbytes>, scan,
// mon on|off, log, line, reboot.
#pragma once

#include <Arduino.h>

#include "../app/CecService.h"

class SerialCli {
public:
    // Optional extra lines for 'status' (Wi-Fi, MQTT). Called with the output.
    using StatusExtra = void (*)(Print& out);

    SerialCli(Stream& io, CecService& cec, const char* version, StatusExtra extra = nullptr);

    // Read whatever input is available and run each completed line.
    // Non-blocking; call from loop().
    void poll();

private:
    void run(const char* line);
    void cmdHelp();
    void cmdStatus();
    void cmdSend(const char* args);
    void cmdScan();
    void cmdMonitor(const char* args);
    void cmdLog();
    void cmdLine();
    void printResult(const char* action, cec::TxResult result);

    Stream& io_;
    CecService& cec_;
    const char* version_;
    StatusExtra extra_;

    char line_[128];
    size_t lineLen_ = 0;
    bool overflow_ = false;
};
