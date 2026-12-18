#pragma once

#include <Arduino.h>

void weatherBegin();
void weatherLoop();

// Drops the cached reading and releases the retry gates, e.g. after the city
// changes from the web UI so the new location is resolved immediately.
void weatherInvalidate();

bool weatherValid();
float weatherTempC();
int weatherCode();
const char* weatherLabel();
