#pragma once

// ---------------------------------------------------------------------------
// STX Christmas tree — board profile
//
// Board : NodeMCU ESP8266 "HW-364A" (0.96" SSD1306 OLED, USB-C)
// Wiring: OLED    SDA = D5 / GPIO14, SCL = D6 / GPIO12, address 0x3C
//                 (some batches ship SDA/SCL swapped; ui.cpp probes both)
//         String  D7 / GPIO13 -> 470R -> S8050 base (10k pull-down to GND),
//                 or 100R -> AO3400A gate (47k pull-down to GND);
//                 low-side switch to LED-string negative lead
//         Key     on-board FLASH key on GPIO0 (active low)
//
// Optional per-board overrides live in include/config.h (git-ignored).
// ---------------------------------------------------------------------------

#include <Arduino.h>

#if __has_include("config.h")
#include "config.h"
#endif

#define STX_VERSION "0.3.0"

#define PIN_I2C_SDA 14  // D5
#define PIN_I2C_SCL 12  // D6
#define PIN_LIGHT   13  // D7
#define PIN_BUTTON  0   // FLASH key, active low

// ---- defaults, all overridable from config.h ------------------------------
#ifndef STX_TZ
#define STX_TZ "CST-8"
#endif

#ifndef STX_LIGHT_PERCENT
#define STX_LIGHT_PERCENT 60
#endif

#ifndef STX_LIGHT_ON_HOUR
#define STX_LIGHT_ON_HOUR 16
#endif
#ifndef STX_LIGHT_ON_MIN
#define STX_LIGHT_ON_MIN 0
#endif
#ifndef STX_LIGHT_OFF_HOUR
#define STX_LIGHT_OFF_HOUR 0
#endif
#ifndef STX_LIGHT_OFF_MIN
#define STX_LIGHT_OFF_MIN 30
#endif

#define STX_AP_SSID "STX-Christmas"
#define STX_AP_PASS "stx12345"

// 0/2 = upright/rotated, 1/3 = mirrored. The tree dock holds the board upside
// down relative to the OLED's native orientation, so default to 180 degrees.
#ifndef STX_DISPLAY_ROTATION
#define STX_DISPLAY_ROTATION 2
#endif
