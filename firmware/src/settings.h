#pragma once

#include <Arduino.h>

// Persistent configuration in EEPROM: Wi-Fi credentials plus the place used for
// the weather row (city, coordinates, timezone).
void settingsBegin();
bool settingsHasWifi();
const char* settingsSsid();
const char* settingsPass();
bool settingsSaveWifi(const char* ssid, const char* pass);
void settingsClearWifi();

const char* settingsCity();
bool settingsSaveCity(const char* city);

bool settingsHasLocation();
float settingsLatitude();
float settingsLongitude();

// Timezone as reported by the weather API: offset east of UTC in seconds plus
// the IANA name and the short abbreviation shown on the display.
int settingsTimezoneOffset();
const char* settingsTimezoneAbbr();
const char* settingsTimezoneName();
bool settingsSaveTimezone(int offsetSeconds, const char* abbr, const char* name);

// Resolve path for the city name (geocoding).
bool settingsSaveLocation(float lat, float lon, const char* timezone);

// Whole place in one write, used by the IP-based auto detection.
bool settingsSaveAutoPlace(const char* city, float lat, float lon, const char* timezone);

// 0 = never configured (IP detection allowed), 1 = detected from IP,
// 2 = manual city, 3 = cleared by the user (no auto detection).
uint8_t settingsPlaceSource();
