#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Arduino_GFX_Library.h>

#ifndef GFX_BLACK
#define GFX_BLACK   0x0000
#define GFX_WHITE   0xFFFF
#define GFX_RED     0xF800
#define GFX_GREEN   0x07E0
#define GFX_BLUE    0x001F
#define GFX_CYAN    0x07FF
#define GFX_MAGENTA 0xF81F
#define GFX_YELLOW  0xFFE0
#define GFX_ORANGE  0xFD20
#define GFX_GRAY    0x8410
#endif

#include <TAMC_GT911.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

// Display pins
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

// Touchscreen pins
#define TOUCH_SDA 19
#define TOUCH_SCL 20
#define TOUCH_INT -1
#define TOUCH_RST 38

// Backlight pin
#define BACKLIGHT_PIN 2

// Wi-Fi credentials
const char* WIFI_SSID = "YOUR_WIFI";
const char* WIFI_PASS = "YOUR_PASS";

// NTP server and timezone
const char* NTP_SERVER = "pool.ntp.org";
const char* TIMEZONE = "America/New_York";

// Display dimensions
#define SCREEN_WIDTH 800
#define SCREEN_HEIGHT 480

// Display objects
Arduino_ESP32RGBPanel *rgbpanel = new Arduino_ESP32RGBPanel(SCREEN_WIDTH, SCREEN_HEIGHT, DE, VSYNC, HSYNC, PCLK, R0, R1, R2, R3, R4, G0, G1, G2, G3, G4, G5, B0, B1, B2, B3, B4);
Arduino_RGB_Display *gfx = new Arduino_RGB_Display(SCREEN_WIDTH, SCREEN_HEIGHT, rgbpanel, 0, true);

// Touchscreen object
TAMC_GT911 ts = TAMC_GT911(TOUCH_SDA, TOUCH_SCL, TOUCH_INT, TOUCH_RST, SCREEN_WIDTH, SCREEN_HEIGHT);

// Backlight PWM channel and frequency
const int BACKLIGHT_CHANNEL = 0;
const int BACKLIGHT_FREQ = 5000;
const int BACKLIGHT_RESOLUTION = 8;

// NTP time variables
time_t now;
struct tm timeinfo;

// Wi-Fi client
WiFiClient wifiClient;

// MDNS client
MDNSResponder mdns;

// Open-Meteo API endpoint
const char* WEATHER_API_URL = "https://api.open-meteo.com/v1/forecast?latitude=39.9526&longitude=-75.1933&hourly=temperature_2m,apparent_temperature,weathercode&daily=temperature_2m_max,temperature_2m_min,weathercode&current_weather=true&timezone=America/New_York";

// JSON document for weather data
StaticJsonDocument<2048> weatherDoc;

// Screen states
enum ScreenState {
  SCREEN_MUSIC,
  SCREEN_WEATHER,
  SCREEN_VICTRON
};

ScreenState currentScreen = SCREEN_WEATHER;

void setup() {
  // Initialize serial communication
  Serial.begin(115200);

  // Initialize display
  rgbpanel->begin();
  rgbpanel->setRotation(1);
  rgbpanel->fillScreen(GFX_BLACK);

  // Initialize touchscreen
  ts.begin();

  // Initialize backlight PWM
  ledcSetup(BACKLIGHT_CHANNEL, BACKLIGHT_FREQ, BACKLIGHT_RESOLUTION);
  ledcAttachPin(BACKLIGHT_PIN, BACKLIGHT_CHANNEL);

  // Connect to Wi-Fi
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.println("Connecting to WiFi...");
  }
  Serial.println("Connected to WiFi");

  // Start MDNS
  if (!mdns.begin("esp32-display")) {
    Serial.println("Error setting up MDNS responder!");
    while (1);
  }
  Serial.println("MDNS responder started");

  // Set NTP time
  configTzTime(TIMEZONE, NTP_SERVER);
  while (!getLocalTime(&timeinfo)) {
    delay(1000);
    Serial.println("Waiting for NTP time sync...");
  }
  Serial.println("NTP time synced");

  // Resolve hostnames
  IPAddress soundBarIP;
  if (mdns.queryHost("SoundBarSetup_11B6", soundBarIP)) {
    Serial.print("SoundBarSetup_11B6 IP: ");
    Serial.println(soundBarIP);
  } else {
    Serial.println("SoundBarSetup_11B6 not found, using default IP");
  }

  IPAddress victronIP;
  if (mdns.queryHost("einstein", victronIP)) {
    Serial.print("einstein IP: ");
    Serial.println(victronIP);
  } else {
    Serial.println("einstein not found, using default IP");
  }

  // Build top navigation bar
  gfx->fillRect(0, 0, SCREEN_WIDTH, 40, GFX_BLACK);
  gfx->setTextColor(GFX_WHITE);
  gfx->setTextSize(2);

  gfx->setCursor(10, 10);
  gfx->print("Music");

  gfx->setCursor(300, 10);
  gfx->print("Weather");

  gfx->setCursor(600, 10);
  gfx->print("Victron");

  // Display NTP clock
  gfx->setCursor(10, 30);
  gfx->print(ctime(&timeinfo));

  // Fetch weather data
  fetchWeatherData();
}

void loop() {
  // Update NTP time
  if (getLocalTime(&timeinfo)) {
    gfx->setCursor(10, 30);
    gfx->print(ctime(&timeinfo));
  }

  // Update backlight brightness based on time
  int brightness = 255;
  if (timeinfo.tm_hour >= 22 || timeinfo.tm_hour < 7) {
    brightness = 128;
  }
  ledcWrite(BACKLIGHT_CHANNEL, brightness);

  // Handle touchscreen input
  if (ts.touched()) {
    TS_Point p = ts.getPoint();
    if (p.z > 100) {
      if (p.x < 300) {
        // Music tab
        currentScreen = SCREEN_MUSIC;
        displayScreen();
      } else if (p.x < 600) {
        // Weather tab
        currentScreen = SCREEN_WEATHER;
        displayScreen();
      } else {
        // Victron tab
        currentScreen = SCREEN_VICTRON;
        displayScreen();
      }
    }
  }
}

void fetchWeatherData() {
  WiFiClientSecure client;
  client.setInsecure();
  if (!client.connect("api.open-meteo.com", 443)) {
    Serial.println("Connection to Open-Meteo failed");
    return;
  }

  client.print(String("GET ") + WEATHER_API_URL + " HTTP/1.1\r\n" +
               "Host: api.open-meteo.com\r\n" +
               "Connection: close\r\n\r\n");

  unsigned long timeout = millis();
  while (client.available() == 0) {
    if (millis() - timeout > 5000) {
      Serial.println("Client Timeout !");
      client.stop();
      return;
    }
  }

  while (client.available()) {
    String line = client.readStringUntil('\r');
    if (line == "\r") {
      break;
    }
  }

  DeserializationError error = deserializeJson(weatherDoc, client);
  if (error) {
    Serial.print("deserializeJson() failed: ");
    Serial.println(error.c_str());
    return;
  }
}

void displayScreen() {
  switch (currentScreen) {
    case SCREEN_MUSIC:
      displayMusicScreen();
      break;
    case SCREEN_WEATHER:
      displayWeatherScreen();
      break;
    case SCREEN_VICTRON:
      displayVictronScreen();
      break;
  }
}

void displayMusicScreen() {
  gfx->fillScreen(GFX_BLACK);
  gfx->setCursor(10, 10);
  gfx->print("SCREEN_MUSIC");
}

void displayWeatherScreen() {
  gfx->fillScreen(GFX_BLACK);
  gfx->setTextColor(GFX_WHITE);
  gfx->setTextSize(2);

  // Display current weather
  gfx->setCursor(10, 50);
  gfx->print("Current Temp: ");
  gfx->print(weatherDoc["current_weather"]["temperature"]);
  gfx->print(" C");

  gfx->setCursor(10, 70);
  gfx->print("Feels Like: ");
  gfx->print(weatherDoc["current_weather"]["apparent_temperature"]);
  gfx->print(" C");

  gfx->setCursor(10, 90);
  gfx->print("Condition: ");
  gfx->print(weatherDoc["current_weather"]["weathercode"]);

  // Display hourly forecast
  for (int i = 0; i < 5; i++) {
    gfx->setCursor(10 + i * 160, 120);
    gfx->print("Hour: ");
    gfx->print(weatherDoc["hourly"]["time"][i]);
    gfx->print("\nTemp: ");
    gfx->print(weatherDoc["hourly"]["temperature_2m"][i]);
    gfx->print(" C\nFeels: ");
    gfx->print(weatherDoc["hourly"]["apparent_temperature"][i]);
    gfx->print(" C\nCond: ");
    gfx->print(weatherDoc["hourly"]["weathercode"][i]);
  }
}

void displayVictronScreen() {
  gfx->fillScreen(GFX_BLACK);
  gfx->setCursor(10, 10);
  gfx->print("SCREEN_VICTRON");
}
