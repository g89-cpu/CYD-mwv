#include <Arduino.h>
#include "secrets.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Arduino_GFX_Library.h>
#include <TAMC_GT911.h>
#include <ArduinoJson.h>
#include "yas209.h"
#include "victron.h"
#include <TJpg_Decoder.h>

uint8_t* artJpgBuf = nullptr;
size_t artJpgLen = 0;
String cachedArtUrl = "";
int titleScrollOffset = 0;
unsigned long lastTitleScrollMs = 0;

#define GFX_BLACK 0x0000
#define GFX_WHITE 0xFFFF
#define GFX_RED 0xF800
#define GFX_GREEN 0x07E0
#define GFX_BLUE 0x001F
#define GFX_CYAN 0x07FF
#define GFX_YELLOW 0xFFE0
#define GFX_GRAY 0x8410
#define GFX_DARK 0x18E3
#define GFX_CARD 0x2124
#define DE 40
#define VSYNC 41
#define HSYNC 39
#define PCLK 42
#define R0 45
#define R1 48
#define R2 47
#define R3 21
#define R4 14
#define G0 5
#define G1 6
#define G2 7
#define G3 15
#define G4 16
#define G5 4
#define B0 8
#define B1 3
#define B2 46
#define B3 9
#define B4 1
#define TOUCH_SDA 19
#define TOUCH_SCL 20
#define TOUCH_INT -1
#define TOUCH_RST 38
#define BACKLIGHT_PIN 2
#define SCREEN_WIDTH 800
#define SCREEN_HEIGHT 480
const char* NTP_SERVER = "pool.ntp.org";
const char* TIMEZONE = "EST5EDT,M3.2.0,M11.1.0";
Arduino_ESP32RGBPanel *rgbpanel = new Arduino_ESP32RGBPanel(DE,VSYNC,HSYNC,PCLK,R0,R1,R2,R3,R4,G0,G1,G2,G3,G4,G5,B0,B1,B2,B3,B4,0,8,4,8,0,8,4,8,1,14000000,false,0,0,SCREEN_WIDTH*10);
Arduino_RGB_Display *gfx = new Arduino_RGB_Display(SCREEN_WIDTH, SCREEN_HEIGHT, rgbpanel);
TAMC_GT911 ts = TAMC_GT911(TOUCH_SDA, TOUCH_SCL, TOUCH_INT, TOUCH_RST, SCREEN_WIDTH, SCREEN_HEIGHT);

bool tftOutput(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t* bitmap) {
  if (y >= SCREEN_HEIGHT) return false;
  gfx->draw16bitRGBBitmap(x, y, bitmap, w, h);
  return true;
}
const char* WEATHER_API_URL = "https://api.open-meteo.com/v1/forecast?latitude=39.9276&longitude=-74.7379&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,wind_speed_10m&hourly=temperature_2m,apparent_temperature,precipitation_probability,precipitation,weather_code,wind_speed_10m,relative_humidity_2m&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_sum,precipitation_probability_max,wind_speed_10m_max,sunrise,sunset&temperature_unit=fahrenheit&wind_speed_unit=mph&precipitation_unit=inch&timezone=America/New_York&forecast_days=5";
JsonDocument weatherDoc; bool weatherLoaded = false;
SemaphoreHandle_t weatherMutex = NULL;
enum ScreenState { SCREEN_MUSIC, SCREEN_WEATHER, SCREEN_VICTRON };
ScreenState currentScreen = SCREEN_WEATHER;
bool inStreamSession = false; bool showDailyForecast = false; int inspectCol = -1;
int themeMode = 0;      // 0=Auto (Open-Meteo Sunrise/Sunset only), 1=Light, 2=Dark
bool lastIsDaylight = false;
bool victronSolarInspect = false;
bool victronBgDrawn = false;
bool victronSolarBgDrawn = false;

extern struct tm timeinfo;
bool isDaylightNow() {
  if (themeMode == 1) return true;
  if (themeMode == 2) return false;
  if (!weatherLoaded || !weatherMutex) return false;
  int riseMin = 0, setMin = 0; bool valid = false;
  if (xSemaphoreTake(weatherMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    const char* sr = weatherDoc["daily"]["sunrise"][0] | "";
    const char* ss = weatherDoc["daily"]["sunset"][0] | "";
    if (strlen(sr) >= 16 && strlen(ss) >= 16) {
      riseMin = atoi(sr + 11) * 60 + atoi(sr + 14);
      setMin  = atoi(ss + 11) * 60 + atoi(ss + 14);
      valid = true;
    }
    xSemaphoreGive(weatherMutex);
  }
  if (!valid) return false;
  int nowMin = timeinfo.tm_hour * 60 + timeinfo.tm_min;
  return (nowMin >= riseMin && nowMin < setMin);
}

uint16_t cBg()    { return isDaylightNow() ? 0xFFFF : GFX_BLACK; }
uint16_t cBar()   { return isDaylightNow() ? 0xE71C : GFX_DARK; }
uint16_t cCard()  { return isDaylightNow() ? 0xF7BE : GFX_CARD; }
uint16_t cInner() { return isDaylightNow() ? 0xE71C : GFX_DARK; }
uint16_t cText()  { return isDaylightNow() ? 0x0000 : GFX_WHITE; }
uint16_t cMuted() { return isDaylightNow() ? 0x4A49 : GFX_GRAY; }
uint16_t cCyan()  { return isDaylightNow() ? 0x0393 : GFX_CYAN; }
uint16_t cWarn()  { return isDaylightNow() ? 0xB260 : GFX_YELLOW; }
uint16_t cGood()  { return isDaylightNow() ? 0x0460 : GFX_GREEN; }
uint16_t cBlue()  { return isDaylightNow() ? 0x02B7 : GFX_BLUE; }

IPAddress soundBarIP(192, 168, 12, 223); IPAddress victronIP(192, 168, 12, 97);
YasState yas; struct tm timeinfo;
unsigned long lastClockDraw = 0, lastWeatherFetch = 0, lastYasPoll = 0, lastVictronDraw = 0, lastTouchMs = 0, stoppedSinceMs = 0;
int touchStartY = -1;
bool touchReleased = true;
void fetchWeatherData(); void startWeatherFetchAsync(); extern volatile bool weatherNeedsRedraw; void drawTopBar(); void displayScreen();
void displayMusicScreen(); void displayWeatherScreen(); void displayInspectCard(int col); void displayVictronScreen(); void displayVictronSolarCard();
String formatCardHour(const char* iso) {
  if (!iso || strlen(iso) < 16) return String(iso ? iso : "");
  int h = atoi(iso + 11);
  const char* suffix = (h >= 12) ? "pm" : "am";
  int h12 = h % 12;
  if (h12 == 0) h12 = 12;
  char buf[12];
  snprintf(buf, sizeof(buf), "%d%s", h12, suffix);
  return String(buf);
}

String formatCardDate(const char* iso) {
  if (!iso || strlen(iso) < 10) return String(iso ? iso : "");
  struct tm t = {};
  t.tm_year = atoi(iso) - 1900;
  t.tm_mon = atoi(iso + 5) - 1;
  t.tm_mday = atoi(iso + 8);
  t.tm_hour = 12;
  mktime(&t);
  const char* days[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  char buf[16];
  snprintf(buf, sizeof(buf), "%s %02d/%02d", days[t.tm_wday], t.tm_mon + 1, t.tm_mday);
  return String(buf);
}

void drawCardCond(int x, int y, const char* condStr) {
  String cond(condStr);
  int sp = cond.indexOf(' ');
  if (sp > 0 && cond.length() > 10) {
    gfx->setCursor(x, y);
    gfx->print(cond.substring(0, sp));
    gfx->setCursor(x, y + 22);
    gfx->print(cond.substring(sp + 1));
  } else if (cond.length() > 10) {
    gfx->setCursor(x, y);
    gfx->print(cond.substring(0, 7));
    gfx->setCursor(x, y + 22);
    gfx->print(cond.substring(7));
  } else {
    gfx->setCursor(x, y);
    gfx->print(cond);
  }
}

const char* wmoToText(int code) {
  if (code == 0) return "Clear"; if (code <= 3) return "Partly Cloudy"; if (code <= 48) return "Fog";
  if (code <= 57) return "Drizzle"; if (code <= 67) return "Rain"; if (code <= 77) return "Snow";
  if (code <= 82) return "Showers"; if (code <= 86) return "Snow Showers"; return "Thunderstorm";
}
void setup() {
  delay(200);
  Serial.begin(115200);
  gfx->begin(); gfx->setRotation(0); gfx->fillScreen(GFX_BLACK);
  ledcAttach(BACKLIGHT_PIN, 5000, 8); ledcWrite(BACKLIGHT_PIN, 255);
  TJpgDec.setCallback(tftOutput);
  ts.begin(); ts.setRotation(ROTATION_INVERTED);
  gfx->setTextColor(GFX_WHITE); gfx->setTextSize(2); gfx->setCursor(20, 20); gfx->print("Connecting to Wi-Fi...");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  WiFi.setSleep(false);
  WiFi.setSleep(false);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  if (MDNS.begin("esp32-display")) {
    IPAddress r;
    if (MDNS.queryHost("SoundBarSetup_XXXX", r)) soundBarIP = r;
    if (MDNS.queryHost("venus", r)) victronIP = r;
  }
  weatherMutex = xSemaphoreCreateMutex();
  configTzTime(TIMEZONE, NTP_SERVER); getLocalTime(&timeinfo);
  victronInit(victronIP);
  if (currentScreen == SCREEN_MUSIC) yasPoll(soundBarIP, yas);
  fetchWeatherData();
  lastWeatherFetch = lastYasPoll = millis(); displayScreen();
}
void loop() {
  unsigned long nowMs = millis();
  if (currentScreen == SCREEN_VICTRON) victronLoop(); else victronDisconnect();
  if (nowMs - lastClockDraw >= 1000) {
    lastClockDraw = nowMs;
    if (getLocalTime(&timeinfo)) {
      bool dayNow = isDaylightNow();
      if (dayNow != lastIsDaylight) { lastIsDaylight = dayNow; displayScreen(); }
      else drawTopBar();
    }
  }
  if (currentScreen == SCREEN_MUSIC && (nowMs - lastYasPoll >= 2500)) {
    lastYasPoll = nowMs;
    String prevTitle = yas.title, prevState = yas.transportState; int prevVol = yas.volume;
    yasPoll(soundBarIP, yas);
    if (yas.title != prevTitle) titleScrollOffset = 0;
    if (yas.title != prevTitle || yas.transportState != prevState || yas.volume != prevVol) displayMusicScreen();
  }
  if (currentScreen == SCREEN_MUSIC && yas.title.length() > 29 && (nowMs - lastTitleScrollMs >= 240)) {
    lastTitleScrollMs = nowMs;
    String padded = yas.title + "   *   ";
    titleScrollOffset = (titleScrollOffset + 1) % padded.length();
    gfx->setTextColor(cText(), cCard());
    gfx->setTextSize(3);
    gfx->setCursor(52, 132);
    String win = "";
    for (int i = 0; i < 29; i++) win += padded[(titleScrollOffset + i) % padded.length()];
    gfx->print(win);
  }
  if (currentScreen == SCREEN_VICTRON && nowMs - lastVictronDraw >= 1500) { lastVictronDraw = nowMs; if (victronSolarInspect) displayVictronSolarCard(); else displayVictronScreen(); }
  unsigned long weatherInterval = !weatherLoaded ? 15000UL : ((currentScreen == SCREEN_WEATHER) ? 900000UL : 3600000UL);
  if (nowMs - lastWeatherFetch >= weatherInterval) {
    lastWeatherFetch = nowMs;
    startWeatherFetchAsync();
  }
  if (weatherNeedsRedraw) {
    weatherNeedsRedraw = false;
    if (currentScreen == SCREEN_WEATHER && inspectCol == -1) displayWeatherScreen();
  }
  ts.read();
  if (ts.isTouched && touchReleased) {
    touchReleased = false;
    TP_Point p = *ts.points;
    int rawX = p.x, rawY = p.y;
    p.x = constrain(map(rawX, 0, 480, 0, SCREEN_WIDTH), 0, SCREEN_WIDTH - 1);
    p.y = constrain(map(rawY, 0, 272, 0, SCREEN_HEIGHT), 0, SCREEN_HEIGHT - 1);
    if (touchStartY < 0) touchStartY = p.y;
    if (nowMs - lastTouchMs > 280) {
      if (p.y < 52) {
        inspectCol = -1; victronSolarInspect = false;
        if (p.x >= 342 && p.x < 438) {
          themeMode = (themeMode + 1) % 3;
          lastIsDaylight = isDaylightNow();
          displayScreen();
        } else if (p.x >= 440 && p.x < 560) {
          currentScreen = SCREEN_MUSIC; yasPoll(soundBarIP, yas); lastYasPoll = millis(); displayScreen();
        } else if (p.x >= 560 && p.x < 680) {
          currentScreen = SCREEN_WEATHER; displayScreen();
          if (!weatherLoaded || (millis() - lastWeatherFetch >= 900000UL)) { lastWeatherFetch = millis(); startWeatherFetchAsync(); }
        } else if (p.x >= 680) {
          currentScreen = SCREEN_VICTRON; lastVictronReconnect = 0; victronLoop(); displayScreen();
        }
        lastTouchMs = nowMs;
      } else if (currentScreen == SCREEN_VICTRON) {
        if (victronSolarInspect) {
          victronSolarInspect = false;
          victronBgDrawn = false;
          displayVictronScreen();
          lastTouchMs = nowMs;
        } else if (p.x >= 410 && p.x <= 775 && p.y >= 68 && p.y <= 188) {
          victronSolarInspect = true;
          victronSolarBgDrawn = false;
          displayVictronSolarCard();
          lastTouchMs = nowMs;
        }
      } else if (currentScreen == SCREEN_MUSIC && p.y >= 340 && p.y <= 440) {
        if (p.x >= 30 && p.x < 195) { yasSetVolume(soundBarIP, yas.volume - 4); yas.volume = max(0, yas.volume - 4); displayMusicScreen(); }
        else if (p.x >= 215 && p.x < 395) { yasAction(soundBarIP, (yas.transportState == "PLAYING") ? "Pause" : "Play"); lastYasPoll = 0; }
        else if (p.x >= 415 && p.x < 585) { yasAction(soundBarIP, "Next"); lastYasPoll = 0; }
        else if (p.x >= 605 && p.x < 770) { yasSetVolume(soundBarIP, yas.volume + 4); yas.volume = min(100, yas.volume + 4); displayMusicScreen(); }
        lastTouchMs = nowMs;
      } else if (currentScreen == SCREEN_WEATHER) {
        if (inspectCol >= 0) { inspectCol = -1; displayWeatherScreen(); lastTouchMs = nowMs; }
        else if (p.y >= 55 && p.y < 155 && p.x >= 630) { showDailyForecast = !showDailyForecast; displayWeatherScreen(); lastTouchMs = nowMs; }
        else if (p.y >= 165) { inspectCol = constrain(p.x / 160, 0, 4); displayInspectCard(inspectCol); lastTouchMs = nowMs; }
      }
    }
  } else if (!ts.isTouched) {
    touchReleased = true;
    if (touchStartY >= 0 && currentScreen == SCREEN_WEATHER && inspectCol < 0) {
      TP_Point p = *ts.points;
    int rawX = p.x, rawY = p.y;
    p.x = constrain(map(rawX, 0, 480, 0, SCREEN_WIDTH), 0, SCREEN_WIDTH - 1);
    p.y = constrain(map(rawY, 0, 272, 0, SCREEN_HEIGHT), 0, SCREEN_HEIGHT - 1);
      if (abs((int)p.y - touchStartY) > 60) { showDailyForecast = !showDailyForecast; displayWeatherScreen(); lastTouchMs = nowMs; }
    }
    touchStartY = -1;
  }
}
volatile bool weatherTaskRunning = false;
volatile bool weatherNeedsRedraw = false;
void weatherTask(void* pv) {
  fetchWeatherData();
  weatherNeedsRedraw = true;
  weatherTaskRunning = false;
  vTaskDelete(NULL);
}
void startWeatherFetchAsync() {
  if (!weatherTaskRunning) {
    weatherTaskRunning = true;
    xTaskCreatePinnedToCore(weatherTask, "weatherTask", 16384, NULL, 1, NULL, 0);
  }
}
void fetchWeatherData() {
  WiFiClientSecure client; client.setInsecure(); HTTPClient http; http.setTimeout(12000);
  if (http.begin(client, WEATHER_API_URL)) {
    if (http.GET() == HTTP_CODE_OK) {
      String payload = http.getString();
      JsonDocument tmpDoc;
      if (!deserializeJson(tmpDoc, payload) && weatherMutex && xSemaphoreTake(weatherMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
        weatherDoc = std::move(tmpDoc); weatherLoaded = true; xSemaphoreGive(weatherMutex);
      }
    }
    http.end();
  }
}
void drawTopBar() {
  gfx->setTextSize(2); gfx->setTextColor(cText(), cBar()); gfx->setCursor(10, 17);
  char timeBuf[32];
  strftime(timeBuf, sizeof(timeBuf), "%a %I:%M:%S %p", &timeinfo);
  gfx->print(timeBuf);

  const char* tLabels[3] = {"Th:Auto", "Th:Lite", "Th:Dark"};
  uint16_t tCol = (themeMode == 0) ? cCard() : cBlue();
  gfx->fillRoundRect(342, 8, 94, 34, 6, tCol);
  gfx->drawRoundRect(342, 8, 94, 34, 6, cMuted());
  gfx->setTextColor((themeMode == 0) ? cText() : GFX_WHITE);
  gfx->setCursor(348, 17); gfx->print(tLabels[themeMode]);

  const char* labels[3] = {"Music", "Weather", "Victron"};
  ScreenState states[3] = {SCREEN_MUSIC, SCREEN_WEATHER, SCREEN_VICTRON};
  for (int i = 0; i < 3; i++) {
    int bx = 445 + i * 116;
    bool active = (currentScreen == states[i]);
    gfx->fillRoundRect(bx, 8, 110, 34, 6, active ? cBlue() : cCard());
    gfx->drawRoundRect(bx, 8, 110, 34, 6, cMuted());
    gfx->setTextColor(active ? GFX_WHITE : cText());
    gfx->setCursor(bx + 14, 17); gfx->print(labels[i]);
  }
}

void displayScreen() {
  victronBgDrawn = false;
  victronSolarBgDrawn = false;
  gfx->fillRect(0, 0, SCREEN_WIDTH, 50, cBar());
  drawTopBar();
  if (currentScreen == SCREEN_MUSIC) displayMusicScreen();
  else if (currentScreen == SCREEN_WEATHER) displayWeatherScreen();
  else if (victronSolarInspect) displayVictronSolarCard();
  else displayVictronScreen();
}

void fetchAlbumArt(const String& url) {
  if (url == cachedArtUrl) return;
  cachedArtUrl = url;
  artJpgLen = 0;
  if (url.length() == 0) return;
  if (!artJpgBuf) artJpgBuf = (uint8_t*)malloc(40960);
  if (!artJpgBuf) return;
  HTTPClient http;
  WiFiClientSecure secClient;
  bool ok = false;
  if (url.startsWith("https")) { secClient.setInsecure(); ok = http.begin(secClient, url); }
  else { ok = http.begin(url); }
  if (ok) {
    http.setTimeout(2500);
    if (http.GET() == HTTP_CODE_OK) {
      int sz = http.getSize();
      if (sz > 0 && sz <= 40960) {
        auto* stream = http.getStreamPtr();
        size_t got = 0;
        while (got < (size_t)sz && stream->available()) {
          got += stream->readBytes(artJpgBuf + got, (size_t)sz - got);
        }
        artJpgLen = got;
      }
    }
    http.end();
  }
}

void displayMusicScreen() {
  gfx->fillRect(0, 51, SCREEN_WIDTH, SCREEN_HEIGHT - 51, cBg());
  gfx->fillRoundRect(30, 72, 740, 162, 12, cCard());
  gfx->drawRoundRect(30, 72, 740, 162, 12, cMuted());

  String stLabel = (yas.transportState == "NO_MEDIA_PRESENT") ? "IDLE / TV" : yas.transportState;
  gfx->setTextColor(cCyan()); gfx->setTextSize(2); gfx->setCursor(52, 90);
  gfx->printf("YAMAHA YAS-209  |  %s", stLabel.c_str());

  gfx->setTextColor(cText()); gfx->setTextSize(3); gfx->setCursor(52, 132);
  if (yas.title.length() <= 29) {
    gfx->print(yas.title);
  } else {
    String padded = yas.title + "   *   ";
    String win = "";
    for (int i = 0; i < 29; i++) win += padded[(titleScrollOffset + i) % padded.length()];
    gfx->print(win);
  }

  gfx->setTextColor(cText()); gfx->setTextSize(2); gfx->setCursor(52, 186);
  String sub = yas.artist;
  if (yas.album.length() > 0 && yas.album != yas.artist) sub += "  |  " + yas.album;
  if (yas.source.length() > 0) sub = yas.source + ": " + sub;
  gfx->print(sub.substring(0, 45));

  fetchAlbumArt(yas.artUrl);
  gfx->fillRoundRect(618, 83, 140, 140, 8, cInner());
  if (artJpgLen > 0 && artJpgBuf) {
    uint16_t jw = 0, jh = 0;
    TJpgDec.getJpgSize(&jw, &jh, artJpgBuf, artJpgLen);
    uint8_t scale = 1;
    if (jw > 280 || jh > 280) scale = 4;
    else if (jw > 140 || jh > 140) scale = 2;
    TJpgDec.setJpgScale(scale);
    int dw = jw / scale, dh = jh / scale;
    int ax = 618 + max(0, (140 - dw) / 2);
    int ay = 83 + max(0, (140 - dh) / 2);
    TJpgDec.drawJpg(ax, ay, artJpgBuf, artJpgLen);
  } else {
    gfx->drawRoundRect(618, 83, 140, 140, 8, cMuted());
    gfx->setTextColor(cCyan()); gfx->setTextSize(2);
    gfx->setCursor(658, 145);
    gfx->print(yas.isWifiStream ? "MUSIC" : "TV/ARC");
  }

  gfx->setTextColor(cText()); gfx->setTextSize(2); gfx->setCursor(30, 268);
  gfx->printf("Volume: %d%%", yas.volume);
  gfx->fillRoundRect(180, 264, 590, 26, 8, cInner());
  int barW = map(constrain(yas.volume, 0, 100), 0, 100, 0, 590);
  if (barW > 0) gfx->fillRoundRect(180, 264, barW, 26, 8, cBlue());

  const char* btns[4] = {"Vol -", (yas.transportState == "PLAYING") ? "Pause" : "Play", "Next", "Vol +"};
  int bx[4] = {30, 215, 415, 605}, bw[4] = {165, 180, 170, 165};
  for (int i = 0; i < 4; i++) {
    gfx->fillRoundRect(bx[i], 332, bw[i], 100, 12, (i == 1) ? cBlue() : cCard());
    gfx->drawRoundRect(bx[i], 332, bw[i], 100, 12, cMuted());
    gfx->setTextColor((i == 1) ? GFX_WHITE : cText());
    gfx->setTextSize(3); gfx->setCursor(bx[i] + 36, 370); gfx->print(btns[i]);
  }
}

void displayWeatherScreen() {
  gfx->fillRect(0, 51, SCREEN_WIDTH, SCREEN_HEIGHT - 51, cBg());
  if (!weatherLoaded || !weatherMutex || xSemaphoreTake(weatherMutex, pdMS_TO_TICKS(200)) != pdTRUE) { gfx->setTextColor(cWarn()); gfx->setTextSize(2); gfx->setCursor(30, 100); gfx->print("Loading weather..."); return; }
  float curTemp = weatherDoc["current"]["temperature_2m"] | 0.0f;
  float feelsLike = weatherDoc["current"]["apparent_temperature"] | 0.0f;
  int curCode = weatherDoc["current"]["weather_code"] | 0;
  gfx->setTextColor(cText()); gfx->setTextSize(4); gfx->setCursor(20, 70); gfx->printf("%.0f F", curTemp);
  gfx->setTextSize(2); gfx->setTextColor(cCyan()); gfx->setCursor(165, 72); gfx->print(wmoToText(curCode));
  gfx->setTextColor(cMuted()); gfx->setCursor(165, 98); gfx->printf("Feels like %.0f F | Southampton, NJ", feelsLike);
  gfx->fillRoundRect(635, 66, 145, 42, 8, cCard()); gfx->drawRoundRect(635, 66, 145, 42, 8, cMuted());
  gfx->setTextColor(cText()); gfx->setCursor(652, 79);
  gfx->print(showDailyForecast ? "Show Hourly" : "Show 5-Day");
  int startHourIdx = max(0, timeinfo.tm_hour + 1);
  for (int i = 0; i < 5; i++) {
    int x = i * 160 + 6;
    gfx->fillRoundRect(x, 165, 148, 300, 10, cCard());
    gfx->drawRoundRect(x, 165, 148, 300, 10, cMuted());
    gfx->setTextColor(cText()); gfx->setTextSize(2);
    if (!showDailyForecast) {
      int idx = startHourIdx + i;
      const char* tStr = weatherDoc["hourly"]["time"][idx] | "00:00";
      gfx->setCursor(x + 14, 185); gfx->print(formatCardHour(tStr));
      gfx->setTextSize(3); gfx->setCursor(x + 14, 235); gfx->printf("%.0f F", (float)(weatherDoc["hourly"]["temperature_2m"][idx] | 0.0f));
      gfx->setTextSize(2); gfx->setTextColor(cCyan()); drawCardCond(x + 14, 290, wmoToText(weatherDoc["hourly"]["weather_code"][idx] | 0));
      gfx->setTextColor(cWarn()); gfx->setCursor(x + 14, 345); gfx->printf("Rain: %d%%", (int)(weatherDoc["hourly"]["precipitation_probability"][idx] | 0));
    } else {
      const char* dStr = weatherDoc["daily"]["time"][i] | "2026-01-01";
      gfx->setCursor(x + 14, 185); gfx->print(formatCardDate(dStr));
      gfx->setTextSize(3); gfx->setCursor(x + 14, 230); gfx->printf("H:%.0f", (float)(weatherDoc["daily"]["temperature_2m_max"][i] | 0.0f));
      gfx->setTextColor(cMuted()); gfx->setCursor(x + 14, 268); gfx->printf("L:%.0f", (float)(weatherDoc["daily"]["temperature_2m_min"][i] | 0.0f));
      gfx->setTextSize(2); gfx->setTextColor(cCyan()); drawCardCond(x + 14, 315, wmoToText(weatherDoc["daily"]["weather_code"][i] | 0));
      gfx->setTextColor(cWarn()); gfx->setCursor(x + 14, 360); gfx->printf("Prec: %d%%", (int)(weatherDoc["daily"]["precipitation_probability_max"][i] | 0));
    }
    gfx->setTextSize(1); gfx->setTextColor(cMuted()); gfx->setCursor(x + 14, 440); gfx->print("Tap for details");
  }
  xSemaphoreGive(weatherMutex);
}

void displayInspectCard(int col) {
  if (!weatherMutex || xSemaphoreTake(weatherMutex, pdMS_TO_TICKS(200)) != pdTRUE) return;
  gfx->fillRoundRect(60, 70, 680, 380, 14, cCard()); gfx->drawRoundRect(60, 70, 680, 380, 14, cCyan());
  gfx->setTextColor(cText()); gfx->setTextSize(3); gfx->setCursor(85, 92);
  if (!showDailyForecast) {
    int idx = max(0, timeinfo.tm_hour + 1) + col;
    const char* tStr = weatherDoc["hourly"]["time"][idx] | "";
    gfx->printf("Hourly Detail: %s", formatCardHour(tStr).c_str());
    gfx->setTextColor(cCyan()); gfx->setCursor(85, 148); gfx->printf("Condition: %s", wmoToText(weatherDoc["hourly"]["weather_code"][idx] | 0));
    gfx->setTextColor(cText()); gfx->setCursor(85, 194); gfx->printf("Temp: %.1f F (Feels: %.1f F)", (float)(weatherDoc["hourly"]["temperature_2m"][idx] | 0.0f), (float)(weatherDoc["hourly"]["apparent_temperature"][idx] | 0.0f));
    gfx->setTextColor(cWarn()); gfx->setCursor(85, 240); gfx->printf("Precip: %d%% (Est: %.2f in)", (int)(weatherDoc["hourly"]["precipitation_probability"][idx] | 0), (float)(weatherDoc["hourly"]["precipitation"][idx] | 0.0f));
    gfx->setTextColor(cText()); gfx->setCursor(85, 286); gfx->printf("Wind: %.1f mph", (float)(weatherDoc["hourly"]["wind_speed_10m"][idx] | 0.0f));
    gfx->setCursor(85, 332); gfx->printf("Humidity: %d%%", (int)(weatherDoc["hourly"]["relative_humidity_2m"][idx] | 0));
  } else {
    const char* dStr = weatherDoc["daily"]["time"][col] | "";
    gfx->printf("Daily Detail: %s", formatCardDate(dStr).c_str());
    gfx->setTextColor(cCyan()); gfx->setCursor(85, 148); gfx->printf("Condition: %s", wmoToText(weatherDoc["daily"]["weather_code"][col] | 0));
    gfx->setTextColor(cText()); gfx->setCursor(85, 194); gfx->printf("High: %.1f F | Low: %.1f F", (float)(weatherDoc["daily"]["temperature_2m_max"][col] | 0.0f), (float)(weatherDoc["daily"]["temperature_2m_min"][col] | 0.0f));
    gfx->setTextColor(cWarn()); gfx->setCursor(85, 240); gfx->printf("Precip: %d%% (Tot: %.2f in)", (int)(weatherDoc["daily"]["precipitation_probability_max"][col] | 0), (float)(weatherDoc["daily"]["precipitation_sum"][col] | 0.0f));
    gfx->setTextColor(cText()); gfx->setCursor(85, 286); gfx->printf("Max Wind: %.1f mph", (float)(weatherDoc["daily"]["wind_speed_10m_max"][col] | 0.0f));
  }
  gfx->fillRoundRect(580, 385, 130, 44, 8, cBlue()); gfx->setTextColor(GFX_WHITE); gfx->setTextSize(2); gfx->setCursor(615, 399); gfx->print("Back");
  xSemaphoreGive(weatherMutex);
}

void displayVictronScreen() {
  if (!victronBgDrawn) {
    gfx->fillRect(0, 51, SCREEN_WIDTH, SCREEN_HEIGHT - 51, cBg());
    gfx->fillRoundRect(25, 68, 365, 392, 12, cCard());
    gfx->drawRoundRect(25, 68, 365, 392, 12, cMuted());
    gfx->fillRoundRect(45, 352, 325, 88, 10, cInner());
    gfx->setTextColor(cMuted(), cInner()); gfx->setTextSize(2); gfx->setCursor(60, 366);
    gfx->print("POWER FLOW");
    gfx->fillRoundRect(410, 68, 365, 120, 12, cCard());
    gfx->drawRoundRect(410, 68, 365, 120, 12, cMuted());
    gfx->setTextColor(cWarn(), cCard()); gfx->setTextSize(2); gfx->setCursor(430, 84);
    gfx->print("SOLAR PV (3 MPPT)");
    gfx->setTextColor(cMuted(), cCard()); gfx->setTextSize(1); gfx->setCursor(668, 86);
    gfx->print("Tap for details");
    gfx->fillRoundRect(410, 204, 365, 120, 12, cCard());
    gfx->drawRoundRect(410, 204, 365, 120, 12, cMuted());
    gfx->setTextColor(cCyan(), cCard()); gfx->setTextSize(2); gfx->setCursor(430, 220);
    gfx->print("AC LOADS");
    gfx->fillRoundRect(410, 340, 365, 120, 12, cCard());
    gfx->drawRoundRect(410, 340, 365, 120, 12, cMuted());
    victronBgDrawn = true;
  }
  char buf[40];
  gfx->setTextColor(cCyan(), cCard()); gfx->setTextSize(2); gfx->setCursor(45, 86);
  gfx->print(victronData.connected ? "24V BATTERY  |  LIVE      " : "BATTERY  |  CONNECTING    ");
  snprintf(buf, sizeof(buf), "%.0f%%  ", victronData.soc);
  gfx->setTextColor(cText(), cCard()); gfx->setTextSize(5); gfx->setCursor(45, 124); gfx->print(buf);
  const char* sysTxt = victronSysStateText(victronData.sysState);
  int txtX = 202 + max(6, (168 - (int)strlen(sysTxt) * 12) / 2);
  gfx->fillRoundRect(202, 126, 168, 36, 8, cInner());
  gfx->setTextColor(cCyan(), cInner()); gfx->setTextSize(2); gfx->setCursor(txtX, 136); gfx->print(sysTxt);
  uint16_t socCol = (victronData.soc > 50) ? cGood() : ((victronData.soc > 20) ? cWarn() : GFX_RED);
  int sw = map(constrain((int)victronData.soc, 0, 100), 0, 100, 0, 325);
  if (sw > 0) gfx->fillRoundRect(45, 184, sw, 26, 8, socCol);
  if (sw < 325) gfx->fillRect(45 + sw, 184, 325 - sw, 26, cInner());
  const char* stTxt = (victronData.battState == 1) ? "Charging" : ((victronData.battState == 2) ? "Discharging" : "Idle");
  gfx->setTextSize(2); gfx->setTextColor(cText(), cCard());
  snprintf(buf, sizeof(buf), "Voltage:  %.2f V      ", victronData.voltage);
  gfx->setCursor(45, 232); gfx->print(buf);
  snprintf(buf, sizeof(buf), "Current:  %.1f A (%.0f W)   ", victronData.current, victronData.battPower);
  gfx->setCursor(45, 268); gfx->print(buf);
  gfx->setTextColor(socCol, cCard());
  snprintf(buf, sizeof(buf), "Battery:  %-14s", stTxt);
  gfx->setCursor(45, 304); gfx->print(buf);
  gfx->setTextColor(cText(), cInner()); gfx->setTextSize(2); gfx->setCursor(60, 400);
  if (victronData.shoreConnected) gfx->print("Shore -> Loads & Batt   ");
  else if (victronData.battPower > 15.0f) gfx->print("Solar -> Battery & Loads");
  else if (victronData.pvPower > 15.0f) gfx->print("Solar + Batt -> AC Loads");
  else gfx->print("Battery -> AC Loads     ");
  float totalYield = victronData.pvYield0 + victronData.pvYield1 + victronData.pvYield2;
  snprintf(buf, sizeof(buf), "%.0f W    ", victronData.pvPower);
  gfx->setTextColor(cText(), cCard()); gfx->setTextSize(4); gfx->setCursor(430, 114); gfx->print(buf);
  snprintf(buf, sizeof(buf), "Today: %.2f kWh    ", totalYield);
  gfx->setTextColor(cGood(), cCard()); gfx->setTextSize(2); gfx->setCursor(430, 158); gfx->print(buf);
  snprintf(buf, sizeof(buf), "%.0f W    ", victronData.acLoads);
  gfx->setTextColor(cText(), cCard()); gfx->setTextSize(4); gfx->setCursor(430, 250); gfx->print(buf);
  snprintf(buf, sizeof(buf), "Out: %.1f V  |  %.1f Hz  ", victronData.acOutV, victronData.acOutF);
  gfx->setTextColor(cText(), cCard()); gfx->setTextSize(2); gfx->setCursor(430, 294); gfx->print(buf);
  gfx->setTextColor(victronData.shoreConnected ? cGood() : cMuted(), cCard());
  gfx->setTextSize(2); gfx->setCursor(430, 356);
  gfx->print(victronData.shoreConnected ? "SHORE / GRID  |  ACTIVE " : "SHORE / GRID            ");
  if (victronData.shoreConnected) {
    snprintf(buf, sizeof(buf), "%.0f W      ", victronData.shorePower);
    gfx->setTextColor(cText(), cCard()); gfx->setTextSize(4); gfx->setCursor(430, 386); gfx->print(buf);
    gfx->setTextColor(cGood(), cCard()); gfx->setTextSize(2); gfx->setCursor(430, 430); gfx->print("AC Input Connected      ");
  } else {
    gfx->setTextColor(cWarn(), cCard()); gfx->setTextSize(3); gfx->setCursor(430, 392); gfx->print("DISCONNECTED  ");
    gfx->setTextColor(cMuted(), cCard()); gfx->setTextSize(2); gfx->setCursor(430, 430); gfx->print("Running Off-Grid        ");
  }
}
void displayVictronSolarCard() {
  const char* names[3] = {"MPPT 0", "MPPT 1", "MPPT 2"};
  if (!victronSolarBgDrawn) {
    gfx->fillRoundRect(60, 70, 680, 380, 14, cCard());
    gfx->drawRoundRect(60, 70, 680, 380, 14, cWarn());
    for (int i = 0; i < 3; i++) {
      int y = 145 + i * 74;
      gfx->fillRoundRect(85, y, 630, 62, 10, cInner());
      gfx->setTextColor(cCyan(), cInner()); gfx->setTextSize(3); gfx->setCursor(105, y + 19);
      gfx->print(names[i]);
    }
    gfx->fillRoundRect(580, 385, 135, 44, 8, cBlue());
    gfx->setTextColor(GFX_WHITE, cBlue()); gfx->setTextSize(2); gfx->setCursor(622, 399);
    gfx->print("Back");
    victronSolarBgDrawn = true;
  }
  float totW = victronData.pvW0 + victronData.pvW1 + victronData.pvW2;
  float totKwh = victronData.pvYield0 + victronData.pvYield1 + victronData.pvYield2;
  char buf[40];
  snprintf(buf, sizeof(buf), "Solar Chargers  |  %.0f W    ", totW);
  gfx->setTextColor(cWarn(), cCard()); gfx->setTextSize(3); gfx->setCursor(85, 92); gfx->print(buf);
  float watts[3] = {victronData.pvW0, victronData.pvW1, victronData.pvW2};
  float volts[3] = {victronData.pvV0, victronData.pvV1, victronData.pvV2};
  float kwh[3]   = {victronData.pvYield0, victronData.pvYield1, victronData.pvYield2};
  for (int i = 0; i < 3; i++) {
    int y = 145 + i * 74;
    gfx->setTextSize(3);
    snprintf(buf, sizeof(buf), "%4.0f W", watts[i]);
    gfx->setTextColor(cText(), cInner()); gfx->setCursor(255, y + 19); gfx->print(buf);
    snprintf(buf, sizeof(buf), "%5.1f V", volts[i]);
    gfx->setTextColor(cMuted(), cInner()); gfx->setCursor(390, y + 19); gfx->print(buf);
    snprintf(buf, sizeof(buf), "%5.2f kWh", kwh[i]);
    gfx->setTextColor(cGood(), cInner()); gfx->setCursor(535, y + 19); gfx->print(buf);
  }
  snprintf(buf, sizeof(buf), "Combined Today: %.2f kWh    ", totKwh);
  gfx->setTextColor(cGood(), cCard()); gfx->setTextSize(2); gfx->setCursor(85, 396); gfx->print(buf);
}
