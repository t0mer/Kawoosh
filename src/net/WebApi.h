// HTTP API and status page on port 80 (CLAUDE.md section 6.2).
//
//   GET  /                 status page with On/Off buttons and recent frames
//   GET  /api/status       {tv_state, power_status, logical_address, ...}
//   POST /api/tv/on|off|toggle            -> {"result": "ACK"}
//   POST /api/cec/send     {"dest":0,"data":"04"} -> {"result": "ACK"}
//   GET  /api/cec/log      last frames as a JSON array
//   GET  /metrics          Prometheus text
//
// POSTs must send Content-Type: application/json. That blocks cross-site
// form posts (CSRF) from other web pages, since no CORS headers are sent.
// HTTP Basic auth applies to every route when a user name is configured.
#pragma once

#include <Arduino.h>
#include <WebServer.h>

#include "../app/CecService.h"
#include "NetPayloads.h"

struct WebConfig {
    uint16_t port;
    const char* user;  // empty: no authentication
    const char* password;
};

class WebApi {
public:
    using StatusProvider = net::NetStatus (*)();

    void begin(const WebConfig& config, CecService& cec, StatusProvider status);
    void loop();

private:
    bool authorized();
    bool requireJson();
    void sendJson(int code, const char* json);
    void sendResult(cec::TxResult result);
    void handleRoot();
    void handleStatus();
    void handlePower(cec::TxResult (CecService::*action)());
    void handleSend();
    void handleLog();
    void handleMetrics();
    void handleNotFound();

    WebConfig config_ = {};
    CecService* cec_ = nullptr;
    StatusProvider status_ = nullptr;
    WebServer* server_ = nullptr;
};
