// The end-of-cycle overlays on a pet's picture (spec 11.3): procedural effects worked out from
// each frame's own pixels (there are hundreds of creatures), drawn round, behind or over it.
// Only the end of a cycle and the Bestiary show them. Pure C++: tested on the desktop.
#pragma once
#include <stdint.h>
#include "gfx.h"
#include "sprite.h"

// Where a sprite was drawn: as spriteDrawScaled(g, s, a, f, cx, groundY, scale) (scale < 0: mirrored).
struct OverlayPlace {
  const Sprite *s;
  uint8_t a, f;
  int cx, groundY;
  float scale;
};

// Glows and auras: draw before the sprite. `fade` 0..256 (256 = fully there), t = ms for the twinkle.
void overlayBehind(Canvas &g, const OverlayPlace &p, uint8_t id, uint32_t t, int fade = 256);
// Everything else: draw after the sprite (and after what it wears).
void overlayFront(Canvas &g, const OverlayPlace &p, uint8_t id, uint32_t t, int fade = 256);
// A small round badge for lists: the overlay's colour, with + or -.
void overlayBadge(Canvas &g, uint8_t id, int cx, int cy, int r);
uint16_t overlayColour(uint8_t id);
