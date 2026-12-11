// The emulator window: the 240x320 screen shown at 2x, the keyboard as the controls.
//
//   Right / Down   turn clockwise          Left / Up   turn anticlockwise
//   Enter / Space  the knob's click (hold it and turn to zoom)
//   Z / Backspace  button A (back)          X          button B (shortcut)
//   P              save a screenshot to tools/emu/tama/shots/
//   N              a new pet now       D   next day of the cycle      M   next mood
//   Esc            quit
#include <SDL.h>
#include <cstdio>
#include <ctime>
#include <string>
#include "app.h"
#include "emu_hal.h"
#include "pet.h"

static const int SCALE = 2;

int main(int argc, char **argv) {
  std::string dir = ".";
  if (argc > 0) {
    std::string self = argv[0];
    size_t p = self.find_last_of("/\\");
    if (p != std::string::npos) dir = self.substr(0, p);
  }
  emu.storePath = dir + "/tama-emu.nvs";
  emu.sdPath = dir + "/sdcard";  // fill it with: python tools/sd/sd_upload.py --out tools/emu/tama/sdcard
  emu.seed = (uint32_t)time(nullptr);

  if (SDL_Init(SDL_INIT_VIDEO) != 0) { printf("SDL_Init failed: %s\n", SDL_GetError()); return 1; }
  // the music player's sound: SDL's audio thread pulls it, as the board's audio task does
  if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
    SDL_AudioSpec want = {}, have = {};
    want.freq = 44100;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = [](void *, Uint8 *stream, int len) { emuAudioPull((int16_t *)stream, len / 4); };
    SDL_AudioDeviceID dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (dev) { emu.audioRealtime = true; SDL_PauseAudioDevice(dev, 0); }
    else printf("no sound: %s\n", SDL_GetError());
  }
  SDL_Window *win = SDL_CreateWindow("Ber's Tama (emulator)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                     SCREEN_W * SCALE, SCREEN_H * SCALE, 0);
  SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC);
  SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);

  printf("Keys: arrows = turn, Enter = click (hold + arrows = zoom), Z = A, X = B, P = screenshot, Esc = quit\n"
         "      N = new pet, D = next day, M = next mood, B = bed (1 min) / wake; hold Enter = long click\n");
  app_setup();

  bool run = true;
  while (run) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) run = false;
      if (e.type != SDL_KEYDOWN && e.type != SDL_KEYUP) continue;
      bool down = e.type == SDL_KEYDOWN;
      SDL_Keycode k = e.key.keysym.sym;
      uint8_t bit = 0;
      if (k == SDLK_RETURN || k == SDLK_SPACE || k == SDLK_KP_ENTER) bit = BTN_PUSH;
      else if (k == SDLK_z || k == SDLK_BACKSPACE) bit = BTN_A;
      else if (k == SDLK_x) bit = BTN_B;
      if (bit) {
        if (down) emu.buttons |= bit; else emu.buttons &= ~bit;
        continue;
      }
      if (!down) continue;
      if (k == SDLK_RIGHT || k == SDLK_DOWN) emu.clicks++;
      else if (k == SDLK_LEFT || k == SDLK_UP) emu.clicks--;
      else if (k == SDLK_ESCAPE) run = false;
      else if (k == SDLK_n) { petNewCycle(app_now()); app_time_changed(); }
      else if (k == SDLK_d) { petJumpToDay(petDay() + 1, app_now()); app_time_changed(); }
      else if (k == SDLK_m) {  // next mood; after the last, none
        PetMood m = petMood() == MOOD_NONE ? MOOD_HAPPY : petMood() + 1 < MOOD_COUNT ? (PetMood)(petMood() + 1) : MOOD_NONE;
        petLogMood(m);
        printf("mood: %s\n", m == MOOD_NONE ? "none" : MOOD_NAMES[m]);
        app_dirty();
      } else if (k == SDLK_b) {  // bed for 1 minute / wake
        if (petAsleep()) petWake(app_now()); else petPutToBed(app_now(), 1);
        app_dirty();
      }
      else if (k == SDLK_p) {
        char name[256];
        snprintf(name, sizeof name, "%s/shots/shot-%ld.png", dir.c_str(), (long)time(nullptr));
        printf(emuSavePng(name) ? "saved %s\n" : "could not save %s (is there a shots folder?)\n", name);
      }
    }
    app_loop();
    if (emu.frameReady) {
      emu.frameReady = false;
      SDL_UpdateTexture(tex, nullptr, hal_canvas().buffer(), SCREEN_W * 2);
    }
    // the backlight: dim the picture the way the real one would
    uint8_t bl = app_asleep() ? 0 : emu.backlight;
    uint8_t m = (uint8_t)(bl ? 40 + bl * 215 / 255 : 0);
    SDL_SetTextureColorMod(tex, m, m, m);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, nullptr, nullptr);
    SDL_RenderPresent(ren);
    SDL_Delay(5);
  }
  SDL_Quit();
  return 0;
}
