// ESP32 CEC physical layer (CLAUDE.md section 4). The only code that touches
// GPIO and timers. Implements CecLink for the protocol layer above it.
//
// ESP32 only: it needs ESP-IDF headers, so host tests do not build it.
#pragma once

#include <stdint.h>

#include "CecFrame.h"
#include "CecLink.h"
#include "CecRxDecoder.h"

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

namespace cec {

struct CecBusCounters {
    uint32_t rxFrames = 0;
    uint32_t txAck = 0;
    uint32_t txNack = 0;
    uint32_t txArbLost = 0;
    uint32_t txBusyTimeout = 0;
    uint32_t txLineError = 0;
};

class CecBus : public CecLink {
public:
    // Configure the open-drain pin, the edge ISR, the ACK release timer, and
    // the TX task (pinned to core 1). txRetries is how many times a NACKed or
    // arbitration-lost frame is resent (spec max 5). Returns false on any
    // setup failure.
    bool begin(uint8_t gpio, uint8_t logicalAddress, uint8_t txRetries);

    // Blocking. Hands the frame to the TX task and waits for its result.
    // Call from one task only.
    TxResult transmit(const CecFrame& frame) override;

    bool receive(CecFrame* out, uint32_t timeoutMs) override;
    void setLogicalAddress(uint8_t la) override;
    uint32_t nowMs() const override;

    CecBusCounters counters() const { return counters_; }

    // Wiring diagnostics for the 'line' CLI command. lineHigh() reads the pin
    // now. edgeCount() counts every edge the ISR has seen, ours included.
    bool lineHigh() const;
    uint32_t edgeCount() const { return edgeCount_; }
    uint8_t gpio() const { return gpio_; }

private:
    static void isrThunk(void* arg);
    static void ackReleaseThunk(void* arg);
    static void txTaskEntry(void* arg);

    void onEdge();
    void onAckRelease();
    void txLoop();
    TxResult doTransmit(const CecFrame& frame);
    TxResult sendBits(const uint8_t* bits, size_t n, uint8_t destination);
    bool waitSignalFree(uint32_t bits);

    uint8_t gpio_ = 0;
    uint8_t txRetries_ = 2;
    volatile uint8_t la_ = 0xF;
    volatile bool txActive_ = false;
    volatile bool lastWasInitiator_ = false;
    volatile uint32_t lastEdgeUs_ = 0;
    volatile uint32_t edgeCount_ = 0;

    CecRxDecoder decoder_;
    CecBusCounters counters_;

    QueueHandle_t rxQueue_ = nullptr;
    QueueHandle_t txReq_ = nullptr;
    QueueHandle_t txRes_ = nullptr;
    esp_timer_handle_t ackTimer_ = nullptr;
};

}  // namespace cec
