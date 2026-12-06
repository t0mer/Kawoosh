#include "MqttNet.h"

namespace {

constexpr uint16_t kBufferSize = 1024;  // discovery payloads need more than the 256 default
constexpr uint16_t kKeepAliveS = 45;
constexpr uint16_t kSocketTimeoutS = 3;  // bounds how long connect() can block loop()
constexpr uint32_t kAuthRetryMs = 60000;

bool due(uint32_t now, uint32_t at) {
    return static_cast<int32_t>(now - at) >= 0;
}

const char* stateName(int state) {
    switch (state) {
        case MQTT_CONNECTION_TIMEOUT: return "connection timeout";
        case MQTT_CONNECTION_LOST: return "connection lost";
        case MQTT_CONNECT_FAILED: return "connect failed";
        case MQTT_DISCONNECTED: return "disconnected";
        case MQTT_CONNECTED: return "connected";
        case MQTT_CONNECT_BAD_PROTOCOL: return "bad protocol";
        case MQTT_CONNECT_BAD_CLIENT_ID: return "bad client id";
        case MQTT_CONNECT_UNAVAILABLE: return "server unavailable";
        case MQTT_CONNECT_BAD_CREDENTIALS: return "bad credentials";
        case MQTT_CONNECT_UNAUTHORIZED: return "not authorized";
    }
    return "unknown";
}

}  // namespace

void MqttNet::begin(const MqttConfig& config, CecService& cec, StatusProvider status) {
    config_ = config;
    cec_ = &cec;
    status_ = status;
    enabled_ = config_.host != nullptr && config_.host[0] != '\0';
    if (!enabled_) {
        Serial.println("MQTT disabled (MQTT_HOST is empty)");
        return;
    }

    snprintf(availabilityTopic_, sizeof(availabilityTopic_), "%s/availability", config_.baseTopic);
    snprintf(stateTopic_, sizeof(stateTopic_), "%s/tv/state", config_.baseTopic);
    snprintf(powerStatusTopic_, sizeof(powerStatusTopic_), "%s/tv/power_status", config_.baseTopic);
    snprintf(setTopic_, sizeof(setTopic_), "%s/tv/set", config_.baseTopic);
    snprintf(rxTopic_, sizeof(rxTopic_), "%s/cec/rx", config_.baseTopic);
    snprintf(txTopic_, sizeof(txTopic_), "%s/cec/tx", config_.baseTopic);
    snprintf(diagTopic_, sizeof(diagTopic_), "%s/diag", config_.baseTopic);

    client_.setServer(config_.host, config_.port);
    client_.setBufferSize(kBufferSize);
    client_.setKeepAlive(kKeepAliveS);
    client_.setSocketTimeout(kSocketTimeoutS);
    client_.setCallback(
        [this](char* topic, uint8_t* payload, unsigned int len) { onMessage(topic, payload, len); });

    cec_->setForwardFrames(config_.forwardFrames);
}

void MqttNet::loop(bool wifiUp) {
    if (!enabled_) {
        return;
    }
    // Drain forwarded frames even while offline, so the queue never holds
    // stale frames to replay later.
    if (!wifiUp || !client_.connected()) {
        cec::CecLogEntry discard;
        while (cec_->nextForwardedFrame(&discard)) {
        }
    }
    if (!wifiUp) {
        return;
    }

    if (!client_.connected()) {
        const uint32_t now = millis();
        if (!due(now, nextAttemptMs_)) {
            return;
        }
        if (connect()) {
            backoffMs_ = 0;
            onConnected();
        } else {
            lastState_ = client_.state();
            const bool authFailure = lastState_ == MQTT_CONNECT_BAD_CREDENTIALS ||
                                     lastState_ == MQTT_CONNECT_UNAUTHORIZED;
            // Bad credentials will not fix themselves; hammering the broker
            // only keeps fail2ban-style lockouts alive. Retry slowly.
            backoffMs_ = authFailure ? kAuthRetryMs : net::nextBackoffMs(backoffMs_);
            nextAttemptMs_ = millis() + backoffMs_;
            Serial.printf("MQTT connect to %s:%u failed: %s, retry in %lu s\n", config_.host,
                          config_.port, stateName(lastState_),
                          static_cast<unsigned long>(backoffMs_ / 1000));
        }
        return;
    }

    client_.loop();
    publishState(cec_->snapshot());
    forwardFrames();
    if (due(millis(), lastDiagMs_ + config_.diagIntervalMs)) {
        publishDiag();
    }
}

bool MqttNet::connect() {
    const bool withAuth = config_.user != nullptr && config_.user[0] != '\0';
    return client_.connect(config_.clientId, withAuth ? config_.user : nullptr,
                           withAuth ? config_.password : nullptr, availabilityTopic_, 1, true,
                           "offline");
}

void MqttNet::onConnected() {
    lastState_ = MQTT_CONNECTED;
    Serial.printf("MQTT connected to %s:%u as %s\n", config_.host, config_.port, config_.clientId);

    publish(availabilityTopic_, "online", true);

    // Commands are events, not state. PubSubClient does not report the
    // retain flag, so clear any retained command before subscribing; it
    // would otherwise fire again on every reconnect.
    publish(setTopic_, "", true);
    publish(txTopic_, "", true);
    client_.subscribe(setTopic_, 1);
    client_.subscribe(txTopic_, 1);

    publishDiscovery();
    stateKnown_ = false;  // republish the current state
    publishState(cec_->snapshot());
    publishDiag();
}

void MqttNet::onMessage(char* topic, uint8_t* payload, unsigned int len) {
    const char* text = reinterpret_cast<const char*>(payload);

    if (strcmp(topic, setTopic_) == 0) {
        cec::TxResult result;
        switch (net::parsePowerCommand(text, len)) {
            case net::PowerCommand::None:
                return;  // empty payload: a cleared topic, not a command
            case net::PowerCommand::On:
                result = cec_->turnOn();
                break;
            case net::PowerCommand::Off:
                result = cec_->turnOff();
                break;
            case net::PowerCommand::Toggle:
                result = cec_->toggle();
                break;
            case net::PowerCommand::Invalid:
            default:
                Serial.printf("MQTT %s: ignoring payload '%.*s'\n", topic, static_cast<int>(len),
                              text);
                return;
        }
        Serial.printf("MQTT %s '%.*s': %s\n", topic, static_cast<int>(len), text,
                      cec::txResultName(result));
        return;
    }

    if (strcmp(topic, txTopic_) == 0) {
        if (len == 0) {
            return;  // cleared topic
        }
        uint8_t dest = 0;
        uint8_t bytes[cec::CEC_MAX_PAYLOAD];
        size_t n = 0;
        if (!net::parseCecSendJson(text, len, &dest, bytes, sizeof(bytes), &n)) {
            Serial.printf("MQTT %s: invalid payload, expected {\"dest\":0,\"data\":\"36\"}\n", topic);
            return;
        }
        Serial.printf("MQTT %s: %s\n", topic, cec::txResultName(cec_->sendRaw(dest, bytes, n)));
    }
}

void MqttNet::publishDiscovery() {
    const net::HaContext ctx = {config_.deviceId, config_.baseTopic, config_.discoveryPrefix,
                                config_.version};
    char topic[128];
    static char payload[kBufferSize];
    for (uint8_t i = 0; i < static_cast<uint8_t>(net::HaEntity::Count); ++i) {
        if (net::buildDiscovery(static_cast<net::HaEntity>(i), ctx, topic, sizeof(topic), payload,
                                sizeof(payload))) {
            publish(topic, payload, true);
        }
    }
}

void MqttNet::publishState(const CecSnapshot& snap) {
    if (!snap.started) {
        return;
    }
    if (stateKnown_ && snap.tvState == lastTvState_) {
        return;
    }
    stateKnown_ = true;
    lastTvState_ = snap.tvState;
    publish(powerStatusTopic_, cec::tvStateName(snap.tvState), true);
    const char* sw = net::haPowerState(snap.tvState);
    if (sw != nullptr) {
        publish(stateTopic_, sw, true);
    }
}

void MqttNet::publishDiag() {
    lastDiagMs_ = millis();
    char json[512];
    if (net::buildDiagJson(status_(), json, sizeof(json)) > 0) {
        publish(diagTopic_, json, true);
    }
}

void MqttNet::forwardFrames() {
    cec::CecLogEntry entry;
    char json[256];
    while (cec_->nextForwardedFrame(&entry)) {
        if (net::buildFrameJson(entry, json, sizeof(json)) > 0) {
            publish(rxTopic_, json, false);
        }
    }
}

bool MqttNet::publish(const char* topic, const char* payload, bool retained) {
    return client_.publish(topic, reinterpret_cast<const uint8_t*>(payload), strlen(payload),
                           retained);
}

void MqttNet::printStatus(Print& out) {
    if (!enabled_) {
        out.println("MQTT disabled (MQTT_HOST is empty)");
        return;
    }
    if (client_.connected()) {
        out.printf("MQTT connected to %s:%u as %s, base topic %s\n", config_.host, config_.port,
                   config_.clientId, config_.baseTopic);
    } else {
        out.printf("MQTT not connected to %s:%u (%s)\n", config_.host, config_.port,
                   stateName(lastState_));
    }
}
