#include "room.h"
#include "hal.h"
#include "room_data.h"
#include <string.h>

// ---------------------------------------------------------------- light
Light lightAt(const DateTime &t) {
  if (t.h >= 8 && t.h < 18) return LIGHT_DAY;
  if ((t.h >= 6 && t.h < 8) || (t.h >= 18 && t.h < 20)) return LIGHT_GOLDEN;
  return LIGHT_NIGHT;
}

const char *lightName(Light l) {
  static const char *const n[] = {"day", "dawn/dusk", "night"};
  return l < LIGHT_COUNT ? n[l] : "?";
}

struct LightLook {
  int mr, mg, mb;     // the room's colour, times this / 256
  int ar, ag, ab;     // then plus this
  uint8_t pr, pg, pb; // the patch of light under the window
  int pa;             // its strength (/256)
  int shift;          // how far right of the window the patch lands
  int sr, sg, sb;     // tint for sprites
};
static const LightLook LOOK[LIGHT_COUNT] = {
  {256, 256, 256, 0, 0, 0, 255, 240, 200, 80, 38, 256, 256, 256},  // day
  {250, 205, 170, 14, 4, 0, 255, 165, 80, 110, 70, 256, 228, 200},  // dawn/dusk: warm and low
  {92, 104, 160, 0, 0, 6, 150, 170, 255, 46, 30, 170, 180, 230},     // night: blue, moonlight
};

void lightSpriteTint(Light l, int &r, int &g, int &b) {
  const LightLook &k = LOOK[l < LIGHT_COUNT ? l : LIGHT_DAY];
  r = k.sr; g = k.sg; b = k.sb;
}

// ---------------------------------------------------------------- style
static int wallpaper = 0, flooring = 0;
int roomWallpaperCount() { return ROOM_WALLPAPERS; }
int roomFloorCount() { return ROOM_FLOORS; }
const char *roomWallpaperName(int i) { return i >= 0 && i < ROOM_WALLPAPERS ? ROOM_WALLPAPER_NAMES[i] : "?"; }
const char *roomFloorName(int i) { return i >= 0 && i < ROOM_FLOORS ? ROOM_FLOOR_NAMES[i] : "?"; }
void roomStyle(int w, int f) {
  if (w >= 0 && w < ROOM_WALLPAPERS) wallpaper = w;
  if (f >= 0 && f < ROOM_FLOORS) flooring = f;
}
int roomHeight() { return ROOM_H; }
int roomFloorTop() { return ROOM_FLOOR_Y; }

// ---------------------------------------------------------------- drawing
static const int WIN_X = 22, WIN_Y = 52;   // the window, in room coordinates
static const int PANEL_X0 = 12;            // shifts the wainscot panels so they sit evenly

static inline void unpack(uint16_t c, int &r, int &g, int &b) {
  r = (c >> 11) << 3; g = ((c >> 5) & 63) << 2; b = (c & 31) << 3;
  r |= r >> 5; g |= g >> 6; b |= b >> 5;
}
static inline uint16_t pack(int r, int g, int b) {
  r = r < 0 ? 0 : r > 255 ? 255 : r;
  g = g < 0 ? 0 : g > 255 ? 255 : g;
  b = b < 0 ? 0 : b > 255 ? 255 : b;
  return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}
static inline int lerp(int a, int b, int t, int n) { return a + (b - a) * t / n; }

// The sky seen through the glass at (u, v) of the window picture.
static uint16_t sky(Light l, int u, int v) {
  int n = ROOM_WIN_H;
  switch (l) {
    case LIGHT_DAY: {
      int du = u - 40, dv = v - 18;  // a small cloud
      if ((du * du) / 3 + dv * dv * 2 < 40 || ((du + 7) * (du + 7)) / 2 + (dv - 2) * (dv - 2) * 2 < 30)
        return pack(250, 252, 255);
      return pack(lerp(80, 175, v, n), lerp(160, 220, v, n), lerp(235, 252, v, n));
    }
    case LIGHT_GOLDEN: {
      int du = u - 34, dv = v - 44;  // the sun, low
      if (du * du + dv * dv < 42) return pack(255, 236, 140);
      if (v < n / 2) return pack(lerp(130, 245, v, n / 2), lerp(120, 150, v, n / 2), lerp(200, 140, v, n / 2));
      return pack(255, lerp(150, 210, v - n / 2, n / 2), lerp(140, 120, v - n / 2, n / 2));
    }
    default: {
      int du = u - 20, dv = v - 16;  // a crescent moon and a few stars
      if (du * du + dv * dv < 30 && (du + 3) * (du + 3) + (dv - 2) * (dv - 2) >= 22) return pack(250, 245, 210);
      uint32_t h = (uint32_t)(u * 73856093u) ^ (uint32_t)(v * 19349663u);
      if (h % 37 == 0) return pack(230, 230, 255);
      return pack(lerp(10, 40, v, n), lerp(14, 52, v, n), lerp(45, 100, v, n));
    }
  }
}

// Is the window picture glass at (u, v)? Used to cast the panes' light onto the floor.
static inline bool glassAt(int u, int v) {
  if (u < 0 || v < 0 || u >= ROOM_WIN_W || v >= ROOM_WIN_H) return false;
  return ROOM_WIN[v * ROOM_WIN_W + u] == ROOM_WIN_GLASS;
}

static uint16_t *cache = nullptr;
static int cacheKey = -1;

static void compose(Light l) {
  const LightLook &k = LOOK[l];
  const uint16_t *wpal = ROOM_TILE_PALS[wallpaper], *fpal = ROOM_FLOOR_PALS[flooring];
  // the glass's rows, so the light patch can be the window's shape squashed onto the floor
  int gTop = ROOM_WIN_H, gBot = 0;
  for (int v = 0; v < ROOM_WIN_H; v++)
    for (int u = 0; u < ROOM_WIN_W; u++)
      if (glassAt(u, v)) { if (v < gTop) gTop = v; if (v > gBot) gBot = v; }
  const int patchTop = ROOM_FLOOR_Y + 4, patchH = 34;
  for (int y = 0; y < ROOM_H; y++) {
    for (int x = 0; x < ROOM_W; x++) {
      uint16_t c;
      bool lit = true;  // false: the sky, which keeps its own colours
      int wu = x - WIN_X, wv = y - WIN_Y;
      uint16_t w = (wu >= 0 && wv >= 0 && wu < ROOM_WIN_W && wv < ROOM_WIN_H) ? ROOM_WIN[wv * ROOM_WIN_W + wu] : ROOM_WIN_KEY;
      if (w == ROOM_WIN_GLASS) { c = sky(l, wu, wv); lit = false; }
      else if (w != ROOM_WIN_KEY) c = w;
      else if (y < ROOM_WALL_Y) c = ROOM_CROWN[y * ROOM_CROWN_W + x % ROOM_CROWN_W];
      else if (y < ROOM_WAINS_Y)
        c = wpal[ROOM_TILE[((y - ROOM_WALL_Y) % ROOM_TILE_H) * ROOM_TILE_W + x % ROOM_TILE_W]];
      else if (y < ROOM_FLOOR_Y)
        c = ROOM_WAINS[(y - ROOM_WAINS_Y) * ROOM_WAINS_W + (x + PANEL_X0) % ROOM_WAINS_W];
      else c = fpal[ROOM_FLOOR[(y - ROOM_FLOOR_Y) * ROOM_W + x]];
      if (lit) {
        int r, g, b;
        unpack(c, r, g, b);
        r = r * k.mr / 256 + k.ar; g = g * k.mg / 256 + k.ag; b = b * k.mb / 256 + k.ab;
        // the light through the panes, slanting across the floor
        if (y >= patchTop && y < patchTop + patchH) {
          int t = y - patchTop;
          int v = gTop + t * (gBot - gTop + 1) / patchH;
          int u = (x - WIN_X - k.shift - t * k.shift / 3 / patchH) * 3 / 4;  // a little wider, a little slanted
          if (glassAt(u, v)) {
            int a = k.pa * (patchH - t / 2) / patchH;  // fades a little toward the room
            r += k.pr * a / 256; g += k.pg * a / 256; b += k.pb * a / 256;
          }
        }
        c = pack(r, g, b);
      }
      cache[y * ROOM_W + x] = c;
    }
  }
}

void roomDraw(Canvas &g, int y0, Light l) {
  if (l >= LIGHT_COUNT) l = LIGHT_DAY;
  if (!cache) cache = (uint16_t *)hal_big_alloc(ROOM_W * ROOM_H * sizeof(uint16_t));
  if (!cache) { g.fillRect(0, y0, ROOM_W, ROOM_H, 0); return; }
  int key = (wallpaper * 16 + flooring) * 4 + l;
  if (key != cacheKey) { compose(l); cacheKey = key; }
  uint16_t *fb = g.getFramebuffer();
  int H = g.height();
  for (int y = 0; y < ROOM_H; y++) {
    int sy = y0 + y;
    if (sy >= 0 && sy < H) memcpy(fb + sy * g.width(), cache + y * ROOM_W, ROOM_W * sizeof(uint16_t));
  }
}
