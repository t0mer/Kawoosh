// Runs the CEC device in its own FreeRTOS task, so Wi-Fi, MQTT and HTTP can
// block without delaying CEC replies (CLAUDE.md section 8: network loss must
// never affect CEC). Every TV command goes through one queue (section 5.5).
//
// Callers (serial CLI, HTTP, MQTT) all run in the Arduino loop task. The
// blocking command methods must only be called from that one task.
#pragma once

#include <Arduino.h>

#include "../../config.h"
#include "../cec/CecBus.h"
#include "../cec/CecDevice.h"
#include "../cec/CecLog.h"
#include "TvController.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

// Point-in-time copy of the CEC state, safe to read from any task.
struct CecSnapshot {
    bool started = false;  // address allocation finished
    cec::TvState tvState = cec::TvState::Unknown;
    uint8_t logicalAddress = 0xF;
    uint16_t physicalAddress = 0;
    cec::CecDeviceCounters counters;
};

class CecService {
public:
    static constexpr size_t kLogSize = CEC_LOG_SIZE;

    // Create the device and controller and start the CEC task. Address
    // allocation runs inside the task, so this returns immediately.
    bool begin(cec::CecBus& bus, const cec::CecDeviceConfig& config, bool sendActiveSource);

    // TV commands. Block until the CEC task has run them (a few ms normally,
    // up to about 1 s if a power poll is in progress). Return BusBusyTimeout
    // if the task does not answer in time.
    cec::TxResult turnOn();
    cec::TxResult turnOff();
    cec::TxResult toggle();
    cec::TxResult sendRaw(uint8_t dest, const uint8_t* bytes, size_t len);

    // Poll logical addresses 0..14. Bit n of *present is set if address n
    // answered. Returns false on timeout.
    bool scan(uint16_t* present);

    CecSnapshot snapshot() const;

    // The PHY, for read-only wiring diagnostics. Valid after begin().
    const cec::CecBus& bus() const { return *bus_; }

    // Copy up to `max` of the newest log entries into `out`, oldest first.
    size_t copyLog(cec::CecLogEntry* out, size_t max) const;

    // Print every frame to Serial as it happens ("mon on").
    void setMonitor(bool on) { monitor_ = on; }
    bool monitor() const { return monitor_; }

    // Queue every frame for MQTT ...cec/rx. Frames are dropped if nobody
    // drains the queue with nextForwardedFrame().
    void setForwardFrames(bool on) { forward_ = on; }
    bool nextForwardedFrame(cec::CecLogEntry* out);

private:
    enum class CommandType : uint8_t { On, Off, Toggle, Raw, Scan };

    struct Command {
        uint32_t seq;
        CommandType type;
        uint8_t dest;
        uint8_t len;
        uint8_t bytes[cec::CEC_MAX_PAYLOAD];
    };

    struct Reply {
        uint32_t seq;
        cec::TxResult result;
        uint16_t present;
    };

    static void taskEntry(void* arg);
    static void frameThunk(void* ctx, const cec::CecFrame& f, bool tx, cec::TxResult r);

    void taskLoop();
    void execute(const Command& cmd, Reply* reply);
    bool call(Command cmd, Reply* reply, uint32_t timeoutMs);
    cec::TxResult simple(CommandType type);
    void onFrame(const cec::CecFrame& f, bool tx, cec::TxResult r);
    void publishSnapshot();

    const cec::CecBus* bus_ = nullptr;
    cec::CecDevice* device_ = nullptr;
    TvController* tv_ = nullptr;

    QueueHandle_t commands_ = nullptr;
    QueueHandle_t replies_ = nullptr;
    QueueHandle_t forwarded_ = nullptr;
    SemaphoreHandle_t logMutex_ = nullptr;
    mutable portMUX_TYPE snapLock_ = portMUX_INITIALIZER_UNLOCKED;

    cec::CecLog<kLogSize> log_;
    CecSnapshot snap_;
    uint32_t seq_ = 0;
    volatile bool monitor_ = false;
    volatile bool forward_ = false;
};
