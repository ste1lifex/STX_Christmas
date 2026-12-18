#pragma once

#include <Arduino.h>

void timeBegin();
void timeLoop();

// True once the clock has a plausible epoch (kept running across Wi-Fi loss).
bool timeValid();
// True after an NTP exchange actually succeeded in this power cycle.
bool timeSynced();

// Re-arms NTP with the timezone currently stored in settings. Call after the
// weather response reports a different UTC offset (city change or DST).
void timeApplyTimezone();
