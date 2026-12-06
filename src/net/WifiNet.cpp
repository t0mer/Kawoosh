#include "WifiNet.h"

#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <WiFi.h>

void WifiNet::begin(const WifiConfig& config) {
    config_ = config;
    WiFi.persistent(false);  // credentials come from secrets.h, not flash
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(config_.hostname);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);  // mains powered; keeps HTTP and MQTT responsive
    WiFi.begin(config_.ssid, config_.password);
    Serial.printf("Wi-Fi connecting to '%s' as %s\n", config_.ssid, config_.hostname);
}

void WifiNet::loop() {
    const bool up = WiFi.status() == WL_CONNECTED;
    if (up != connected_) {
        connected_ = up;
        if (up) {
            Serial.printf("Wi-Fi connected, IP %s, RSSI %d dBm\n",
                          WiFi.localIP().toString().c_str(), WiFi.RSSI());
            if (!servicesStarted_) {
                onFirstConnect();
            }
        } else {
            Serial.println("Wi-Fi disconnected, reconnecting");
        }
    }
    if (otaEnabled_) {
        ArduinoOTA.handle();
    }
}

void WifiNet::onFirstConnect() {
    servicesStarted_ = true;

    if (MDNS.begin(config_.hostname)) {
        MDNS.addService("http", "tcp", 80);
        Serial.printf("mDNS: http://%s.local/\n", config_.hostname);
    } else {
        Serial.println("mDNS start failed");
    }

    // Never run OTA without a password: anyone on the LAN could flash firmware.
    if (config_.otaPassword == nullptr || config_.otaPassword[0] == '\0') {
        Serial.println("OTA disabled: set OTA_PASS in secrets.h to enable it");
        return;
    }
    ArduinoOTA.setHostname(config_.hostname);
    ArduinoOTA.setPassword(config_.otaPassword);
    ArduinoOTA.onStart([]() { Serial.println("OTA update starting"); });
    ArduinoOTA.onEnd([]() { Serial.println("OTA update done, rebooting"); });
    ArduinoOTA.onError([](ota_error_t error) { Serial.printf("OTA error %u\n", error); });
    ArduinoOTA.begin();
    otaEnabled_ = true;
    Serial.println("OTA ready");
}

void WifiNet::printStatus(Print& out) const {
    if (connected_) {
        out.printf("Wi-Fi connected to '%s', IP %s, RSSI %d dBm, http://%s.local/\n", config_.ssid,
                   WiFi.localIP().toString().c_str(), WiFi.RSSI(), config_.hostname);
    } else {
        out.printf("Wi-Fi not connected (SSID '%s')\n", config_.ssid);
    }
}
