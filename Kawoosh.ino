// Kawoosh: ESP32 HDMI-CEC bridge that turns an LG TV on and off.
//
// Build with Arduino IDE: board "ESP32 Dev Module", ESP32 core 3.x or newer.
// Copy secrets.h.example to secrets.h before building (needed once Wi-Fi is added).
//
// Open Serial Monitor at 115200 baud (line ending: Newline) and type 'help'.
// Wi-Fi, MQTT and HTTP are added in later steps.

#include "config.h"
#include "src/app/TvController.h"
#include "src/cec/CecBus.h"
#include "src/cec/CecDevice.h"
#include "src/cec/CecLog.h"
#include "src/cli/SerialCli.h"

namespace {

cec::CecBus bus;
cec::CecLog<CEC_LOG_SIZE> frameLog;

const cec::CecDeviceConfig deviceConfig = {
    CEC_PHYSICAL_ADDRESS,
    cec::DEVICE_TYPE_PLAYBACK,
    CEC_OSD_NAME,
    CEC_VENDOR_ID,
    cec::CEC_VERSION_1_4,
    TV_POLL_INTERVAL_S * 1000u,
};

cec::CecDevice* device = nullptr;
TvController* tv = nullptr;
SerialCli* cli = nullptr;

void logStateChange(void*, cec::TvState from, cec::TvState to) {
    Serial.printf("TV state %s -> %s\n", cec::tvStateName(from), cec::tvStateName(to));
}

// Every frame on the bus, received or sent: keep it in the log, and print it
// live while the monitor is on.
void recordFrame(void*, const cec::CecFrame& frame, bool tx, cec::TxResult result) {
    frameLog.add(frame, tx, result);
    if (cli != nullptr && cli->monitorEnabled()) {
        cec::CecLogEntry entry;
        entry.frame = frame;
        entry.tx = tx;
        entry.result = result;
        cli->printFrame(entry);
    }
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
    device->onFrame(recordFrame, nullptr);

    static TvController controller(dev, CEC_SEND_ACTIVE_SOURCE != 0);
    tv = &controller;

    static SerialCli console(Serial, dev, controller, frameLog, KAWOOSH_VERSION);
    cli = &console;

    const uint8_t la = device->start();
    Serial.printf("CEC logical address %u, TV %s\n", la, cec::tvStateName(device->tvState()));
    Serial.println("type 'help' for commands");
}

void loop() {
    device->tick();
    tv->tick();
    cli->poll();
    delay(2);
}
