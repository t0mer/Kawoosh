// Kawoosh: ESP32 HDMI-CEC bridge that turns an LG TV on and off.
//
// Build with Arduino IDE: board "ESP32 Dev Module", ESP32 core 3.x or newer.
// Copy secrets.h.example to secrets.h before building (needed once Wi-Fi is added).
//
// This is the CEC bring-up only: bus, device, and a serial status line.
// Wi-Fi, MQTT, HTTP and the serial CLI are added in later steps.

#include "config.h"
#include "src/cec/CecBus.h"
#include "src/cec/CecDevice.h"

namespace {

cec::CecBus bus;

const cec::CecDeviceConfig deviceConfig = {
    CEC_PHYSICAL_ADDRESS,
    cec::DEVICE_TYPE_PLAYBACK,
    CEC_OSD_NAME,
    CEC_VENDOR_ID,
    cec::CEC_VERSION_1_4,
    TV_POLL_INTERVAL_S * 1000u,
};

cec::CecDevice* device = nullptr;

void logStateChange(void*, cec::TvState from, cec::TvState to) {
    Serial.printf("TV state %s -> %s\n", cec::tvStateName(from), cec::tvStateName(to));
}

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.printf("\nKawoosh %s starting\n", KAWOOSH_VERSION);

    if (!bus.begin(CEC_GPIO, cec::LA_UNREGISTERED, CEC_TX_RETRIES)) {
        Serial.println("CEC bus init failed");
        while (true) {
            delay(1000);
        }
    }

    static cec::CecDevice dev(bus, deviceConfig);
    device = &dev;
    device->onStateChange(logStateChange, nullptr);

    const uint8_t la = device->start();
    Serial.printf("CEC logical address %u, TV %s\n", la, cec::tvStateName(device->tvState()));
}

void loop() {
    device->tick();
    delay(5);
}
