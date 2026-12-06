// Places functions called from the GPIO ISR in IRAM on the ESP32, and is a
// no-op on the host. Pure modules use this so the ISR never runs flash code.
//
// Put CEC_IRAM on the function definition only, never also on the
// declaration: IRAM_ATTR generates a unique section name per use, and two
// uses on one function conflict.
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
