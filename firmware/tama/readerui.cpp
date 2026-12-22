#include "readerui.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "hal.h"
#include "ui.h"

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
