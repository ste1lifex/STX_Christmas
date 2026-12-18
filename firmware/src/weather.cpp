#include "weather.h"

#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <math.h>
#include <string.h>

#include "board.h"
#include "net.h"
#include "settings.h"
#include "timesync.h"

namespace {

constexpr uint32_t kRefreshMs = 15UL * 60UL * 1000UL;
constexpr uint32_t kRetryMs = 60UL * 1000UL;
constexpr uint32_t kGeoRetryMs = 5UL * 60UL * 1000UL;
constexpr uint32_t kIpRetryMs = 2UL * 60UL * 1000UL;

bool s_valid = false;
float s_temp = 0.0f;
int s_code = -1;
uint32_t s_lastTry = 0;
uint32_t s_lastOk = 0;
uint32_t s_lastGeo = 0;
uint32_t s_lastIp = 0;

String urlEncode(const char* text) {
  static const char* hex = "0123456789ABCDEF";
  String out;
  for (const char* p = text; p != nullptr && *p != 0; ++p) {
    const uint8_t c = static_cast<uint8_t>(*p);
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
        c == '-' || c == '_' || c == '.') {
      out += static_cast<char>(c);
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 0x0F];
    }
  }
  return out;
}

bool readNumber(const String& payload, int from, float* value) {
  int end = from;
  while (end < static_cast<int>(payload.length()) && payload[end] != ',' &&
         payload[end] != '}') {
    ++end;
  }
  if (end <= from) return false;
  *value = payload.substring(from, end).toFloat();
  return true;
}

bool numberAfter(const String& payload, const char* marker, float* value, int from = 0) {
  const int at = payload.indexOf(marker, from);
  if (at < 0) return false;
  return readNumber(payload, at + static_cast<int>(strlen(marker)), value);
}

bool stringAfter(const String& payload, const char* marker, char* out, size_t size,
                 int from = 0) {
  const int at = payload.indexOf(marker, from);
  if (at < 0) return false;
  const int start = at + static_cast<int>(strlen(marker));
  const int end = payload.indexOf('"', start);
  if (end < 0) return false;
  const String value = payload.substring(start, end);
  strncpy(out, value.c_str(), size - 1);
  out[size - 1] = 0;
  return true;
}

// Ask the geocoder for the coordinates and the IANA zone of a city name.
bool geocode(const char* city) {
  WiFiClient client;
  HTTPClient http;
  http.setTimeout(8000);

  String url = F("http://geocoding-api.open-meteo.com/v1/search?name=");
  url += urlEncode(city);
  url += F("&count=1&language=zh&format=json");

  if (!http.begin(client, url)) {
    Serial.println("[weather] geocode begin failed");
    return false;
  }
  const int status = http.GET();
  if (status != HTTP_CODE_OK) {
    Serial.printf("[weather] geocode http %d\n", status);
    http.end();
    return false;
  }
  const String payload = http.getString();
  http.end();

  const int results = payload.indexOf("\"results\"");
  if (results < 0) {
    Serial.printf("[weather] no match for '%s'\n", city);
    return false;
  }

  float lat = 0.0f;
  float lon = 0.0f;
  char tz[32] = {0};
  if (!numberAfter(payload, "\"latitude\":", &lat, results)) return false;
  if (!numberAfter(payload, "\"longitude\":", &lon, results)) return false;
  stringAfter(payload, "\"timezone\":\"", tz, sizeof(tz), results);
  if (lat == 0.0f && lon == 0.0f) return false;

  settingsSaveLocation(lat, lon, tz);
  Serial.printf("[weather] '%s' -> %.4f, %.4f, %s\n", city, lat, lon, tz);
  return true;
}

// First boot without a city: ask ip-api where this network is. A VPN or a
// wrong registry record can point elsewhere, in which case the user overrides
// the city from the web page.
bool ipLocate() {
  WiFiClient client;
  HTTPClient http;
  http.setTimeout(6000);

  if (!http.begin(client, F("http://ip-api.com/json/?fields=status,city,lat,lon,timezone"))) {
    return false;
  }
  const int status = http.GET();
  if (status != HTTP_CODE_OK) {
    Serial.printf("[weather] ip locate http %d\n", status);
    http.end();
    return false;
  }
  const String payload = http.getString();
  http.end();

  if (payload.indexOf("\"status\":\"success\"") < 0) return false;

  float lat = 0.0f;
  float lon = 0.0f;
  char city[32] = {0};
  char tz[32] = {0};
  if (!numberAfter(payload, "\"lat\":", &lat)) return false;
  if (!numberAfter(payload, "\"lon\":", &lon)) return false;
  if (lat == 0.0f && lon == 0.0f) return false;
  stringAfter(payload, "\"city\":\"", city, sizeof(city));
  stringAfter(payload, "\"timezone\":\"", tz, sizeof(tz));

  settingsSaveAutoPlace(city[0] != 0 ? city : "AUTO", lat, lon, tz);
  Serial.printf("[weather] ip location '%s' %.4f, %.4f, %s\n", city, lat, lon, tz);
  return true;
}

void applyTimezone(const String& payload) {
  float offset = 0.0f;
  if (!numberAfter(payload, "\"utc_offset_seconds\":", &offset)) return;

  char name[32] = {0};
  char abbr[16] = {0};
  stringAfter(payload, "\"timezone\":\"", name, sizeof(name));
  stringAfter(payload, "\"timezone_abbreviation\":\"", abbr, sizeof(abbr));

  const int seconds = static_cast<int>(offset);
  if (seconds == settingsTimezoneOffset() &&
      strcmp(abbr, settingsTimezoneAbbr()) == 0 &&
      strcmp(name, settingsTimezoneName()) == 0) {
    return;
  }

  settingsSaveTimezone(seconds, abbr, name);
  timeApplyTimezone();
  Serial.printf("[weather] timezone %s (%s, %+d s)\n", name, abbr, seconds);
}

bool parseCurrent(const String& payload, float* temp, int* code) {
  const int cur = payload.indexOf("\"current\":{");
  if (cur < 0) return false;

  const int t = payload.indexOf("\"temperature_2m\":", cur);
  const int c = payload.indexOf("\"weather_code\":", cur);
  if (t < 0 || c < 0) return false;

  float value = 0.0f;
  if (!readNumber(payload, t + 17, &value)) return false;
  *temp = value;

  int cEnd = c + 15;
  while (cEnd < static_cast<int>(payload.length()) && payload[cEnd] != ',' &&
         payload[cEnd] != '}') {
    ++cEnd;
  }
  if (cEnd <= c + 15) return false;
  *code = payload.substring(c + 15, cEnd).toInt();
  return true;
}

void fetch() {
  WiFiClient client;
  HTTPClient http;
  http.setTimeout(5000);

  String url = F("http://api.open-meteo.com/v1/forecast?latitude=");
  url += String(settingsLatitude(), 4);
  url += F("&longitude=");
  url += String(settingsLongitude(), 4);
  url += F("&current=temperature_2m,weather_code&timezone=auto");

  if (!http.begin(client, url)) {
    Serial.println("[weather] begin failed");
    return;
  }
  const int status = http.GET();
  if (status != HTTP_CODE_OK) {
    Serial.printf("[weather] http %d\n", status);
    http.end();
    return;
  }
  const String payload = http.getString();
  http.end();

  applyTimezone(payload);

  float temp = 0.0f;
  int code = -1;
  if (!parseCurrent(payload, &temp, &code)) {
    Serial.printf("[weather] parse failed: %s\n", payload.c_str());
    return;
  }

  s_temp = temp;
  s_code = code;
  s_valid = true;
  s_lastOk = millis();
  Serial.printf("[weather] %.1f C, wmo %d (%s)\n", temp, code, weatherLabel());
}

}  // namespace

void weatherBegin() {
  Serial.printf("[weather] city '%s', tz '%s'%s\n", settingsCity(),
                settingsTimezoneName(),
                settingsHasLocation() ? " (coordinates cached)" : " (no coordinates yet)");
  weatherInvalidate();
  s_lastIp = millis() - kIpRetryMs;
}

void weatherInvalidate() {
  s_valid = false;
  s_lastTry = millis() - kRetryMs;
  s_lastGeo = millis() - kGeoRetryMs;
}

bool weatherValid() { return s_valid; }
float weatherTempC() { return s_temp; }
int weatherCode() { return s_code; }

const char* weatherLabel() {
  if (!s_valid) return "--";
  const int c = s_code;
  if (c == 0) return "SUN";
  if (c >= 1 && c <= 3) return "CLOUD";
  if (c == 45 || c == 48) return "FOG";
  if (c >= 51 && c <= 57) return "DRIZ";
  if (c >= 61 && c <= 67) return "RAIN";
  if (c >= 71 && c <= 77) return "SNOW";
  if (c >= 80 && c <= 82) return "RAIN";
  if (c == 85 || c == 86) return "SNOW";
  if (c >= 95) return "STORM";
  return "WX";
}

void weatherLoop() {
  if (!netConnected()) return;
  const uint32_t now = millis();

  if (!settingsHasLocation()) {
    const char* city = settingsCity();
    if (city[0] != 0) {
      if (now - s_lastGeo < kGeoRetryMs) return;
      s_lastGeo = now;
      geocode(city);
    } else if (settingsPlaceSource() == 0) {
      if (now - s_lastIp < kIpRetryMs) return;
      s_lastIp = now;
      ipLocate();
    }
    return;
  }

  if (s_valid ? (now - s_lastOk < kRefreshMs) : (now - s_lastTry < kRetryMs)) return;
  s_lastTry = now;
  fetch();
}
