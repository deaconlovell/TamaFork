// Desktop stand-in for Arduino_Canvas: the same drawing calls, into an RGB565
// framebuffer. Drawing code adapted from upstream's tools/emu/Arduino_GFX_Library.h;
// the 5x7 font (tools/emu/font.cpp) is Adafruit's, BSD licence.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include <algorithm>

extern const uint8_t GLCD_FONT[];

class Canvas {
public:
  Canvas(int w, int h) : w_(w), h_(h), fb(w * h, 0), owner(w * h, 0) {}
  // The text check (decision 132): which text run each pixel shows (0: not text). A run drawn
  // onto pixels another run still shows calls onOverlap.
  int textRun = 0;
  void (*onOverlap)(int was, int now) = nullptr;
  void ownerClear() { std::fill(owner.begin(), owner.end(), 0); }
  int width() const { return w_; }
  int height() const { return h_; }
  const uint16_t *buffer() const { return fb.data(); }
  uint16_t *getFramebuffer() { return fb.data(); }  // as on the real Arduino_Canvas
  uint16_t pixel(int x, int y) const { return fb[(size_t)y * w_ + x]; }

  void fillScreen(uint16_t c) { std::fill(fb.begin(), fb.end(), c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) {
    if (w < 0) { x += w; w = -w; }
    if (h < 0) { y += h; h = -h; }
    int x0 = std::max(x, 0), y0 = std::max(y, 0), x1 = std::min(x + w, w_), y1 = std::min(y + h, h_);
    for (int j = y0; j < y1; j++)
      for (int i = x0; i < x1; i++) { own((size_t)j * w_ + i, c); fb[(size_t)j * w_ + i] = c; }
  }
  void drawPixel(int x, int y, uint16_t c) { px(x, y, c); }
  void drawFastHLine(int x, int y, int w, uint16_t c) { fillRect(x, y, w, 1, c); }
  void drawFastVLine(int x, int y, int h, uint16_t c) { fillRect(x, y, 1, h, c); }
  void drawRect(int x, int y, int w, int h, uint16_t c) {
    fillRect(x, y, w, 1, c); fillRect(x, y + h - 1, w, 1, c);
    fillRect(x, y, 1, h, c); fillRect(x + w - 1, y, 1, h, c);
  }
  void fillCircle(int x0, int y0, int r, uint16_t c) {
    for (int y = -r; y <= r; y++)
      for (int x = -r; x <= r; x++)
        if (x * x + y * y <= r * r) px(x0 + x, y0 + y, c);
  }
  void drawCircle(int x0, int y0, int r, uint16_t c) {
    if (r <= 0) return;
    int f = 1 - r, ddx = 1, ddy = -2 * r, x = 0, y = r;
    px(x0, y0 + r, c); px(x0, y0 - r, c); px(x0 + r, y0, c); px(x0 - r, y0, c);
    while (x < y) {
      if (f >= 0) { y--; ddy += 2; f += ddy; }
      x++; ddx += 2; f += ddx;
      px(x0 + x, y0 + y, c); px(x0 - x, y0 + y, c); px(x0 + x, y0 - y, c); px(x0 - x, y0 - y, c);
      px(x0 + y, y0 + x, c); px(x0 - y, y0 + x, c); px(x0 + y, y0 - x, c); px(x0 - y, y0 - x, c);
    }
  }
  static bool inRR(int x, int y, int rx, int ry, int w, int h, int r) {
    if (x < rx || y < ry || x >= rx + w || y >= ry + h) return false;
    int dx = 0, dy = 0;
    if (x < rx + r) dx = rx + r - x; else if (x >= rx + w - r) dx = x - (rx + w - r - 1);
    if (y < ry + r) dy = ry + r - y; else if (y >= ry + h - r) dy = y - (ry + h - r - 1);
    return dx == 0 || dy == 0 || dx * dx + dy * dy <= r * r;
  }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
    r = std::min(r, std::min(w / 2, h / 2));
    for (int j = y; j < y + h; j++)
      for (int i = x; i < x + w; i++)
        if (inRR(i, j, x, y, w, h, r)) px(i, j, c);
  }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
    r = std::min(r, std::min(w / 2, h / 2));
    for (int j = y; j < y + h; j++)
      for (int i = x; i < x + w; i++)
        if (inRR(i, j, x, y, w, h, r) && !inRR(i, j, x + 1, y + 1, w - 2, h - 2, r)) px(i, j, c);
  }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) {
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
      px(x0, y0, c);
      if (x0 == x1 && y0 == y1) break;
      int e2 = 2 * err;
      if (e2 >= dy) { err += dy; x0 += sx; }
      if (e2 <= dx) { err += dx; y0 += sy; }
    }
  }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
    int minx = std::min({x0, x1, x2}), maxx = std::max({x0, x1, x2});
    int miny = std::min({y0, y1, y2}), maxy = std::max({y0, y1, y2});
    auto s = [](int ax, int ay, int bx, int by, int cx, int cy) { return (ax - cx) * (by - cy) - (bx - cx) * (ay - cy); };
    for (int y = miny; y <= maxy; y++)
      for (int x = minx; x <= maxx; x++) {
        int d1 = s(x, y, x0, y0, x1, y1), d2 = s(x, y, x1, y1, x2, y2), d3 = s(x, y, x2, y2, x0, y0);
        bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
        if (!(neg && pos)) px(x, y, c);
      }
  }

  // text: the classic 5x7 font, 6*size per character, like Arduino_GFX
  void setTextColor(uint16_t c) { tc = c; }
  void setTextSize(uint8_t s) { ts = s ? s : 1; }
  void setCursor(int x, int y) { cx = x; cy = y; }
  void print(char ch) {
    if (ch == '\n') { cy += 8 * ts; cx = 0; return; }
    const uint8_t *g = GLCD_FONT + (uint8_t)ch * 5;
    for (int i = 0; i < 5; i++) {
      uint8_t line = g[i];
      for (int j = 0; j < 8; j++, line >>= 1)
        if (line & 1) fillRect(cx + i * ts, cy + j * ts, ts, ts, tc);
    }
    cx += 6 * ts;
  }
  void print(const char *s) { while (*s) print(*s++); }
  template <typename... A> void printf(const char *f, A... a) {
    char buf[256];
    snprintf(buf, sizeof buf, f, a...);
    print(buf);
  }

private:
  std::vector<int> owner;
  std::vector<uint16_t> ownerCol;   // the colour a letter left there: gone if something was copied over it
  void own(size_t p, uint16_t c) {
    if (ownerCol.size() != fb.size()) ownerCol.assign(fb.size(), 0);
    if ((owner[p] & 1) && fb[p] != ownerCol[p]) owner[p] = 0;
    // textRun: a run's number * 2, + 1 for its letters (not its outline). Only covered letters count.
    if ((textRun & 1) && (owner[p] & 1) && (owner[p] >> 1) != (textRun >> 1) && onOverlap) onOverlap(owner[p] >> 1, textRun >> 1);
    owner[p] = textRun;
    ownerCol[p] = c;
  }

  int w_, h_;
  std::vector<uint16_t> fb;
  int cx = 0, cy = 0;
  uint16_t tc = 0xFFFF;
  uint8_t ts = 1;
  void px(int x, int y, uint16_t c) {
    if (x >= 0 && y >= 0 && x < w_ && y < h_) { own((size_t)y * w_ + x, c); fb[(size_t)y * w_ + x] = c; }
  }
};
