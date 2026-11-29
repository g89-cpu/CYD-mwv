#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
typedef uint8_t byte;
#include <cstdarg>
#include <cmath>
#include <ctime>
#include <string>
#include <algorithm>
#include <thread>
#include <chrono>
using std::min; using std::max;
template<typename T> T constrain(T x, T a, T b) { return x < a ? a : (x > b ? b : x); }
inline long map(long x, long in_min, long in_max, long out_min, long out_max) { return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min; }
inline unsigned long millis() { static auto t0 = std::chrono::steady_clock::now(); return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count(); }
inline void delay(unsigned long ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
inline void ledcAttach(int, int, int) {}
inline void ledcWrite(int, int) {}
inline void configTzTime(const char* tz, const char*) { setenv("TZ", tz, 1); tzset(); }
inline bool getLocalTime(struct tm* info) { time_t now = time(nullptr); localtime_r(&now, info); return true; }
class String : public std::string {
public:
  using std::string::string;
  String(const std::string& s) : std::string(s) {}
  String(int v) : std::string(std::to_string(v)) {}
  String(unsigned int v) : std::string(std::to_string(v)) {}
  String(long v) : std::string(std::to_string(v)) {}
  int indexOf(const String& s, size_t pos = 0) const { size_t p = find(s, pos); return p == npos ? -1 : (int)p; }
  bool startsWith(const String& s) const { return rfind(s, 0) == 0; }
  bool endsWith(const String& s) const { return size() >= s.size() && compare(size() - s.size(), s.size(), s) == 0; }
  String substring(size_t b, size_t e = npos) const { return b >= size() ? String("") : String(substr(b, e == npos ? npos : e - b)); }
  void replace(const String& a, const String& b) { size_t p = 0; while ((p = find(a, p)) != npos) { std::string::replace(p, a.size(), b); p += b.size(); } }
  int toInt() const { return std::atoi(c_str()); }
  String toString() const { return *this; }
};
inline String operator+(const char* a, const String& b) { return String(a) + b; }
struct SerialMock {
  void begin(int) {}
  void print(const String& s) { std::printf("%s", s.c_str()); std::fflush(stdout); }
  void println(const String& s = "") { std::printf("%s\n", s.c_str()); std::fflush(stdout); }
  void printf(const char* fmt, ...) { va_list a; va_start(a, fmt); std::vprintf(fmt, a); va_end(a); std::fflush(stdout); }
} Serial;
class IPAddress {
  uint8_t o[4];
public:
  IPAddress(uint8_t a=0, uint8_t b=0, uint8_t c=0, uint8_t d=0) : o{a,b,c,d} {}
  String toString() const { char b[24]; std::snprintf(b, sizeof(b), "%u.%u.%u.%u", o[0], o[1], o[2], o[3]); return String(b); }
};
