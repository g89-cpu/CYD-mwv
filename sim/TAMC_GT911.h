#pragma once
#include "Arduino.h"
#include <SDL2/SDL.h>
#define ROTATION_INVERTED 0
#define ROTATION_NORMAL 1
struct TP_Point { uint16_t x = 0, y = 0, size = 1; };
class TAMC_GT911 {
public:
  bool isTouched = false;
  TP_Point points[1];
  TAMC_GT911(int, int, int, int, int, int) {}
  void begin() {}
  void setRotation(int) {}
  void read() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) std::exit(0);
      if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) { isTouched = true; points[0].x = e.button.x; points[0].y = e.button.y; }
      if (e.type == SDL_MOUSEMOTION && isTouched) { points[0].x = e.motion.x; points[0].y = e.motion.y; }
      if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) { isTouched = false; points[0].x = e.button.x; points[0].y = e.button.y; }
    }
  }
};
