// Accessories on the pet (decision 27). The pets are 1,000+ different creatures, so where a
// hat, glasses or a scarf goes is worked out from each frame's own pixels: the top of the head
// on the side it faces, the eyes (the dark pixels inside the head), and the narrowest row
// below them (the neck). Pure C++: tested on the desktop.
#pragma once
#include "gfx.h"
#include "sprite.h"
#include "items.h"

struct WearSpots {
  int headX, headY, headW;   // the top of the head (hats sit on it) and its width
  int eyeX, eyeY;            // between / on the eyes
  int neckX, neckY, neckW;   // the neck
  bool eyesFound;            // false: eyeX/eyeY are a guess
};

// In frame pixels (0,0 = the frame's top left), as drawn (after mirroring). False if empty.
bool wearSpots(const Sprite &s, uint8_t a, uint8_t f, bool mirrored, WearSpots &out);
// Draws what the pet wears over a sprite drawn with spriteDraw(g, s, a, f, cx, groundY, ±1), or with
// spriteDrawScaled at `scale` inside the clip rectangle (the rooms, the dollhouse). Tint as spriteTint (256 = none).
void wearDraw(Canvas &g, const Sprite &s, uint8_t a, uint8_t f, int cx, int groundY, bool mirrored,
              int tr = 256, int tg = 256, int tb = 256, float scale = 1.0f,
              int clipX = 0, int clipY = 0, int clipW = 1 << 14, int clipH = 1 << 14);
// One item's picture at any size, centred on (cx, cy): for the Market and the wardrobe.
int marketArtCount();   // the pictures in market_data.h
void marketArtDraw(Canvas &g, int art, int cx, int cy, float scale, bool flip = false,
                   int tr = 256, int tg = 256, int tb = 256);
// The same, turned `deg` degrees clockwise about its middle.
void marketArtDrawTurned(Canvas &g, int art, int cx, int cy, float scale, bool flip, float deg,
                         int tr = 256, int tg = 256, int tb = 256);
// Draw these items in place of what is worn now (a past pet in the Bestiary); -1s: back to normal.
void wearShowItems(int head, int eyes, int neck, int held = -1);
bool wearShows();   // accessories show from the pet's adult days (spec 18.1)
// Shows this item as if worn (the Market's try-on); 0 = only what is worn.
void wearPreview(int id);
