#include <string.h>

#include <ArduinoJson.h>
#include <unity.h>

#include "CecFrame.h"
#include "CecOpcodes.h"
#include "NetPayloads.h"

using namespace net;

namespace {

NetStatus sampleStatus() {
    NetStatus s;
    s.cecReady = true;
    s.tvState = cec::TvState::Standby;
    s.logicalAddress = 4;
    s.physicalAddress = 0x1000;
    s.counters.rxFrames = 12;
    s.counters.txAck = 5;
    s.counters.txNack = 2;
    s.version = "2026.12.0";
    s.uptimeS = 3600;
    s.rssi = -61;
    s.freeHeap = 200000;
    return s;
}

JsonDocument parse(const char* text) {
    JsonDocument doc;
    TEST_ASSERT_EQUAL(DeserializationError::Ok, deserializeJson(doc, text).code());
    return doc;
}

const HaContext kCtx = {"a1b2c3", "kawoosh/a1b2c3", "homeassistant", "2026.12.0"};

}  // namespace

void setUp() {}
void tearDown() {}

void test_ha_power_state_mapping() {
    TEST_ASSERT_EQUAL_STRING("ON", haPowerState(cec::TvState::On));
    TEST_ASSERT_EQUAL_STRING("ON", haPowerState(cec::TvState::ToOn));
    TEST_ASSERT_EQUAL_STRING("OFF", haPowerState(cec::TvState::Standby));
    TEST_ASSERT_EQUAL_STRING("OFF", haPowerState(cec::TvState::ToStandby));
    TEST_ASSERT_EQUAL_STRING("OFF", haPowerState(cec::TvState::Unreachable));
    TEST_ASSERT_NULL(haPowerState(cec::TvState::Unknown));
}

void test_status_json() {
    char buf[256];
    TEST_ASSERT_TRUE(buildStatusJson(sampleStatus(), buf, sizeof(buf)) > 0);
    JsonDocument doc = parse(buf);
    TEST_ASSERT_EQUAL_STRING("OFF", doc["tv_state"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("standby", doc["power_status"].as<const char*>());
    TEST_ASSERT_EQUAL(4, doc["logical_address"].as<int>());
    TEST_ASSERT_EQUAL_STRING("1.0.0.0", doc["physical_address"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("2026.12.0", doc["version"].as<const char*>());
    TEST_ASSERT_EQUAL(3600, doc["uptime"].as<int>());
    TEST_ASSERT_EQUAL(-61, doc["rssi"].as<int>());
}

void test_status_json_unknown_and_starting() {
    NetStatus s = sampleStatus();
    s.cecReady = false;
    s.tvState = cec::TvState::Unknown;
    char buf[256];
    TEST_ASSERT_TRUE(buildStatusJson(s, buf, sizeof(buf)) > 0);
    JsonDocument doc = parse(buf);
    TEST_ASSERT_EQUAL_STRING("UNKNOWN", doc["tv_state"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("starting", doc["power_status"].as<const char*>());
}

void test_status_json_too_small_buffer_fails_cleanly() {
    char buf[16];
    TEST_ASSERT_EQUAL_UINT32(0, buildStatusJson(sampleStatus(), buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_diag_json() {
    char buf[512];
    TEST_ASSERT_TRUE(buildDiagJson(sampleStatus(), buf, sizeof(buf)) > 0);
    JsonDocument doc = parse(buf);
    TEST_ASSERT_EQUAL(-61, doc["rssi"].as<int>());
    TEST_ASSERT_EQUAL(3600, doc["uptime_s"].as<int>());
    TEST_ASSERT_EQUAL(200000, doc["heap_free"].as<int>());
    TEST_ASSERT_EQUAL(12, doc["rx_frames"].as<int>());
    TEST_ASSERT_EQUAL(2, doc["tx_nack"].as<int>());
}

void test_frame_json_rx_and_tx() {
    cec::CecLogEntry rx;
    const uint8_t p[] = {cec::OP_REPORT_POWER_STATUS, 0x01};
    TEST_ASSERT_TRUE(cec::cecBuildFrame(&rx.frame, 0, 0xF, p, 2));
    rx.frame.timestampMs = 12345;
    rx.frame.ack = true;
    char buf[256];
    TEST_ASSERT_TRUE(buildFrameJson(rx, buf, sizeof(buf)) > 0);
    JsonDocument doc = parse(buf);
    TEST_ASSERT_EQUAL(12345, doc["ts_ms"].as<int>());
    TEST_ASSERT_EQUAL_STRING("rx", doc["dir"].as<const char*>());
    TEST_ASSERT_EQUAL(15, doc["destination"].as<int>());
    TEST_ASSERT_EQUAL_STRING("0x90", doc["opcode"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("REPORT_POWER_STATUS", doc["opcode_name"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("01", doc["operands"].as<const char*>());
    TEST_ASSERT_TRUE(doc["ack"].as<bool>());
    TEST_ASSERT_TRUE(doc["result"].isNull());

    cec::CecLogEntry tx;
    TEST_ASSERT_TRUE(cec::cecBuildFrame(&tx.frame, 4, 0, nullptr, 0));
    tx.tx = true;
    tx.result = cec::TxResult::Nack;
    TEST_ASSERT_TRUE(buildFrameJson(tx, buf, sizeof(buf)) > 0);
    doc = parse(buf);
    TEST_ASSERT_EQUAL_STRING("tx", doc["dir"].as<const char*>());
    TEST_ASSERT_TRUE(doc["opcode"].isNull());
    TEST_ASSERT_EQUAL_STRING("POLL", doc["opcode_name"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("NACK", doc["result"].as<const char*>());
}

void test_metrics_text() {
    static char buf[2048];
    TEST_ASSERT_TRUE(buildMetrics(sampleStatus(), buf, sizeof(buf)) > 0);
    TEST_ASSERT_NOT_NULL(strstr(buf, "kawoosh_cec_rx_frames_total 12\n"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "kawoosh_cec_address_conflicts_total 0\n"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "kawoosh_cec_tx_total{result=\"ack\"} 5\n"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "kawoosh_tv_state{state=\"standby\"} 1\n"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "kawoosh_tv_state{state=\"on\"} 0\n"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "kawoosh_wifi_rssi_dbm -61\n"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "kawoosh_build_info{version=\"2026.12.0\"} 1\n"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "# TYPE kawoosh_cec_tx_total counter\n"));
}

void test_metrics_overflow_returns_zero() {
    char buf[64];
    TEST_ASSERT_EQUAL_UINT32(0, buildMetrics(sampleStatus(), buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_discovery_switch() {
    char topic[128];
    char payload[1024];
    TEST_ASSERT_TRUE(buildDiscovery(HaEntity::PowerSwitch, kCtx, topic, sizeof(topic), payload,
                                    sizeof(payload)));
    TEST_ASSERT_EQUAL_STRING("homeassistant/switch/kawoosh_a1b2c3/tv_power/config", topic);
    JsonDocument doc = parse(payload);
    TEST_ASSERT_EQUAL_STRING("kawoosh/a1b2c3/tv/state", doc["state_topic"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("kawoosh/a1b2c3/tv/set", doc["command_topic"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("kawoosh/a1b2c3/availability",
                             doc["availability_topic"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("kawoosh_a1b2c3_tv_power", doc["unique_id"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("kawoosh_a1b2c3", doc["device"]["identifiers"][0].as<const char*>());
}

void test_discovery_every_entity_fits_and_has_availability() {
    char topic[128];
    char payload[1024];
    for (uint8_t i = 0; i < static_cast<uint8_t>(HaEntity::Count); ++i) {
        const HaEntity e = static_cast<HaEntity>(i);
        TEST_ASSERT_TRUE(buildDiscovery(e, kCtx, topic, sizeof(topic), payload, sizeof(payload)));
        // Fits the 1024-byte MQTT buffer with room for the topic and header.
        TEST_ASSERT_TRUE(strlen(payload) + strlen(topic) + 16 < 1024);
        JsonDocument doc = parse(payload);
        TEST_ASSERT_FALSE(doc["availability_topic"].isNull());
        TEST_ASSERT_FALSE(doc["unique_id"].isNull());
    }
}

void test_discovery_buttons_and_diagnostics() {
    char topic[128];
    char payload[1024];
    TEST_ASSERT_TRUE(buildDiscovery(HaEntity::ButtonOff, kCtx, topic, sizeof(topic), payload,
                                    sizeof(payload)));
    TEST_ASSERT_EQUAL_STRING("homeassistant/button/kawoosh_a1b2c3/tv_off/config", topic);
    JsonDocument doc = parse(payload);
    TEST_ASSERT_EQUAL_STRING("OFF", doc["payload_press"].as<const char*>());

    TEST_ASSERT_TRUE(buildDiscovery(HaEntity::Rssi, kCtx, topic, sizeof(topic), payload,
                                    sizeof(payload)));
    doc = parse(payload);
    TEST_ASSERT_EQUAL_STRING("diagnostic", doc["entity_category"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("kawoosh/a1b2c3/diag", doc["state_topic"].as<const char*>());
}

void test_parse_power_command() {
    TEST_ASSERT_EQUAL(PowerCommand::On, parsePowerCommand("ON", 2));
    TEST_ASSERT_EQUAL(PowerCommand::Off, parsePowerCommand("off", 3));
    TEST_ASSERT_EQUAL(PowerCommand::Toggle, parsePowerCommand(" Toggle\n", 8));
    TEST_ASSERT_EQUAL(PowerCommand::None, parsePowerCommand("", 0));
    TEST_ASSERT_EQUAL(PowerCommand::None, parsePowerCommand("  ", 2));
    TEST_ASSERT_EQUAL(PowerCommand::Invalid, parsePowerCommand("1", 1));
    TEST_ASSERT_EQUAL(PowerCommand::Invalid, parsePowerCommand("ONN", 3));
    // Length bounds the payload: MQTT payloads are not NUL-terminated.
    TEST_ASSERT_EQUAL(PowerCommand::On, parsePowerCommand("ONXYZ", 2));
}

void test_parse_cec_send_json() {
    uint8_t dest = 0xFF;
    uint8_t bytes[15];
    size_t len = 0;
    const char* ok = "{\"dest\":0,\"data\":\"36\"}";
    TEST_ASSERT_TRUE(parseCecSendJson(ok, strlen(ok), &dest, bytes, sizeof(bytes), &len));
    TEST_ASSERT_EQUAL_UINT8(0, dest);
    TEST_ASSERT_EQUAL_UINT32(1, len);
    TEST_ASSERT_EQUAL_UINT8(0x36, bytes[0]);

    const char* poll = "{\"dest\":4,\"data\":\"\"}";
    TEST_ASSERT_TRUE(parseCecSendJson(poll, strlen(poll), &dest, bytes, sizeof(bytes), &len));
    TEST_ASSERT_EQUAL_UINT32(0, len);

    const char* bad[] = {
        "",                                  // empty
        "not json",                          // malformed
        "{\"data\":\"36\"}",                 // missing dest
        "{\"dest\":0}",                      // missing data
        "{\"dest\":16,\"data\":\"36\"}",     // dest out of range
        "{\"dest\":-1,\"data\":\"36\"}",     // negative dest
        "{\"dest\":\"0\",\"data\":\"36\"}",  // dest as string
        "{\"dest\":0,\"data\":\"3\"}",       // odd hex digits
        "{\"dest\":0,\"data\":\"zz\"}",      // not hex
        "{\"dest\":0,\"data\":\"36 04\"}",   // spaces not allowed
        "{\"dest\":0,\"data\":\"00112233445566778899aabbccddeeff\"}",  // 16 bytes
    };
    for (const char* json : bad) {
        TEST_ASSERT_FALSE_MESSAGE(
            parseCecSendJson(json, strlen(json), &dest, bytes, sizeof(bytes), &len), json);
    }
}

void test_device_id_and_mac() {
    const uint8_t mac[6] = {0x24, 0x0A, 0xC4, 0xA1, 0xB2, 0xC3};
    char id[7];
    deviceIdFromMac(mac, id, sizeof(id));
    TEST_ASSERT_EQUAL_STRING("a1b2c3", id);
    char full[13];
    macHex(mac, full, sizeof(full));
    TEST_ASSERT_EQUAL_STRING("240ac4a1b2c3", full);
}

void test_backoff_doubles_and_caps() {
    TEST_ASSERT_EQUAL_UINT32(1000, nextBackoffMs(0));
    TEST_ASSERT_EQUAL_UINT32(2000, nextBackoffMs(1000));
    TEST_ASSERT_EQUAL_UINT32(32000, nextBackoffMs(16000));
    TEST_ASSERT_EQUAL_UINT32(60000, nextBackoffMs(32000));
    TEST_ASSERT_EQUAL_UINT32(60000, nextBackoffMs(60000));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_ha_power_state_mapping);
    RUN_TEST(test_status_json);
    RUN_TEST(test_status_json_unknown_and_starting);
    RUN_TEST(test_status_json_too_small_buffer_fails_cleanly);
    RUN_TEST(test_diag_json);
    RUN_TEST(test_frame_json_rx_and_tx);
    RUN_TEST(test_metrics_text);
    RUN_TEST(test_metrics_overflow_returns_zero);
    RUN_TEST(test_discovery_switch);
    RUN_TEST(test_discovery_every_entity_fits_and_has_availability);
    RUN_TEST(test_discovery_buttons_and_diagnostics);
    RUN_TEST(test_parse_power_command);
    RUN_TEST(test_parse_cec_send_json);
    RUN_TEST(test_device_id_and_mac);
    RUN_TEST(test_backoff_doubles_and_caps);
    return UNITY_END();
}
