#include "../src/main.cpp"
int main() {
  setup();
  while (true) {
    loop();
    gfx->present();
    delay(16);
  }
  return 0;
}
