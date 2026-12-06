// Kawoosh: ESP32 HDMI-CEC bridge that turns an LG TV on and off.
//
// Build with Arduino IDE: board "ESP32 Dev Module", ESP32 core 3.x or newer.
// Libraries (Library Manager): PubSubClient 2.8, ArduinoJson 7.x.
// Copy secrets.h.example to secrets.h and fill in your Wi-Fi details first.
//
// Serial Monitor: 115200 baud, line ending "Newline", type 'help'.
// Web: http://kawoosh-<id>.local/  MQTT: kawoosh/<id>/...

#include <esp_mac.h>

#include "config.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy secrets.h.example to secrets.h (next to Kawoosh.ino) and fill in your Wi-Fi details."
#endif

#include "src/app/CecService.h"
#include "src/cec/CecBus.h"
#include "src/cli/SerialCli.h"
#include "src/net/MqttNet.h"
#include "src/net/NetPayloads.h"
#include "src/net/WebApi.h"
#include "src/net/WifiNet.h"

namespace {

cec::CecBus bus;
CecService cecService;
WifiNet wifi;
MqttNet mqtt;
WebApi web;
SerialCli* cli = nullptr;

const cec::CecDeviceConfig deviceConfig = {
    CEC_PHYSICAL_ADDRESS,
    cec::DEVICE_TYPE_PLAYBACK,
    CEC_OSD_NAME,
    CEC_VENDOR_ID,
    cec::CEC_VERSION_1_4,
    TV_POLL_INTERVAL_S * 1000u,
};

// Identity derived from the MAC: id = last 3 bytes, unique per board.
char deviceId[8];
char hostname[32];
char baseTopic[48];
char mqttClientId[32];

net::NetStatus currentStatus() {
    const CecSnapshot snap = cecService.snapshot();
    net::NetStatus s;
    s.cecReady = snap.started;
    s.tvState = snap.tvState;
    s.logicalAddress = snap.logicalAddress;
    s.physicalAddress = snap.physicalAddress;
    s.counters = snap.counters;
    s.version = KAWOOSH_VERSION;
    s.uptimeS = millis() / 1000;
    s.rssi = wifi.connected() ? WiFi.RSSI() : 0;
    s.freeHeap = ESP.getFreeHeap();
    return s;
}

void printNetworkStatus(Print& out) {
    wifi.printStatus(out);
    mqtt.printStatus(out);
}

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.printf("\nKawoosh %s starting\n", KAWOOSH_VERSION);

    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    net::deviceIdFromMac(mac, deviceId, sizeof(deviceId));
    char fullMac[13];
    net::macHex(mac, fullMac, sizeof(fullMac));
    snprintf(hostname, sizeof(hostname), "kawoosh-%s", deviceId);
    snprintf(baseTopic, sizeof(baseTopic), "%s/%s", MQTT_BASE_TOPIC, deviceId);
    snprintf(mqttClientId, sizeof(mqttClientId), "kawoosh-%s", fullMac);

    // CEC first: it runs in its own task and never waits for the network.
    if (!bus.begin(CEC_GPIO, cec::LA_UNREGISTERED, CEC_TX_RETRIES) ||
        !cecService.begin(bus, deviceConfig, CEC_SEND_ACTIVE_SOURCE != 0)) {
        Serial.println("CEC init failed");
        while (true) {
            delay(1000);
        }
    }

    wifi.begin({WIFI_SSID, WIFI_PASS, hostname, OTA_PASS});

    const MqttConfig mqttConfig = {
        MQTT_HOST,
        static_cast<uint16_t>(MQTT_PORT),
        MQTT_USER,
        MQTT_PASS,
        baseTopic,
        deviceId,
        mqttClientId,
        HA_DISCOVERY_PREFIX,
        KAWOOSH_VERSION,
        CEC_LOG_MQTT != 0,
        MQTT_DIAG_INTERVAL_S * 1000u,
    };
    mqtt.begin(mqttConfig, cecService, currentStatus);

    web.begin({80, HTTP_USER, HTTP_PASS}, cecService, currentStatus);

    static SerialCli console(Serial, cecService, KAWOOSH_VERSION, printNetworkStatus);
    cli = &console;
    Serial.println("type 'help' for commands");
}

void loop() {
    wifi.loop();
    web.loop();
    mqtt.loop(wifi.connected());
    cli->poll();
    delay(2);
}
