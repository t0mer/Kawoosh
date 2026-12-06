// MQTT with Home Assistant discovery (CLAUDE.md section 6.1).
//
// Topics, under kawoosh/<id>:
//   availability     pub, retained, LWT  online / offline
//   tv/state         pub, retained       ON / OFF (HA switch)
//   tv/power_status  pub, retained       detailed state, lowercase
//   tv/set           sub                 ON / OFF / TOGGLE
//   cec/rx           pub                 JSON per frame (CEC_LOG_MQTT only)
//   cec/tx           sub                 {"dest":0,"data":"36"}
//   diag             pub, retained       JSON, every MQTT_DIAG_INTERVAL_S
#pragma once

#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include "../app/CecService.h"
#include "NetPayloads.h"

struct MqttConfig {
    const char* host;  // MQTT is disabled when empty
    uint16_t port;
    const char* user;  // empty: connect without credentials
    const char* password;
    const char* baseTopic;  // "kawoosh/<id>"
    const char* deviceId;   // "<id>", for discovery
    const char* clientId;   // unique per board
    const char* discoveryPrefix;
    const char* version;
    bool forwardFrames;  // publish every frame to cec/rx
    uint32_t diagIntervalMs;
};

class MqttNet {
public:
    using StatusProvider = net::NetStatus (*)();

    void begin(const MqttConfig& config, CecService& cec, StatusProvider status);

    // Call from loop(). Connects, reconnects with backoff, and publishes.
    void loop(bool wifiUp);

    bool enabled() const { return enabled_; }
    void printStatus(Print& out);

private:
    bool connect();
    void onConnected();
    void onMessage(char* topic, uint8_t* payload, unsigned int len);
    void publishDiscovery();
    void publishState(const CecSnapshot& snap);
    void publishDiag();
    void forwardFrames();
    bool publish(const char* topic, const char* payload, bool retained);

    MqttConfig config_ = {};
    CecService* cec_ = nullptr;
    StatusProvider status_ = nullptr;
    WiFiClient net_;
    PubSubClient client_{net_};
    bool enabled_ = false;

    char availabilityTopic_[64] = {};
    char stateTopic_[64] = {};
    char powerStatusTopic_[64] = {};
    char setTopic_[64] = {};
    char rxTopic_[64] = {};
    char txTopic_[64] = {};
    char diagTopic_[64] = {};

    uint32_t backoffMs_ = 0;
    uint32_t nextAttemptMs_ = 0;
    int lastState_ = 0;
    bool stateKnown_ = false;
    bool lastStarted_ = false;
    cec::TvState lastTvState_ = cec::TvState::Unknown;
    uint32_t lastDiagMs_ = 0;
};
