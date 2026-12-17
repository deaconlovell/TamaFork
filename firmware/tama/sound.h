// UI sounds (spec 15, 25): short chiptune jingles through the headphones, made on the fly by a tiny
// sound chip (adapted from Tamanimals' gbsynth). They play only when no music is on: the jukebox has
// the headphones to itself.
#pragma once
#include <stdint.h>

// A sound isn't cut off by a less important one while it plays (SFX_PRIO in sound.cpp): the dial's tick
// and the click give way to everything, a game's sounds to each other, the jingles to nothing smaller.
enum Sfx : uint8_t {
  SFX_TICK,        // the dial turning, a click each detent
  SFX_CLICK,       // the knob pressed: a switch's click
  SFX_BACK,        // A
  SFX_ZOOM_IN,     // hold and turn: floor plan > home > forms
  SFX_ZOOM_OUT,
  SFX_COIN,        // coins came in
  SFX_LOG,         // a habit logged
  SFX_NEED_MET,    // ...and that met the need
  SFX_GAME_OVER,
  SFX_EVOLVE,      // the pet grows up
  SFX_CYCLE_END,   // the goodbye at the end of a cycle
  // in the games
  SFX_G_RIGHT,     // a right answer, a round done
  SFX_G_WRONG,
  SFX_G_JUMP,
  SFX_G_POINT,     // a hurdle cleared, a coin picked up, a good landing
  SFX_G_THROW,     // Sword Shoot's sword flies
  SFX_G_THUNK,     // ...and sticks
  SFX_G_CLANG,     // ...or hits another
  SFX_G_CRASH,     // the end of a run: a hurdle, spikes, a wreck, a splat
  SFX_G_BOUNCE,
  SFX_G_SPIN,      // Oh Flip: the spin starts
  SFX_G_PLACE,     // a piece put in
  SFX_G_CHOO,      // Train Turn's train sets off
  SFX_COUNT
};
extern const char *const SFX_NAMES[SFX_COUNT];

void soundPlay(Sfx s);
// Part of a recorded sound: parts from..to of `parts` (the zoom: a quarter a click). If that sound is
// playing up to here it just carries on, so parts asked for quickly run together as the whole sound;
// otherwise it starts there. It waits at the end of the part for the next.
void soundScrub(Sfx s, int from, int to, int parts);
void soundService(uint32_t now);   // each loop: lets the headphone output go quiet a little after the last sound
uint32_t soundLengthMs(Sfx s);

// Background music (decision 113): the loop for what's on screen, /bgm/<key>.bgm on the card, under
// the sounds at Settings > Music. A change fades over to the new one, which carries on from where it
// was last left. nullptr or "" = none; no file = none (looked for again every 30 s). The app calls it every loop (soundService plays it).
void soundMusic(const char *key);
const char *soundMusicNow();   // the loop playing ("" = none)
void soundMusicRetry();
// Jukebox everywhere (decision 114): the song's fill adds the sounds over its `had` frames (of n).
int soundOverMusic(int16_t *lr, int had, int n);       // look for a missing loop again now (tests; after a card copy)
