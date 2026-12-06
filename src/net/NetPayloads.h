// Payloads shared by MQTT and HTTP: JSON documents, Prometheus metrics,
// Home Assistant discovery, and command parsing (CLAUDE.md section 6).
// PURE: no Wi-Fi or Arduino calls, so it is tested on the host. Uses
// ArduinoJson, which is header-only.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../cec/CecDevice.h"
#include "../cec/CecLog.h"

namespace net {

// Everything the status, diag and metrics payloads report.
struct NetStatus {
    bool cecReady = false;
    cec::TvState tvState = cec::TvState::Unknown;
    uint8_t logicalAddress = 0xF;
    uint16_t physicalAddress = 0;
    cec::CecDeviceCounters counters;
    const char* version = "";
    uint32_t uptimeS = 0;
    int32_t rssi = 0;
    uint32_t freeHeap = 0;
};

// Home Assistant switch state: "ON" for on/to_on, "OFF" for standby,
// to_standby and unreachable, nullptr for unknown (leave the switch as is).
const char* haPowerState(cec::TvState state);

// "1.0.0.0" style physical address. `out` needs at least 8 bytes.
void formatPhysicalAddress(uint16_t pa, char* out, size_t cap);

// Each builder writes NUL-terminated output and returns its length, or 0 if
// it does not fit in `cap`.

// GET /api/status:
// {tv_state, power_status, logical_address, physical_address, version, uptime, rssi}
size_t buildStatusJson(const NetStatus& s, char* out, size_t cap);

// MQTT .../diag: addresses, RSSI, uptime, heap, version and counters.
size_t buildDiagJson(const NetStatus& s, char* out, size_t cap);

// One frame log entry (CLAUDE.md section 6.4):
// {ts_ms, dir, initiator, destination, opcode, opcode_name, operands, ack[, result]}
// opcode is "0x90" style, or null for a polling message.
size_t buildFrameJson(const cec::CecLogEntry& e, char* out, size_t cap);

// GET /metrics in Prometheus text format.
size_t buildMetrics(const NetStatus& s, char* out, size_t cap);

// Home Assistant MQTT discovery (one device, several entities).
enum class HaEntity : uint8_t {
    PowerSwitch,
    PowerStatus,
    Rssi,
    Uptime,
    LogicalAddress,
    ButtonOn,
    ButtonOff,
    Count,
};

struct HaContext {
    const char* id;          // device id, last 3 MAC bytes in hex
    const char* baseTopic;   // "kawoosh/<id>"
    const char* prefix;      // "homeassistant"
    const char* version;
};

// Build the config topic and retained JSON payload for one entity.
bool buildDiscovery(HaEntity entity, const HaContext& ctx, char* topic, size_t topicCap,
                    char* payload, size_t payloadCap);

// MQTT .../tv/set payload: "ON", "OFF" or "TOGGLE" (case-insensitive,
// surrounding spaces ignored). Empty payloads are ignored (None), because
// tools publish an empty retained message to clear a topic.
enum class PowerCommand : uint8_t { None, On, Off, Toggle, Invalid };
PowerCommand parsePowerCommand(const char* payload, size_t len);

// {"dest":0,"data":"36"} as used by MQTT .../cec/tx and POST /api/cec/send.
// dest must be an integer 0..15; data a hex string with no spaces (empty
// means a polling message), at most `cap` bytes.
bool parseCecSendJson(const char* json, size_t len, uint8_t* dest, uint8_t* bytes, size_t cap,
                      size_t* outLen);

// Device id: last 3 MAC bytes as lowercase hex ("a1b2c3"). `out` >= 7 bytes.
void deviceIdFromMac(const uint8_t mac[6], char* out, size_t cap);

// Whole MAC as lowercase hex, for a unique MQTT client id. `out` >= 13 bytes.
void macHex(const uint8_t mac[6], char* out, size_t cap);

// Reconnect backoff: 0 -> 1 s, then doubles, capped at 60 s.
uint32_t nextBackoffMs(uint32_t currentMs);

}  // namespace net
