// Compile-time defaults for Kawoosh. Edit the values here, or define them
// before this file is included. See CLAUDE.md section 7.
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

// Publish every CEC frame to MQTT .../cec/rx (noisy; for debugging).
#ifndef CEC_LOG_MQTT
#define CEC_LOG_MQTT           0
#endif

// How often MQTT .../diag is published.
#ifndef MQTT_DIAG_INTERVAL_S
#define MQTT_DIAG_INTERVAL_S   60
#endif
