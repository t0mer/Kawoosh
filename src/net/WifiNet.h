// Wi-Fi station with automatic reconnect, plus mDNS and ArduinoOTA once the
// first connection is up.
#pragma once

#include <Arduino.h>

struct WifiConfig {
    const char* ssid;
    const char* password;
    const char* hostname;     // also the mDNS name: <hostname>.local
    const char* otaPassword;  // OTA stays disabled if empty
};

class WifiNet {
public:
    void begin(const WifiConfig& config);

    // Call from loop(): tracks connection changes and serves OTA.
    void loop();

    bool connected() const { return connected_; }
    void printStatus(Print& out) const;

private:
    void onFirstConnect();

    WifiConfig config_ = {};
    bool connected_ = false;
    bool servicesStarted_ = false;
    bool otaEnabled_ = false;
};
