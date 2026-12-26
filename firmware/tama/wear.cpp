#include "wear.h"
#include <math.h>
#include <string.h>
#include "hal.h"
#include "items.h"
#include "pet.h"
#define MARKET_DATA_IMPL
#include "market_data.h"

static inline int luma(uint16_t c) {
  int r = (c >> 11) << 3, g = ((c >> 5) & 63) << 2, b = (c & 31) << 3;
  return (r * 3 + g * 6 + b) / 10;
}

bool wearSpots(const Sprite &s, uint8_t a, uint8_t f, bool mirrored, WearSpots &o) {
  if (!s.has(a)) return false;
  const SpriteAct &act = s.acts[a];
  if (f >= act.frames) f = 0;
  const uint8_t *src = act.data + (uint32_t)f * act.w * act.h;
  const int w = act.w, h = act.h;
  // only the biggest connected shape: the creature, not the hearts, Zs or sweat drops round it.
  // Shapes are found after trimming a pixel off every edge, so a drop that just touches the
  // head comes apart from it; then the trim is put back.
  static const int MAXPX = 160 * 160;
  static uint8_t *mask = nullptr, *core = nullptr;   // in PSRAM, with the queue: 100 KB
  static uint16_t *queue = nullptr;
  if (!mask) mask = (uint8_t *)hal_big_alloc(MAXPX);
  if (!core) core = (uint8_t *)hal_big_alloc(MAXPX);
  if (!queue) queue = (uint16_t *)hal_big_alloc(MAXPX * sizeof(uint16_t));
  bool masked = mask && core && queue && w * h <= MAXPX;
  if (masked) {
    auto opaque = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && src[y * w + x] != 0xFF; };
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
        core[y * w + x] = opaque(x, y) && opaque(x - 1, y) && opaque(x + 1, y) && opaque(x, y - 1) && opaque(x, y + 1);
    memset(mask, 0, w * h);
    int best = 0, bestLabel = 0, label = 0;
    for (int i = 0; i < w * h && label < 250; i++) {
      if (!core[i] || mask[i]) continue;
      label++;
      int qh = 0, qt = 0, n = 0;
      queue[qt++] = (uint16_t)i;
      mask[i] = (uint8_t)label;
      while (qh < qt) {
        int k = queue[qh++], x = k % w, y = k / w;
        n++;
        const int nb[4] = {x > 0 ? k - 1 : -1, x < w - 1 ? k + 1 : -1, y > 0 ? k - w : -1, y < h - 1 ? k + w : -1};
        for (int j : nb)
          if (j >= 0 && core[j] && !mask[j]) { mask[j] = (uint8_t)label; queue[qt++] = (uint16_t)j; }
      }
      if (n > best) { best = n; bestLabel = label; }
    }
    if (!best) masked = false;   // all thin lines: use every pixel
    for (int i = 0; i < w * h; i++) core[i] = mask[i] == bestLabel && best;
    for (int y = 0; y < h; y++)   // the trim back: painted pixels next to the body
      for (int x = 0; x < w; x++) {
        int i = y * w + x;
        mask[i] = opaque(x, y) && (core[i] || (x > 0 && core[i - 1]) || (x < w - 1 && core[i + 1]) ||
                                   (y > 0 && core[i - w]) || (y < h - 1 && core[i + w]));
      }
  }
  auto at = [&](int x, int y) -> bool {
    return x >= 0 && y >= 0 && x < w && y < h && (masked ? mask[y * w + x] : src[y * w + x] != 0xFF);
  };
  int x0 = w, x1 = -1, y0 = h, y1 = -1;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      if (at(x, y)) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
  if (x1 < 0) return false;
  const int W = x1 - x0 + 1, H = y1 - y0 + 1;
  // side on or facing us, in the art as stored
  long l = 0, r = 0;
  for (int y = y0; y < y0 + H / 2; y++)
    for (int x = x0; x <= x1; x++)
      if (at(x, y)) (x < x0 + W / 2 ? l : r)++;
  int d = l > r * 23 / 20 ? -1 : r > l * 23 / 20 ? 1 : 0;   // 0: facing us
  // side on, it is known which way (a raised wing or a big tail can outweigh the head);
  // one that is wider than tall is side on, however even it is
  bool raisedWings = s.stage == 2 && (s.dex == 372 || s.dex == 376);   // Pegasus and phoenix: tall, but side on
  if (s.dex == 369) d = 0;                                             // the octopus: wide, but facing us
  else if (d || raisedWings || W * 10 > H * 11) d = spriteFacesLeft(s, a) ? -1 : 1;
  int headX, brim, headW, eyeX, eyeY, neckX, neckY, neckW;
  // dark pixels with painted pixels all round: eyes, mostly (outlines touch the background)
  auto darkInside = [&](int x, int y) {
    if (!at(x, y)) return false;
    uint8_t i = src[y * w + x];
    if (i == 0xFF || i >= s.palCount || luma(s.pal[i]) >= 70) return false;
    return at(x - 1, y) && at(x + 1, y) && at(x, y - 1) && at(x, y + 1) && at(x - 2, y) && at(x + 2, y);
  };
  // the dark pixel nearest (px, py) within rad, and the middle of the dark ones around it
  auto findEye = [&](int px, int py, int rad, int &ex, int &ey) {
    int best = rad * rad + 1, bx = -1, by = -1;
    for (int y = py - rad; y <= py + rad; y++)
      for (int x = px - rad; x <= px + rad; x++) {
        int dd = (x - px) * (x - px) + (y - py) * (y - py);
        if (dd < best && darkInside(x, y)) { best = dd; bx = x; by = y; }
      }
    if (bx < 0) return false;
    long sx = 0, sy = 0, n = 0;
    for (int y = by - 3; y <= by + 3; y++)
      for (int x = bx - 3; x <= bx + 3; x++)
        if (darkInside(x, y)) { sx += x; sy += y; n++; }
    ex = (int)(sx / n); ey = (int)(sy / n);
    return true;
  };
  if (d != 0) {
    // side on: the head is the front of the top of the creature
    int hs = (W < H ? W : H) / 2;
    if (hs < W / 4) hs = W / 4;   // long and low (a crocodile): the head is still a good size
    if (hs < 12) hs = 12;
    if (hs > 56) hs = 56;
    int top = -1;
    for (int y = y0; y <= y1 && top < 0; y++)
      for (int x = x0; x <= x1; x++) if (at(x, y)) { top = y; break; }
    int frontX = d > 0 ? x0 : x1, frontY = top;   // the frontmost pixel of the upper part
    for (int y = top; y <= top + hs && y <= y1; y++)
      for (int x = x0; x <= x1; x++)
        if (at(x, y) && (d > 0 ? x > frontX : x < frontX)) { frontX = x; frontY = y; }
    int zx0 = d > 0 ? frontX - hs : frontX, zx1 = d > 0 ? frontX : frontX + hs;
    int ztop = -1;   // the top of the head, near the front
    for (int y = top; y <= y1 && ztop < 0; y++)
      for (int x = zx0; x <= zx1; x++) if (at(x, y)) { ztop = y; break; }
    int a0 = zx1 + 1, a1 = zx0 - 1, ry = ztop + hs / 6;
    for (int x = zx0; x <= zx1; x++) if (at(x, ry)) { if (x < a0) a0 = x; if (x > a1) a1 = x; }
    if (a1 < a0) { a0 = zx0; a1 = zx1; }
    headX = (a0 + a1) / 2; headW = a1 - a0 + 1; brim = ztop;
    if (headW > hs) headW = hs;
    if (headW < hs * 2 / 3) headW = hs * 2 / 3;
    int px = frontX - d * hs * 35 / 100, py = frontY - hs / 8;
    if (py < ztop + hs / 5) py = ztop + hs / 5;
    o.eyesFound = findEye(px, py, hs * 3 / 10, eyeX, eyeY);
    if (!o.eyesFound) { eyeX = px; eyeY = py; }
    neckX = eyeX - d * hs * 35 / 100;
    neckY = eyeY + hs * 45 / 100;
    neckW = hs * 7 / 10;
    if (neckY > y1 - 4) neckY = y1 - 4;
  } else {
    // facing us: the head is on top, in the middle
    int top = y0, s0 = x1 + 1, s1 = x0 - 1, hy = top + H / 7;
    for (int x = x0; x <= x1; x++) if (at(x, hy)) { if (x < s0) s0 = x; if (x > s1) s1 = x; }
    if (s1 < s0) { s0 = x0; s1 = x1; }
    headW = s1 - s0 + 1; headX = (s0 + s1) / 2; brim = top;
    for (int y = top; y < top + H / 5; y++) {   // below the tips of any ears
      int n = 0;
      for (int x = headX - headW / 4; x <= headX + headW / 4; x++) n += at(x, y);
      if (n * 3 >= headW / 2 * 2) { brim = y; break; }
    }
    int px = headX, py = brim + headW * 4 / 10;
    o.eyesFound = findEye(px, py, headW / 3, eyeX, eyeY);
    if (o.eyesFound) eyeX = headX;   // between the two
    else { eyeX = px; eyeY = py; }
    neckX = headX; neckW = headW * 8 / 10;
    neckY = eyeY + headW / 2;
    // the narrowest row below the eyes, if the body narrows there
    for (int y = eyeY + headW * 3 / 10; y <= eyeY + headW * 9 / 10 && y < y1 - 2; y++) {
      int b0 = headX, b1 = headX;
      if (!at(headX, y)) continue;
      while (at(b0 - 1, y)) b0--;
      while (at(b1 + 1, y)) b1++;
      if (b1 - b0 + 1 < neckW) { neckW = b1 - b0 + 1; neckY = y; neckX = (b0 + b1) / 2; }
    }
  }
  if (neckW > headW) neckW = headW;
  o.headX = headX; o.headY = brim; o.headW = headW;
  o.eyeX = eyeX; o.eyeY = eyeY;
  o.neckX = neckX; o.neckY = neckY; o.neckW = neckW;
  if (mirrored) { o.headX = w - 1 - o.headX; o.eyeX = w - 1 - o.eyeX; o.neckX = w - 1 - o.neckX; }
  return true;
}

int marketArtCount() { return MARKET_ARTS; }
void marketArtDraw(Canvas &g, int art, int cx, int cy, float scale, bool flip, int tr, int tg, int tb) {
  if (art < 0 || art >= MARKET_ARTS || scale <= 0.05f) return;
  const MarketArt &m = MARKET_ART[art];
  uint16_t *fb = g.getFramebuffer();
  int W = g.width(), H = g.height();
  int dw = (int)(m.w * scale + 0.5f), dh = (int)(m.h * scale + 0.5f);
  if (dw < 1 || dh < 1) return;
  int x0 = cx - dw / 2, y0 = cy - dh / 2;
  bool tinted = tr != 256 || tg != 256 || tb != 256;
  for (int dy = 0; dy < dh; dy++) {
    int y = y0 + dy;
    if (y < 0 || y >= H) continue;
    int v = dy * m.h / dh;
    for (int dx = 0; dx < dw; dx++) {
      int x = x0 + dx;
      if (x < 0 || x >= W) continue;
      int u = dx * m.w / dw;
      uint16_t c = m.px[v * m.w + (flip ? m.w - 1 - u : u)];
      if (c == MARKET_KEY) continue;
      if (tinted) {
        int r = (c >> 11) * tr >> 8, gg = ((c >> 5) & 63) * tg >> 8, b = (c & 31) * tb >> 8;
        c = (uint16_t)(((r > 31 ? 31 : r) << 11) | ((gg > 63 ? 63 : gg) << 5) | (b > 31 ? 31 : b));
      }
      fb[y * W + x] = c;
    }
  }
}

// while wearDraw draws a small pet (the dollhouse), its items stay inside the pet's room
static int clipX0 = 0, clipY0 = 0, clipX1 = 1 << 14, clipY1 = 1 << 14;
void marketArtDrawTurned(Canvas &g, int art, int cx, int cy, float scale, bool flip, float deg, int tr, int tg,
                         int tb) {
  bool clipped = clipX0 > 0 || clipY0 > 0 || clipX1 < g.width() || clipY1 < g.height();
  if (deg > -0.5f && deg < 0.5f && !clipped) { marketArtDraw(g, art, cx, cy, scale, flip, tr, tg, tb); return; }
  if (art < 0 || art >= MARKET_ARTS || scale <= 0.05f) return;
  const MarketArt &m = MARKET_ART[art];
  uint16_t *fb = g.getFramebuffer();
  int W = g.width(), H = g.height();
  float a = deg * 3.14159265f / 180.0f, cs = cosf(a), sn = sinf(a);
  float hw = m.w * scale / 2, hh = m.h * scale / 2;
  int r = (int)(sqrtf(hw * hw + hh * hh) + 1.5f);   // every turned pixel lands within this
  bool tinted = tr != 256 || tg != 256 || tb != 256;
  // back from the screen to the picture: turn the other way, then unscale. Stepped along each row
  // (no division or rounding call per pixel: Sword Shoot's wheel was slow), with an offset that
  // keeps the values positive so (int) rounds down.
  const float OFF = 4096, inv = 1.0f / scale, stepX = cs * inv, stepY = -sn * inv;
  int xa = cx - r, xb = cx + r;
  if (xa < 0) xa = 0;
  if (xa < clipX0) xa = clipX0;
  if (xb >= W) xb = W - 1;
  if (xb >= clipX1) xb = clipX1 - 1;
  for (int dy = -r; dy <= r; dy++) {
    int y = cy + dy;
    if (y < 0 || y >= H || y < clipY0 || y >= clipY1) continue;
    int dx0 = xa - cx;
    float px = (dx0 * cs + dy * sn) * inv + m.w / 2.0f + OFF, py = (-dx0 * sn + dy * cs) * inv + m.h / 2.0f + OFF;
    for (int x = xa; x <= xb; x++, px += stepX, py += stepY) {
      int u = (int)px - (int)OFF, v = (int)py - (int)OFF;
      if (u < 0 || v < 0 || u >= m.w || v >= m.h) continue;
      uint16_t c = m.px[v * m.w + (flip ? m.w - 1 - u : u)];
      if (c == MARKET_KEY) continue;
      if (tinted) {
        int rr = (c >> 11) * tr >> 8, gg = ((c >> 5) & 63) * tg >> 8, b = (c & 31) * tb >> 8;
        c = (uint16_t)(((rr > 31 ? 31 : rr) << 11) | ((gg > 63 ? 63 : gg) << 5) | (b > 31 ? 31 : b));
      }
      fb[y * W + x] = c;
    }
  }
}

static int preview = 0;
void wearPreview(int id) { preview = id; }

bool wearShows() { return petAlive() && !petNeedsHatch(); }   // every stage (Ber: the baby wore nothing in the house)

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

// Every frame of an action is worked out once (and kept for the last few actions). A frame whose
// head jumps away from the rest (a tear drop lying on it, say) takes the steady frames' spots.
struct ActSpots { int16_t dex = -1; uint8_t stage = 0, act = 0, n = 0; WearSpots sp[24]; bool ok[24]; };
static ActSpots actCache[6];   // enough for everyone on the Bestiary's stage at once
static int actNext = 0;

static bool steadySpots(const Sprite &s, uint8_t a, uint8_t f, bool mirrored, WearSpots &out) {
  if (!s.has(a)) return false;
  const SpriteAct &act = s.acts[a];
  ActSpots *c = nullptr;
  for (auto &k : actCache)
    if (k.dex == s.dex && k.stage == s.stage && k.act == a) c = &k;
  if (!c) {
    c = &actCache[actNext];
    actNext = (actNext + 1) % 6;
    c->dex = s.dex; c->stage = s.stage; c->act = a;
    c->n = act.frames < 24 ? act.frames : 24;
    for (int i = 0; i < c->n; i++) c->ok[i] = wearSpots(s, a, (uint8_t)i, false, c->sp[i]);
    // the middle head height and place, and the frame that has it
    int ys[25], m = 0;
    for (int i = 0; i < c->n; i++) if (c->ok[i]) ys[m++] = c->sp[i].headY;
    // standing still gets a vote too (feet lined up): it settles an action of two frames
    WearSpots idle;
    if (a != ACT_IDLE && s.has(ACT_IDLE) && wearSpots(s, ACT_IDLE, 0, false, idle))
      ys[m++] = idle.headY - s.acts[ACT_IDLE].base + act.base;
    if (m >= 3) {
      for (int i = 1; i < m; i++)
        for (int j = i; j > 0 && ys[j] < ys[j - 1]; j--) { int t = ys[j]; ys[j] = ys[j - 1]; ys[j - 1] = t; }
      int med = ys[m / 2], ref = -1, bestD = 1 << 30;
      for (int i = 0; i < c->n; i++) {
        int d = c->sp[i].headY - med;
        if (c->ok[i] && d * d < bestD) { bestD = d * d; ref = i; }
      }
      if (ref < 0) ref = 0;
      for (int i = 0; i < c->n; i++) {
        if (!c->ok[i] || i == ref) continue;
        const WearSpots &r = c->sp[ref], &q = c->sp[i];
        int dy = q.headY - r.headY, dx = q.headX - r.headX, tol = r.headW / 4 > 4 ? r.headW / 4 : 4;
        if (dy > tol || dy < -tol || dx > r.headW / 3 || dx < -r.headW / 3) c->sp[i] = r;
      }
    }
  }
  if (f >= c->n || !c->ok[f]) return false;
  out = c->sp[f];
  if (mirrored) { out.headX = act.w - 1 - out.headX; out.eyeX = act.w - 1 - out.eyeX; out.neckX = act.w - 1 - out.neckX; }
  return true;
}

static int shown[WEAR_SLOTS] = {-1, -1, -1, -1};   // a past pet's things (the Bestiary), else what is worn now
void wearShowItems(int head, int eyes, int neck, int held) {
  shown[0] = head; shown[1] = eyes; shown[2] = neck; shown[3] = held < 0 && head >= 0 ? 0 : held;
}

void wearDraw(Canvas &g, const Sprite &s, uint8_t a, uint8_t f, int cx, int groundY, bool mirrored,
              int tr, int tg, int tb, float scale, int cx0, int cy0, int cw, int ch) {
  if (scale < 0.2f) return;   // too small to see
  int head = itemWorn(IK_HEAD), eyes = itemWorn(IK_EYES), neck = itemWorn(IK_NECK), held = itemWorn(IK_HELD);
  if (shown[0] >= 0) { head = shown[0]; eyes = shown[1]; neck = shown[2]; held = shown[3]; }
  else if (const Item *p = itemById(preview)) {
    if (p->kind == IK_HEAD) head = preview;
    else if (p->kind == IK_EYES) eyes = preview;
    else if (p->kind == IK_NECK) neck = preview;
    else if (p->kind == IK_HELD) held = preview;
  }
  if (!head && !eyes && !neck && !held) return;
  WearSpots sp;
  if (!steadySpots(s, a, f, mirrored, sp)) return;
  const SpriteAct &act = s.acts[a];
  // a point (px, py) of the frame, on screen: spriteDraw / spriteDrawScaled put the frame's
  // bottom middle (its base row) at (cx, groundY)
  auto X = [&](float px) { return cx + (int)lroundf((px - act.w / 2) * scale); };
  auto Y = [&](float py) { return groundY + (int)lroundf((py - act.base) * scale); };
  clipX0 = cx0; clipY0 = cy0; clipX1 = cx0 + cw; clipY1 = cy0 + ch;
  bool flip = spriteFacesLeft(s, a) != mirrored;      // art faces right as drawn: turn it with the pet
  auto art = [](int id) { const Item *it = itemById(id); return it ? it->art : -1; };
  // Ber's nudge from the Wardrobe: forward (the way the pet faces), down, and size
  auto fx = [&](ItemKind k) { return flip ? -itemFit(k, FIT_X) : itemFit(k, FIT_X); };
  auto fy = [](ItemKind k) { return itemFit(k, FIT_Y); };
  auto fs = [](ItemKind k) { return 1.0f + 0.1f * itemFit(k, FIT_SIZE); };
  auto fr = [&](ItemKind k) { return 5.0f * (flip ? -itemFit(k, FIT_ROT) : itemFit(k, FIT_ROT)); };
  if (held) {   // held: floats in front of the pet, about chest high, bobbing gently (decision 129)
    int k = art(held);
    if (k >= 0) {
      const MarketArt &m = MARKET_ART[k];
      int big = m.w > m.h ? m.w : m.h;
      float sc = clampf(sp.headW * 0.9f / big, 0.5f, 1.2f) * fs(IK_HELD);
      int face = flip ? -1 : 1;   // art faces right as drawn; flip: the pet faces left
      float hx = sp.neckX + face * (sp.headW * 0.55f + m.w * sc * 0.5f) + fx(IK_HELD);
      float bobY = (float)(((hal_millis() / 160) % 8) < 4 ? 0 : 1);
      float hy = sp.neckY + m.h * sc * 0.15f + bobY + fy(IK_HELD);
      marketArtDrawTurned(g, k, X(hx), Y(hy), sc * scale, flip, fr(IK_HELD), tr, tg, tb);
    }
  }
  if (neck) {
    int k = art(neck);
    if (k >= 0) {
      const MarketArt &m = MARKET_ART[k];
      float sc = clampf(sp.neckW * 1.15f / m.w, 0.55f, 1.3f) * fs(IK_NECK);
      marketArtDrawTurned(g, k, X(sp.neckX + fx(IK_NECK)), Y(sp.neckY + m.h * sc * 0.3f + fy(IK_NECK)), sc * scale,
                          flip, fr(IK_NECK), tr, tg, tb);
    }
  }
  if (eyes) {
    int k = art(eyes);
    if (k >= 0) {
      const MarketArt &m = MARKET_ART[k];
      float sc = clampf(sp.headW * 0.85f / m.w, 0.5f, 1.2f) * fs(IK_EYES);
      marketArtDrawTurned(g, k, X(sp.eyeX + fx(IK_EYES)), Y(sp.eyeY + fy(IK_EYES)), sc * scale, flip, fr(IK_EYES), tr,
                          tg, tb);
    }
  }
  if (head) {
    int k = art(head);
    if (k >= 0) {
      const MarketArt &m = MARKET_ART[k];
      float sc = clampf(sp.headW * 0.75f / m.w, 0.55f, 1.3f) * fs(IK_HEAD);
      int hh = (int)(m.h * sc);
      marketArtDrawTurned(g, k, X(sp.headX + fx(IK_HEAD)), Y(sp.headY - hh / 2 + hh / 5 + fy(IK_HEAD)), sc * scale,
                          flip, fr(IK_HEAD), tr, tg, tb);
    }
  }
  clipX0 = clipY0 = 0;
  clipX1 = clipY1 = 1 << 14;
}
