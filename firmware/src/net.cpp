#include "net.h"

#include <DNSServer.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <time.h>

#include "board.h"
#include "light.h"
#include "settings.h"
#include "timesync.h"
#include "weather.h"

namespace {

constexpr uint32_t kConnectTimeoutMs = 20000;
constexpr uint32_t kRetryIntervalMs = 20000;

ESP8266WebServer s_server(80);
DNSServer s_dns;

bool s_portal = false;
bool s_usedDefaults = false;
uint32_t s_lastRetry = 0;
String s_ssid;
String s_pass;
String s_scanOptions;

String htmlEscape(const String& in) {
  String out;
  out.reserve(in.length() + 8);
  for (unsigned int i = 0; i < in.length(); ++i) {
    char c = in[i];
    switch (c) {
      case '&': out += F("&amp;"); break;
      case '<': out += F("&lt;"); break;
      case '>': out += F("&gt;"); break;
      case '"': out += F("&quot;"); break;
      case '\'': out += F("&#39;"); break;
      default: out += c; break;
    }
  }
  return out;
}

void timestamp(char* out, size_t len) {
  time_t now = time(nullptr);
  if (now < 1700000000) {
    strncpy(out, "--", len);
    return;
  }
  struct tm t;
  localtime_r(&now, &t);
  strftime(out, len, "%Y-%m-%d %H:%M:%S", &t);
}

String pageHead(const char* title) {
  String p = F(
      "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
      "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
      "<title>");
  p += title;
  p += F(
      "</title><style>"
      "body{font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;"
      "background:#0f1418;color:#e8eef2;margin:0;padding:24px}"
      "main{max-width:420px;margin:0 auto;background:#1a2128;border-radius:14px;padding:22px}"
      "h1{font-size:20px;margin:0 0 4px}.sub{color:#8fa3b0;margin:0 0 18px;font-size:13px}"
      "label{display:block;font-size:12px;color:#8fa3b0;margin:16px 0 6px}"
      "select,input{width:100%;box-sizing:border-box;padding:11px;border-radius:8px;"
      "border:1px solid #2f3b46;background:#0d1115;color:#fff;font-size:15px}"
      "input[type=submit]{margin-top:22px;background:#c62828;border:0;color:#fff;"
      "font-weight:600;padding:13px;font-size:15px;cursor:pointer}"
      "table{width:100%;border-collapse:collapse;font-size:14px}"
      "td{padding:7px 0;border-bottom:1px solid #232c34}td:last-child{text-align:right;color:#cfdae2}"
      "small{color:#6d7f8b;display:block;margin-top:16px;line-height:1.55;font-size:12px}"
      "</style></head><body><main>");
  return p;
}

String portalPage() {
  String p = pageHead("STX Christmas setup");
  p += F("<h1>STX Christmas</h1><p class=\"sub\">Wi-Fi setup &middot; firmware ");
  p += STX_VERSION;
  p += F("</p><form method=\"post\" action=\"/save\"><label>Network</label><select name=\"ssid\">");
  p += s_scanOptions;
  p += F(
      "</select><label>or type the SSID</label>"
      "<input name=\"ssid_manual\" maxlength=\"32\" placeholder=\"hidden network\">"
      "<label>Password</label><input name=\"pass\" type=\"password\" maxlength=\"64\">"
      "<label>City for the weather row</label>"
      "<input name=\"city\" maxlength=\"31\" placeholder=\"Beijing / 北京\" value=\"");
  p += htmlEscape(settingsCity());
  p += F(
      "\"><input type=\"submit\" value=\"Save and restart\"></form>"
      "<small>The board restarts, joins the network and syncs the clock over NTP.<br>"
      "The city is resolved to coordinates once and cached in flash.</small>"
      "</main></body></html>");
  return p;
}

String statusPage() {
  char stamp[24];
  timestamp(stamp, sizeof(stamp));

  String p = pageHead("STX Christmas");
  p += F("<h1>STX Christmas</h1><p class=\"sub\">firmware ");
  p += STX_VERSION;
  p += F("</p><table>");
  p += F("<tr><td>Time</td><td>");
  p += stamp;
  p += F("</td></tr><tr><td>Network</td><td>");
  p += WiFi.localIP().toString();
  p += F("</td></tr><tr><td>Signal</td><td>");
  p += String(WiFi.RSSI());
  p += F(" dBm</td></tr><tr><td>Lights</td><td>");
  p += lightModeName();
  p += F(" (");
  p += String(lightDuty() * 100 / 1023);
  p += F("%)</td></tr><tr><td>Heap</td><td>");
  p += String(ESP.getFreeHeap());
  p += F("</td></tr><tr><td>City</td><td>");
  if (settingsCity()[0]) {
    p += htmlEscape(settingsCity());
    if (settingsHasLocation()) {
      p += F(" (");
      p += String(settingsLatitude(), 3);
      p += F(", ");
      p += String(settingsLongitude(), 3);
      p += F(")");
    }
  } else {
    p += F("not set");
  }
  p += F("</td></tr><tr><td>Zone</td><td>");
  if (settingsTimezoneName()[0]) {
    p += settingsTimezoneName();
    if (settingsTimezoneAbbr()[0]) {
      p += F(" (");
      p += settingsTimezoneAbbr();
      p += F(")");
    }
  } else {
    p += F("auto");
  }
  p += F("</td></tr>");
  if (weatherValid()) {
    p += F("<tr><td>Weather</td><td>");
    p += String(weatherTempC(), 1);
    p += F(" C ");
    p += weatherLabel();
    p += F("</td></tr>");
  }
  p += F("</table><form method=\"post\" action=\"/location\">"
         "<label>City for the weather row</label>"
         "<input name=\"city\" maxlength=\"31\" placeholder=\"Beijing / 北京\" value=\"");
  p += htmlEscape(settingsCity());
  p += F("\"><input type=\"submit\" value=\"Set city\"></form>");
  p += F("<small><a style=\"color:#8ab4f8\" href=\"/status\">/status</a> JSON &middot; "
         "mode: "
         "<a style=\"color:#8ab4f8\" href=\"/api/light?mode=breathe\">breathe</a> &middot; "
         "<a style=\"color:#8ab4f8\" href=\"/api/light?mode=candle\">candle</a> &middot; "
         "<a style=\"color:#8ab4f8\" href=\"/api/light?mode=twinkle\">twinkle</a> &middot; "
         "<a style=\"color:#8ab4f8\" href=\"/api/light?mode=pulse\">pulse</a> &middot; "
         "<a style=\"color:#8ab4f8\" href=\"/api/light?mode=steady\">steady</a> &middot; "
         "<a style=\"color:#8ab4f8\" href=\"/api/light?mode=off\">off</a> &middot; "
         "<a style=\"color:#8ab4f8\" href=\"/api/light?on=auto\">auto</a>"
         "</small></main></body></html>");
  return p;
}

void handleRoot() {
  if (netPortalActive()) {
    s_server.send(200, "text/html; charset=utf-8", portalPage());
  } else {
    s_server.send(200, "text/html; charset=utf-8", statusPage());
  }
}

void handleSave() {
  if (!s_portal) {
    s_server.send(400, "text/plain; charset=utf-8", "not in setup mode");
    return;
  }

  String ssid = s_server.arg("ssid_manual");
  ssid.trim();
  if (!ssid.length()) ssid = s_server.arg("ssid");
  String pass = s_server.arg("pass");

  if (!ssid.length()) {
    s_server.send(400, "text/html; charset=utf-8",
                  F("<body style=\"font-family:sans-serif;background:#0f1418;color:#eee;padding:30px\">"
                    "<h2>SSID is empty</h2><a style=\"color:#8ab4f8\" href=\"/\">Back</a></body>"));
    return;
  }

  settingsSaveWifi(ssid.c_str(), pass.c_str());
  String city = s_server.arg("city");
  city.trim();
  if (city.length()) settingsSaveCity(city.c_str());
  String body = F(
      "<!doctype html><meta charset=\"utf-8\"><body style=\"font-family:sans-serif;"
      "background:#0f1418;color:#e8eef2;padding:30px\"><h2>Saved</h2><p>Joining <b>");
  body += htmlEscape(ssid);
  body += F("</b> &hellip; the board is restarting.</p></body>");
  s_server.send(200, "text/html; charset=utf-8", body);
  Serial.printf("[net] credentials saved for '%s', restarting\n", ssid.c_str());
  delay(600);
  ESP.restart();
}

void handleStatus() {
  char stamp[24];
  timestamp(stamp, sizeof(stamp));

  String j = F("{\"fw\":\"" STX_VERSION "\",\"mode\":\"");
  j += s_portal ? F("ap") : F("sta");
  j += F("\",\"ip\":\"");
  j += s_portal ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  j += F("\",\"rssi\":");
  j += String(WiFi.RSSI());
  j += F(",\"uptime\":");
  j += String(millis() / 1000);
  j += F(",\"time\":\"");
  j += stamp;
  j += F("\",\"light_mode\":\"");
  j += lightModeName();
  j += F("\",\"duty\":");
  j += String(lightDuty());
  j += F(",\"heap\":");
  j += String(ESP.getFreeHeap());
  j += F(",\"city\":\"");
  j += htmlEscape(settingsCity());
  j += F("\",\"lat\":");
  j += String(settingsLatitude(), 4);
  j += F(",\"lon\":");
  j += String(settingsLongitude(), 4);
  j += F(",\"tz\":\"");
  j += htmlEscape(settingsTimezoneName());
  j += F("\",\"tzabbr\":\"");
  j += htmlEscape(settingsTimezoneAbbr());
  j += F("\",\"tzo\":");
  j += String(settingsTimezoneOffset());
  j += F(",\"temp\":");
  j += weatherValid() ? String(weatherTempC(), 1) : String("null");
  j += F(",\"wmo\":");
  j += weatherValid() ? String(weatherCode()) : String("null");
  j += F("}");
  s_server.send(200, "application/json", j);
}

void handleLocation() {
  String city = s_server.arg("city");
  city.trim();
  settingsSaveCity(city.c_str());  // empty string clears the city and its coordinates
  weatherInvalidate();
  timeApplyTimezone();  // fall back to the compiled zone until the API answers

  if (s_server.uri().startsWith("/api/")) {
    String j = F("{\"city\":\"");
    j += htmlEscape(city);
    j += F("\",\"pending\":");
    j += settingsHasLocation() ? F("false") : F("true");
    j += F("}");
    s_server.send(200, "application/json", j);
    return;
  }

  s_server.sendHeader("Location", "/");
  s_server.send(303, "text/plain; charset=utf-8", "");
}

void handleApiLight() {
  if (s_server.hasArg("mode")) {
    String mode = s_server.arg("mode");
    mode.trim();
    if (!lightSetModeByName(mode.c_str())) {
      s_server.send(
          400, "text/plain; charset=utf-8",
          "use /api/light?mode=breathe|candle|twinkle|pulse|steady|off|next");
      return;
    }
  } else {
    String value = s_server.arg("on");
    value.toLowerCase();
    if (value == "auto") {
      lightClearOverride();
    } else if (value == "1" || value == "on" || value == "true") {
      lightSetOverride(true);
    } else if (value == "0" || value == "off" || value == "false") {
      lightSetOverride(false);
    } else {
      s_server.send(
          400, "text/plain; charset=utf-8",
          "use /api/light?mode=breathe|candle|twinkle|pulse|steady|off|next or ?on=1|0|auto");
      return;
    }
  }
  lightLoop();  // apply the change before reporting it
  String j = F("{\"mode\":\"");
  j += lightModeName();
  j += F("\",\"duty\":");
  j += String(lightDuty());
  j += F("}");
  s_server.send(200, "application/json", j);
}

void startServer() {
  s_server.on("/", HTTP_GET, handleRoot);
  s_server.on("/save", HTTP_POST, handleSave);
  s_server.on("/status", HTTP_GET, handleStatus);
  s_server.on("/location", HTTP_POST, handleLocation);
  s_server.on("/api/light", HTTP_GET, handleApiLight);
  s_server.on("/api/location", HTTP_GET, handleLocation);
  s_server.onNotFound(handleRoot);
  s_server.begin();
}

void buildScanList() {
  s_scanOptions = F("<option value=\"\">-- pick a network --</option>");
  int found = WiFi.scanNetworks();
  for (int i = 0; i < found; ++i) {
    String name = WiFi.SSID(i);
    if (!name.length()) name = F("(hidden)");
    Serial.printf("[net]   '%s' %d dBm\n", name.c_str(), WiFi.RSSI(i));
    String label = htmlEscape(name);
    s_scanOptions += F("<option value=\"");
    s_scanOptions += label;
    s_scanOptions += F("\">");
    s_scanOptions += label;
    s_scanOptions += F("  ");
    s_scanOptions += String(WiFi.RSSI(i));
    s_scanOptions += F(" dBm</option>");
  }
  WiFi.scanDelete();
  Serial.printf("[net] scan found %d networks\n", found);
}

void startPortal() {
  if (s_portal) return;
  s_portal = true;

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(STX_AP_SSID, STX_AP_PASS);
  delay(100);
  buildScanList();

  s_dns.setErrorReplyCode(DNSReplyCode::NoError);
  s_dns.start(53, "*", WiFi.softAPIP());

  Serial.printf("[net] setup AP '%s' / '%s' at http://%s\n", STX_AP_SSID, STX_AP_PASS,
                WiFi.softAPIP().toString().c_str());
}

bool waitForLink() {
  uint32_t started = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - started < kConnectTimeoutMs) {
    delay(100);
  }
  return WiFi.status() == WL_CONNECTED;
}

}  // namespace

void netBegin() {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("stx-christmas");

  s_ssid = settingsHasWifi() ? settingsSsid() : "";
  s_pass = settingsHasWifi() ? settingsPass() : "";

#if defined(WIFI_SSID) && defined(WIFI_PASS)
  if (!s_ssid.length()) {
    s_ssid = WIFI_SSID;
    s_pass = WIFI_PASS;
    s_usedDefaults = true;
    Serial.println("[net] using credentials from config.h");
  }
#endif

  if (!s_ssid.length()) {
    Serial.println("[net] no credentials stored");
    startPortal();
    startServer();
    return;
  }

  Serial.printf("[net] joining '%s'\n", s_ssid.c_str());
  WiFi.begin(s_ssid.c_str(), s_pass.c_str());
  if (waitForLink()) {
    Serial.printf("[net] online %s rssi %d dBm\n", WiFi.localIP().toString().c_str(),
                  WiFi.RSSI());
    s_lastRetry = millis();
    if (s_usedDefaults && !settingsHasWifi()) {
      settingsSaveWifi(s_ssid.c_str(), s_pass.c_str());
      Serial.println("[net] first-boot credentials stored in EEPROM");
    }
  } else {
    Serial.println("[net] join timed out, starting setup AP");
    WiFi.disconnect(true);
    startPortal();
  }
  startServer();
}

void netLoop() {
  if (s_portal) {
    s_dns.processNextRequest();
    s_server.handleClient();
    // Keep trying the stored credentials: a weak link can miss the first join,
    // and a later success should bring the clock back without re-provisioning.
    if (s_ssid.length() && WiFi.status() != WL_CONNECTED &&
        millis() - s_lastRetry > kRetryIntervalMs) {
      s_lastRetry = millis();
      Serial.println("[net] portal active, retrying stored credentials");
      WiFi.begin(s_ssid.c_str(), s_pass.c_str());
    }
    return;
  }

  s_server.handleClient();

  if (WiFi.status() != WL_CONNECTED && millis() - s_lastRetry > kRetryIntervalMs) {
    s_lastRetry = millis();
    if (s_ssid.length()) {
      Serial.printf("[net] link lost, retrying '%s'\n", s_ssid.c_str());
      WiFi.disconnect();
      WiFi.begin(s_ssid.c_str(), s_pass.c_str());
    }
  }
}

bool netConnected() { return WiFi.status() == WL_CONNECTED; }
bool netPortalActive() { return s_portal && WiFi.status() != WL_CONNECTED; }
int netRssi() { return WiFi.RSSI(); }

String netIp() {
  return s_portal ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
}

void netStartPortal() {
  // The cached credentials must go too: otherwise the portal keeps retrying the
  // old network, reconnects, and drops the setup page before the user can save
  // anything. With them cleared the board stays in setup mode until a new
  // network is saved and the board restarts.
  Serial.println("[net] portal requested, dropping cached credentials");
  s_ssid = "";
  s_pass = "";
  s_lastRetry = 0;
  WiFi.disconnect(true);
  startPortal();
}
