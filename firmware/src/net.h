#pragma once

#include <Arduino.h>

void netBegin();
void netLoop();
bool netConnected();
bool netPortalActive();
int netRssi();
String netIp();

// Drop the current link, raise the setup access point and keep it up.
void netStartPortal();
