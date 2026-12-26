#include "sprite.h"
#include "hal.h"
#include <stdio.h>
#include <string.h>

static const size_t MAX_FILE = 3UL * 1024 * 1024;

static bool drawnFacingLeft(int dex, int stage);

bool Sprite::load(int16_t d, uint8_t st) {
  unload();
  if (d < 1 || d > 999 || st > 2) return false;
  char path[32];
  snprintf(path, sizeof path, "/animals/%c%03d.bin", "cjp"[st], d);
  size_t size = 0;
  uint8_t *b = hal_file_load(path, &size, MAX_FILE);
  if (!b && st != 2) {  // no file for this stage: show the adult rather than nothing
    snprintf(path, sizeof path, "/animals/p%03d.bin", d);
    b = hal_file_load(path, &size, MAX_FILE);
  }
  if (!b) { hal_log("[sprite] %s not on the card\n", path); return false; }
  if (!parse(b, size)) { hal_log("[sprite] %s is damaged\n", path); return false; }
  dex = d;
  stage = st;
  if (drawnFacingLeft(d, st)) {   // its walks are the wrong way round: it would walk backwards
    SpriteAct t = acts[ACT_WALKL]; acts[ACT_WALKL] = acts[ACT_WALKR]; acts[ACT_WALKR] = t;
  }
  hal_log("[sprite] loaded %s (%u KB)\n", path, (unsigned)(size / 1024));
  return true;
}

// The creature art has a thin white rim outside its dark outline. It vanished on the old black
// background but shows on the room's wallpaper, so it is peeled off when a sprite loads.
static bool isPale(uint16_t c) {
  int r = (c >> 11) << 3, g = ((c >> 5) & 63) << 2, b = (c & 31) << 3;
  int lo = r < g ? (r < b ? r : b) : (g < b ? g : b), hi = r > g ? (r > b ? r : b) : (g > b ? g : b);
  return lo >= 176 && hi - lo <= 64;  // light and nearly grey
}

// Up to three layers of pale pixels that touch the see-through background become see-through.
// Pale fur inside an outline is never reached, because the outline stops the peeling.
static void trimFringe(uint8_t *data, int w, int h, int frames, const bool *pale) {
  for (int f = 0; f < frames; f++) {
    uint8_t *px = data + (uint32_t)f * w * h;
    for (int pass = 0; pass < 3; pass++) {
      bool any = false;
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
          uint8_t i = px[y * w + x];
          if (i == 0xFF || i == 0xFE || !pale[i]) continue;
          bool edge = x == 0 || y == 0 || x == w - 1 || y == h - 1 ||
                      px[y * w + x - 1] == 0xFF || px[y * w + x + 1] == 0xFF ||
                      px[(y - 1) * w + x] == 0xFF || px[(y + 1) * w + x] == 0xFF;
          if (edge) { px[y * w + x] = 0xFE; any = true; }  // marked; cleared after the pass
        }
      for (int k = 0; k < w * h; k++) if (px[k] == 0xFE) px[k] = 0xFF;
      if (!any) break;
    }
  }
}

// 1 + the lowest painted row in any frame
static uint8_t baseRow(const uint8_t *data, int w, int h, int frames) {
  int base = 1;
  for (int f = 0; f < frames; f++) {
    const uint8_t *fr = data + (uint32_t)f * w * h;
    for (int r = h - 1; r >= base; r--) {
      bool any = false;
      for (int c = 0; c < w && !any; c++) any = fr[r * w + c] != 0xFF;
      if (any) { base = r + 1; break; }
    }
  }
  return (uint8_t)base;
}

bool Sprite::parse(uint8_t *b, size_t size, bool trim) {
  unload();
  blob = b;
  if (size < 7 || memcmp(b, "TPK2", 4) != 0) { unload(); return false; }
  uint8_t nActs = b[4];
  memcpy(&palCount, b + 5, 2);
  if (palCount > 256 || 7UL + palCount * 2UL > size) { unload(); return false; }
  memcpy(pal, b + 7, palCount * 2);
  const uint8_t *p = b + 7 + palCount * 2, *end = b + size;
  bool pale[256];
  for (int i = 0; i < 256; i++) pale[i] = i < palCount && isPale(pal[i]);
  for (uint8_t i = 0; i < nActs; i++) {
    if (p + 4 > end) { unload(); return false; }
    uint8_t id = p[0], w = p[1], h = p[2], nf = p[3];
    p += 4;
    uint32_t bytes = (uint32_t)nf * 2 + (uint32_t)w * h * nf;
    if (!w || !h || !nf || nf > 24 || bytes > (uint32_t)(end - p)) { unload(); return false; }
    if (id >= ACT_COUNT) { p += bytes; continue; }  // an action this build doesn't know
    SpriteAct &a = acts[id];
    a.w = w; a.h = h; a.frames = nf;
    for (uint8_t k = 0; k < nf; k++, p += 2) {
      uint16_t ms = p[0] | (p[1] << 8);
      a.ms[k] = ms ? ms : 100;  // 0 would freeze the animation
    }
    a.data = p;
    if (trim && palCount < 0xFE) trimFringe(b + (p - b), w, h, nf, pale);  // 0xFE marks pixels while peeling
    p += (uint32_t)w * h * nf;
    a.base = baseRow(a.data, w, h, nf);
  }
  loaded = acts[ACT_IDLE].frames > 0;  // a pet needs at least its standing pose
  if (!loaded) unload();
  return loaded;
}

// ---- a part at a time: 1 reading, 2 peeling the rims
void SpriteLoader::stop() {
  if (f) hal_fclose(f);
  if (blob) hal_file_free(blob);
  f = nullptr; blob = nullptr; phase = 0;
}
bool SpriteLoader::begin(int16_t d, uint8_t st, uint32_t want) {
  stop();
  if (d < 1 || d > 999 || st > 2) return false;
  char path[32];
  snprintf(path, sizeof path, "/animals/%c%03d.bin", "cjp"[st], d);
  f = hal_fopen(path);
  if (!f && st != 2) { snprintf(path, sizeof path, "/animals/p%03d.bin", d); f = hal_fopen(path); }
  uint8_t head[7];
  if (!f || hal_fread(f, head, 7) != 7 || memcmp(head, "TPK2", 4)) { stop(); return false; }
  uint32_t end = hal_fsize(f), pos = 7 + (head[5] | head[6] << 8) * 2;
  bool swap = drawnFacingLeft(d, st);   // its walks are the wrong way round, as in load
  parts[0] = {0, pos};
  nParts = 1; size = pos;
  int found = 0;
  for (int i = 0; i < head[4] && nParts < ACT_COUNT; i++) {
    uint8_t h[4];
    if (!hal_fseek(f, pos) || hal_fread(f, h, 4) != 4) { stop(); return false; }
    uint32_t bytes = 4 + h[3] * 2u + (uint32_t)h[1] * h[2] * h[3];
    if (bytes > end - pos) { stop(); return false; }
    int id = swap && h[0] == ACT_WALKL ? ACT_WALKR : swap && h[0] == ACT_WALKR ? ACT_WALKL : h[0];
    if (id < ACT_COUNT && (want >> id & 1)) { parts[nParts++] = {pos, bytes}; size += bytes; found++; }
    pos += bytes;
  }
  blob = found ? (uint8_t *)hal_big_alloc(size) : nullptr;
  if (!blob) { stop(); return false; }
  dex = d; stage = st;
  at = done = 0; part = 0; act = frame = 0;
  phase = hal_fseek(f, 0) ? 1 : 0;
  if (!phase) stop();
  return phase != 0;
}
int SpriteLoader::step(Sprite &out) {
  if (phase == 1) {
    const Part &p = parts[part];
    int n = p.bytes - done > 8192 ? 8192 : (int)(p.bytes - done);
    if (n && hal_fread(f, blob + at, n) != n) { stop(); return -1; }
    at += n; done += n;
    if (done < p.bytes) return 0;
    done = 0;
    if (++part < nParts) {
      if (!hal_fseek(f, parts[part].from)) { stop(); return -1; }
      return 0;
    }
    hal_fclose(f); f = nullptr;
    blob[4] = (uint8_t)(nParts - 1);
    uint8_t *b = blob;
    blob = nullptr;   // the sprite's now
    if (!out.parse(b, size, false)) { stop(); return -1; }
    out.loaded = false;   // not to be drawn yet
    phase = 2;
    return 0;
  }
  if (phase != 2) return -1;
  while (act < ACT_COUNT && frame >= out.acts[act].frames) { act++; frame = 0; }
  if (act < ACT_COUNT) {   // one frame's rim
    SpriteAct &a = out.acts[act];
    bool pale[256];
    for (int i = 0; i < 256; i++) pale[i] = i < out.palCount && isPale(out.pal[i]);
    uint8_t *px = const_cast<uint8_t *>(a.data) + (uint32_t)frame * a.w * a.h;
    if (out.palCount < 0xFE) trimFringe(px, a.w, a.h, 1, pale);
    if (++frame == a.frames) a.base = baseRow(a.data, a.w, a.h, a.frames);
    return 0;
  }
  out.dex = dex; out.stage = stage;
  if (drawnFacingLeft(dex, stage)) { SpriteAct t = out.acts[ACT_WALKL]; out.acts[ACT_WALKL] = out.acts[ACT_WALKR]; out.acts[ACT_WALKR] = t; }
  out.loaded = true;
  phase = 0;
  return 1;
}

void Sprite::unload() {
  if (blob) hal_file_free(blob);
  blob = nullptr;
  loaded = false;
  dex = 0;
  palCount = 0;
  for (auto &a : acts) a = SpriteAct();
}

uint32_t Sprite::loopMs(uint8_t a) const {
  if (!has(a)) return 0;
  uint32_t t = 0;
  for (uint8_t k = 0; k < acts[a].frames; k++) t += acts[a].ms[k];
  return t;
}

uint8_t Sprite::frameAt(uint8_t a, uint32_t t) const {
  uint32_t loop = loopMs(a);
  if (!loop) return 0;
  t %= loop;
  for (uint8_t k = 0; k < acts[a].frames; k++) {
    if (t < acts[a].ms[k]) return k;
    t -= acts[a].ms[k];
  }
  return 0;
}

bool spriteFootprint(const Sprite &s, uint8_t a, uint8_t f, int &left, int &right, int &lift) {
  if (!s.has(a)) return false;
  const SpriteAct &act = s.acts[a];
  if (f >= act.frames) f = 0;
  const uint8_t *src = act.data + (uint32_t)f * act.w * act.h;
  int low = -1;  // this frame's lowest painted row
  for (int r = act.base - 1; r >= 0 && low < 0; r--)
    for (int c = 0; c < act.w; c++)
      if (src[r * act.w + c] != 0xFF) { low = r; break; }
  if (low < 0) return false;
  int l = act.w, rt = -1;
  for (int r = low; r > low - 8 && r >= 0; r--)  // the feet and belly: the bottom 8 rows
    for (int c = 0; c < act.w; c++)
      if (src[r * act.w + c] != 0xFF) { if (c < l) l = c; if (c > rt) rt = c; }
  left = l - act.w / 2;
  right = rt + 1 - act.w / 2;
  lift = act.base - 1 - low;
  return true;
}

static int tintR = 256, tintG = 256, tintB = 256;
void spriteTint(int r, int g, int b) { tintR = r; tintG = g; tintB = b; }

// The palette in the room's light (spriteTint), worked out once per draw.
static void tintedPalette(const Sprite &s, uint16_t *pal) {
  bool tinted = tintR != 256 || tintG != 256 || tintB != 256;
  for (int i = 0; i < s.palCount && i < 256; i++) {
    uint16_t c = s.pal[i];
    if (tinted) {
      int r = (c >> 11) * tintR >> 8, gg = ((c >> 5) & 63) * tintG >> 8, b = (c & 31) * tintB >> 8;
      c = (uint16_t)(((r > 31 ? 31 : r) << 11) | ((gg > 63 ? 63 : gg) << 5) | (b > 31 ? 31 : b));
    }
    pal[i] = c;
  }
}

void spriteDrawScaled(Canvas &g, const Sprite &s, uint8_t a, uint8_t f, int cx, int groundY, float scale,
                      int clipX, int clipY, int clipW, int clipH) {
  bool flip = scale < 0;   // a negative scale: mirrored left to right
  if (flip) scale = -scale;
  if (!s.has(a) || scale <= 0.05f) return;
  const SpriteAct &act = s.acts[a];
  if (f >= act.frames) f = 0;
  const uint8_t *src = act.data + (uint32_t)f * act.w * act.h;
  uint16_t pal[256];
  tintedPalette(s, pal);
  uint16_t *fb = g.getFramebuffer();
  int W = g.width(), H = g.height();
  int dw = (int)(act.w * scale), dh = (int)(act.h * scale);
  int x0 = cx - dw / 2, y0 = groundY - (int)(act.base * scale);
  int cx0 = clipX < 0 ? 0 : clipX, cy0 = clipY < 0 ? 0 : clipY;
  int cx1 = clipX + clipW > W ? W : clipX + clipW, cy1 = clipY + clipH > H ? H : clipY + clipH;
  int step = (int)(65536 / scale);  // source pixels per screen pixel, 16.16
  for (int dy = 0; dy < dh; dy++) {
    int y = y0 + dy;
    if (y < cy0 || y >= cy1) continue;
    int r = (dy * step) >> 16;
    if (r >= act.h) continue;
    for (int dx = 0; dx < dw; dx++) {
      int x = x0 + dx;
      if (x < cx0 || x >= cx1) continue;
      int c = (dx * step) >> 16;
      if (c >= act.w) continue;
      uint8_t i = src[r * act.w + (flip ? act.w - 1 - c : c)];
      if (i != 0xFF && i < s.palCount) fb[y * W + x] = pal[i];
    }
  }
}

void spriteDraw(Canvas &g, const Sprite &s, uint8_t a, uint8_t f, int cx, int groundY, int scale) {
  if (!s.has(a)) return;
  bool flip = scale < 0;   // a negative scale: mirrored left to right
  if (flip) scale = -scale;
  uint16_t pal[256];
  tintedPalette(s, pal);
  const SpriteAct &act = s.acts[a];
  if (f >= act.frames) f = 0;
  const uint8_t *src = act.data + (uint32_t)f * act.w * act.h;
  uint16_t *fb = g.getFramebuffer();  // write straight into the canvas: much faster than fillRect
  int W = g.width(), H = g.height();
  int x0 = cx - act.w * scale / 2, y0 = groundY - act.base * scale;
  for (int r = 0; r < act.h; r++) {
    for (int c = 0; c < act.w; c++) {
      uint8_t i = src[r * act.w + (flip ? act.w - 1 - c : c)];
      if (i == 0xFF || i >= s.palCount) continue;
      uint16_t col = pal[i];
      for (int dy = 0; dy < scale; dy++) {
        int y = y0 + r * scale + dy;
        if (y < 0 || y >= H) continue;
        for (int dx = 0; dx < scale; dx++) {
          int x = x0 + c * scale + dx;
          if (x >= 0 && x < W) fb[y * W + x] = col;
        }
      }
    }
  }
}

// Every picture faces the way its "walk right" does, and that is right, except these few whose
// "walk right" is really a walk left (all looked over by eye, 2026-12-22): dex * 3 + stage.
static bool drawnFacingLeft(int dex, int stage) {
#define L(d, st) (d) * 3 + (st)
  static const int16_t LEFT[] = {
    L(5, 0), L(22, 0), L(41, 0), L(41, 1), L(41, 2), L(80, 0), L(90, 0), L(90, 1), L(90, 2), L(95, 0),
    L(100, 0), L(100, 1), L(100, 2), L(134, 0), L(171, 1), L(191, 0), L(198, 0), L(222, 1), L(263, 2), L(286, 2)};
#undef L
  for (int16_t v : LEFT)
    if (v == dex * 3 + stage) return true;
  return false;
}

// Which way an action looks, as drawn (its two walks are put right as it loads).
bool spriteFacesLeft(const Sprite &s, uint8_t a) {
  if (a == ACT_WALKL) return true;
  if (a == ACT_WALKR) return false;
  return drawnFacingLeft(s.dex, s.stage);
}
