#include "light.h"

#include <math.h>
#include <strings.h>
#include <time.h>

#include "board.h"
#include "timesync.h"

namespace {

constexpr uint16_t kMaxDuty = 1023;
constexpr uint16_t kSteadyDuty = static_cast<uint16_t>(STX_LIGHT_PERCENT * kMaxDuty / 100);
constexpr uint32_t kFrameIntervalMs = 16;  // ~60 FPS smooth PWM updates
constexpr float kPi = 3.14159265f;

const char* const kModeNames[] = {
    "BREATHE",
    "CANDLE",
    "TWINKLE",
    "PULSE",
    "STEADY",
    "OFF",
};

uint16_t s_applied = 0;
LightMode s_activeMode = LightMode::Breathe;  // Effect used whenever lights are on
LightMode s_visibleMode = LightMode::Breathe;
bool s_override = false;
bool s_overrideOn = false;
bool s_haveWindow = false;
bool s_lastWindow = true;

uint32_t s_modeStartMs = 0;
uint32_t s_modeChangedAt = 0;
uint32_t s_lastFrameMs = 0;

// Candle flicker state
float s_candleLevel = 0.72f;
float s_candleTarget = 0.75f;
uint32_t s_candleNextMs = 0;

// Twinkle sparkle state
uint32_t s_twinkleNextMs = 0;
uint32_t s_twinkleStartMs = 0;
bool s_twinkleActive = false;
float s_twinklePeak = 1.0f;

// True when the current local time falls inside the on-window. A window that
// starts at 16:00 and ends at 00:30 wraps past midnight.
bool inWindow(int hour, int minute) {
  const int now = hour * 60 + minute;
  const int start = STX_LIGHT_ON_HOUR * 60 + STX_LIGHT_ON_MIN;
  const int end = STX_LIGHT_OFF_HOUR * 60 + STX_LIGHT_OFF_MIN;
  if (start == end) return true;
  if (start < end) return now >= start && now < end;
  return now >= start || now < end;
}

// Perceptual gamma mapping so low-brightness transitions look silky smooth.
uint16_t gammaDuty(float level) {
  if (level <= 0.0f) return 0;
  if (level >= 1.0f) return kMaxDuty;
  const uint16_t d = static_cast<uint16_t>(lroundf(powf(level, 2.2f) * kMaxDuty));
  return d < 1 ? 1 : d;
}

uint16_t computeEffectDuty(LightMode mode, uint32_t now) {
  const uint32_t elapsed = now - s_modeStartMs;

  switch (mode) {
    case LightMode::Breathe: {
      // Smooth 4.2 s cosine breath between soft warm glow and full brightness.
      constexpr uint32_t kPeriodMs = 4200;
      const float phase = static_cast<float>(elapsed % kPeriodMs) / kPeriodMs;
      const float wave = 0.5f - 0.5f * cosf(2.0f * kPi * phase);
      return gammaDuty(0.14f + 0.86f * wave);
    }

    case LightMode::Candle: {
      // Organic warm fireplace/candlelight shimmer with gentle low-pass smoothing.
      if (static_cast<int32_t>(now - s_candleNextMs) >= 0) {
        const long roll = random(100);
        if (roll < 15) {
          s_candleTarget = random(28, 48) / 100.0f;  // brief soft dip
        } else if (roll < 75) {
          s_candleTarget = random(56, 86) / 100.0f;  // warm mid flicker
        } else {
          s_candleTarget = random(86, 101) / 100.0f; // bright flare
        }
        s_candleNextMs = now + static_cast<uint32_t>(random(65, 145));
      }
      s_candleLevel += (s_candleTarget - s_candleLevel) * 0.20f;
      return gammaDuty(s_candleLevel);
    }

    case LightMode::Twinkle: {
      // Calm starry glow with soft random sparkles that swell and fade.
      constexpr float kBase = 0.40f;
      constexpr uint32_t kRiseMs = 110;
      constexpr uint32_t kFallMs = 340;
      if (!s_twinkleActive && static_cast<int32_t>(now - s_twinkleNextMs) >= 0) {
        s_twinkleActive = true;
        s_twinkleStartMs = now;
        s_twinklePeak = random(85, 101) / 100.0f;
      }
      float level = kBase;
      if (s_twinkleActive) {
        const uint32_t dt = now - s_twinkleStartMs;
        if (dt < kRiseMs) {
          const float u = static_cast<float>(dt) / kRiseMs;
          level = kBase + (s_twinklePeak - kBase) * u;
        } else if (dt < kRiseMs + kFallMs) {
          const float u = static_cast<float>(dt - kRiseMs) / kFallMs;
          const float ease = 1.0f - u;
          level = kBase + (s_twinklePeak - kBase) * ease * ease;
        } else {
          s_twinkleActive = false;
          s_twinkleNextMs = now + static_cast<uint32_t>(random(380, 1150));
        }
      }
      return gammaDuty(level);
    }

    case LightMode::Pulse: {
      // Gentle double-beat heartbeat glow ("lub-dub ... pause") every 2.0 s.
      constexpr uint32_t kPeriodMs = 2000;
      const float t = static_cast<float>(elapsed % kPeriodMs) / kPeriodMs;
      const float d1 = (t - 0.14f) / 0.055f;
      const float d2 = (t - 0.32f) / 0.070f;
      const float beat = expf(-d1 * d1) + 0.80f * expf(-d2 * d2);
      const float level = 0.20f + 0.80f * (beat > 1.0f ? 1.0f : beat);
      return gammaDuty(level);
    }

    case LightMode::Steady:
      return kSteadyDuty;

    case LightMode::Off:
    case LightMode::Count:
    default:
      return 0;
  }
}

void resetAnimationState(uint32_t now) {
  s_modeStartMs = now;
  s_candleLevel = 0.72f;
  s_candleTarget = 0.78f;
  s_candleNextMs = now;
  s_twinkleActive = false;
  s_twinkleNextMs = now + 200;
}

void applyDuty(uint16_t target) {
  if (target != s_applied) {
    s_applied = target;
    analogWrite(PIN_LIGHT, target);
  }
}

}  // namespace

void lightBegin() {
  pinMode(PIN_LIGHT, OUTPUT);
  digitalWrite(PIN_LIGHT, LOW);
  analogWriteRange(kMaxDuty);
  analogWriteFreq(1000);
  analogWrite(PIN_LIGHT, 0);
  s_applied = 0;

  randomSeed(ESP.getChipId() ^ micros());
  const uint32_t now = millis();
  resetAnimationState(now);
  s_lastFrameMs = now;
}

void lightLoop() {
  const uint32_t now = millis();
  if (now - s_lastFrameMs < kFrameIntervalMs) return;
  s_lastFrameMs = now;

  const bool valid = timeValid();
  bool window = true;

  if (valid) {
    time_t ts = time(nullptr);
    struct tm t;
    localtime_r(&ts, &t);
    window = inWindow(t.tm_hour, t.tm_min);

    if (s_haveWindow && window != s_lastWindow && s_override) {
      s_override = false;
      Serial.println("[light] override cleared at schedule change");
    }
    s_haveWindow = true;
    s_lastWindow = window;
  }

  bool shouldLight = true;
  if (s_override) {
    shouldLight = s_overrideOn;
  } else if (valid) {
    shouldLight = window;
  }

  const LightMode nextVisible = shouldLight ? s_activeMode : LightMode::Off;
  if (nextVisible != s_visibleMode) {
    s_visibleMode = nextVisible;
    resetAnimationState(now);
    Serial.printf("[light] mode -> %s\n", lightModeName(s_visibleMode));
  }

  const uint16_t target = shouldLight ? computeEffectDuty(s_activeMode, now) : 0;
  applyDuty(target);
}

void lightNextMode() {
  const uint8_t next =
      (static_cast<uint8_t>(s_visibleMode) + 1) % static_cast<uint8_t>(LightMode::Count);
  lightSetMode(static_cast<LightMode>(next));
}

bool lightSetMode(LightMode mode) {
  if (static_cast<uint8_t>(mode) >= static_cast<uint8_t>(LightMode::Count)) return false;

  const uint32_t now = millis();
  s_modeChangedAt = now;

  if (mode == LightMode::Off) {
    s_override = true;
    s_overrideOn = false;
    s_visibleMode = LightMode::Off;
    applyDuty(0);
  } else {
    s_activeMode = mode;
    s_override = true;
    s_overrideOn = true;
    s_visibleMode = mode;
    resetAnimationState(now);
    applyDuty(computeEffectDuty(mode, now));
  }

  Serial.printf("[light] mode -> %s (%u/%u)\n", lightModeName(s_visibleMode),
                lightModeIndex(), lightModeCount());
  return true;
}

bool lightSetModeByName(const char* name) {
  if (!name || !name[0]) return false;
  if (strcasecmp(name, "next") == 0) {
    lightNextMode();
    return true;
  }
  for (uint8_t i = 0; i < static_cast<uint8_t>(LightMode::Count); ++i) {
    if (strcasecmp(name, kModeNames[i]) == 0) {
      return lightSetMode(static_cast<LightMode>(i));
    }
  }
  return false;
}

void lightToggleOverride() {
  lightSetOverride(s_visibleMode == LightMode::Off);
}

void lightSetOverride(bool on) {
  lightSetMode(on ? s_activeMode : LightMode::Off);
}

void lightClearOverride() {
  if (s_override) Serial.println("[light] override released");
  s_override = false;
  s_lastFrameMs = millis() - kFrameIntervalMs;
}

LightMode lightMode() { return s_visibleMode; }

const char* lightModeName(LightMode mode) {
  const uint8_t idx = static_cast<uint8_t>(mode);
  return idx < static_cast<uint8_t>(LightMode::Count) ? kModeNames[idx] : "OFF";
}

const char* lightModeName() { return lightModeName(s_visibleMode); }

uint8_t lightModeIndex() { return static_cast<uint8_t>(s_visibleMode) + 1; }

uint8_t lightModeCount() { return static_cast<uint8_t>(LightMode::Count); }

uint32_t lightModeChangedAt() { return s_modeChangedAt; }

uint16_t lightDuty() { return s_applied; }
