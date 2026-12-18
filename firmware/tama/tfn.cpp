#include "tfn.h"
#include <string.h>
#include <stdio.h>
#include "hal.h"

static uint16_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static const size_t MAX_FONT = 1 << 20;

bool Tfn::load(const char *path) {
  unload();
  size_t n = 0;
  uint8_t *d = hal_file_load(path, &n, MAX_FONT);
  if (!d) return false;
  bool good = n >= 32 && !memcmp(d, "TFN1", 4) && d[4] == 1;
  if (good) {
    uint16_t ng = rd16(d + 14), nk = rd16(d + 16);
    uint32_t go = rd32(d + 20), ko = rd32(d + 24), bo = rd32(d + 28);
    good = go + 12u * ng <= n && ko + 6u * nk <= n && bo <= n && ng > 0;
    if (good) {
      data = d; size = n;
      px = d[5]; style = d[6];
      ascent = (int16_t)rd16(d + 8); descent = (int16_t)rd16(d + 10); line = rd16(d + 12);
      nGlyphs = ng; nKerns = nk;
      glyphs = d + go; kerns = d + ko; bitmaps = d + bo;
    }
  }
  if (!good) { hal_log("[tfn] not a font: %s\n", path); hal_file_free(d); }
  return good;
}

void Tfn::unload() {
  if (data) hal_file_free(data);
  data = nullptr; size = 0; nGlyphs = nKerns = 0;
}

bool Tfn::find(uint32_t cp, TfnGlyph &g) const {
  int lo = 0, hi = nGlyphs - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    const uint8_t *e = glyphs + 12 * mid;
    uint16_t c = rd16(e);
    if (c == cp) {
      g.cp = c; g.adv16 = rd16(e + 2); g.w = e[4]; g.h = e[5]; g.x = (int8_t)e[6]; g.y = (int8_t)e[7];
      uint32_t off = rd32(e + 8);
      g.bits = g.w && g.h && bitmaps + off + (size_t)((g.w + 1) / 2) * g.h <= data + size ? bitmaps + off : nullptr;
      if (!g.bits) g.w = g.h = 0;
      return true;
    }
    if (c < cp) lo = mid + 1; else hi = mid - 1;
  }
  return false;
}

bool Tfn::glyph(uint32_t cp, TfnGlyph &g) const {
  if (!data) return false;
  if (cp == 0xA0) cp = ' ';
  if (cp <= 0xFFFF && find(cp, g)) return true;
  if (find('?', g)) return true;
  memset(&g, 0, sizeof g);
  return true;
}

int Tfn::kern16(uint32_t a, uint32_t b) const {
  if (!nKerns || a > 0xFFFF || b > 0xFFFF) return 0;
  uint32_t key = a << 16 | b;
  int lo = 0, hi = nKerns - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    const uint8_t *e = kerns + 6 * mid;
    uint32_t k = (uint32_t)rd16(e) << 16 | rd16(e + 2);
    if (k == key) return (int16_t)rd16(e + 4);
    if (k < key) lo = mid + 1; else hi = mid - 1;
  }
  return 0;
}

uint32_t utf8Next(const char *&p, const char *end) {
  uint8_t c = (uint8_t)*p++;
  if (c < 0x80) return c;
  int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : -1;
  if (more < 0) return '?';
  uint32_t cp = c & (0x3F >> more);
  for (int i = 0; i < more; i++) {
    if (p >= end || ((uint8_t)*p & 0xC0) != 0x80) return '?';
    cp = cp << 6 | ((uint8_t)*p++ & 0x3F);
  }
  return cp;
}

int Tfn::width16(const char *s, int n) const {
  const char *p = s, *end = s + n;
  int w = 0;
  uint32_t prev = 0;
  TfnGlyph g;
  while (p < end) {
    uint32_t cp = utf8Next(p, end);
    if (!glyph(cp, g)) return 0;
    if (prev) w += kern16(prev, cp);
    w += g.adv16;
    prev = cp;
  }
  return w;
}

uint16_t rgb565Mix(uint16_t a, uint16_t b, int t) {
  int r = ((a >> 11) * (15 - t) + (b >> 11) * t + 7) / 15;
  int gg = (((a >> 5) & 63) * (15 - t) + ((b >> 5) & 63) * t + 7) / 15;
  int bl = ((a & 31) * (15 - t) + (b & 31) * t + 7) / 15;
  return r << 11 | gg << 5 | bl;
}

void tfnDrawGlyph(Canvas &g, const TfnGlyph &gl, int x, int y, uint16_t color) {
  if (!gl.bits) return;
  uint16_t *fb = g.getFramebuffer();
  const int W = g.width(), H = g.height();
  int rowBytes = (gl.w + 1) / 2;
  for (int yy = 0; yy < gl.h; yy++) {
    int py = y + gl.y + yy;
    if (py < 0 || py >= H) continue;
    const uint8_t *row = gl.bits + rowBytes * yy;
    uint16_t *line = fb + py * W;
    for (int xx = 0; xx < gl.w; xx++) {
      int v = xx & 1 ? row[xx >> 1] & 15 : row[xx >> 1] >> 4;
      if (!v) continue;
      int px = x + gl.x + xx;
      if (px < 0 || px >= W) continue;
      line[px] = v == 15 ? color : rgb565Mix(line[px], color, v);
    }
  }
}

int tfnDraw(Canvas &g, const Tfn &f, int x16, int y, const char *s, int n, uint16_t color) {
  const char *p = s, *end = s + n;
  uint32_t prev = 0;
  TfnGlyph gl;
  while (p < end) {
    uint32_t cp = utf8Next(p, end);
    if (!f.glyph(cp, gl)) break;
    if (prev) x16 += f.kern16(prev, cp);
    tfnDrawGlyph(g, gl, (x16 + 8) >> 4, y, color);
    x16 += gl.adv16;
    prev = cp;
  }
  return x16;
}

static const char *STYLE_NAME[4] = {"r", "i", "b", "bi"};

bool TfnSet::load(const char *fc, int size) {
  if (ok() && px == size && !strcmp(face, fc)) return true;
  unload();
  char path[96];
  bool custom = strcmp(fc, "literata") && strcmp(fc, "atkinson");
  for (int s = 0; s < 4; s++) {
    if (custom) snprintf(path, sizeof path, "/books/fonts/custom/%s/%s-%s-%d.tfn", fc, fc, STYLE_NAME[s], size);
    else snprintf(path, sizeof path, "/books/fonts/%s-%s-%d.tfn", fc, STYLE_NAME[s], size);
    f[s].load(path);
  }
  if (!ok()) { unload(); return false; }
  snprintf(face, sizeof face, "%s", fc);
  px = size;
  return true;
}

void TfnSet::unload() {
  for (auto &x : f) x.unload();
  face[0] = 0; px = 0;
}
