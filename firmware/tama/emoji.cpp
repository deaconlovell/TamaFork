// Emoji in UI text (decision 126). See emoji.h; the file's layout is in tools/fonts/make_emoji.py.
#include "emoji.h"
#include "hal.h"
#include "tfn.h"
#include <stdlib.h>

static uint8_t *head = nullptr;    // the header, offsets and keys: kept in PSRAM once read
static const uint32_t *keyOff = nullptr;
static const char *keys = nullptr;
static int count = 0;
static uint32_t glyphsAt = 0, glyphBytes = 0;
static uint8_t sizes[2];
static bool tried = false;

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static bool load() {
  if (tried) return count > 0;
  tried = true;
  HalFile *f = hal_fopen(EMOJI_PATH);
  if (!f) return false;
  uint8_t h[24];
  bool ok = hal_fread(f, h, 24) == 24 && !memcmp(h, "TEM1", 4);
  uint32_t n = ok ? (h[4] | h[5] << 8) : 0, kAt = rd32(h + 8), kLen = rd32(h + 12);
  glyphsAt = rd32(h + 16);
  glyphBytes = rd32(h + 20);
  sizes[0] = h[6];
  sizes[1] = h[7];
  ok = ok && n && kAt == 24 + 4 * n && glyphsAt >= kAt + kLen && kAt + kLen < 512 * 1024 &&
       glyphBytes == (uint32_t)(sizes[0] * sizes[0] * 5 / 2 + sizes[1] * sizes[1] * 5 / 2);
  if (ok) {
    head = (uint8_t *)malloc(kAt + kLen + 1);   // over 4 KB: PSRAM
    ok = head && hal_fseek(f, 0) && hal_fread(f, head, kAt + kLen) == (int)(kAt + kLen);
  }
  hal_fclose(f);
  if (!ok) { free(head); head = nullptr; return false; }
  head[kAt + kLen] = 0;
  keyOff = (const uint32_t *)(head + 24);
  keys = (const char *)head + kAt;
  count = (int)n;
  hal_log("[emoji] %d emoji\n", count);
  return true;
}

int emojiCount() { load(); return count; }

// A small cache of drawn emoji (each both sizes), the least lately used going first.
static const int SLOTS = 24;
static int slotIdx[SLOTS];
static uint32_t slotUsed[SLOTS], useTick = 0;
static uint8_t *slotData = nullptr;

void emojiReset() {
  free(head);
  head = nullptr;
  keyOff = nullptr;
  keys = nullptr;
  count = 0;
  tried = false;
  for (int i = 0; i < SLOTS; i++) slotIdx[i] = -1;
}

static const uint8_t *glyph(int idx) {
  if (!slotData) {
    slotData = (uint8_t *)malloc(SLOTS * glyphBytes);
    if (!slotData) return nullptr;
    for (int i = 0; i < SLOTS; i++) slotIdx[i] = -1;
  }
  int old = 0;
  for (int i = 0; i < SLOTS; i++) {
    if (slotIdx[i] == idx) { slotUsed[i] = ++useTick; return slotData + i * glyphBytes; }
    if (slotUsed[i] < slotUsed[old]) old = i;
  }
  uint8_t *d = slotData + old * glyphBytes;
  slotIdx[old] = -1;
  HalFile *f = hal_fopen(EMOJI_PATH);
  if (!f) return nullptr;
  bool ok = hal_fseek(f, glyphsAt + (uint32_t)idx * glyphBytes) && hal_fread(f, d, glyphBytes) == (int)glyphBytes;
  hal_fclose(f);
  if (!ok) return nullptr;
  slotIdx[old] = idx;
  slotUsed[old] = ++useTick;
  return d;
}

bool emojiCodepoint(uint32_t cp) {
  return cp >= 0x1F000 || (cp >= 0x2000 && cp < 0x2C00) || cp == 0xFE0F || cp == 0x20E3 || cp == 0x200D ||
         cp == 0x3030 || cp == 0x303D || cp == 0x3297 || cp == 0x3299 || cp == 0xA9 || cp == 0xAE;
}

static int find(const char *key, int n) {   // the emoji whose key is these n bytes, or -1
  int lo = 0, hi = count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    const char *k = keys + keyOff[mid];
    int c = strncmp(k, key, n);
    if (!c) c = k[n] ? 1 : 0;   // the key is longer
    if (!c) return mid;
    if (c < 0) lo = mid + 1; else hi = mid - 1;
  }
  return -1;
}

int emojiAt(const char *s, int &len) {
  // the characters from s, up to 10 of them (an emoji's longest), with U+FE0F left out of the key
  char key[48];
  int kEnd[10], sEnd[10], n = 0, k = 0;
  const char *p = s;
  while (n < 10 && *p) {
    const char *at = p;
    uint32_t cp = utf8Next(p, p + 4);
    if (cp == 0xFE0F) { if (n) sEnd[n - 1] = (int)(p - s); continue; }
    if (n && cp < 0x80) break;   // an emoji only begins with plain text (a keycap's digit)
    if (n && !emojiCodepoint(cp) && !(cp >= 0xE0020 && cp <= 0xE007F)) break;
    int b = (int)(p - at);
    if (k + b > (int)sizeof key) break;
    memcpy(key + k, at, b);
    k += b;
    kEnd[n] = k;
    sEnd[n] = (int)(p - s);
    n++;
  }
  if (!n) { len = 1; return -1; }
  if (load())
    for (int i = n; i > 0; i--) {
      if (i == 1 && (unsigned char)s[0] < 0x80) break;   // a digit alone is just a digit
      int e = find(key, kEnd[i - 1]);
      if (e >= 0) { len = sEnd[i - 1]; return e; }
    }
  len = sEnd[0];   // not an emoji (or no file): leave this one character out
  if ((unsigned char)s[0] < 0x80) len = 1;
  return -1;
}

void emojiDraw(Canvas &g, int idx, int x, int y, int px, bool silhouette, uint16_t c) {
  if (idx < 0 || idx >= count || px <= 0) return;
  const uint8_t *d = glyph(idx);
  if (!d) return;
  // the source size that scales most cleanly: one that divides px, else the bigger
  int si = px % sizes[1] == 0 ? 1 : px % sizes[0] == 0 ? 0 : px < sizes[1] ? 0 : 1;
  if (si == 0 && px > sizes[0] && px % sizes[0]) si = 1;
  int s = sizes[si];
  if (si) d += sizes[0] * sizes[0] * 5 / 2;
  const uint8_t *alpha = d + s * s * 2;
  uint16_t *fb = g.getFramebuffer();
  int W = g.width(), H = g.height();
  for (int dy = 0; dy < px; dy++) {
    int yy = y + dy;
    if (yy < 0 || yy >= H) continue;
    int sy = dy * s / px;
    for (int dx = 0; dx < px; dx++) {
      int xx = x + dx;
      if (xx < 0 || xx >= W) continue;
      int i = sy * s + dx * s / px;
      int a = alpha[i >> 1];
      a = i & 1 ? a & 15 : a >> 4;
      if (!a) continue;
      uint16_t &o = fb[yy * W + xx];
      if (silhouette) { if (a >= 6) o = c; continue; }
      uint16_t v = d[i * 2] | d[i * 2 + 1] << 8;
      if (a == 15) { o = v; continue; }
      int r = ((v >> 11) * a + (o >> 11) * (15 - a)) / 15;
      int gg = (((v >> 5) & 63) * a + ((o >> 5) & 63) * (15 - a)) / 15;
      int b = ((v & 31) * a + (o & 31) * (15 - a)) / 15;
      o = (uint16_t)(r << 11 | gg << 5 | b);
    }
  }
}
