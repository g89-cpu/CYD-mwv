#pragma once
#include "Arduino.h"
#include <SDL2/SDL.h>
static const uint8_t FONT5X7[96][5] = {
{0,0,0,0,0},{0,0,95,0,0},{0,7,0,7,0},{20,127,20,127,20},{36,42,127,42,18},{35,19,8,100,98},{54,73,85,34,80},{0,5,3,0,0},
{0,28,34,65,0},{0,65,34,28,0},{20,8,62,8,20},{8,8,62,8,8},{0,80,48,0,0},{8,8,8,8,8},{0,96,96,0,0},{32,16,8,4,2},
{62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},{24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},
{54,73,73,73,54},{6,73,73,41,30},{0,54,54,0,0},{0,86,54,0,0},{8,20,34,65,0},{20,20,20,20,20},{0,65,34,20,8},{2,1,81,9,6},
{50,73,121,65,62},{126,17,17,17,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},
{127,8,8,8,127},{0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},{127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},
{127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},{1,1,127,1,1},{63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},
{99,20,8,20,99},{7,8,112,8,7},{97,81,73,69,67},{0,127,65,65,0},{2,4,8,16,32},{0,65,65,127,0},{4,2,1,2,4},{64,64,64,64,64},
{0,1,2,4,0},{32,84,84,84,120},{127,72,68,68,56},{56,68,68,68,32},{56,68,68,72,127},{56,84,84,84,24},{8,126,9,1,2},{12,82,82,82,62},
{127,8,4,4,120},{0,68,125,64,0},{32,64,68,61,0},{127,16,40,68,0},{0,65,127,64,0},{124,4,24,4,120},{124,8,4,4,120},{56,68,68,68,56},
{124,20,20,20,8},{8,20,20,24,124},{124,8,4,4,8},{72,84,84,84,32},{4,63,68,64,32},{60,64,64,32,124},{28,32,64,32,28},{60,64,48,64,60},
{68,40,16,40,68},{12,80,80,80,60},{68,100,84,76,68},{0,8,54,65,0},{0,0,127,0,0},{0,65,54,8,0},{16,8,8,16,8},{0,0,0,0,0}};
class Arduino_ESP32RGBPanel { public: template<typename... A> Arduino_ESP32RGBPanel(A...) {} };
class Arduino_RGB_Display {
  int w, h, cx = 0, cy = 0, tsize = 1;
  uint16_t tcol = 0xFFFF;
  SDL_Window* win = nullptr; SDL_Renderer* ren = nullptr; SDL_Texture* fb = nullptr;
  void setCol(uint16_t c) {
    uint8_t r = ((c >> 11) & 0x1F) * 255 / 31, g = ((c >> 5) & 0x3F) * 255 / 63, b = (c & 0x1F) * 255 / 31;
    SDL_SetRenderDrawColor(ren, r, g, b, 255);
  }
  void drawChar(int x, int y, char ch) {
    int idx = (ch >= 32 && ch <= 127) ? (ch - 32) : 0;
    if (hasBg) { setCol(tbg); SDL_Rect bgR = {x, y, 6 * tsize, 8 * tsize}; SDL_RenderFillRect(ren, &bgR); }
    setCol(tcol);
    for (int col = 0; col < 5; col++) {
      uint8_t bits = FONT5X7[idx][col];
      for (int row = 0; row < 7; row++) if (bits & (1 << row)) {
        SDL_Rect r = {x + col * tsize, y + row * tsize, tsize, tsize};
        SDL_RenderFillRect(ren, &r);
      }
    }
  }
public:
  Arduino_RGB_Display(int W, int H, Arduino_ESP32RGBPanel*) : w(W), h(H) {}
  void begin() {
    SDL_Init(SDL_INIT_VIDEO);
    win = SDL_CreateWindow("4.3\" CYD Simulator (800x480)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, SDL_WINDOW_SHOWN);
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    fb = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, w, h);
    SDL_SetRenderTarget(ren, fb);
  }
  void setRotation(int) {}
  void fillScreen(uint16_t c) { setCol(c); SDL_RenderClear(ren); }
  void fillRect(int x, int y, int rw, int rh, uint16_t c) { setCol(c); SDL_Rect r{x, y, rw, rh}; SDL_RenderFillRect(ren, &r); }
  void fillRoundRect(int x, int y, int rw, int rh, int, uint16_t c) { fillRect(x, y, rw, rh, c); }
  void drawRoundRect(int x, int y, int rw, int rh, int, uint16_t c) { setCol(c); SDL_Rect r{x, y, rw, rh}; SDL_RenderDrawRect(ren, &r); }
  void draw16bitRGBBitmap(int x, int y, const uint16_t* bmp, int bw, int bh) {
    for (int j = 0; j < bh; j++) {
      for (int i = 0; i < bw; i++) {
        setCol(bmp[j * bw + i]);
        SDL_RenderDrawPoint(ren, x + i, y + j);
      }
    }
  }
  void setCursor(int x, int y) { cx = x; cy = y; }
  void setTextSize(int s) { tsize = max(1, s); }
  uint16_t tbg = 0xFFFF; bool hasBg = false;
  void setTextColor(uint16_t c) { tcol = c; hasBg = false; }
  void setTextColor(uint16_t c, uint16_t bg) { tcol = c; tbg = bg; hasBg = true; }
  void print(const String& s) {
    for (char ch : s) {
      if (ch == '\n') { cx = 10; cy += 8 * tsize; continue; }
      drawChar(cx, cy, ch); cx += 6 * tsize;
    }
  }
  void printf(const char* fmt, ...) { char b[512]; va_list a; va_start(a, fmt); std::vsnprintf(b, sizeof(b), fmt, a); va_end(a); print(String(b)); }
  void present() { if (!ren) return; SDL_SetRenderTarget(ren, nullptr); SDL_RenderCopy(ren, fb, nullptr, nullptr); SDL_RenderPresent(ren); SDL_SetRenderTarget(ren, fb); }
};
