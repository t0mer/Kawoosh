// Compile-time defaults for Kawoosh. Override any of these with build_flags
// (-DNAME=value) in platformio.ini. See CLAUDE.md section 7.
#pragma once

#ifndef KAWOOSH_VERSION
#define KAWOOSH_VERSION "dev"
#endif

// CEC line
#ifndef CEC_GPIO
#define CEC_GPIO               26
#endif
#ifndef CEC_TX_RETRIES
#define CEC_TX_RETRIES         2
#endif
#ifndef CEC_PHYSICAL_ADDRESS
#define CEC_PHYSICAL_ADDRESS   0x1000
#endif
#ifndef CEC_OSD_NAME
#define CEC_OSD_NAME           "Kawoosh"
#endif
#ifndef CEC_VENDOR_ID
#define CEC_VENDOR_ID          0x000000
#endif
#ifndef CEC_SEND_ACTIVE_SOURCE
#define CEC_SEND_ACTIVE_SOURCE 0
#endif

// Timers / sizes
#ifndef TV_POLL_INTERVAL_S
#define TV_POLL_INTERVAL_S     30
#endif
#ifndef CEC_LOG_SIZE
#define CEC_LOG_SIZE           100
#endif

// MQTT / HA
#ifndef MQTT_BASE_TOPIC
#define MQTT_BASE_TOPIC        "kawoosh"
#endif
#ifndef HA_DISCOVERY_PREFIX
#define HA_DISCOVERY_PREFIX    "homeassistant"
#endif
