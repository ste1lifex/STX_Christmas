#include "timesync.h"

#include <coredecls.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "board.h"
#include "net.h"
#include "settings.h"

namespace {

constexpr uint32_t kRetryIntervalMs = 30000;
constexpr uint32_t kResyncIntervalMs = 6UL * 3600UL * 1000UL;

const char* kNtp1 = "ntp.aliyun.com";
const char* kNtp2 = "ntp.tencent.com";
const char* kNtp3 = "pool.ntp.org";

bool s_synced = false;
uint32_t s_attemptMs = 0;
uint32_t s_okMs = 0;
char s_tz[24] = STX_TZ;

// The API reports the offset east of UTC. A POSIX TZ string uses the opposite
// sign ("UTC-8" is UTC+8), and minutes are needed for a few zones.
void buildTz() {
  if (settingsTimezoneName()[0] == 0) {
    strncpy(s_tz, STX_TZ, sizeof(s_tz) - 1);
    s_tz[sizeof(s_tz) - 1] = 0;
    return;
  }
  const int off = settingsTimezoneOffset();
  const int absOff = off < 0 ? -off : off;
  snprintf(s_tz, sizeof(s_tz), "UTC%c%d:%02d", off >= 0 ? '-' : '+', absOff / 3600,
           (absOff % 3600) / 60);
}

void request() {
  buildTz();
  configTzTime(s_tz, kNtp1, kNtp2, kNtp3);
  s_attemptMs = millis();
}

}  // namespace

void timeBegin() {
  if (netConnected()) request();
}

bool timeValid() { return time(nullptr) > 1700000000; }
bool timeSynced() { return s_synced && timeValid(); }

void timeApplyTimezone() {
  if (!netConnected()) return;
  request();
  s_okMs = millis();
  Serial.printf("[time] timezone %s -> TZ '%s'\n", settingsTimezoneName(), s_tz);
}

void timeLoop() {
  uint32_t now = millis();

  if (!s_synced) {
    if (!timeValid() && netConnected() && now - s_attemptMs > kRetryIntervalMs) {
      Serial.println("[time] retrying ntp");
      request();
    }
    if (timeValid()) {
      s_synced = true;
      s_okMs = now;
      Serial.printf("[time] synced, epoch %lu\n", (unsigned long)time(nullptr));
    }
    return;
  }

  if (now - s_okMs > kResyncIntervalMs && netConnected()) {
    Serial.println("[time] periodic resync");
    request();
    s_okMs = now;
  }
}
