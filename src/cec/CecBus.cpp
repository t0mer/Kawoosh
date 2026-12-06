#include "CecBus.h"

#include <esp_rom_sys.h>
#include <driver/gpio.h>

#include "CecIram.h"
#include "CecTiming.h"

namespace cec {

namespace {

constexpr uint32_t kRxQueueDepth = 32;
constexpr uint32_t kTxTaskStack = 4096;
constexpr UBaseType_t kTxTaskPriority = 10;
constexpr BaseType_t kTxCore = 1;  // WiFi runs on core 0

inline gpio_num_t pinOf(uint8_t gpio) {
    return static_cast<gpio_num_t>(gpio);
}

inline int64_t nowUsLong() {
    return esp_timer_get_time();
}

// Busy-wait until the absolute time `targetUs`. Timing-critical: no yielding.
inline void waitUntil(int64_t targetUs) {
    while (esp_timer_get_time() < targetUs) {
    }
}

}  // namespace

bool CecBus::begin(uint8_t gpio, uint8_t logicalAddress, uint8_t txRetries) {
    gpio_ = gpio;
    txRetries_ = txRetries > 5 ? 5 : txRetries;
    la_ = logicalAddress;

    rxQueue_ = xQueueCreate(kRxQueueDepth, sizeof(CecFrame));
    txReq_ = xQueueCreate(2, sizeof(CecFrame));
    txRes_ = xQueueCreate(2, sizeof(TxResult));
    if (rxQueue_ == nullptr || txReq_ == nullptr || txRes_ == nullptr) {
        return false;
    }

    // Open-drain with the internal pull-up off: the TV provides the pull-up.
    // Writing 0 drives the line low. Writing 1 releases it. Never drive high.
    gpio_config_t cfg = {};
    cfg.pin_bit_mask = 1ULL << gpio;
    cfg.mode = GPIO_MODE_INPUT_OUTPUT_OD;
    cfg.pull_up_en = GPIO_PULLUP_DISABLE;
    cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    cfg.intr_type = GPIO_INTR_ANYEDGE;
    if (gpio_config(&cfg) != ESP_OK) {
        return false;
    }
    gpio_set_level(pinOf(gpio), 1);

    const esp_err_t isrErr = gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
    if (isrErr != ESP_OK && isrErr != ESP_ERR_INVALID_STATE) {
        return false;  // INVALID_STATE: already installed by the framework
    }
    if (gpio_isr_handler_add(pinOf(gpio), isrThunk, this) != ESP_OK) {
        return false;
    }

    // One-shot timer that releases our ACK pull-down about 1.5 ms after it
    // starts. The Arduino core has no ISR dispatch for esp_timer, so the
    // callback runs in the high-priority esp_timer task. The timer is armed
    // ACK_RELEASE_LEAD_US early to absorb that latency. esp_timer is built
    // into IRAM in this core (CONFIG_ESP_TIMER_IN_IRAM), so arming it from
    // the GPIO ISR is safe.
    esp_timer_create_args_t args = {};
    args.callback = ackReleaseThunk;
    args.arg = this;
    args.dispatch_method = ESP_TIMER_TASK;
    args.name = "cec_ack";
    if (esp_timer_create(&args, &ackTimer_) != ESP_OK) {
        return false;
    }

    if (xTaskCreatePinnedToCore(txTaskEntry, "cec_tx", kTxTaskStack, this, kTxTaskPriority,
                                nullptr, kTxCore) != pdPASS) {
        return false;
    }
    return true;
}

TxResult CecBus::transmit(const CecFrame& frame) {
    TxResult result = TxResult::LineError;
    if (xQueueSend(txReq_, &frame, portMAX_DELAY) != pdTRUE) {
        return result;
    }
    xQueueReceive(txRes_, &result, portMAX_DELAY);
    return result;
}

bool CecBus::receive(CecFrame* out, uint32_t timeoutMs) {
    return xQueueReceive(rxQueue_, out, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}

void CecBus::setLogicalAddress(uint8_t la) {
    la_ = la;
}

bool CecBus::lineHigh() const {
    return gpio_get_level(pinOf(gpio_)) != 0;
}

uint32_t CecBus::nowMs() const {
    return static_cast<uint32_t>(nowUsLong() / 1000);
}

// ---------------------------------------------------------------------------
// Receive path: ISR context. Everything here must be IRAM-resident.
// ---------------------------------------------------------------------------

CEC_IRAM void CecBus::isrThunk(void* arg) {
    static_cast<CecBus*>(arg)->onEdge();
}

CEC_IRAM void CecBus::onEdge() {
    const uint32_t now = static_cast<uint32_t>(esp_timer_get_time());
    lastEdgeUs_ = now;
    edgeCount_ = edgeCount_ + 1;  // single writer (this ISR)

    if (gpio_get_level(pinOf(gpio_)) == 0) {
        // Falling edge. The decoder says whether to ACK this bit.
        if (decoder_.onFall(now, la_, txActive_)) {
            gpio_set_level(pinOf(gpio_), 0);
            esp_timer_start_once(ackTimer_, ACK_LOW_HOLD_US - ACK_RELEASE_LEAD_US);
        }
        return;
    }

    // Rising edge. A completed frame goes to the RX queue. Nothing else here.
    if (decoder_.onRise(now, txActive_)) {
        const CecFrame& frame = decoder_.frame();
        if (frame.initiator != la_) {
            lastWasInitiator_ = false;
        }
        ++counters_.rxFrames;
        BaseType_t woken = pdFALSE;
        xQueueSendFromISR(rxQueue_, &frame, &woken);
        if (woken == pdTRUE) {
            portYIELD_FROM_ISR();
        }
    }
}

void CecBus::ackReleaseThunk(void* arg) {
    static_cast<CecBus*>(arg)->onAckRelease();
}

void CecBus::onAckRelease() {
    // Only release if we are not mid-transmission. A transmit never starts
    // while a follower's ACK is in progress, so this is the normal case.
    if (!txActive_) {
        gpio_set_level(pinOf(gpio_), 1);
    }
}

// ---------------------------------------------------------------------------
// Transmit path: dedicated task on core 1, bit timing by busy-wait.
// ---------------------------------------------------------------------------

void CecBus::txTaskEntry(void* arg) {
    static_cast<CecBus*>(arg)->txLoop();
}

void CecBus::txLoop() {
    for (;;) {
        CecFrame frame;
        if (xQueueReceive(txReq_, &frame, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        const TxResult result = doTransmit(frame);
        switch (result) {
            case TxResult::Ack: ++counters_.txAck; break;
            case TxResult::Nack: ++counters_.txNack; break;
            case TxResult::ArbitrationLost: ++counters_.txArbLost; break;
            case TxResult::BusBusyTimeout: ++counters_.txBusyTimeout; break;
            case TxResult::LineError: ++counters_.txLineError; break;
            case TxResult::Invalid: break;
        }
        xQueueSend(txRes_, &result, portMAX_DELAY);
    }
}

TxResult CecBus::doTransmit(const CecFrame& frame) {
    uint8_t bits[CEC_MAX_BITS];
    const size_t n = cecEncodeBits(frame, bits, sizeof(bits));
    if (n == 0) {
        return TxResult::Invalid;
    }

    const bool broadcast = frame.isBroadcast();
    const uint8_t maxAttempts = static_cast<uint8_t>(1 + txRetries_);
    TxResult last = TxResult::Nack;

    for (uint8_t attempt = 0; attempt < maxAttempts; ++attempt) {
        uint32_t freeBits = SIGNAL_FREE_NEW_BITS;
        if (attempt > 0) {
            freeBits = SIGNAL_FREE_RETRY_BITS;
        } else if (lastWasInitiator_) {
            freeBits = SIGNAL_FREE_LAST_INITIATOR_BITS;
        }
        if (!waitSignalFree(freeBits)) {
            return TxResult::BusBusyTimeout;
        }

        // Keep the RX path out while we drive the line. Reset the decoder
        // before clearing txActive so the ISR never sees a half-built frame.
        txActive_ = true;
        last = sendBits(bits, n, frame.destination);
        decoder_.reset();
        txActive_ = false;
        lastWasInitiator_ = true;

        if (last == TxResult::Ack) {
            return last;
        }
        if (last == TxResult::Nack && broadcast) {
            return last;  // a broadcast rejection is final
        }
        if (last == TxResult::Nack || last == TxResult::ArbitrationLost) {
            continue;  // retry with the short signal-free time
        }
        return last;  // LineError and similar: do not retry
    }
    return last;
}

TxResult CecBus::sendBits(const uint8_t* bits, size_t n, uint8_t destination) {
    const uint8_t pin = gpio_;
    int64_t bitStart = esp_timer_get_time();

    // Start bit: 3.7 ms low, then release. The line must go high promptly.
    gpio_set_level(pinOf(pin), 0);
    waitUntil(bitStart + START_LOW_NOM_US);
    gpio_set_level(pinOf(pin), 1);
    waitUntil(bitStart + START_LOW_NOM_US + LINE_RELEASE_MAX_US);
    if (gpio_get_level(pinOf(pin)) == 0) {
        return TxResult::LineError;
    }
    bitStart += START_TOTAL_US;

    for (size_t pos = 0; pos < n; ++pos) {
        waitUntil(bitStart);
        const bool value = bits[pos] != 0;
        const size_t bitIdx = pos % 10;
        const bool inHeader = pos < 10;

        gpio_set_level(pinOf(pin), 0);
        if (inHeader && bitIdx < 8 && value) {
            // Arbitration: we send a 1 in the header. Release at 0.6 ms, then
            // check the line at the sample point. If it is still low, another
            // initiator is pulling it low and has won.
            waitUntil(bitStart + ONE_LOW_NOM_US);
            gpio_set_level(pinOf(pin), 1);
            waitUntil(bitStart + SAMPLE_POINT_US);
            if (gpio_get_level(pinOf(pin)) == 0) {
                return TxResult::ArbitrationLost;
            }
        } else {
            const uint32_t lowUs = value ? ONE_LOW_NOM_US : ZERO_LOW_NOM_US;
            waitUntil(bitStart + lowUs);
            gpio_set_level(pinOf(pin), 1);
            if (bitIdx == 9) {
                // ACK bit. Sample at 1.05 ms. A high line means "1", which is
                // a NACK for a directed frame and an accept for broadcast.
                waitUntil(bitStart + SAMPLE_POINT_US);
                const uint8_t ackBit = static_cast<uint8_t>(gpio_get_level(pinOf(pin)));
                if (!cecIsAcked(destination, ackBit)) {
                    return TxResult::Nack;
                }
            }
        }
        bitStart += BIT_PERIOD_US;
    }
    return TxResult::Ack;
}

bool CecBus::waitSignalFree(uint32_t bits) {
    const int64_t start = esp_timer_get_time();
    const uint32_t needUs = bits * BIT_PERIOD_US;
    for (;;) {
        const int64_t now = esp_timer_get_time();
        const uint32_t sinceEdge = static_cast<uint32_t>(now) - lastEdgeUs_;
        if (gpio_get_level(pinOf(gpio_)) != 0 && sinceEdge >= needUs) {
            return true;
        }
        if (now - start > static_cast<int64_t>(TX_BUSY_TIMEOUT_MS) * 1000) {
            return false;
        }
        esp_rom_delay_us(100);
    }
}

}  // namespace cec
