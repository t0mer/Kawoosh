// HDMI-CEC opcodes, operand values and logical addresses used by Kawoosh.
// PURE header: no hardware includes.
#pragma once

#include <stdint.h>

namespace cec {

// Logical addresses (CEC 1.4 table 10).
constexpr uint8_t LA_TV = 0x0;
constexpr uint8_t LA_PLAYBACK_1 = 0x4;
constexpr uint8_t LA_PLAYBACK_2 = 0x8;
constexpr uint8_t LA_PLAYBACK_3 = 0xB;
constexpr uint8_t LA_UNREGISTERED = 0xF;  // also the broadcast destination
constexpr uint8_t LA_BROADCAST = 0xF;

// Device types.
constexpr uint8_t DEVICE_TYPE_TV = 0x00;
constexpr uint8_t DEVICE_TYPE_PLAYBACK = 0x04;

// Opcodes.
constexpr uint8_t OP_FEATURE_ABORT = 0x00;
constexpr uint8_t OP_IMAGE_VIEW_ON = 0x04;
constexpr uint8_t OP_TEXT_VIEW_ON = 0x0D;
constexpr uint8_t OP_STANDBY = 0x36;
constexpr uint8_t OP_GIVE_OSD_NAME = 0x46;
constexpr uint8_t OP_SET_OSD_NAME = 0x47;
constexpr uint8_t OP_ACTIVE_SOURCE = 0x82;
constexpr uint8_t OP_GIVE_PHYSICAL_ADDRESS = 0x83;
constexpr uint8_t OP_REPORT_PHYSICAL_ADDRESS = 0x84;
constexpr uint8_t OP_SET_STREAM_PATH = 0x86;
constexpr uint8_t OP_DEVICE_VENDOR_ID = 0x87;
constexpr uint8_t OP_GIVE_DEVICE_VENDOR_ID = 0x8C;
constexpr uint8_t OP_GIVE_DEVICE_POWER_STATUS = 0x8F;
constexpr uint8_t OP_REPORT_POWER_STATUS = 0x90;
constexpr uint8_t OP_GET_MENU_LANGUAGE = 0x91;
constexpr uint8_t OP_CEC_VERSION = 0x9E;
constexpr uint8_t OP_GET_CEC_VERSION = 0x9F;
constexpr uint8_t OP_ABORT = 0xFF;

// Feature Abort reasons.
constexpr uint8_t ABORT_UNRECOGNIZED = 0x00;
constexpr uint8_t ABORT_REFUSED = 0x04;

// CEC version we advertise (1.4).
constexpr uint8_t CEC_VERSION_1_4 = 0x05;

// Power status operands.
constexpr uint8_t POWER_ON = 0x00;
constexpr uint8_t POWER_STANDBY = 0x01;
constexpr uint8_t POWER_TO_ON = 0x02;
constexpr uint8_t POWER_TO_STANDBY = 0x03;

}  // namespace cec
