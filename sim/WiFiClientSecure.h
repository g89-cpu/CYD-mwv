#pragma once
#include "Arduino.h"
#define WL_CONNECTED 3
struct WiFiMock {
  void begin(const char*, const char*) {}
  int status() { return WL_CONNECTED; }
  IPAddress localIP() { return IPAddress(127, 0, 0, 1); }
} WiFi;
class WiFiClient {};
class WiFiClientSecure : public WiFiClient { public: void setInsecure() {} };
