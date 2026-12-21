#include "readerui.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "hal.h"
#include "ui.h"

int uiWidth(const Tfn &f, const char *s) { return f.ok() ? f.width16(s, strlen(s)) / 16 : 6 * (int)strlen(s); }

void uiTextLive(Canvas &g, const Tfn &f, int x, int y, const char *s, uint16_t c, int maxW) {
  int n = strlen(s), over = f.ok() ? (f.width16(s, n) + 15) / 16 - (maxW - x) : 0;
  if (over <= 0) { uiText(g, f, x, y, s, c, maxW); return; }
  // slide it (decision 132): draw it shifted, then put back what it drew outside x..maxW
  int off = textSlide(s, x, y, over + 1);
  int y0 = y - f.ascent - 1, y1 = y + f.descent + 1, W = g.width();
  if (y0 < 0) y0 = 0;
  if (y1 > g.height()) y1 = g.height();
  int left = x, right = W - maxW > 0 ? W - maxW : 0;
  uint16_t *fb = g.getFramebuffer(), *keep = (uint16_t *)malloc(sizeof(uint16_t) * (left + right) * (y1 - y0 > 0 ? y1 - y0 : 1));
  if (!keep) { uiText(g, f, x, y, s, c, maxW); return; }
  for (int r = y0, k = 0; r < y1; r++) {
    memcpy(keep + k, fb + r * W, left * 2); k += left;
    memcpy(keep + k, fb + r * W + maxW, right * 2); k += right;
  }
  tfnDraw(g, f, (x - off) * 16, y, s, n, c);
  for (int r = y0, k = 0; r < y1; r++) {
    memcpy(fb + r * W, keep + k, left * 2); k += left;
    memcpy(fb + r * W + maxW, keep + k, right * 2); k += right;
  }
  free(keep);
}
void uiText(Canvas &g, const Tfn &f, int x, int y, const char *s, uint16_t c, int maxW) {
  if (!f.ok()) { g.setTextColor(c); g.setTextSize(1); g.setCursor(x, y - 8); g.print(s); return; }
  int n = strlen(s);
  bool cut = false;
  int ell = f.width16("\xE2\x80\xA6", 3);
  while (n > 0 && f.width16(s, n) + (cut ? ell : 0) > (maxW - x) * 16) {
    n--;
    while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    cut = true;
  }
  while (cut && n > 0 && s[n - 1] == ' ') n--;
  int x16 = tfnDraw(g, f, x * 16, y, s, n, c);
  if (cut) tfnDraw(g, f, x16, y, "\xE2\x80\xA6", 3, c);
}

int uiLines(Canvas &g, const Tfn &f, int x, int y, const char *s, uint16_t c, int maxW, int maxLines, bool live) {
  int lines = 0;
  while (*s && lines < maxLines) {
    while (*s == ' ') s++;
    int n = strlen(s), w = (maxW - x) * 16;
    if (lines == maxLines - 1 || !f.ok() || f.width16(s, n) <= w) {
      if (live) uiTextLive(g, f, x, y, s, c, maxW); else uiText(g, f, x, y, s, c, maxW);
      return lines + 1;
    }
    int brk = 0;
    for (int i = 1; i < n; i++)
      if (s[i] == ' ' && f.width16(s, i) <= w) brk = i;
    if (!brk) { if (live) uiTextLive(g, f, x, y, s, c, maxW); else uiText(g, f, x, y, s, c, maxW); return lines + 1; }
    char part[128];
    snprintf(part, sizeof part, "%.*s", brk < 127 ? brk : 127, s);
    uiText(g, f, x, y, part, c, maxW);
    s += brk + 1;
    y += f.line;
    lines++;
  }
  return lines;
}

bool uiLoadThumb(const char *id, std::vector<uint16_t> &px) {
  char path[48];
  snprintf(path, sizeof path, "/books/thumbs/%s.565", id);
  size_t n = 0;
  uint8_t *raw = hal_file_load(path, &n, 60 * 90 * 2);
  if (!raw) return false;
  bool ok = n == 60 * 90 * 2;
  if (ok) { px.resize(60 * 90); memcpy(px.data(), raw, n); }   // little-endian, as the ESP32 and the PC are
  hal_file_free(raw);
  return ok;
}

void uiPixels(Canvas &g, int x, int y, const uint16_t *px, int w, int h, int scale2) {
  int W = w * scale2 / 2, H = h * scale2 / 2;
  for (int yy = 0; yy < H; yy++) {
    const uint16_t *row = px + (yy * 2 / scale2) * w;
    for (int xx = 0; xx < W; xx++) g.drawPixel(x + xx, y + yy, row[xx * 2 / scale2]);
  }
}

void uiNoCover(Canvas &g, const Tfn &f, int x, int y, int w, int h, const char *id, const char *title) {
  uint32_t k = 0;
  for (const char *p = id; *p; p++) k = k * 31 + (uint8_t)*p;
  static const uint16_t SHADES[] = {RGB565(176, 74, 58), RGB565(58, 110, 150), RGB565(70, 130, 90), RGB565(150, 100, 40),
                                    RGB565(110, 70, 140), RGB565(60, 60, 70), RGB565(160, 60, 100), RGB565(40, 120, 120)};
  uint16_t bg = SHADES[k % 8];
  g.fillRect(x, y, w, h, bg);
  g.drawRect(x + 3, y + 3, w - 6, h - 6, RGB565(250, 240, 220));
  uiLines(g, f, x + 7, y + 8 + f.ascent, title, RGB565(255, 250, 240), x + w - 6, (h - 16) / (f.line ? f.line : 10));
}

void uiToast(Canvas &g, const Tfn &f, const ReaderTheme &t, int y, const char *msg) {
  int w = uiWidth(f, msg) + 20, x = (SCREEN_W - w) / 2;
  if (x < 4) x = 4;
  g.fillRoundRect(x, y, w, f.line + 10, 6, t.text);
  uiText(g, f, x + 10, y + 5 + f.ascent, msg, t.bg, SCREEN_W - 4);
}
