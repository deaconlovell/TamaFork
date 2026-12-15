// UI sounds (spec 15, 25): short chiptune jingles through the headphones, made on the fly by a tiny
// sound chip (adapted from Tamanimals' gbsynth). They play only when no music is on: the jukebox has
// the headphones to itself.
#pragma once
#include <stdint.h>

// In order of importance: a sound isn't cut off by a less important one while it plays.
enum Sfx : uint8_t {
  SFX_CLICK,       // the knob's click
  SFX_BACK,        // A
  SFX_COIN,        // coins came in
  SFX_LOG,         // a habit logged
  SFX_NEED_MET,    // ...and that met the need
  SFX_GAME_OVER,
  SFX_EVOLVE,      // the pet grows up
  SFX_CYCLE_END,   // the goodbye at the end of a cycle
  SFX_COUNT
};
extern const char *const SFX_NAMES[SFX_COUNT];

void soundPlay(Sfx s);
void soundService(uint32_t now);   // each loop: lets the headphone output go quiet a little after the last sound
uint32_t soundLengthMs(Sfx s);
