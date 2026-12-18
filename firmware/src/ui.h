#pragma once

#include <Arduino.h>

void uiBegin();  // I2C + SSD1306, blocking boot splash
void uiLoop();   // redraws the frame at ~5 Hz
