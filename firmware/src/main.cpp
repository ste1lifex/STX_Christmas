// STX Christmas tree — ESP8266 firmware
//
//  * SSD1306 clock synced over NTP (Asia/Shanghai by default)
//  * LED string on D7 through an AO3400A low-side switch, 1 kHz PWM
//  * light schedule compiled in, manual override on the FLASH key
//  * first-boot Wi-Fi setup access point with a small web form
//
// The display and the string are independent of the network: without Wi-Fi the
// clock shows dashes and the tree keeps its default brightness.

#include <Arduino.h>

#include "board.h"
#include "light.h"
#include "net.h"
#include "settings.h"
#include "timesync.h"
#include "ui.h"
#include "weather.h"

namespace {

bool s_btnDown = false;
bool s_btnLong = false;
uint32_t s_btnAt = 0;
uint32_t s_lastLog = 0;

void logStatus() {
  char stamp[24] = "--";
  if (timeValid()) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &t);
  }
  Serial.printf("[stx] %s | wifi %s rssi %d | light %s (%u) | heap %u\n", stamp,
                netConnected() ? "up" : (netPortalActive() ? "ap" : "down"),
                netRssi(), lightModeName(), lightDuty(), ESP.getFreeHeap());
}

void buttonLoop() {
  const bool pressed = digitalRead(PIN_BUTTON) == LOW;
  const uint32_t now = millis();

  if (pressed && !s_btnDown) {
    s_btnDown = true;
    s_btnLong = false;
    s_btnAt = now;
  } else if (!pressed && s_btnDown) {
    s_btnDown = false;
    if (!s_btnLong && now - s_btnAt > 40) {
      lightNextMode();
    }
  }

  if (s_btnDown && !s_btnLong && now - s_btnAt > 3000) {
    s_btnLong = true;
    Serial.println("[btn] long press: clearing wifi and opening the setup AP");
    settingsClearWifi();
    netStartPortal();
  }
}

}  // namespace

void setup() {
  // The string must be off before anything else can fail.
  pinMode(PIN_LIGHT, OUTPUT);
  digitalWrite(PIN_LIGHT, LOW);
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  Serial.begin(115200);
  delay(50);
  Serial.println();
  Serial.printf("[stx] STX Christmas %s\n", STX_VERSION);
  Serial.printf("[stx] chip %08X, flash %u KB, heap %u\n",
                (unsigned)ESP.getChipId(), (unsigned)(ESP.getFlashChipSize() / 1024),
                (unsigned)ESP.getFreeHeap());

  settingsBegin();
  uiBegin();
  lightBegin();
  netBegin();
  timeBegin();
  weatherBegin();

  Serial.println("[stx] boot complete");
  logStatus();
  s_lastLog = millis();
}

void loop() {
  netLoop();
  timeLoop();
  lightLoop();
  weatherLoop();
  uiLoop();
  buttonLoop();

  if (millis() - s_lastLog > 60000) {
    s_lastLog = millis();
    logStatus();
  }
  delay(2);
}
