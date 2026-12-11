#include "overlay.h"
#include <math.h>
#include <string.h>
#include "cycle_score.h"
#include "wear.h"
#include "ui.h"

static inline uint16_t rgb(int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }
// b over a, k of 256
static inline uint16_t mixk(uint16_t a, uint16_t b, int k) {
  if (k <= 0) return a;
  if (k >= 256) return b;
  int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31, br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
  return (uint16_t)(((ar + (br - ar) * k / 256) << 11) | ((ag + (bg - ag) * k / 256) << 5) | (ab + (bb - ab) * k / 256));
}
static inline uint32_t hash2(int x, int y) {
  uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u;
  h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
  return h;
}

// ---------------------------------------------------------------- where the sprite is
static const int MW = 240, MH = 240;     // the mask covers this much round the pet, screen pixels
static uint8_t mask[MW * MH / 8];

struct Geo {
  Canvas *g;
  uint16_t *fb;
  int W, H;
  int mx0, my0;                // the mask's top left on screen
  int bx0, by0, bx1, by1;      // the pet's painted pixels (screen, inclusive)
  int headX, headY, headW, eyeX, eyeY, neckY, mouthX, mouthY;
  int dir;                     // +1 faces right, -1 left
  int ground;
  int fade;
  bool ok;
  bool in(int x, int y) const {
    x -= mx0; y -= my0;
    if (x < 0 || y < 0 || x >= MW || y >= MH) return false;
    int i = y * MW + x;
    return (mask[i >> 3] >> (i & 7)) & 1;
  }
  void px(int x, int y, uint16_t c, int k = 256) {
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    uint16_t &d = fb[y * W + x];
    d = mixk(d, c, k * fade / 256);
  }
  void rect(int x, int y, int w, int h, uint16_t c, int k = 256) {
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) px(x + i, y + j, c, k);
  }
  void disc(int cx, int cy, int r, uint16_t c, int k = 256) {
    for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) if (i * i + j * j <= r * r + r / 2) px(cx + i, cy + j, c, k);
  }
  void ring(int cx, int cy, int rx, int ry, uint16_t c, int k = 256) {   // an ellipse's outline, 1 px
    int n = (rx + ry) * 4;
    for (int i = 0; i < n; i++) {
      float a = 6.2832f * i / n;
      px(cx + (int)lroundf(cosf(a) * rx), cy + (int)lroundf(sinf(a) * ry), c, k);
    }
  }
  void line(int x0, int y0, int x1, int y1, uint16_t c, int k = 256) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
      px(x0, y0, c, k);
      if (x0 == x1 && y0 == y1) break;
      int e2 = 2 * e;
      if (e2 >= dy) { e += dy; x0 += sx; }
      if (e2 <= dx) { e += dx; y0 += sy; }
    }
  }
  void star(int cx, int cy, int r, uint16_t c, int k = 256) {   // a four-pointed twinkle
    for (int i = -r; i <= r; i++) { px(cx + i, cy, c, k); px(cx, cy + i, c, k); }
    if (r >= 3) { px(cx - 1, cy - 1, c, k); px(cx + 1, cy - 1, c, k); px(cx - 1, cy + 1, c, k); px(cx + 1, cy + 1, c, k); }
  }
};

static bool geoOf(Canvas &g, const OverlayPlace &p, Geo &o, int fade) {
  memset(&o, 0, sizeof o);
  const Sprite &s = *p.s;
  if (!s.has(p.a)) return false;
  bool flip = p.scale < 0;
  float sc = flip ? -p.scale : p.scale;
  const SpriteAct &act = s.acts[p.a];
  uint8_t f = p.f < act.frames ? p.f : 0;
  const uint8_t *src = act.data + (uint32_t)f * act.w * act.h;
  o.g = &g;
  o.fb = g.getFramebuffer();
  o.W = g.width();
  o.H = g.height();
  o.fade = fade;
  int dw = (int)(act.w * sc), dh = (int)(act.h * sc);
  int x0 = p.cx - dw / 2, y0 = p.groundY - (int)(act.base * sc);
  o.mx0 = p.cx - MW / 2;
  o.my0 = p.groundY - MH + 8;
  memset(mask, 0, sizeof mask);
  int step = (int)(65536 / sc);
  o.bx0 = 1 << 14; o.by0 = 1 << 14; o.bx1 = -1; o.by1 = -1;
  for (int dy = 0; dy < dh; dy++) {
    int r = (dy * step) >> 16;
    if (r >= act.h) continue;
    for (int dx = 0; dx < dw; dx++) {
      int c = (dx * step) >> 16;
      if (c >= act.w) continue;
      uint8_t i = src[r * act.w + (flip ? act.w - 1 - c : c)];
      if (i == 0xFF || i >= s.palCount) continue;
      int x = x0 + dx, y = y0 + dy, mx = x - o.mx0, my = y - o.my0;
      if (mx < 0 || my < 0 || mx >= MW || my >= MH) continue;
      int k = my * MW + mx;
      mask[k >> 3] |= 1 << (k & 7);
      if (x < o.bx0) o.bx0 = x;
      if (x > o.bx1) o.bx1 = x;
      if (y < o.by0) o.by0 = y;
      if (y > o.by1) o.by1 = y;
    }
  }
  if (o.bx1 < 0) return false;
  bool left = spriteFacesLeft(s, p.a) != flip;
  o.dir = left ? -1 : 1;
  o.ground = p.groundY;
  WearSpots w;
  if (wearSpots(s, p.a, f, flip, w)) {
    o.headX = x0 + (int)(w.headX * sc); o.headY = y0 + (int)(w.headY * sc); o.headW = (int)(w.headW * sc);
    o.eyeX = x0 + (int)(w.eyeX * sc);   o.eyeY = y0 + (int)(w.eyeY * sc);
    o.neckY = y0 + (int)(w.neckY * sc);
  } else {
    o.headX = (o.bx0 + o.bx1) / 2; o.headY = o.by0; o.headW = (o.bx1 - o.bx0) / 2;
    o.eyeX = o.headX + o.dir * o.headW / 4; o.eyeY = o.by0 + (o.by1 - o.by0) / 4;
    o.neckY = o.by0 + (o.by1 - o.by0) / 2;
  }
  if (o.headW < 8) o.headW = 8;
  // the mouth: below the eyes, toward the way it faces
  o.mouthX = o.eyeX + o.dir * o.headW / 4;
  o.mouthY = o.eyeY + (o.neckY > o.eyeY + 4 ? (o.neckY - o.eyeY) * 2 / 3 : o.headW / 4);
  o.ok = true;
  return true;
}

// a soft halo round the pet's outline (behind it), `w` px wide, strongest at the edge
static void outlineGlow(Geo &o, uint16_t c, int w, int k) {
  for (int y = o.by0 - w; y <= o.by1 + w; y++)
    for (int x = o.bx0 - w; x <= o.bx1 + w; x++) {
      if (o.in(x, y)) continue;
      int best = 99;
      for (int j = -w; j <= w && best > 1; j++)
        for (int i = -w; i <= w; i++) {
          int d = (i < 0 ? -i : i) > (j < 0 ? -j : j) ? (i < 0 ? -i : i) : (j < 0 ? -j : j);
          if (d < best && o.in(x + i, y + j)) best = d;
        }
      if (best <= w) o.px(x, y, c, k * (w + 1 - best) / (w + 1));
    }
}

// ---------------------------------------------------------------- the effects
static float wave(uint32_t t, int period, float phase = 0) { return 0.5f + 0.5f * sinf(6.2832f * ((float)(t % period) / period) + phase); }

void overlayBehind(Canvas &g, const OverlayPlace &p, uint8_t id, uint32_t t, int fade) {
  Geo o;
  if (!geoOf(g, p, o, fade)) return;
  switch (id) {
    case 0: outlineGlow(o, rgb(120, 220, 255), 3, (int)(150 + 90 * wave(t, 1600))); break;    // Hydration Glow
    case 2: outlineGlow(o, rgb(255, 190, 120), 3, (int)(140 + 80 * wave(t, 2000))); break;    // Well-Fed Glow
    case 4: outlineGlow(o, rgb(255, 240, 90), 2, (int)(110 + 120 * wave(t, 500))); break;     // Energized Aura
    case 10: {   // Neat Aura: a clean shine on the floor under it
      int cx = (o.bx0 + o.bx1) / 2, rx = (o.bx1 - o.bx0) / 2 + 6;
      for (int j = -3; j <= 3; j++)
        for (int i = -rx; i <= rx; i++)
          if (i * i * 9 + j * j * rx * rx / 1 <= rx * rx * 9) o.px(cx + i, o.ground + j, rgb(255, 250, 200), 120);
      break;
    }
    case 12: {   // Scholar Halo's glow
      outlineGlow(o, rgb(255, 230, 150), 2, 90);
      break;
    }
    default: break;
  }
}

void overlayFront(Canvas &g, const OverlayPlace &p, uint8_t id, uint32_t t, int fade) {
  Geo o;
  if (!geoOf(g, p, o, fade)) return;
  const int bw = o.bx1 - o.bx0 + 1, bh = o.by1 - o.by0 + 1, cx = (o.bx0 + o.bx1) / 2;
  switch (id) {
    case 0: {   // Hydration Glow: a shimmer running over it, and dewdrops
      int ph = (int)(t / 30);
      for (int y = o.by0; y <= o.by1; y++)
        for (int x = o.bx0; x <= o.bx1; x++)
          if (o.in(x, y) && ((x + y - ph) % 29 + 29) % 29 < 2) o.px(x, y, col::WHITE, 110);
      for (int i = 0; i < 3; i++) {
        int dx = o.bx0 - 6 + (int)(hash2(i, 7) % (bw + 12)), dy = o.by0 + (int)(hash2(i, 9) % (bh / 2 + 1));
        int fall = (int)((t / 40 + i * 17) % 24);
        o.disc(dx, dy + fall, 2, rgb(90, 190, 255), 200 - fall * 6);
        o.px(dx - 1, dy + fall - 1, col::WHITE, 200 - fall * 6);
      }
      break;
    }
    case 1: {   // Dehydration Pallor: washed out, with cracks
      for (int y = o.by0; y <= o.by1; y++)
        for (int x = o.bx0; x <= o.bx1; x++) {
          if (!o.in(x, y)) continue;
          uint16_t c = o.fb[y * o.W + x];
          int r = (c >> 11) << 3, gg = ((c >> 5) & 63) << 2, b = (c & 31) << 3;
          int l = (r * 3 + gg * 6 + b) / 10;
          o.px(x, y, rgb(l + 30 > 255 ? 255 : l + 30, l + 28 > 255 ? 255 : l + 28, l + 20 > 255 ? 255 : l + 20), 180);
        }
      for (int i = 0; i < 4; i++) {   // little cracks on it
        int x = o.bx0 + (int)(hash2(i, 3) % bw), y = o.by0 + bh / 4 + (int)(hash2(i, 5) % (bh / 2 + 1));
        if (!o.in(x, y)) continue;
        uint16_t c = rgb(110, 100, 95);
        int x1 = x + 2, y1 = y + 2, x2 = x1 - 1, y2 = y1 + 2;
        if (o.in(x1, y1)) o.line(x, y, x1, y1, c, 220);
        if (o.in(x2, y2)) o.line(x1, y1, x2, y2, c, 220);
      }
      break;
    }
    case 2: {   // Well-Fed Glow: a little heart floating up
      int k = (int)((t / 30) % 40);
      int hx = o.headX + o.dir * (o.headW / 2 + 6), hy = o.headY - k / 2;
      uint16_t c = rgb(255, 120, 150);
      o.disc(hx - 2, hy, 2, c, 255 - k * 5);
      o.disc(hx + 2, hy, 2, c, 255 - k * 5);
      for (int j = 0; j < 4; j++) o.rect(hx - 3 + j, hy + 1 + j, 7 - 2 * j, 1, c, 255 - k * 5);
      break;
    }
    case 3: {   // Hungry Rumble: wobbly lines by the belly
      int by = o.by0 + bh * 2 / 3, sh = (t / 80) % 2 ? 1 : -1;
      uint16_t c = rgb(150, 90, 60);
      for (int side = -1; side <= 1; side += 2) {
        int x0 = side < 0 ? o.bx0 - 10 : o.bx1 + 4;
        for (int k = 0; k < 2; k++)
          for (int i = 0; i < 6; i++) o.px(x0 + i + sh, by + k * 5 + ((i / 2) % 2 ? 1 : -1), c);
      }
      break;
    }
    case 4: {   // Energized Aura: sparks round the head
      uint16_t c = rgb(255, 225, 40);
      for (int i = 0; i < 3; i++) {
        if (((t / 120) + i) % 3 == 0) continue;
        float a = -2.4f + i * 0.9f;
        int r = o.headW / 2 + 8;
        int x = o.headX + (int)(cosf(a) * r), y = o.headY + 4 + (int)(sinf(a) * r);
        o.line(x, y, x + 2, y - 3, c);
        o.line(x + 2, y - 3, x, y - 5, c);
        o.line(x, y - 5, x + 2, y - 8, c);
      }
      break;
    }
    case 5: {   // Drowsy Droop: heavy lids over the eyes, and a z
      int lw = o.headW / 2 + 2;
      for (int y = o.eyeY - 4; y <= o.eyeY; y++)
        for (int x = o.eyeX - lw / 2; x <= o.eyeX + lw / 2; x++) {
          if (!o.in(x, y)) continue;
          uint16_t c = o.fb[(o.eyeY - 6 < 0 ? 0 : o.eyeY - 6) * o.W + (x < 0 ? 0 : x >= o.W ? o.W - 1 : x)];
          o.px(x, y, mixk(c, 0x0000, 50));
        }
      for (int x = o.eyeX - lw / 2; x <= o.eyeX + lw / 2; x++) if (o.in(x, o.eyeY + 1)) o.px(x, o.eyeY + 1, rgb(60, 40, 50));
      int k = (int)((t / 40) % 30);
      textOutlined(*o.g, o.headX + o.dir * (o.headW / 2 + 2) - 3, o.headY - 4 - k / 2, 1, col::WHITE, rgb(80, 80, 160), "z");
      break;
    }
    case 6: {   // Dental Shine: a twinkle at the mouth
      int r = 2 + (int)(3 * wave(t, 900));
      o.star(o.mouthX + o.dir * 3, o.mouthY - 1, r, col::WHITE);
      o.px(o.mouthX + o.dir * 3, o.mouthY - 1, rgb(180, 240, 255));
      break;
    }
    case 7: {   // Stink Lines: three wavy green lines rising from the mouth
      uint16_t c = rgb(140, 200, 60);
      for (int i = 0; i < 3; i++) {
        int x0 = o.mouthX + o.dir * (4 + i * 4);
        for (int k = 0; k < 12; k++) {
          int y = o.mouthY - 2 - k;
          int x = x0 + (int)lroundf(1.6f * sinf((k + t / 60.0f + i * 2) * 0.8f));
          o.px(x, y, c, 255 - k * 14);
        }
      }
      break;
    }
    case 8: {   // Fresh Sparkle: twinkles all round
      for (int i = 0; i < 6; i++) {
        float a = 6.2832f * i / 6 + 0.4f;
        int x = cx + (int)(cosf(a) * (bw / 2 + 6)), y = (o.by0 + o.by1) / 2 + (int)(sinf(a) * (bh / 2 + 4));
        int r = (int)(4 * wave(t, 1100, i * 1.3f));
        if (r) o.star(x, y, r, i % 2 ? col::WHITE : rgb(160, 235, 255));
      }
      break;
    }
    case 9: {   // Grime Layer: smudges on it, and a fly going round
      uint16_t c = rgb(110, 80, 45);
      for (int y = o.by0; y <= o.by1; y++)
        for (int x = o.bx0; x <= o.bx1; x++)
          if (o.in(x, y) && hash2((x - o.bx0) / 2, (y - o.by0) / 2) % 9 == 0) o.px(x, y, c, 150);
      float a = t / 250.0f;
      int fx = cx + (int)(cosf(a) * (bw / 2 + 8)), fy = o.by0 + 6 + (int)(sinf(a * 1.7f) * 6);
      o.rect(fx - 1, fy - 1, 2, 2, 0x0000);
      o.px(fx - 2, fy - 3, rgb(200, 220, 255), 200);
      o.px(fx + 1, fy - 3, rgb(200, 220, 255), 200);
      break;
    }
    case 10: {   // Neat Aura: twinkles at its feet
      for (int i = 0; i < 4; i++) {
        int x = o.bx0 - 4 + (bw + 8) * i / 3, r = (int)(3 * wave(t, 1000, i * 1.7f));
        if (r) o.star(x, o.ground - 2 - (i % 2) * 3, r, rgb(255, 240, 150));
      }
      break;
    }
    case 11: {   // Clutter Cloud: dust drifting round it, and a puff at its feet
      uint16_t c = rgb(150, 140, 130);
      for (int i = 0; i < 9; i++) {
        float a = t / 900.0f + i * 0.7f;
        int x = cx + (int)(cosf(a) * (bw / 2 + 4 + (i % 3) * 3));
        int y = (o.by0 + o.by1) / 2 + (int)(sinf(a * 1.3f) * (bh / 2 + 2));
        o.disc(x, y, i % 3 == 0 ? 1 : 0, c, 200);
      }
      for (int i = 0; i < 3; i++) o.disc(o.bx0 + bw * (i + 1) / 4, o.ground - 2, 3, rgb(190, 180, 170), 140);
      break;
    }
    case 12: {   // Scholar Halo
      int y = o.headY - 6 - (int)(2 * wave(t, 1400));
      int rx = o.headW * 2 / 5 + 3;
      o.ring(o.headX, y, rx, rx / 3 + 1, rgb(255, 215, 60));
      o.ring(o.headX, y + 1, rx, rx / 3 + 1, rgb(255, 245, 160), 200);
      break;
    }
    case 13: {   // Fog of Distraction: an empty thought cloud over its head
      int x = o.headX + o.dir * 6, y = o.headY - 18 - (int)(2 * wave(t, 1800));
      uint16_t c = rgb(200, 200, 210);
      o.disc(x - 7, y, 5, c, 220);
      o.disc(x + 1, y - 3, 6, c, 220);
      o.disc(x + 8, y + 1, 5, c, 220);
      o.disc(x, y + 3, 5, c, 220);
      o.disc(o.headX + o.dir * 2, o.headY - 6, 1, c, 220);
      o.disc(o.headX + o.dir * 4, o.headY - 10, 2, c, 220);
      for (int i = 0; i < 3; i++) if ((t / 400) % 4 > (uint32_t)i) o.px(x - 3 + i * 4, y, rgb(120, 120, 140));
      break;
    }
    case 16: {   // Athletic Build: a sweatband and speed lines
      int y = o.headY + 3;
      for (int j = 0; j < 2; j++)
        for (int x = o.headX - o.headW / 2; x <= o.headX + o.headW / 2; x++) if (o.in(x, y + j)) o.px(x, y + j, rgb(240, 70, 80));
      uint16_t c = rgb(255, 255, 255);
      for (int i = 0; i < 3; i++) {
        int yy = o.by0 + bh * (i + 1) / 4, len = 6 + (int)(4 * wave(t, 600, i));
        int x0 = o.dir > 0 ? o.bx0 - 4 - len : o.bx1 + 4;
        o.rect(x0, yy, len, 1, c, 200);
      }
      break;
    }
    case 17: {   // Sluggish Slump: weighed down (shade over its top), and a sweat drop
      for (int y = o.by0; y <= o.by0 + bh / 3; y++)
        for (int x = o.bx0; x <= o.bx1; x++)
          if (o.in(x, y)) o.px(x, y, rgb(60, 60, 110), 70 - (y - o.by0) * 60 / (bh / 3 + 1));
      int k = (int)((t / 50) % 20);
      int sx = o.headX - o.dir * (o.headW / 2 + 2), sy = o.headY + 2 + k / 3;
      o.disc(sx, sy, 2, rgb(120, 190, 255), 230 - k * 8);
      o.px(sx, sy - 3, rgb(120, 190, 255), 230 - k * 8);
      break;
    }
    default: break;
  }
}

uint16_t overlayColour(uint8_t id) {
  static const uint16_t C[HABIT_COUNT][2] = {
    {0x7E7F, 0xA514}, {0xFDEF, 0x9A87}, {0xFF25, 0x6B5A}, {0xFFFF, 0x8E47},
    {0xA79F, 0x8A85}, {0xFF52, 0x9CD3}, {0xFEA7, 0xBDF7}, {0x0000, 0x0000}, {0xFA2A, 0x7BB6}};
  return id / 2 < HABIT_COUNT ? C[id / 2][id & 1] : col::GREY;
}

void overlayBadge(Canvas &g, uint8_t id, int cx, int cy, int r) {
  g.fillCircle(cx, cy, r + 1, 0x18C3);
  g.fillCircle(cx, cy, r, overlayColour(id));
  uint16_t ink = overlayBad(id) ? 0xF800 : 0x0400;
  g.fillRect(cx - r / 2, cy, r, 1, ink);
  g.fillRect(cx - r / 2, cy - 1, r, 1, ink);
  if (!overlayBad(id)) { g.fillRect(cx, cy - r / 2, 1, r, ink); g.fillRect(cx - 1, cy - r / 2, 1, r, ink); }
}
