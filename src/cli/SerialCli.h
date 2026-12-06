// Serial command line (CLAUDE.md section 6.3), 115200 baud.
// Commands: help, status, on, off, toggle, send <dest> <hexbytes>, scan,
// mon on|off, log, reboot.
#pragma once

#include <Arduino.h>

#include "../app/TvController.h"
#include "../cec/CecDevice.h"
#include "../cec/CecLog.h"

class SerialCli {
public:
    SerialCli(Stream& io, cec::CecDevice& device, TvController& tv, const cec::CecLogView& log,
              const char* version);

    // Read whatever input is available and run each completed line.
    // Non-blocking; call from loop().
    void poll();

    // True while "mon on" is active.
    bool monitorEnabled() const { return monitor_; }

    // Print one frame in the log format. Used by the live monitor.
    void printFrame(const cec::CecLogEntry& entry);

private:
    void run(const char* line);
    void cmdHelp();
    void cmdStatus();
    void cmdSend(const char* args);
    void cmdScan();
    void cmdMonitor(const char* args);
    void cmdLog();
    void printResult(const char* action, cec::TxResult result);

    Stream& io_;
    cec::CecDevice& device_;
    TvController& tv_;
    const cec::CecLogView& log_;
    const char* version_;

    char line_[128];
    size_t lineLen_ = 0;
    bool overflow_ = false;
    bool monitor_ = false;
};
