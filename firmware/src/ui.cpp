#include "ui.h"

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Wire.h>
#include <math.h>
#include <string.h>
#include <time.h>

#include "board.h"
#include "light.h"
#include "net.h"
#include "settings.h"
#include "timesync.h"
#include "weather.h"

namespace {

Adafruit_SSD1306 s_oled(128, 64, &Wire, -1);
bool s_ready = false;
uint32_t s_lastDraw = 0;
uint32_t s_seenModeChange = 0;

// Seven-segment bit map: bit0=a, 1=b, 2=c, 3=d, 4=e, 5=f, 6=g.
const uint8_t kSeg[10] = {
    0b0111111,  // 0
    0b0000110,  // 1
    0b1011011,  // 2
    0b1001111,  // 3
    0b1100110,  // 4
    0b1101101,  // 5
    0b1111101,  // 6
    0b0000111,  // 7
    0b1111111,  // 8
    0b1101111,  // 9
};

const char* const kWeekday[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};

struct I2cCandidate {
  uint8_t sda;
  uint8_t scl;
};

// HW-364A: SDA = D6 / GPIO14, SCL = D5 / GPIO12. Some batches swap the two, and
// a plain NodeMCU with an external OLED uses D2/D1, so probe all four orders.
const I2cCandidate kCandidates[] = {
    {14, 12},
    {12, 14},
    {4, 5},
    {5, 4},
};

// The panel is a 128x64 yellow/blue part: the top 16 physical rows are yellow.
// With the board mounted upside down (rotation 2) that band lands in the last
// 16 framebuffer rows, so the date and status live there and the clock stays in
// the blue area above.
constexpr int kTimeY = 1;
constexpr int kDigitX[4] = {4, 36, 68, 100};
constexpr int kSecondsY = 41;
constexpr int kDateY = 48;
constexpr int kStatusY = 56;

bool probeBus(const I2cCandidate& bus, uint8_t* address) {
  Wire.begin(bus.sda, bus.scl);
  Wire.setClock(100000);
  delay(2);

  bool hit = false;
  for (uint8_t candidate = 1; candidate < 127; ++candidate) {
    Wire.beginTransmission(candidate);
    if (Wire.endTransmission() == 0) {
      Serial.printf("[ui] i2c 0x%02X at SDA=%u SCL=%u\n", candidate, bus.sda, bus.scl);
      if (!hit) *address = candidate;
      hit = true;
    }
  }
  return hit;
}

// Digit box is 24 x 38 px with 5 px strokes. Verticals run into the middle bar
// so the left/right columns stay continuous at this pixel size.
void drawDigit(int x, int y, uint8_t mask) {
  if (mask & 0b0000001) s_oled.fillRect(x + 5, y, 14, 5, SSD1306_WHITE);       // a
  if (mask & 0b0000010) s_oled.fillRect(x + 19, y + 5, 5, 15, SSD1306_WHITE);  // b
  if (mask & 0b0000100) s_oled.fillRect(x + 19, y + 19, 5, 15, SSD1306_WHITE); // c
  if (mask & 0b0001000) s_oled.fillRect(x + 5, y + 33, 14, 5, SSD1306_WHITE);  // d
  if (mask & 0b0010000) s_oled.fillRect(x, y + 19, 5, 15, SSD1306_WHITE);      // e
  if (mask & 0b0100000) s_oled.fillRect(x, y + 5, 5, 15, SSD1306_WHITE);       // f
  if (mask & 0b1000000) s_oled.fillRect(x + 5, y + 16, 14, 5, SSD1306_WHITE);  // g
}

void drawSignal(int right, int bottom) {
  const int rssi = netRssi();
  const int level = rssi > -60 ? 4 : rssi > -70 ? 3 : rssi > -80 ? 2 : rssi > -90 ? 1 : 0;
  for (int i = 0; i < 4; ++i) {
    const int h = 2 + i * 2;
    const int x = right - 18 + i * 5;
    if (i < level) {
      s_oled.fillRect(x, bottom - h + 1, 4, h, SSD1306_WHITE);
    } else {
      s_oled.drawFastHLine(x, bottom, 4, SSD1306_WHITE);
    }
  }
}

void drawClock(const struct tm& t, bool valid, bool colonOn) {
  const int value[4] = {t.tm_hour / 10, t.tm_hour % 10, t.tm_min / 10, t.tm_min % 10};
  for (int i = 0; i < 4; ++i) {
    drawDigit(kDigitX[i], kTimeY, valid ? kSeg[value[i] % 10] : 0b1000000);
  }
  if (valid) {
    if (colonOn) {
      s_oled.fillRect(61, kTimeY + 12, 6, 6, SSD1306_WHITE);
      s_oled.fillRect(61, kTimeY + 26, 6, 6, SSD1306_WHITE);
    }
    const int w = (124 * t.tm_sec) / 60;
    s_oled.fillRect(2, kSecondsY, w, 4, SSD1306_WHITE);
  }
}

void drawDate(const struct tm& t, bool valid) {
  char line[20];
  if (valid) {
    snprintf(line, sizeof(line), "%02d-%02d %s", t.tm_mon + 1, t.tm_mday,
             kWeekday[t.tm_wday % 7]);
  } else {
    snprintf(line, sizeof(line), "-- -- ---");
  }
  s_oled.setTextSize(1);
  s_oled.setCursor(0, kDateY);
  s_oled.print(line);

  // Persistent light mode centered in the 54 px gap between date (0..52) and
  // Wi-Fi signal bars (108..126).
  const char* mode = lightModeName();
  const int modeW = static_cast<int>(strlen(mode)) * 6 - 1;
  const int modeX = 54 + (54 - modeW) / 2;
  s_oled.setCursor(modeX, kDateY);
  s_oled.print(mode);

  drawSignal(126, kDateY + 7);
}

void drawDegree(int x, int y) {
  for (int dy = 0; dy < 3; ++dy) {
    for (int dx = 0; dx < 3; ++dx) {
      if (dx == 1 && dy == 1) continue;
      s_oled.drawPixel(x + dx, y + dy, SSD1306_WHITE);
    }
  }
}

void drawWeather() {
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", static_cast<int>(lroundf(weatherTempC())));
  s_oled.setTextSize(1);
  s_oled.setCursor(0, kStatusY);
  s_oled.print(buf);

  int x = 6 * strlen(buf) + 1;
  drawDegree(x, kStatusY);
  s_oled.setCursor(x + 4, kStatusY);
  s_oled.print(F("C "));
  s_oled.print(weatherLabel());
}

void drawStatus() {
  s_oled.setTextSize(1);
  if (!netConnected()) {
    s_oled.setCursor(0, kStatusY);
    s_oled.print(F("NO WIFI"));
  } else if (weatherValid()) {
    drawWeather();
  } else if (settingsCity()[0] == 0) {
    s_oled.setCursor(0, kStatusY);
    s_oled.print(F("SET CITY"));
  } else {
    s_oled.setCursor(0, kStatusY);
    s_oled.print(F("WX WAIT"));
  }
  // Keep the zone label compact: use the API abbreviation when it fits, else a
  // fixed offset such as +5:30.
  char zone[6];
  const char* abbr = settingsTimezoneAbbr();
  if (abbr[0] != 0 && strlen(abbr) <= 5) {
    strncpy(zone, abbr, sizeof(zone) - 1);
    zone[sizeof(zone) - 1] = 0;
  } else if (settingsTimezoneName()[0] != 0) {
    const int off = settingsTimezoneOffset();
    const int absOff = off < 0 ? -off : off;
    snprintf(zone, sizeof(zone), "%c%d:%02d", off >= 0 ? '+' : '-', absOff / 3600,
             (absOff % 3600) / 60);
  } else {
    strncpy(zone, "CST", sizeof(zone) - 1);
    zone[sizeof(zone) - 1] = 0;
  }
  const int x = 128 - 6 * static_cast<int>(strlen(zone));
  s_oled.setCursor(x, kStatusY);
  s_oled.print(zone);
}

void drawModeToast() {
  char line[24];
  snprintf(line, sizeof(line), "LIGHT %u/%u %s",
           lightModeIndex(), lightModeCount(), lightModeName());
  s_oled.setTextSize(1);
  s_oled.setCursor(0, kDateY);
  s_oled.print(line);

  // Live PWM brightness bar along the second row of the yellow band.
  s_oled.drawRect(0, kStatusY + 1, 128, 6, SSD1306_WHITE);
  const int fill = static_cast<int>(lightDuty() * 124UL / 1023UL);
  if (fill > 0) {
    s_oled.fillRect(2, kStatusY + 3, fill, 2, SSD1306_WHITE);
  }
}

void drawPortal() {
  s_oled.setTextSize(2);
  s_oled.setCursor(4, 0);
  s_oled.print(F("WIFI SETUP"));
  s_oled.setTextSize(1);
  s_oled.setCursor(2, 20);
  s_oled.print(F("AP   STX-Christmas"));
  s_oled.setCursor(2, 30);
  s_oled.print(F("PASS stx12345"));
  s_oled.setCursor(2, 40);
  s_oled.print(F("OPEN 192.168.4.1"));
}

void drawSplash() {
  s_oled.setTextSize(3);
  s_oled.setCursor(37, 4);
  s_oled.print(F("STX"));
  s_oled.setTextSize(1);
  s_oled.setCursor(22, 28);
  s_oled.print(F("CHRISTMAS TREE"));
  s_oled.setCursor(52, 38);
  s_oled.print(F(STX_VERSION));
}

}  // namespace

void uiBegin() {
  uint8_t address = 0x3C;
  bool found = false;
  for (const I2cCandidate& bus : kCandidates) {
    if (probeBus(bus, &address)) {
      found = true;
      break;
    }
  }

  if (found) {
    Wire.setClock(400000);
  } else {
    Serial.println("[ui] no i2c device responded");
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setClock(400000);
  }

  s_ready = found && s_oled.begin(SSD1306_SWITCHCAPVCC, address);
  if (!s_ready) {
    Serial.println("[ui] SSD1306 init failed");
    return;
  }

  s_oled.setRotation(STX_DISPLAY_ROTATION);
  s_oled.clearDisplay();
  s_oled.setTextColor(SSD1306_WHITE);
  drawSplash();
  s_oled.display();
  Serial.println("[ui] ready");
  delay(1200);
}

void uiLoop() {
  if (!s_ready) return;
  const uint32_t now = millis();
  const uint32_t changedAt = lightModeChangedAt();
  const bool showToast = changedAt != 0 && (now - changedAt) < 2400;
  const bool modeJustChanged = changedAt != s_seenModeChange;
  const uint32_t interval = showToast ? 60 : 200;

  if (!modeJustChanged && (now - s_lastDraw) < interval) return;
  s_lastDraw = now;
  s_seenModeChange = changedAt;

  s_oled.clearDisplay();
  if (netPortalActive()) {
    drawPortal();
    if (showToast) {
      drawModeToast();
    } else {
      char line[24];
      snprintf(line, sizeof(line), "LIGHT: %s", lightModeName());
      s_oled.setTextSize(1);
      s_oled.setCursor(2, kStatusY);
      s_oled.print(line);
    }
  } else {
    const bool valid = timeValid();
    struct tm t = {};
    if (valid) {
      time_t stamp = time(nullptr);
      localtime_r(&stamp, &t);
    }
    drawClock(t, valid, (now / 500) & 1);
    if (showToast) {
      drawModeToast();
    } else {
      drawDate(t, valid);
      drawStatus();
    }
  }
  s_oled.display();
}
