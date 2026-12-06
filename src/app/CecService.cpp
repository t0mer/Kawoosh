#include "CecService.h"

namespace {

constexpr uint32_t kTaskStack = 6144;
constexpr UBaseType_t kTaskPriority = 4;  // below the CEC TX task (10)
constexpr BaseType_t kTaskCore = 1;       // Wi-Fi runs on core 0
constexpr uint32_t kCommandTimeoutMs = 3000;
constexpr uint32_t kScanTimeoutMs = 10000;  // 15 polls, each with retries
constexpr TickType_t kIdleWaitTicks = pdMS_TO_TICKS(5);

}  // namespace

bool CecService::begin(cec::CecBus& bus, const cec::CecDeviceConfig& config, bool sendActiveSource) {
    commands_ = xQueueCreate(4, sizeof(Command));
    replies_ = xQueueCreate(1, sizeof(Reply));
    forwarded_ = xQueueCreate(16, sizeof(cec::CecLogEntry));
    logMutex_ = xSemaphoreCreateMutex();
    if (commands_ == nullptr || replies_ == nullptr || forwarded_ == nullptr || logMutex_ == nullptr) {
        return false;
    }

    bus_ = &bus;
    static cec::CecDevice device(bus, config);
    static TvController controller(device, sendActiveSource);
    device_ = &device;
    tv_ = &controller;
    device_->onFrame(frameThunk, this);

    return xTaskCreatePinnedToCore(taskEntry, "cec", kTaskStack, this, kTaskPriority, nullptr,
                                   kTaskCore) == pdPASS;
}

cec::TxResult CecService::turnOn() { return simple(CommandType::On); }
cec::TxResult CecService::turnOff() { return simple(CommandType::Off); }
cec::TxResult CecService::toggle() { return simple(CommandType::Toggle); }

cec::TxResult CecService::sendRaw(uint8_t dest, const uint8_t* bytes, size_t len) {
    if (dest > 0xF || len > cec::CEC_MAX_PAYLOAD || (len > 0 && bytes == nullptr)) {
        return cec::TxResult::Invalid;
    }
    Command cmd = {};
    cmd.type = CommandType::Raw;
    cmd.dest = dest;
    cmd.len = static_cast<uint8_t>(len);
    memcpy(cmd.bytes, bytes, len);
    Reply reply = {};
    if (!call(cmd, &reply, kCommandTimeoutMs)) {
        return cec::TxResult::BusBusyTimeout;
    }
    return reply.result;
}

bool CecService::scan(uint16_t* present) {
    Command cmd = {};
    cmd.type = CommandType::Scan;
    Reply reply = {};
    if (!call(cmd, &reply, kScanTimeoutMs)) {
        return false;
    }
    if (present != nullptr) {
        *present = reply.present;
    }
    return true;
}

CecSnapshot CecService::snapshot() const {
    portENTER_CRITICAL(&snapLock_);
    const CecSnapshot copy = snap_;
    portEXIT_CRITICAL(&snapLock_);
    return copy;
}

size_t CecService::copyLog(cec::CecLogEntry* out, size_t max) const {
    if (out == nullptr || max == 0) {
        return 0;
    }
    xSemaphoreTake(logMutex_, portMAX_DELAY);
    const size_t total = log_.size();
    const size_t n = total < max ? total : max;
    for (size_t i = 0; i < n; ++i) {
        out[i] = log_.at(total - n + i);
    }
    xSemaphoreGive(logMutex_);
    return n;
}

bool CecService::nextForwardedFrame(cec::CecLogEntry* out) {
    return xQueueReceive(forwarded_, out, 0) == pdTRUE;
}

cec::TxResult CecService::simple(CommandType type) {
    Command cmd = {};
    cmd.type = type;
    Reply reply = {};
    if (!call(cmd, &reply, kCommandTimeoutMs)) {
        return cec::TxResult::BusBusyTimeout;
    }
    return reply.result;
}

bool CecService::call(Command cmd, Reply* reply, uint32_t timeoutMs) {
    cmd.seq = ++seq_;
    if (xQueueSend(commands_, &cmd, pdMS_TO_TICKS(timeoutMs)) != pdTRUE) {
        return false;
    }
    // Replies carry the sequence number, so a late reply to an earlier,
    // timed-out command is discarded rather than mistaken for this one.
    const TickType_t start = xTaskGetTickCount();
    const TickType_t limit = pdMS_TO_TICKS(timeoutMs);
    for (;;) {
        const TickType_t elapsed = xTaskGetTickCount() - start;
        if (elapsed >= limit) {
            return false;
        }
        if (xQueueReceive(replies_, reply, limit - elapsed) != pdTRUE) {
            return false;
        }
        if (reply->seq == cmd.seq) {
            return true;
        }
    }
}

void CecService::taskEntry(void* arg) {
    static_cast<CecService*>(arg)->taskLoop();
}

void CecService::taskLoop() {
    const uint8_t la = device_->start();
    Serial.printf("CEC logical address %u, TV %s\n", la, cec::tvStateName(device_->tvState()));
    publishSnapshot();

    for (;;) {
        Command cmd;
        if (xQueueReceive(commands_, &cmd, kIdleWaitTicks) == pdTRUE) {
            Reply reply = {};
            reply.seq = cmd.seq;
            execute(cmd, &reply);
            xQueueOverwrite(replies_, &reply);
        }
        device_->tick();
        tv_->tick();
        publishSnapshot();
    }
}

void CecService::execute(const Command& cmd, Reply* reply) {
    switch (cmd.type) {
        case CommandType::On:
            reply->result = tv_->turnOn();
            break;
        case CommandType::Off:
            reply->result = tv_->turnOff();
            break;
        case CommandType::Toggle:
            reply->result = tv_->toggle();
            break;
        case CommandType::Raw:
            reply->result = tv_->sendRaw(cmd.dest, cmd.bytes, cmd.len);
            break;
        case CommandType::Scan: {
            uint16_t present = 0;
            for (uint8_t addr = 0; addr < 0xF; ++addr) {
                if (addr == device_->logicalAddress()) {
                    continue;
                }
                if (device_->poll(addr) == cec::TxResult::Ack) {
                    present = static_cast<uint16_t>(present | (1u << addr));
                }
            }
            reply->present = present;
            reply->result = cec::TxResult::Ack;
            break;
        }
    }
}

void CecService::frameThunk(void* ctx, const cec::CecFrame& f, bool tx, cec::TxResult r) {
    static_cast<CecService*>(ctx)->onFrame(f, tx, r);
}

void CecService::onFrame(const cec::CecFrame& f, bool tx, cec::TxResult r) {
    cec::CecLogEntry entry;
    entry.frame = f;
    entry.tx = tx;
    entry.result = r;

    xSemaphoreTake(logMutex_, portMAX_DELAY);
    log_.add(f, tx, r);
    xSemaphoreGive(logMutex_);

    if (monitor_) {
        char line[96];
        cec::cecFormatLogEntry(entry, line, sizeof(line));
        Serial.println(line);
    }
    if (forward_) {
        xQueueSend(forwarded_, &entry, 0);  // drop when full; never block CEC
    }
}

void CecService::publishSnapshot() {
    CecSnapshot next;
    next.started = true;
    next.tvState = device_->tvState();
    next.logicalAddress = device_->logicalAddress();
    next.physicalAddress = device_->physicalAddress();
    next.counters = device_->counters();

    portENTER_CRITICAL(&snapLock_);
    snap_ = next;
    portEXIT_CRITICAL(&snapLock_);
}
