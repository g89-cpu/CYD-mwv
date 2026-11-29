#pragma once
#include "WiFi.h"
struct MDNSMock {
  bool begin(const char*) { return true; }
  bool queryHost(const char*, IPAddress&) { return false; }
} MDNS;
