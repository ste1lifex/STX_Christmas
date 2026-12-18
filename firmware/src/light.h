#pragma once

#include <Arduino.h>

enum class LightMode : uint8_t {
  Breathe = 0,
  Candle,
  Twinkle,
  Pulse,
  Steady,
  Off,
  Count,
};

void lightBegin();
void lightLoop();

// Cycles through all lighting modes (BREATHE -> CANDLE -> TWINKLE -> PULSE ->
// STEADY -> OFF -> BREATHE). Used by short-pressing the FLASH button.
void lightNextMode();
bool lightSetMode(LightMode mode);
bool lightSetModeByName(const char* name);

// Manual override: forces the string on/off until the schedule next changes
// state, or until lightClearOverride() puts it back on the schedule.
void lightToggleOverride();
void lightSetOverride(bool on);
void lightClearOverride();

LightMode lightMode();
const char* lightModeName(LightMode mode);
const char* lightModeName();
uint8_t lightModeIndex();  // 1-based index for UI display (1..6)
uint8_t lightModeCount();
uint32_t lightModeChangedAt();
uint16_t lightDuty();
