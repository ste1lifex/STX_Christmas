#include "settings.h"

#include <EEPROM.h>
#include <string.h>

namespace {

constexpr uint32_t kMagic = 0x53545831UL;     // "STX1" — Wi-Fi blob (unchanged)
constexpr uint32_t kLocMagic = 0x53545832UL;  // "STX2" — place/timezone blob
constexpr int kSize = 256;

// Wi-Fi blob (0..127), layout kept from the first firmware version.
constexpr int kMagicOff = 0;
constexpr int kSsidOff = 4;
constexpr int kSsidLen = 33;  // 32 + NUL
constexpr int kPassOff = kSsidOff + kSsidLen;
constexpr int kPassLen = 65;  // 64 + NUL
constexpr int kSumOff = kPassOff + kPassLen;

// Place blob (128..223): coordinates, city, timezone.
constexpr int kLocOff = 128;
constexpr int kLatOff = kLocOff + 4;
constexpr int kLonOff = kLocOff + 8;
constexpr int kCityOff = kLocOff + 12;
constexpr int kCityLen = 32;
constexpr int kOffOff = kCityOff + kCityLen;
constexpr int kAbbrOff = kOffOff + 4;
constexpr int kAbbrLen = 12;
constexpr int kNameOff = kAbbrOff + kAbbrLen;
constexpr int kNameLen = 32;
constexpr int kSourceOff = kNameOff + kNameLen;
constexpr int kLocSumOff = kSourceOff + 1;

bool s_hasWifi = false;
char s_ssid[kSsidLen] = {0};
char s_pass[kPassLen] = {0};

bool s_hasLoc = false;
float s_lat = 0.0f;
float s_lon = 0.0f;
char s_city[kCityLen] = {0};
int32_t s_tzOffset = 0;
char s_tzAbbr[kAbbrLen] = {0};
char s_tzName[kNameLen] = {0};
uint8_t s_source = 0;  // 0 = never set, 1 = IP, 2 = manual city, 3 = cleared by user

uint32_t checksum(const uint8_t* data, size_t len) {
  uint32_t h = 2166136261UL;  // FNV-1a
  for (size_t i = 0; i < len; ++i) {
    h ^= data[i];
    h *= 16777619UL;
  }
  return h;
}

void readBuffer(uint8_t* buf) {
  for (int i = 0; i < kSize; ++i) buf[i] = EEPROM.read(i);
}

void writeBuffer(const uint8_t* buf) {
  for (int i = 0; i < kSize; ++i) EEPROM.write(i, buf[i]);
  EEPROM.commit();
}

void parseWifi(const uint8_t* buf) {
  uint32_t magic = 0;
  memcpy(&magic, buf + kMagicOff, sizeof(magic));
  uint32_t sum = 0;
  memcpy(&sum, buf + kSumOff, sizeof(sum));

  if (magic != kMagic || sum != checksum(buf, kSumOff)) {
    s_hasWifi = false;
    return;
  }

  memcpy(s_ssid, buf + kSsidOff, kSsidLen);
  memcpy(s_pass, buf + kPassOff, kPassLen);
  s_ssid[kSsidLen - 1] = 0;
  s_pass[kPassLen - 1] = 0;
  s_hasWifi = s_ssid[0] != 0;
}

void parsePlace(const uint8_t* buf) {
  uint32_t magic = 0;
  memcpy(&magic, buf + kLocOff, sizeof(magic));
  uint32_t sum = 0;
  memcpy(&sum, buf + kLocSumOff, sizeof(sum));

  if (magic != kLocMagic || sum != checksum(buf + kLocOff, kLocSumOff - kLocOff)) {
    s_hasLoc = false;
    s_lat = 0.0f;
    s_lon = 0.0f;
    s_city[0] = 0;
    s_tzOffset = 0;
    s_tzAbbr[0] = 0;
    s_tzName[0] = 0;
    s_source = 0;
    return;
  }

  memcpy(&s_lat, buf + kLatOff, sizeof(s_lat));
  memcpy(&s_lon, buf + kLonOff, sizeof(s_lon));
  memcpy(&s_tzOffset, buf + kOffOff, sizeof(s_tzOffset));
  memcpy(s_city, buf + kCityOff, kCityLen);
  memcpy(s_tzAbbr, buf + kAbbrOff, kAbbrLen);
  memcpy(s_tzName, buf + kNameOff, kNameLen);
  s_source = buf[kSourceOff];
  s_city[kCityLen - 1] = 0;
  s_tzAbbr[kAbbrLen - 1] = 0;
  s_tzName[kNameLen - 1] = 0;
  s_hasLoc = s_lat != 0.0f || s_lon != 0.0f;
}

void writePlace(uint8_t* buf) {
  memset(buf + kLocOff, 0, kSize - kLocOff);
  memcpy(buf + kLocOff, &kLocMagic, sizeof(kLocMagic));
  memcpy(buf + kLatOff, &s_lat, sizeof(s_lat));
  memcpy(buf + kLonOff, &s_lon, sizeof(s_lon));
  strncpy(reinterpret_cast<char*>(buf + kCityOff), s_city, kCityLen - 1);
  memcpy(buf + kOffOff, &s_tzOffset, sizeof(s_tzOffset));
  strncpy(reinterpret_cast<char*>(buf + kAbbrOff), s_tzAbbr, kAbbrLen - 1);
  strncpy(reinterpret_cast<char*>(buf + kNameOff), s_tzName, kNameLen - 1);
  buf[kSourceOff] = s_source;

  const uint32_t sum = checksum(buf + kLocOff, kLocSumOff - kLocOff);
  memcpy(buf + kLocSumOff, &sum, sizeof(sum));
}

void commitPlace() {
  uint8_t buf[kSize];
  readBuffer(buf);
  writePlace(buf);
  writeBuffer(buf);
}

void resetPlace() {
  s_hasLoc = false;
  s_lat = 0.0f;
  s_lon = 0.0f;
  s_city[0] = 0;
  s_tzOffset = 0;
  s_tzAbbr[0] = 0;
  s_tzName[0] = 0;
  s_source = 0;
}

}  // namespace

void settingsBegin() {
  EEPROM.begin(kSize);

  uint8_t buf[kSize];
  readBuffer(buf);
  parseWifi(buf);
  parsePlace(buf);

  Serial.printf("[cfg] stored ssid '%s'%s\n", s_ssid, s_hasWifi ? "" : " (none)");
  Serial.printf("[cfg] city '%s', tz '%s' %s\n", s_city, s_tzName,
                s_hasLoc ? "with coordinates" : "without coordinates");
}

bool settingsHasWifi() { return s_hasWifi; }
const char* settingsSsid() { return s_ssid; }
const char* settingsPass() { return s_pass; }

bool settingsSaveWifi(const char* ssid, const char* pass) {
  if (ssid == nullptr || ssid[0] == 0) return false;

  uint8_t buf[kSize];
  readBuffer(buf);

  memset(buf, 0, kLocOff);
  memcpy(buf + kMagicOff, &kMagic, sizeof(kMagic));
  strncpy(reinterpret_cast<char*>(buf + kSsidOff), ssid, kSsidLen - 1);
  strncpy(reinterpret_cast<char*>(buf + kPassOff), pass != nullptr ? pass : "",
          kPassLen - 1);
  const uint32_t sum = checksum(buf, kSumOff);
  memcpy(buf + kSumOff, &sum, sizeof(sum));

  writeBuffer(buf);
  parseWifi(buf);
  Serial.printf("[cfg] saved ssid '%s'\n", s_ssid);
  return true;
}

void settingsClearWifi() {
  uint8_t buf[kSize];
  readBuffer(buf);
  memset(buf, 0, kLocOff);
  writeBuffer(buf);
  s_hasWifi = false;
  s_ssid[0] = 0;
  s_pass[0] = 0;
  Serial.println("[cfg] wifi credentials cleared");
}

const char* settingsCity() { return s_city; }
bool settingsHasLocation() { return s_hasLoc; }
float settingsLatitude() { return s_lat; }
float settingsLongitude() { return s_lon; }
int settingsTimezoneOffset() { return s_tzOffset; }
const char* settingsTimezoneAbbr() { return s_tzAbbr; }
const char* settingsTimezoneName() { return s_tzName; }

bool settingsSaveCity(const char* city) {
  s_city[0] = 0;
  if (city != nullptr) strncpy(s_city, city, kCityLen - 1);
  // A new city invalidates the coordinates and the timezone that came with the
  // previous one; both are resolved again from the API.
  s_lat = 0.0f;
  s_lon = 0.0f;
  s_hasLoc = false;
  s_tzOffset = 0;
  s_tzAbbr[0] = 0;
  s_tzName[0] = 0;
  s_source = s_city[0] ? 2 : 3;  // manual city, or an explicit opt-out
  commitPlace();
  Serial.printf("[cfg] city '%s', coordinates and timezone pending\n", s_city);
  return true;
}

bool settingsSaveLocation(float lat, float lon, const char* timezone) {
  if (!s_city[0]) return false;  // never store coordinates without a city
  s_lat = lat;
  s_lon = lon;
  s_hasLoc = true;
  if (timezone != nullptr && timezone[0]) {
    strncpy(s_tzName, timezone, kNameLen - 1);
  }
  commitPlace();
  return true;
}

bool settingsSaveTimezone(int offsetSeconds, const char* abbr, const char* name) {
  s_tzOffset = offsetSeconds;
  if (abbr != nullptr) {
    s_tzAbbr[0] = 0;
    strncpy(s_tzAbbr, abbr, kAbbrLen - 1);
  }
  if (name != nullptr) {
    s_tzName[0] = 0;
    strncpy(s_tzName, name, kNameLen - 1);
  }
  commitPlace();
  return true;
}

bool settingsSaveAutoPlace(const char* city, float lat, float lon,
                           const char* timezone) {
  resetPlace();
  if (city != nullptr) strncpy(s_city, city, kCityLen - 1);
  s_lat = lat;
  s_lon = lon;
  s_hasLoc = true;
  s_source = 1;
  if (timezone != nullptr && timezone[0]) {
    strncpy(s_tzName, timezone, kNameLen - 1);
  }
  commitPlace();
  return true;
}

uint8_t settingsPlaceSource() { return s_source; }
