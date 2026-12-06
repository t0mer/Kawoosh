// Places functions called from the GPIO ISR in IRAM on the ESP32, and is a
// no-op on the host. Pure modules use this so the ISR never runs flash code.
#pragma once

#if defined(__has_include)
#  if __has_include(<esp_attr.h>)
#    include <esp_attr.h>
#  endif
#endif

#ifndef CEC_IRAM
#  if defined(IRAM_ATTR)
#    define CEC_IRAM IRAM_ATTR
#  else
#    define CEC_IRAM
#  endif
#endif
