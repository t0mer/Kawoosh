#include "NetPayloads.h"

#include <ArduinoJson.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../cec/CecFrame.h"

namespace net {

namespace {

// Serialize `doc` into `out`, or return 0 if it does not fit.
size_t finish(const JsonDocument& doc, char* out, size_t cap) {
    if (out == nullptr || cap == 0) {
        return 0;
    }
    out[0] = '\0';
    if (measureJson(doc) + 1 > cap) {
        return 0;
    }
    return serializeJson(doc, out, cap);
}

// snprintf-append that remembers whether anything was cut off.
struct TextWriter {
    char* out;
    size_t cap;
    size_t pos;
    bool overflow;

    void add(const char* fmt, ...) {
        if (overflow) {
            return;
        }
        va_list args;
        va_start(args, fmt);
        const int n = vsnprintf(out + pos, cap - pos, fmt, args);
        va_end(args);
        if (n < 0 || static_cast<size_t>(n) >= cap - pos) {
            overflow = true;
            out[pos] = '\0';
            return;
        }
        pos += static_cast<size_t>(n);
    }
};

bool equalsIgnoreCase(const char* a, size_t len, const char* word) {
    if (strlen(word) != len) {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        char c = a[i];
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
        if (c != word[i]) {
            return false;
        }
    }
    return true;
}

void addDevice(JsonDocument& doc, const HaContext& ctx) {
    char ident[32];
    snprintf(ident, sizeof(ident), "kawoosh_%s", ctx.id);
    char name[32];
    snprintf(name, sizeof(name), "Kawoosh %s", ctx.id);
    JsonObject dev = doc["device"].to<JsonObject>();
    dev["identifiers"].to<JsonArray>().add(ident);
    dev["name"] = name;
    dev["manufacturer"] = "Kawoosh";
    dev["model"] = "ESP32 HDMI-CEC bridge";
    dev["sw_version"] = ctx.version;
}

const cec::TvState kAllStates[] = {
    cec::TvState::On,      cec::TvState::Standby, cec::TvState::ToOn,
    cec::TvState::ToStandby, cec::TvState::Unknown, cec::TvState::Unreachable,
};

}  // namespace

const char* haPowerState(cec::TvState state) {
    switch (state) {
        case cec::TvState::On:
        case cec::TvState::ToOn:
            return "ON";
        case cec::TvState::Standby:
        case cec::TvState::ToStandby:
        case cec::TvState::Unreachable:
            return "OFF";
        case cec::TvState::Unknown:
            return nullptr;
    }
    return nullptr;
}

void formatPhysicalAddress(uint16_t pa, char* out, size_t cap) {
    if (out == nullptr || cap == 0) {
        return;
    }
    snprintf(out, cap, "%u.%u.%u.%u", (pa >> 12) & 0xF, (pa >> 8) & 0xF, (pa >> 4) & 0xF, pa & 0xF);
}

size_t buildStatusJson(const NetStatus& s, char* out, size_t cap) {
    char pa[16];
    formatPhysicalAddress(s.physicalAddress, pa, sizeof(pa));
    const char* sw = haPowerState(s.tvState);

    JsonDocument doc;
    doc["tv_state"] = sw != nullptr ? sw : "UNKNOWN";
    doc["power_status"] = s.cecReady ? cec::tvStateName(s.tvState) : "starting";
    doc["logical_address"] = s.logicalAddress;
    doc["physical_address"] = pa;
    doc["version"] = s.version;
    doc["uptime"] = s.uptimeS;
    doc["rssi"] = s.rssi;
    return finish(doc, out, cap);
}

size_t buildDiagJson(const NetStatus& s, char* out, size_t cap) {
    char pa[16];
    formatPhysicalAddress(s.physicalAddress, pa, sizeof(pa));

    JsonDocument doc;
    doc["logical_address"] = s.logicalAddress;
    doc["physical_address"] = pa;
    doc["rssi"] = s.rssi;
    doc["uptime_s"] = s.uptimeS;
    doc["heap_free"] = s.freeHeap;
    doc["version"] = s.version;
    doc["rx_frames"] = s.counters.rxFrames;
    doc["tx_ack"] = s.counters.txAck;
    doc["tx_nack"] = s.counters.txNack;
    doc["tx_arbitration_lost"] = s.counters.txArbLost;
    doc["tx_busy_timeout"] = s.counters.txBusyTimeout;
    doc["tx_line_error"] = s.counters.txLineError;
    doc["address_conflicts"] = s.counters.addressConflicts;
    return finish(doc, out, cap);
}

size_t buildFrameJson(const cec::CecLogEntry& e, char* out, size_t cap) {
    const cec::CecFrame& f = e.frame;
    char operands[2 * cec::CEC_MAX_PAYLOAD + 1];
    cec::cecBytesToHex(f.operands(), f.operandCount(), operands, sizeof(operands));
    char opcode[8];
    snprintf(opcode, sizeof(opcode), "0x%02X", f.opcode());

    JsonDocument doc;
    doc["ts_ms"] = f.timestampMs;
    doc["dir"] = e.tx ? "tx" : "rx";
    doc["initiator"] = f.initiator;
    doc["destination"] = f.destination;
    if (f.hasOpcode()) {
        doc["opcode"] = opcode;
    } else {
        doc["opcode"] = nullptr;
    }
    doc["opcode_name"] = f.opcodeName();
    doc["operands"] = operands;
    doc["ack"] = f.ack;
    if (e.tx) {
        doc["result"] = cec::txResultName(e.result);
    }
    return finish(doc, out, cap);
}

size_t buildMetrics(const NetStatus& s, char* out, size_t cap) {
    if (out == nullptr || cap == 0) {
        return 0;
    }
    TextWriter w{out, cap, 0, false};
    out[0] = '\0';
    const cec::CecDeviceCounters& c = s.counters;

    w.add("# HELP kawoosh_cec_rx_frames_total CEC frames received.\n");
    w.add("# TYPE kawoosh_cec_rx_frames_total counter\n");
    w.add("kawoosh_cec_rx_frames_total %lu\n", static_cast<unsigned long>(c.rxFrames));

    w.add("# HELP kawoosh_cec_tx_total CEC transmissions by result.\n");
    w.add("# TYPE kawoosh_cec_tx_total counter\n");
    w.add("kawoosh_cec_tx_total{result=\"ack\"} %lu\n", static_cast<unsigned long>(c.txAck));
    w.add("kawoosh_cec_tx_total{result=\"nack\"} %lu\n", static_cast<unsigned long>(c.txNack));
    w.add("kawoosh_cec_tx_total{result=\"arbitration_lost\"} %lu\n",
          static_cast<unsigned long>(c.txArbLost));
    w.add("kawoosh_cec_tx_total{result=\"bus_busy_timeout\"} %lu\n",
          static_cast<unsigned long>(c.txBusyTimeout));
    w.add("kawoosh_cec_tx_total{result=\"line_error\"} %lu\n",
          static_cast<unsigned long>(c.txLineError));

    w.add("# HELP kawoosh_cec_address_conflicts_total Times another device used our address.\n");
    w.add("# TYPE kawoosh_cec_address_conflicts_total counter\n");
    w.add("kawoosh_cec_address_conflicts_total %lu\n",
          static_cast<unsigned long>(c.addressConflicts));

    w.add("# HELP kawoosh_tv_state TV power state; 1 for the current state.\n");
    w.add("# TYPE kawoosh_tv_state gauge\n");
    for (cec::TvState st : kAllStates) {
        w.add("kawoosh_tv_state{state=\"%s\"} %d\n", cec::tvStateName(st),
              (s.cecReady && st == s.tvState) ? 1 : 0);
    }

    w.add("# HELP kawoosh_wifi_rssi_dbm Wi-Fi signal strength.\n");
    w.add("# TYPE kawoosh_wifi_rssi_dbm gauge\n");
    w.add("kawoosh_wifi_rssi_dbm %ld\n", static_cast<long>(s.rssi));

    w.add("# HELP kawoosh_heap_free_bytes Free heap memory.\n");
    w.add("# TYPE kawoosh_heap_free_bytes gauge\n");
    w.add("kawoosh_heap_free_bytes %lu\n", static_cast<unsigned long>(s.freeHeap));

    w.add("# HELP kawoosh_uptime_seconds Seconds since boot.\n");
    w.add("# TYPE kawoosh_uptime_seconds gauge\n");
    w.add("kawoosh_uptime_seconds %lu\n", static_cast<unsigned long>(s.uptimeS));

    // The version is a label value: keep only characters that need no escaping.
    char version[32];
    size_t vi = 0;
    for (const char* p = s.version; p != nullptr && *p != '\0' && vi + 1 < sizeof(version); ++p) {
        if (*p != '"' && *p != '\\' && *p != '\n') {
            version[vi++] = *p;
        }
    }
    version[vi] = '\0';
    w.add("# HELP kawoosh_build_info Firmware build information.\n");
    w.add("# TYPE kawoosh_build_info gauge\n");
    w.add("kawoosh_build_info{version=\"%s\"} 1\n", version);

    if (w.overflow) {
        out[0] = '\0';
        return 0;
    }
    return w.pos;
}

bool buildDiscovery(HaEntity entity, const HaContext& ctx, char* topic, size_t topicCap,
                    char* payload, size_t payloadCap) {
    if (topic == nullptr || payload == nullptr || ctx.id == nullptr || ctx.baseTopic == nullptr ||
        ctx.prefix == nullptr) {
        return false;
    }

    const char* component = "sensor";
    const char* object = "";
    const char* name = "";
    switch (entity) {
        case HaEntity::PowerSwitch: component = "switch"; object = "tv_power"; name = "TV Power"; break;
        case HaEntity::PowerStatus: object = "tv_power_status"; name = "TV Power Status"; break;
        case HaEntity::Rssi: object = "rssi"; name = "Wi-Fi Signal"; break;
        case HaEntity::Uptime: object = "uptime"; name = "Uptime"; break;
        case HaEntity::LogicalAddress: object = "logical_address"; name = "CEC Logical Address"; break;
        case HaEntity::ButtonOn: component = "button"; object = "tv_on"; name = "TV On"; break;
        case HaEntity::ButtonOff: component = "button"; object = "tv_off"; name = "TV Off"; break;
        case HaEntity::Count: return false;
    }

    const int tn = snprintf(topic, topicCap, "%s/%s/kawoosh_%s/%s/config", ctx.prefix, component,
                            ctx.id, object);
    if (tn < 0 || static_cast<size_t>(tn) >= topicCap) {
        return false;
    }

    char uniqueId[48];
    snprintf(uniqueId, sizeof(uniqueId), "kawoosh_%s_%s", ctx.id, object);
    char availability[96];
    snprintf(availability, sizeof(availability), "%s/availability", ctx.baseTopic);
    char stateTopic[96];
    char commandTopic[96];
    snprintf(commandTopic, sizeof(commandTopic), "%s/tv/set", ctx.baseTopic);
    char diagTopic[96];
    snprintf(diagTopic, sizeof(diagTopic), "%s/diag", ctx.baseTopic);

    JsonDocument doc;
    doc["name"] = name;
    doc["unique_id"] = uniqueId;
    doc["availability_topic"] = availability;

    switch (entity) {
        case HaEntity::PowerSwitch:
            snprintf(stateTopic, sizeof(stateTopic), "%s/tv/state", ctx.baseTopic);
            doc["state_topic"] = stateTopic;
            doc["command_topic"] = commandTopic;
            doc["payload_on"] = "ON";
            doc["payload_off"] = "OFF";
            doc["icon"] = "mdi:television";
            break;
        case HaEntity::PowerStatus:
            snprintf(stateTopic, sizeof(stateTopic), "%s/tv/power_status", ctx.baseTopic);
            doc["state_topic"] = stateTopic;
            doc["icon"] = "mdi:television-classic";
            break;
        case HaEntity::Rssi:
            doc["state_topic"] = diagTopic;
            doc["value_template"] = "{{ value_json.rssi }}";
            doc["unit_of_measurement"] = "dBm";
            doc["device_class"] = "signal_strength";
            doc["state_class"] = "measurement";
            doc["entity_category"] = "diagnostic";
            break;
        case HaEntity::Uptime:
            doc["state_topic"] = diagTopic;
            doc["value_template"] = "{{ value_json.uptime_s }}";
            doc["unit_of_measurement"] = "s";
            doc["device_class"] = "duration";
            doc["entity_category"] = "diagnostic";
            break;
        case HaEntity::LogicalAddress:
            doc["state_topic"] = diagTopic;
            doc["value_template"] = "{{ value_json.logical_address }}";
            doc["entity_category"] = "diagnostic";
            doc["icon"] = "mdi:identifier";
            break;
        case HaEntity::ButtonOn:
            doc["command_topic"] = commandTopic;
            doc["payload_press"] = "ON";
            doc["icon"] = "mdi:television";
            break;
        case HaEntity::ButtonOff:
            doc["command_topic"] = commandTopic;
            doc["payload_press"] = "OFF";
            doc["icon"] = "mdi:television-off";
            break;
        case HaEntity::Count:
            return false;
    }
    addDevice(doc, ctx);
    return finish(doc, payload, payloadCap) > 0;
}

PowerCommand parsePowerCommand(const char* payload, size_t len) {
    if (payload == nullptr) {
        return PowerCommand::None;
    }
    size_t start = 0;
    while (start < len && (payload[start] == ' ' || payload[start] == '\t' ||
                           payload[start] == '\r' || payload[start] == '\n')) {
        ++start;
    }
    size_t end = len;
    while (end > start && (payload[end - 1] == ' ' || payload[end - 1] == '\t' ||
                           payload[end - 1] == '\r' || payload[end - 1] == '\n')) {
        --end;
    }
    if (end == start) {
        return PowerCommand::None;
    }
    const char* word = payload + start;
    const size_t n = end - start;
    if (equalsIgnoreCase(word, n, "on")) return PowerCommand::On;
    if (equalsIgnoreCase(word, n, "off")) return PowerCommand::Off;
    if (equalsIgnoreCase(word, n, "toggle")) return PowerCommand::Toggle;
    return PowerCommand::Invalid;
}

bool parseCecSendJson(const char* json, size_t len, uint8_t* dest, uint8_t* bytes, size_t cap,
                      size_t* outLen) {
    if (json == nullptr || dest == nullptr || outLen == nullptr) {
        return false;
    }
    JsonDocument doc;
    if (deserializeJson(doc, json, len) != DeserializationError::Ok) {
        return false;
    }
    if (!doc["dest"].is<int>() || !doc["data"].is<const char*>()) {
        return false;
    }
    const int d = doc["dest"].as<int>();
    if (d < 0 || d > 0xF) {
        return false;
    }
    const char* data = doc["data"].as<const char*>();
    size_t n = 0;
    if (data[0] != '\0') {
        if (bytes == nullptr || !cec::cecHexToBytes(data, bytes, cap, &n)) {
            return false;
        }
    }
    *dest = static_cast<uint8_t>(d);
    *outLen = n;
    return true;
}

void deviceIdFromMac(const uint8_t mac[6], char* out, size_t cap) {
    if (out == nullptr || cap == 0) {
        return;
    }
    snprintf(out, cap, "%02x%02x%02x", mac[3], mac[4], mac[5]);
}

void macHex(const uint8_t mac[6], char* out, size_t cap) {
    if (out == nullptr || cap == 0) {
        return;
    }
    snprintf(out, cap, "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

uint32_t nextBackoffMs(uint32_t currentMs) {
    constexpr uint32_t kFirst = 1000;
    constexpr uint32_t kMax = 60000;
    if (currentMs == 0) {
        return kFirst;
    }
    if (currentMs >= kMax / 2) {
        return kMax;
    }
    return currentMs * 2;
}

}  // namespace net
