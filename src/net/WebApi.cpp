#include "WebApi.h"

namespace {

// Static page: no build step, no external assets. Text from the device is
// always inserted with textContent, never as HTML.
const char kPage[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Kawoosh</title>
<style>
:root { color-scheme: light dark; --bg:#f6f7f9; --fg:#1d2330; --card:#fff; --muted:#6b7280; --accent:#2563eb; --on-accent:#fff; }
@media (prefers-color-scheme: dark) { :root { --bg:#111418; --fg:#e5e7eb; --card:#1b2027; --muted:#9ca3af; --accent:#60a5fa; --on-accent:#0b1220; } }
body { margin:0; font-family:system-ui,sans-serif; background:var(--bg); color:var(--fg); }
main { max-width:900px; margin:0 auto; padding:16px; }
.card { background:var(--card); border-radius:10px; padding:16px; margin-bottom:16px; box-shadow:0 1px 3px rgba(0,0,0,.12); }
h1 { font-size:1.4rem; margin:0 0 12px; }
.state { font-size:1.6rem; font-weight:600; }
.muted { color:var(--muted); font-size:.9rem; }
button { font-size:1rem; padding:10px 22px; margin:8px 8px 0 0; border:0; border-radius:8px; background:var(--accent); color:var(--on-accent); cursor:pointer; }
button:disabled { opacity:.5; }
pre { margin:0; font-size:.8rem; overflow-x:auto; white-space:pre; }
</style>
</head>
<body>
<main>
<div class="card">
  <h1>Kawoosh</h1>
  <div class="state" id="tv">TV: ...</div>
  <div class="muted" id="meta"></div>
  <button onclick="power('on')">On</button>
  <button onclick="power('off')">Off</button>
  <button onclick="power('toggle')">Toggle</button>
  <div class="muted" id="result"></div>
</div>
<div class="card">
  <div class="muted">Last 50 CEC frames, newest first</div>
  <pre id="log"></pre>
</div>
</main>
<script>
const hex = n => n.toString(16).toUpperCase();
function line(f) {
  const ops = (f.operands.match(/../g) || []).join(' ');
  const end = f.dir === 'tx' ? f.result.toLowerCase() : (f.ack ? 'ack' : 'nack');
  const op = f.opcode ? f.opcode + ' ' + f.opcode_name : f.opcode_name;
  return `${f.ts_ms} ${f.dir.toUpperCase()} ${hex(f.initiator)}->${hex(f.destination)} ${op} [${ops}] ${end}`;
}
async function refresh() {
  try {
    const s = await (await fetch('/api/status')).json();
    document.getElementById('tv').textContent = 'TV: ' + s.power_status;
    document.getElementById('meta').textContent =
      `CEC ${s.logical_address} @ ${s.physical_address} · RSSI ${s.rssi} dBm · up ${s.uptime} s · ${s.version}`;
    const log = await (await fetch('/api/cec/log')).json();
    document.getElementById('log').textContent = log.slice(-50).reverse().map(line).join('\n');
  } catch (e) {
    document.getElementById('meta').textContent = 'offline: ' + e;
  }
}
async function power(action) {
  const out = document.getElementById('result');
  out.textContent = action + '...';
  document.querySelectorAll('button').forEach(b => b.disabled = true);
  try {
    const r = await fetch('/api/tv/' + action,
      { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: '{}' });
    out.textContent = action + ': ' + (await r.json()).result;
  } catch (e) {
    out.textContent = action + ' failed: ' + e;
  }
  document.querySelectorAll('button').forEach(b => b.disabled = false);
  refresh();
}
refresh();
setInterval(refresh, 5000);
</script>
</body>
</html>
)HTML";

// Kept off the loop task's stack.
cec::CecLogEntry logCopy[CecService::kLogSize];
char metricsBuffer[3072];

int httpCodeFor(cec::TxResult result) {
    switch (result) {
        case cec::TxResult::Ack: return 200;
        case cec::TxResult::Invalid: return 400;
        case cec::TxResult::BusBusyTimeout: return 503;
        default: return 502;  // the CEC bus or the TV refused
    }
}

}  // namespace

void WebApi::begin(const WebConfig& config, CecService& cec, StatusProvider status) {
    config_ = config;
    cec_ = &cec;
    status_ = status;
    server_ = new WebServer(config_.port);

    static const char* kHeaders[] = {"Content-Type"};
    server_->collectHeaders(kHeaders, 1);

    server_->on("/", HTTP_GET, [this]() { handleRoot(); });
    server_->on("/api/status", HTTP_GET, [this]() { handleStatus(); });
    server_->on("/api/tv/on", HTTP_POST, [this]() { handlePower(&CecService::turnOn); });
    server_->on("/api/tv/off", HTTP_POST, [this]() { handlePower(&CecService::turnOff); });
    server_->on("/api/tv/toggle", HTTP_POST, [this]() { handlePower(&CecService::toggle); });
    server_->on("/api/cec/send", HTTP_POST, [this]() { handleSend(); });
    server_->on("/api/cec/log", HTTP_GET, [this]() { handleLog(); });
    server_->on("/metrics", HTTP_GET, [this]() { handleMetrics(); });
    server_->onNotFound([this]() { handleNotFound(); });
    server_->begin();

    if (config_.user == nullptr || config_.user[0] == '\0') {
        Serial.println("HTTP API on port 80 has no authentication (set HTTP_USER in secrets.h)");
    }
}

void WebApi::loop() {
    if (server_ != nullptr) {
        server_->handleClient();
    }
}

bool WebApi::authorized() {
    if (config_.user == nullptr || config_.user[0] == '\0') {
        return true;
    }
    if (server_->authenticate(config_.user, config_.password)) {
        return true;
    }
    server_->requestAuthentication(BASIC_AUTH, "Kawoosh");
    return false;
}

bool WebApi::requireJson() {
    if (server_->header("Content-Type").startsWith("application/json")) {
        return true;
    }
    sendJson(415, "{\"error\":\"Content-Type must be application/json\"}");
    return false;
}

void WebApi::sendJson(int code, const char* json) {
    server_->sendHeader("Cache-Control", "no-store");
    server_->send(code, "application/json", json);
}

void WebApi::sendResult(cec::TxResult result) {
    char body[48];
    snprintf(body, sizeof(body), "{\"result\":\"%s\"}", cec::txResultName(result));
    sendJson(httpCodeFor(result), body);
}

void WebApi::handleRoot() {
    if (!authorized()) return;
    server_->send_P(200, "text/html; charset=utf-8", kPage);
}

void WebApi::handleStatus() {
    if (!authorized()) return;
    char json[256];
    if (net::buildStatusJson(status_(), json, sizeof(json)) == 0) {
        sendJson(500, "{\"error\":\"status too large\"}");
        return;
    }
    sendJson(200, json);
}

void WebApi::handlePower(cec::TxResult (CecService::*action)()) {
    if (!authorized() || !requireJson()) return;
    sendResult((cec_->*action)());
}

void WebApi::handleSend() {
    if (!authorized() || !requireJson()) return;
    const String body = server_->arg("plain");
    uint8_t dest = 0;
    uint8_t bytes[cec::CEC_MAX_PAYLOAD];
    size_t len = 0;
    if (!net::parseCecSendJson(body.c_str(), body.length(), &dest, bytes, sizeof(bytes), &len)) {
        sendJson(400,
                 "{\"error\":\"expected {\\\"dest\\\":0-15,\\\"data\\\":\\\"hex bytes\\\"}\"}");
        return;
    }
    sendResult(cec_->sendRaw(dest, bytes, len));
}

void WebApi::handleLog() {
    if (!authorized()) return;
    const size_t n = cec_->copyLog(logCopy, CecService::kLogSize);

    // Stream entry by entry instead of building one large string.
    server_->sendHeader("Cache-Control", "no-store");
    server_->setContentLength(CONTENT_LENGTH_UNKNOWN);
    server_->send(200, "application/json", "");
    server_->sendContent("[");
    char json[256];
    bool first = true;
    for (size_t i = 0; i < n; ++i) {
        if (net::buildFrameJson(logCopy[i], json, sizeof(json)) == 0) {
            continue;
        }
        if (!first) {
            server_->sendContent(",");
        }
        first = false;
        server_->sendContent(json);
    }
    server_->sendContent("]");
    server_->sendContent("");  // end of chunked response
}

void WebApi::handleMetrics() {
    if (!authorized()) return;
    if (net::buildMetrics(status_(), metricsBuffer, sizeof(metricsBuffer)) == 0) {
        server_->send(500, "text/plain", "metrics too large\n");
        return;
    }
    server_->send(200, "text/plain; version=0.0.4", metricsBuffer);
}

void WebApi::handleNotFound() {
    if (!authorized()) return;
    sendJson(404, "{\"error\":\"not found\"}");
}
