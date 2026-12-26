// Animal sprites from the SD card, in upstream's TPK2 format (sdmon.cpp, ported):
//
//   "TPK2", u8 actionCount, u16 paletteCount, paletteCount x u16 RGB565,
//   then per action: u8 id, u8 w, u8 h, u8 frames, frames x u16 ms, frames*w*h indices
//
// Index 0xFF is transparent. Files are /animals/{c,j,p}NNN.bin (baby, little guy, adult).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "gfx.h"

enum : uint8_t {
  ACT_IDLE = 0, ACT_WALKL, ACT_WALKR, ACT_SLEEP, ACT_EAT, ACT_HURT, ACT_ATTACK, ACT_POSE,
  ACT_HOP, ACT_NOD, ACT_BREATH, ACT_SIT,
  ACT_SAD, ACT_SICK, ACT_TIRED, ACT_HUNGRY, ACT_DIRTY, ACT_HAPPY,  // the mood faces
  ACT_COUNT
};

struct SpriteAct {
  uint8_t w = 0, h = 0, frames = 0;
  uint8_t base = 0;              // 1 + the lowest painted row: where the feet are
  uint16_t ms[24];
  const uint8_t *data = nullptr; // frames * w * h indices
};

struct Sprite {
  bool loaded = false;
  int16_t dex = 0;
  uint8_t stage = 0;             // 0 baby, 1 little guy, 2 adult
  uint16_t palCount = 0;
  uint16_t pal[256];
  SpriteAct acts[ACT_COUNT];

  bool load(int16_t dex, uint8_t stage);  // from the card; false if missing or damaged
  bool parse(uint8_t *blob, size_t size, bool trim = true);  // takes ownership of blob (tests call this directly)
  void unload();
  bool has(uint8_t a) const { return loaded && a < ACT_COUNT && acts[a].frames > 0; }
  uint32_t loopMs(uint8_t a) const;        // one pass through the action's frames
  uint8_t frameAt(uint8_t a, uint32_t t) const;

private:
  uint8_t *blob = nullptr;
};

// Loads only some of a creature's actions, a little at a time, so a moving screen doesn't stall (the
// Bestiary's parade): begin, then step until it isn't 0. A whole creature is about 580 KB; its idle
// and one walk are about a third of that.
struct SpriteLoader {
  bool begin(int16_t dex, uint8_t stage, uint32_t acts);  // acts: bits 1 << ACT_*; false if it isn't on the card
  int step(Sprite &out);                                  // 0 more to do, 1 loaded into out, -1 failed
  void stop();
  bool busy() const { return phase != 0; }
private:
  struct Part { uint32_t from, bytes; } parts[ACT_COUNT];
  struct HalFile *f = nullptr;
  uint8_t *blob = nullptr;
  uint32_t size = 0, at = 0, done = 0;   // of the blob; and of the part being read
  int nParts = 0, part = 0, phase = 0, act = 0, frame = 0;
  int16_t dex = 0;
  uint8_t stage = 0;
};

// Where frame f of action a touches the ground: the left and right edge of its lowest
// few painted rows (relative to cx), and how far its lowest row is lifted above the
// action's ground line (a hop). False when the frame is empty.
bool spriteFootprint(const Sprite &s, uint8_t a, uint8_t f, int &left, int &right, int &lift);

// Draws frame f of action a, centred on cx with its feet on groundY, at an integer scale.
void spriteDraw(Canvas &g, const Sprite &s, uint8_t a, uint8_t f, int cx, int groundY, int scale);  // scale < 0: mirrored
bool spriteFacesLeft(const Sprite &s, uint8_t a);   // as drawn: right, but for a short list
// Tints every spriteDraw after it (the room's light): 256 = unchanged. Set it back when done.
void spriteTint(int r, int g, int b);
// Any size (nearest pixel), kept inside the clip rectangle: for the zoom and the dollhouse.
// scale < 0: mirrored
void spriteDrawScaled(Canvas &g, const Sprite &s, uint8_t a, uint8_t f, int cx, int groundY, float scale,
                      int clipX, int clipY, int clipW, int clipH);
