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
static const int HUD_ROW = 20, HINT_ROW = 296;  // the screen rows between the HUD and the hint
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

static const int EXTRA = 24;               // floor rows below the room, for the full-screen view
static const int CACHE_H = ROOM_H + EXTRA;
// Each room is composed once into its own buffer and reused until its style or light changes.
static uint16_t *caches[ROOM_KINDS];
static int cacheKeys[ROOM_KINDS] = {-1, -1, -1, -1, -1, -1};
static int partKeys[ROOM_KINDS] = {-1, -1, -1, -1, -1, -1}, partRows[ROOM_KINDS];  // composed ahead, part-way

// The furniture's colour at (x, y), or ROOM_WIN_KEY if there is none. `glowing` = part of a
// lamp's shade, which shines rather than taking the room's light.
static uint16_t decorAt(RoomKind kind, int x, int y, bool &glowing) {
  glowing = false;
  if (kind >= ROOM_KINDS) return ROOM_WIN_KEY;
  const RoomLook &look = ROOM_LOOKS[kind];
  for (int i = look.count - 1; i >= 0; i--) {  // the front-most first
    const RoomDecor &d = look.decor[i];
    int u = x - d.x, v = y - d.y;
    if (u < 0 || v < 0 || u >= d.w || v >= d.h) continue;
    uint16_t c = d.px[v * d.w + u];
    if (c == ROOM_WIN_KEY) continue;
    glowing = d.gx >= 0 && v < d.gy + 14;
    return c;
  }
  return ROOM_WIN_KEY;
}

// Rows y0..y1-1 of the room into the room buffer (a miniature needs only its band).
// Into dst, whose first row is room row dstY0 (Home and the zoom: the room buffer, from row 0).
static void compose(Light l, RoomKind kind, int y0, int y1, uint16_t *dst, int dstY0) {
  const LightLook &k = LOOK[l];
  const RoomLook &look = ROOM_LOOKS[kind];
  int wi = look.wall < 0 ? wallpaper : look.wall, fi = look.floor < 0 ? flooring : look.floor;
  const uint16_t *wpal = ROOM_TILE_PALS[wi], *fpal = ROOM_FLOOR_PALS[fi];
  // the glass's rows, so the light patch can be the window's shape squashed onto the floor
  int gTop = ROOM_WIN_H, gBot = 0;
  for (int v = 0; v < ROOM_WIN_H; v++)
    for (int u = 0; u < ROOM_WIN_W; u++)
      if (glassAt(u, v)) { if (v < gTop) gTop = v; if (v > gBot) gBot = v; }
  const int patchTop = ROOM_FLOOR_Y + 4, patchH = 34;
  const int floorH = ROOM_H - ROOM_FLOOR_Y;
  for (int y = y0; y < y1; y++) {
    for (int x = 0; x < ROOM_W; x++) {
      uint16_t c;
      bool lit = true;  // false: the sky, which keeps its own colours
      int wu = x - WIN_X, wv = y - WIN_Y;
      uint16_t w = (wu >= 0 && wv >= 0 && wu < ROOM_WIN_W && wv < ROOM_WIN_H) ? ROOM_WIN[wv * ROOM_WIN_W + wu] : ROOM_WIN_KEY;
      bool glowing;
      uint16_t d = decorAt(kind, x, y, glowing);
      if (d != ROOM_WIN_KEY) { c = d; lit = !(glowing && l == LIGHT_NIGHT); }
      else if (w == ROOM_WIN_GLASS) { c = sky(l, wu, wv); lit = false; }
      else if (w != ROOM_WIN_KEY) c = w;
      else if (y < ROOM_WALL_Y) c = ROOM_CROWN[y * ROOM_CROWN_W + x % ROOM_CROWN_W];
      else if (y < ROOM_WAINS_Y)
        c = wpal[ROOM_TILE[((y - ROOM_WALL_Y) % ROOM_TILE_H) * ROOM_TILE_W + x % ROOM_TILE_W]];
      else if (y < ROOM_FLOOR_Y)
        c = ROOM_WAINS[(y - ROOM_WAINS_Y) * ROOM_WAINS_W + (x + PANEL_X0) % ROOM_WAINS_W];
      else c = fpal[ROOM_FLOOR[((y - ROOM_FLOOR_Y) % floorH) * ROOM_W + x]];  // repeats below the room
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
        // a lit lamp warms the room around it at night (and a little at dusk)
        if (l != LIGHT_DAY)
          for (int i = 0; i < look.count; i++) {
            const RoomDecor &dc = look.decor[i];
            if (dc.gx < 0) continue;
            int dx = x - (dc.x + dc.gx), dy = (y - (dc.y + dc.gy)) * 3 / 2, R = 92;
            int dd = dx * dx + dy * dy;
            if (dd >= R * R) continue;
            int f = 256 - dd * 256 / (R * R);           // 256 at the lamp, 0 at the edge
            int a = f * f / 256 * (l == LIGHT_NIGHT ? 170 : 60) / 256;
            r += 255 * a / 256; g += 180 * a / 256; b += 90 * a / 256;
          }
        c = pack(r, g, b);
      }
      dst[(y - dstY0) * ROOM_W + x] = c;
    }
  }
}

static int roomKey(RoomKind kind, Light l) { return ((kind * 16 + wallpaper) * 16 + flooring) * 4 + l; }

// A room's buffer, up to date (what is left of it composed now); null if out of memory.
static uint16_t *roomBuf(RoomKind kind, Light l) {
  if (kind >= ROOM_KINDS) kind = RK_HOME;
  if (!caches[kind]) caches[kind] = (uint16_t *)hal_big_alloc(ROOM_W * CACHE_H * sizeof(uint16_t));
  if (!caches[kind]) return nullptr;
  int key = roomKey(kind, l);
  if (cacheKeys[kind] != key) {
    int from = partKeys[kind] == key ? partRows[kind] : 0;
    compose(l, kind, from, CACHE_H, caches[kind], 0);
    cacheKeys[kind] = key;
    partKeys[kind] = -1;
  }
  return caches[kind];
}

// A slice of composing a room ahead of time (so flying into it doesn't stall); true when ready.
static bool roomStep(RoomKind kind, Light l) {
  if (!caches[kind]) caches[kind] = (uint16_t *)hal_big_alloc(ROOM_W * CACHE_H * sizeof(uint16_t));
  if (!caches[kind]) return true;  // no memory: it is composed when needed, if ever
  int key = roomKey(kind, l);
  if (cacheKeys[kind] == key) return true;
  if (partKeys[kind] != key) { partKeys[kind] = key; partRows[kind] = 0; }
  int y1 = partRows[kind] + 60 < CACHE_H ? partRows[kind] + 60 : CACHE_H;
  compose(l, kind, partRows[kind], y1, caches[kind], 0);
  partRows[kind] = y1;
  if (y1 < CACHE_H) return false;
  cacheKeys[kind] = key;
  partKeys[kind] = -1;
  return true;
}

static void drawRows(Canvas &g, int y0, Light l, RoomKind kind, int rows) {
  if (l >= LIGHT_COUNT) l = LIGHT_DAY;
  const uint16_t *cache = roomBuf(kind, l);
  if (!cache) { g.fillRect(0, y0, ROOM_W, rows, 0); return; }
  uint16_t *fb = g.getFramebuffer();
  int H = g.height();
  for (int y = 0; y < rows; y++) {
    int sy = y0 + y;
    if (sy >= 0 && sy < H) memcpy(fb + sy * g.width(), cache + y * ROOM_W, ROOM_W * sizeof(uint16_t));
  }
}

void roomDraw(Canvas &g, int y0, Light l, RoomKind kind) { drawRows(g, y0, l, kind, ROOM_H); }

void roomDrawFull(Canvas &g, Light l, RoomKind kind) {
  const int top = SCREEN_H - CACHE_H;  // the same place as on Home, with more floor below
  drawRows(g, top, l, kind, CACHE_H);
  uint16_t *fb = g.getFramebuffer();
  // above: the crown's top row again, the ceiling's edge
  for (int y = 0; y < top; y++) memcpy(fb + y * SCREEN_W, fb + top * SCREEN_W, SCREEN_W * 2);
}

// ---------------------------------------------------------------- the dollhouse (floor plan)
// Screen layout, top to bottom: the roof, three floors of two rooms with brick between them, and
// the front of the ground floor with the door. Each opening shows a live miniature of its room.
static const int HX = 8, HW = 224, WALL = 7, MIDW = 8, BAND = 6, SLOT_W = 101, SLOT_H = 50;
static const int ROOF_Y = 22, ROW0_Y = 70, DOOR_Y = 238;   // screen rows
static const RoomKind SLOT_KIND[6] = {RK_BEDROOM, RK_BATHROOM, RK_KITCHEN, RK_ATTIC, RK_LIVING, RK_LIBRARY};

Rect16 houseSlot(int i) {
  if (i >= 0 && i < 6) {
    int col = i % 2, row = i / 2;
    return {(int16_t)(HX + WALL + col * (SLOT_W + MIDW)), (int16_t)(ROW0_Y + row * (SLOT_H + BAND)), SLOT_W, SLOT_H};
  }
  return {(int16_t)HX, (int16_t)(DOOR_Y), (int16_t)HW, (int16_t)(HINT_ROW - DOOR_Y)};
}

// The part of a room (room coordinates) its miniature shows: twice the opening's size.
Rect16 houseCrop() { return {20, 140, SLOT_W * 2, SLOT_H * 2}; }  // wainscot to the pet's feet

static uint16_t *house = nullptr;
static uint16_t *scratch = nullptr;   // one miniature's band of its room, at full size
static int houseKey = -1;             // what the finished house shows
static int buildKey = -1, buildStep = 0;   // the one being built, and its next step
static const int BUILD_STEPS = 7;     // the shell, then each room

static inline uint16_t tileAt(const uint16_t *t, int x, int y) { return t[(y & 31) * 32 + (x & 31)]; }
static inline uint16_t shade(uint16_t c, const LightLook &k, int mul) {  // the room's light, times mul/256
  int r, g, b;
  unpack(c, r, g, b);
  return pack((r * k.mr / 256 + k.ar) * mul / 256, (g * k.mg / 256 + k.ag) * mul / 256, (b * k.mb / 256 + k.ab) * mul / 256);
}

// Glassy red behind the house: a deep gradient with two soft glossy bands and a thin bright
// streak. `shift` slides the shine sideways (later: the motion sensor tilts it).
static uint16_t glass(int x, int y, int shift) {
  int t = y * 256 / SCREEN_H;
  int r = 170 - t * 80 / 256, g = 12 + t * 6 / 256, b = 40 - t * 10 / 256;
  int d = (x + y / 2 - 60 - shift) & 255;           // diagonal position, repeating
  int band = d < 40 ? 40 - (d > 20 ? d - 20 : 20 - d) * 2 : 0;   // a soft band 40 px wide
  int d2 = (x + y / 2 - 150 - shift) & 255;
  if (d2 < 3) band += 70;                             // a thin bright streak
  else if (d2 < 14) band += 14;
  r += band * 2; g += band; b += band;
  if (((x * 7 + y * 13) % 97) == 0) { r += 40; g += 30; b += 30; }  // tiny glints
  return pack(r, g, b);
}

// Step 0 draws the shell (glass, brick, roof, door); steps 1..6 put in one room each.
static void buildHouse(Light l, int shift, int step) {
  const LightLook &k = LOOK[l];
  uint16_t *fb = house;
  const int top = HUD_ROW;  // the buffer covers screen rows HUD_ROW .. HINT_ROW-1
  auto put = [&](int x, int y, uint16_t c) { if (x >= 0 && x < SCREEN_W && y >= top && y < HINT_ROW) fb[(y - top) * SCREEN_W + x] = c; };
  if (step > 0) {  // a room's miniature
    int i = step - 1;
    Rect16 s = houseSlot(i), c = houseCrop();
    compose(l, SLOT_KIND[i], c.y, c.y + c.h, scratch, c.y);
    for (int y = 0; y < s.h; y++)
      for (int x = 0; x < s.w; x++) {
        const uint16_t *p = scratch + (y * 2) * ROOM_W + c.x + x * 2;
        int r = 0, g = 0, b = 0;  // the average of 2x2 pixels
        for (int k2 = 0; k2 < 4; k2++) {
          int rr, gg, bb;
          unpack(p[(k2 >> 1) * ROOM_W + (k2 & 1)], rr, gg, bb);
          r += rr; g += gg; b += bb;
        }
        put(s.x + x, s.y + y, pack(r / 4, g / 4, b / 4));
      }
    for (int x = s.x - 1; x <= s.x + s.w; x++) { put(x, s.y - 1, pack(50, 30, 20)); put(x, s.y + s.h, pack(50, 30, 20)); }
    for (int y = s.y; y < s.y + s.h; y++) { put(s.x - 1, y, pack(50, 30, 20)); put(s.x + s.w, y, pack(50, 30, 20)); }
    return;
  }
  for (int y = top; y < HINT_ROW; y++)
    for (int x = 0; x < SCREEN_W; x++) put(x, y, glass(x, y, shift));
  // brick body, darker toward the bottom edge of each band
  for (int y = ROW0_Y - BAND; y < HINT_ROW; y++)
    for (int x = HX; x < HX + HW; x++) put(x, y, shade(tileAt(HOUSE_BRICK, x, y), k, 256));
  // the roof: a shingled triangle with eaves past the walls, a dark outline and a chimney
  const int apexX = SCREEN_W / 2, eaveY = ROW0_Y - BAND, roofTop = ROOF_Y;
  for (int y = roofTop; y < eaveY; y++) {
    int half = (y - roofTop) * (SCREEN_W / 2 + 2) / (eaveY - roofTop);
    for (int x = apexX - half; x <= apexX + half; x++) {
      bool edge = x <= apexX - half + 1 || x >= apexX + half - 1 || y >= eaveY - 2;
      put(x, y, edge ? pack(40, 14, 18) : shade(tileAt(HOUSE_ROOF, x, y - roofTop), k, 256));
    }
  }
  for (int y = roofTop + 6; y < roofTop + 30; y++)   // chimney, drawn behind the roof's slope
    for (int x = 176; x < 192; x++) {
      int half = (y - roofTop) * (SCREEN_W / 2 + 2) / (eaveY - roofTop);
      if (x <= apexX + half - 2) continue;
      put(x, y, x == 176 || x == 191 || y == roofTop + 6 ? pack(40, 14, 18) : shade(tileAt(HOUSE_BRICK, x, y), k, 230));
    }
  // the front door, at the bottom middle, with a lantern each side that glows after dark
  int dx = SCREEN_W / 2 - HOUSE_DOOR_W / 2, dy = HINT_ROW - HOUSE_DOOR_H;
  for (int y = 0; y < HOUSE_DOOR_H; y++)
    for (int x = 0; x < HOUSE_DOOR_W; x++) {
      uint16_t c = HOUSE_DOOR[y * HOUSE_DOOR_W + x];
      if (c != ROOM_WIN_KEY) put(dx + x, dy + y, shade(c, k, 256));
    }
  for (int side = -1; side <= 1; side += 2) {
    int lx = SCREEN_W / 2 + side * 40, ly = dy + 16;
    bool lit = l != LIGHT_DAY;
    if (lit)
      for (int y = -22; y <= 22; y++)
        for (int x = -22; x <= 22; x++) {
          int dd = x * x + y * y;
          if (dd >= 22 * 22) continue;
          int sy = ly + y, sx = lx + x;
          if (sy < top || sy >= HINT_ROW || sx < 0 || sx >= SCREEN_W) continue;
          int a = (22 * 22 - dd) * 110 / (22 * 22);
          int r, g, b;
          unpack(fb[(sy - top) * SCREEN_W + sx], r, g, b);
          put(sx, sy, pack(r + 255 * a / 256, g + 190 * a / 256, b + 90 * a / 256));
        }
    for (int y = -6; y <= 6; y++)
      for (int x = -4; x <= 4; x++) {
        bool frame = x == -4 || x == 4 || y == -6 || y == 6 || y == 0;
        put(lx + x, ly + y, frame ? pack(30, 24, 30) : lit ? pack(255, 230, 150) : pack(120, 130, 150));
      }
  }
}

static int houseKeyFor(Light l, int shift) {
  return ((wallpaper * 16 + flooring) * 4 + l) * 1024 + (shift & 1023);  // Home's style shows in its window
}

static bool houseBuffers() {
  if (!house) house = (uint16_t *)hal_big_alloc(SCREEN_W * (HINT_ROW - HUD_ROW) * sizeof(uint16_t));
  if (!scratch) scratch = (uint16_t *)hal_big_alloc(ROOM_W * SLOT_H * 2 * sizeof(uint16_t));
  return house && scratch;
}

// One step of bringing the house up to date; true when it is.
static bool houseStep(Light l, int shift) {
  int key = houseKeyFor(l, shift);
  if (key == houseKey) return true;
  if (key != buildKey) { buildKey = key; buildStep = 0; }
  buildHouse(l, shift, buildStep++);
  if (buildStep >= BUILD_STEPS) { houseKey = key; buildKey = -1; return true; }
  return false;
}

static bool readyHouse(Light l, int shift) {
  if (!houseBuffers()) return false;
  while (!houseStep(l, shift)) {}
  return true;
}

bool housePrepare(Light l) {
  if (l >= LIGHT_COUNT) l = LIGHT_DAY;
  if (!houseBuffers() || !houseStep(l, 0)) return false;
  for (int k = 0; k < ROOM_KINDS; k++)  // then the rooms, to fly into
    if (!roomStep((RoomKind)k, l)) return false;
  return true;
}

void houseDraw(Canvas &g, Light l, int shift) {
  if (l >= LIGHT_COUNT) l = LIGHT_DAY;
  if (!readyHouse(l, shift)) return;
  memcpy(g.getFramebuffer() + HUD_ROW * SCREEN_W, house, SCREEN_W * (HINT_ROW - HUD_ROW) * sizeof(uint16_t));
}

// ---------------------------------------------------------------- the zoom
// At t the house is magnified z = 1 + t, anchored so the room's opening slides from its place in
// the house to where its part of the room sits when the room fills the screen. The room shows through a window
// that starts as that opening and opens out to the whole screen as t nears 1.
struct ZoomGeo { float z, px, py; float wx0, wy0, wx1, wy1; };
static ZoomGeo zoomGeo(float t, int slot) {
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  Rect16 s = houseSlot(slot), c = houseCrop();
  ZoomGeo k;
  k.z = 1 + t;
  k.px = s.x + (c.x - s.x) * t;
  k.py = s.y + (c.y + HUD_ROW - s.y) * t;
  float e = t * t;  // the window opens late
  float ax0 = k.px, ay0 = k.py, ax1 = k.px + s.w * k.z, ay1 = k.py + s.h * k.z;
  k.wx0 = ax0 + (0 - ax0) * e;
  k.wy0 = ay0 + (HUD_ROW - ay0) * e;
  k.wx1 = ax1 + (SCREEN_W - ax1) * e;
  k.wy1 = ay1 + (HINT_ROW - ay1) * e;
  return k;
}

void zoomPlace(float t, int rx, int ry, int &sx, int &sy, float &scale, Rect16 &clip, int slot) {
  ZoomGeo k = zoomGeo(t, slot);
  Rect16 c = houseCrop();
  scale = k.z / 2;
  sx = (int)(k.px + (rx - c.x) * scale);
  sy = (int)(k.py + (ry - c.y) * scale);
  clip = {(int16_t)k.wx0, (int16_t)k.wy0, (int16_t)(k.wx1 - k.wx0), (int16_t)(k.wy1 - k.wy0)};
}

void zoomDraw(Canvas &g, Light l, float t, int slot) {
  if (l >= LIGHT_COUNT) l = LIGHT_DAY;
  if (slot < 0 || slot >= 6) slot = HOME_SLOT;
  if (!readyHouse(l, 0)) return;
  const uint16_t *cache = roomBuf(SLOT_KIND[slot], l);
  if (!cache) return;
  ZoomGeo k = zoomGeo(t, slot);
  Rect16 s = houseSlot(slot), c = houseCrop();
  // per row and per column: where to read in the house and in the room (-1 = outside)
  static int16_t hx[SCREEN_W], rx[SCREEN_W], hy[SCREEN_H], ry[SCREEN_H];
  for (int x = 0; x < SCREEN_W; x++) {
    int a = (int)(s.x + (x - k.px) / k.z), b = (int)(c.x + (x - k.px) * 2 / k.z);
    hx[x] = a < 0 ? 0 : a >= SCREEN_W ? SCREEN_W - 1 : a;
    rx[x] = b < 0 || b >= ROOM_W ? -1 : b;
  }
  for (int y = HUD_ROW; y < HINT_ROW; y++) {
    int a = (int)(s.y + (y - k.py) / k.z), b = (int)(c.y + (y - k.py) * 2 / k.z);
    hy[y] = a < HUD_ROW ? HUD_ROW : a >= HINT_ROW ? HINT_ROW - 1 : a;
    ry[y] = b < 0 || b >= CACHE_H ? -1 : b;
  }
  int x0 = (int)k.wx0, x1 = (int)(k.wx1 + 0.999f), y0 = (int)k.wy0, y1 = (int)(k.wy1 + 0.999f);
  uint16_t *fb = g.getFramebuffer();
  for (int y = HUD_ROW; y < HINT_ROW; y++) {
    uint16_t *row = fb + y * SCREEN_W;
    const uint16_t *hrow = house + (hy[y] - HUD_ROW) * SCREEN_W;
    bool inY = y >= y0 && y < y1 && ry[y] >= 0;
    const uint16_t *rrow = inY ? cache + ry[y] * ROOM_W : nullptr;
    for (int x = 0; x < SCREEN_W; x++)
      row[x] = inY && x >= x0 && x < x1 && rx[x] >= 0 ? rrow[rx[x]] : hrow[hx[x]];
  }
}
