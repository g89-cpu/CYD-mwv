#pragma once
#include "WiFi.h"
#include <curl/curl.h>
#define HTTP_CODE_OK 200
class HTTPClient {
  String url, resp;
  int timeoutMs = 5000;
  struct curl_slist* hdrs = nullptr;
  static size_t writeCb(char* ptr, size_t sz, size_t nm, void* ud) { ((String*)ud)->append(ptr, sz * nm); return sz * nm; }
public:
  bool begin(WiFiClient&, const String& u) { url = u; return true; }
  bool begin(const String& u) { url = u; return true; }
  void setTimeout(int ms) { timeoutMs = ms; }
  void addHeader(const String& k, const String& v) { hdrs = curl_slist_append(hdrs, (k + ": " + v).c_str()); }
  int perform(const char* postBody) {
    resp = ""; CURL* c = curl_easy_init(); if (!c) return -1;
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "ESP32-CYD/1.0");
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, 10000L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &resp);
    if (hdrs) curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
    if (postBody) { curl_easy_setopt(c, CURLOPT_POSTFIELDS, postBody); curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)std::strlen(postBody)); }
    CURLcode res = curl_easy_perform(c); long code = 0;
    if (res == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code); else std::puts(curl_easy_strerror(res));
    curl_easy_cleanup(c); return res == CURLE_OK ? (int)code : -1;
  }
  int GET() { return perform(nullptr); }
  int POST(const String& body) { return perform(body.c_str()); }
  int getSize() { return (int)resp.size(); }
  struct MemStream {
    const uint8_t* p; size_t len, pos = 0;
    int available() { return (int)(len - pos); }
    size_t readBytes(uint8_t* dst, size_t n) { size_t c = std::min(n, len - pos); std::memcpy(dst, p + pos, c); pos += c; return c; }
  } ms;
  MemStream* getStreamPtr() { ms = {(const uint8_t*)resp.data(), resp.size(), 0}; return &ms; }
  String getString() { return resp; }
  void end() { if (hdrs) { curl_slist_free_all(hdrs); hdrs = nullptr; } }
};
