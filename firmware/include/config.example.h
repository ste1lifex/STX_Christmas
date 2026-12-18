#pragma once

// Copy this file to include/config.h (git-ignored) to provision the board at
// build time. Everything here is optional: with no config.h the board starts
// its own setup access point ("STX-Christmas" / "stx12345") on first boot.

// ---- Wi-Fi credentials baked at build time --------------------------------
// Used only when the board has no credentials stored in EEPROM.
// #define WIFI_SSID "your-2.4g-ssid"
// #define WIFI_PASS "your-password"

// ---- light schedule and brightness ---------------------------------------
// The string is on between ON and OFF local time (crossing midnight is fine).
// #define STX_LIGHT_ON_HOUR  16
// #define STX_LIGHT_ON_MIN   0
// #define STX_LIGHT_OFF_HOUR 0
// #define STX_LIGHT_OFF_MIN  30
// #define STX_LIGHT_PERCENT  60

// ---- time zone ------------------------------------------------------------
// POSIX TZ string; CST-8 = China Standard Time (UTC+8).
// #define STX_TZ "CST-8"

// ---- display --------------------------------------------------------------
// 0 = native, 2 = 180 degrees (default: the dock holds the board upside down).
// #define STX_DISPLAY_ROTATION 2
