#include "room.h"
#include "hal.h"
#include "room_data.h"
#include "library_data.h"
#include "house_data.h"
#include "market_data.h"
#include "room_patterns.h"
#include "weather_fx.h"
#include <math.h>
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
// The recoloured wallpapers and floors (room_data.h) come first, then the patterned tiles
// (room_patterns.h, decision 129): a style past the recoloured ones is a pattern.
int roomWallpaperCount() { return ROOM_WALLPAPERS + PATTERN_WALLS; }
int roomFloorCount() { return ROOM_FLOORS + PATTERN_FLOORS; }
const char *roomWallpaperName(int i) {
  return i >= 0 && i < ROOM_WALLPAPERS ? ROOM_WALLPAPER_NAMES[i]
         : i >= 0 && i < roomWallpaperCount() ? PATTERN_WALL_NAMES[i - ROOM_WALLPAPERS] : "?";
}
const char *roomFloorName(int i) {
  return i >= 0 && i < ROOM_FLOORS ? ROOM_FLOOR_NAMES[i] : i >= 0 && i < roomFloorCount() ? PATTERN_FLOOR_NAMES[i - ROOM_FLOORS] : "?";
}
void roomStyle(int w, int f) {
  if (w >= 0 && w < roomWallpaperCount()) wallpaper = w;
  if (f >= 0 && f < roomFloorCount()) flooring = f;
}
// a pattern's tile, or null for a recoloured style
static const uint16_t *wallPattern(int i) { return i >= ROOM_WALLPAPERS ? PATTERN_WALL[i - ROOM_WALLPAPERS] : nullptr; }
static const uint16_t *floorPattern(int i) { return i >= ROOM_FLOORS ? PATTERN_FLOOR[i - ROOM_FLOORS] : nullptr; }
// the bought decor's spots: centre x and bottom y, in room coordinates
static const int16_t SPOT_AT[5][2] = {{116, 156}, {26, 272}, {170, 272}, {194, 106}, {120, 268}};
static const int SPOT_RUG_K = 4;   // the rug: under all the furniture
static int16_t spotArt[5] = {-1, -1, -1, -1, -1};
static int32_t decorGen = 0;  // part of each cache's key: a change recomposes the Living Room
void roomDecor(int spot, int art) {
  if (spot < 0 || spot >= 5) return;
  if (art >= MARKET_ARTS) art = -1;
  if (spotArt[spot] == art) return;
  spotArt[spot] = (int16_t)art;
  decorGen++;
}
static uint8_t furnitureMask = 0x0F;
void roomFurniture(uint8_t mask) {
  if (mask == furnitureMask) return;
  furnitureMask = mask;
  decorGen++;
}
// How far each of the Living Room's things is moved, sized and tilted from its own place (decision 145):
// the spots above, then the four furniture pieces.
struct SpotFit { int16_t dx, dy; int8_t size, tilt; };
static SpotFit spotFit[ROOM_SPOTS];
// Adjusting one thing recomposes only the rows it (and its light) left and reached (below)
static void patchBefore(int spot);
static void patchAfter(int spot);
void roomFit(int spot, int dx, int dy, int size, int tilt) {
  if (spot < 0 || spot >= ROOM_SPOTS) return;
  SpotFit &f = spotFit[spot];
  if (f.dx == dx && f.dy == dy && f.size == size && f.tilt == tilt) return;
  patchBefore(spot);
  f = {(int16_t)dx, (int16_t)dy, (int8_t)size, (int8_t)tilt};
  decorGen++;
  patchAfter(spot);
}
// Is the room's built-in piece i drawn? The Living Room's are bought; every other room keeps its own.
static bool pieceShown(RoomKind kind, int i) { return kind != RK_LIVING || ((furnitureMask >> i) & 1); }
// house paint: each part's colours (0 = as painted, HOUSE_PAINT_BASE)
static const uint8_t PAINT_COL[PAINT_PARTS][PAINT_STYLES][3] = {
  // siding: mint, butter, lilac, peach, sky, navy (decision 129: the last three), and mint again
  {{154, 234, 201}, {250, 228, 140}, {200, 176, 246}, {255, 190, 150}, {150, 200, 240}, {60, 74, 140}, {154, 234, 201}},
  // roof: pink, blueberry, cherry, mint, plum, lemon, rose
  {{252, 129, 172}, {104, 170, 250}, {240, 76, 88}, {120, 210, 170}, {150, 90, 160}, {245, 220, 90}, {232, 138, 168}},
  // gate: wood, mint, sunny, lilac, cherry, coral, teal
  {{169, 91, 78}, {84, 186, 158}, {246, 188, 56}, {190, 160, 230}, {220, 60, 80}, {255, 138, 120}, {63, 178, 176}},
};
static uint8_t paintStyle[PAINT_PARTS];
void roomHousePaint(int siding, int roof, int gate) {
  int v[PAINT_PARTS] = {siding, roof, gate};
  bool changed = false;
  for (int k = 0; k < PAINT_PARTS; k++) {
    int s = v[k] < 0 || v[k] >= PAINT_STYLES ? 0 : v[k];
    if (paintStyle[k] != s) { paintStyle[k] = (uint8_t)s; changed = true; }
  }
  if (changed) decorGen++;   // the floor plan's key holds decorGen
}
uint16_t roomPaintColour(int part, int style) {
  if (part < 0 || part >= PAINT_PARTS || style < 0 || style >= PAINT_STYLES) return 0;
  const uint8_t *c = PAINT_COL[part][style];
  return (uint16_t)(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3));
}
// a painted pixel in its new colour: each channel scaled by new / as-painted, so shading survives
static uint16_t repaint(uint16_t c, int part) {
  const uint8_t *from = HOUSE_PAINT_BASE[part], *to = PAINT_COL[part][paintStyle[part]];
  int r = ((c >> 11) & 31) << 3, g = ((c >> 5) & 63) << 2, b = (c & 31) << 3;
  r = r * to[0] / from[0];
  g = g * to[1] / from[1];
  b = b * to[2] / from[2];
  r = r > 255 ? 255 : r; g = g > 255 ? 255 : g; b = b > 255 ? 255 : b;
  return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

void roomSwatch(Canvas &g, bool floor, int i, int x, int y, int w, int h) {
  uint16_t *fb = g.getFramebuffer();
  int W = g.width(), H = g.height(), floorH = ROOM_H - ROOM_FLOOR_Y;
  if (floor ? i < 0 || i >= roomFloorCount() : i < 0 || i >= roomWallpaperCount()) return;
  const uint16_t *pat = floor ? floorPattern(i) : wallPattern(i);
  for (int v = 0; v < h; v++)
    for (int u = 0; u < w; u++) {
      int sx = x + u, sy = y + v;
      if (sx < 0 || sy < 0 || sx >= W || sy >= H) continue;
      if (pat) { fb[sy * W + sx] = pat[(v % PATTERN_T) * PATTERN_T + u % PATTERN_T]; continue; }
      fb[sy * W + sx] = floor ? ROOM_FLOOR_PALS[i][ROOM_FLOOR[(v % floorH) * ROOM_W + (u + 40) % ROOM_W]]
                              : ROOM_TILE_PALS[i][ROOM_TILE[(v % ROOM_TILE_H) * ROOM_TILE_W + u % ROOM_TILE_W]];
    }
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

// The weather's sky (weather_fx.h: 0 clear, 1 some cloud, 2 grey): part of each cached picture's key.
static int skyNow = 0;
static int skyClassNow() { return weatherSky(weatherNow()); }

// The sky seen through the glass at (u, v) of the window picture.
static uint16_t sky(Light l, int u, int v) {
  int n = ROOM_WIN_H;
  if (skyNow == 2) {   // grey: no sun, moon or stars
    if (l == LIGHT_DAY) return pack(lerp(92, 138, v, n), lerp(102, 146, v, n), lerp(122, 164, v, n));
    if (l == LIGHT_GOLDEN) return pack(lerp(104, 160, v, n), lerp(92, 126, v, n), lerp(116, 132, v, n));
    return pack(lerp(26, 52, v, n), lerp(30, 56, v, n), lerp(44, 76, v, n));
  }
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
static int64_t cacheKeys[ROOM_KINDS] = {-1, -1, -1, -1, -1, -1};
static int64_t partKeys[ROOM_KINDS] = {-1, -1, -1, -1, -1, -1}, partRows[ROOM_KINDS];  // composed ahead, part-way

// ---- The Living Room's things, worked out once per change: where each one is, and how a screen
// pixel leads back into its picture.
// The lamps: where the light comes from in the picture, the rows that shine, how far it reaches
// (squashed a little up and down) and its colour.
struct LampLook { int16_t art; int8_t gx, gy; int8_t top, bottom; int16_t reach; uint8_t r, g, b; };
static const LampLook LAMPS[] = {
  {ART_FURN_LAMP, 18, 16, 0, 30, 92, 255, 180, 90},    // Standing Lamp: warm
  {ART_FLOOR_LAMP, 14, 12, 0, 25, 80, 255, 150, 120},  // Floor Lamp: stained glass, rosy
  {ART_LAVA_LAMP, 9, 18, 5, 28, 64, 255, 80, 170},     // Lava Lamp: pink
};
struct Placed {
  const uint16_t *px;            // null: nothing there
  int w, h, x0, y0, x1, y1;      // the picture's size, and the box it fills in the room (x1, y1 past the end)
  bool plain;                    // as painted: no size or tilt
  int32_t a, b;                  // back into the picture: 16.16 cos and sin over the size
  int cx2, cy2;                  // its middle, in half pixels
  const LampLook *lamp;
  int lx, ly, reach;             // a lamp's light, in the room
};
static Placed placed[ROOM_SPOTS];
static int32_t placedGen = -1;

// A spot's picture and its middle before any adjusting (half pixels); false if it is empty.
static bool spotPicture(int s, const uint16_t *&px, int &w, int &h, int &cx2, int &cy2, int &art) {
  if (s < 5) {
    art = spotArt[s];
    if (art < 0) return false;
    const MarketArt &m = MARKET_ART[art];
    px = m.px; w = m.w; h = m.h;
    cx2 = (SPOT_AT[s][0] - w / 2) * 2 + w;
    cy2 = (SPOT_AT[s][1] - h) * 2 + h;
    return true;
  }
  int i = s - 5;
  if (!pieceShown(RK_LIVING, i)) return false;
  const RoomDecor &d = ROOM_LOOKS[RK_LIVING].decor[i];
  static const int16_t ART[4] = {ART_FURN_LAMP, ART_FURN_TV, ART_FURN_SOFA, ART_FURN_PLANT};
  art = ART[i];
  px = d.px; w = d.w; h = d.h;
  cx2 = d.x * 2 + w; cy2 = d.y * 2 + h;
  return true;
}

static void placeAll() {
  if (placedGen == decorGen) return;
  placedGen = decorGen;
  for (int s = 0; s < ROOM_SPOTS; s++) {
    Placed &p = placed[s];
    const SpotFit &f = spotFit[s];
    int art;
    p.px = nullptr; p.lamp = nullptr;
    if (!spotPicture(s, p.px, p.w, p.h, p.cx2, p.cy2, art)) { p.px = nullptr; continue; }
    float sc = (10 + f.size) / 10.0f, t = f.tilt * 5 * 3.14159265f / 180.0f, cs = cosf(t), sn = sinf(t);
    p.cx2 += f.dx * 2;
    p.cy2 += f.dy * 2;
    // things that stand on the floor grow up from it; pictures and rugs grow from their middle
    if (s != 0 && s != 3 && s != SPOT_RUG_K) p.cy2 -= (int)lroundf(p.h * (sc - 1));
    p.plain = !f.size && !f.tilt;
    p.a = (int32_t)lroundf(cs / sc * 65536); p.b = (int32_t)lroundf(sn / sc * 65536);
    if (p.plain) {
      p.x0 = (p.cx2 - p.w) / 2; p.y0 = (p.cy2 - p.h) / 2;
      p.x1 = p.x0 + p.w; p.y1 = p.y0 + p.h;
    } else {
      float hw = (fabsf(cs) * p.w + fabsf(sn) * p.h) * sc / 2, hh = (fabsf(sn) * p.w + fabsf(cs) * p.h) * sc / 2;
      p.x0 = (int)floorf(p.cx2 / 2.0f - hw); p.x1 = (int)ceilf(p.cx2 / 2.0f + hw);
      p.y0 = (int)floorf(p.cy2 / 2.0f - hh); p.y1 = (int)ceilf(p.cy2 / 2.0f + hh);
    }
    for (const LampLook &l : LAMPS) if (l.art == art) p.lamp = &l;
    if (p.lamp) {   // the light moves, tilts and grows with its lamp
      float u = (p.lamp->gx - p.w / 2.0f) * sc, v = (p.lamp->gy - p.h / 2.0f) * sc;
      p.lx = (int)lroundf(p.cx2 / 2.0f + u * cs - v * sn);
      p.ly = (int)lroundf(p.cy2 / 2.0f + u * sn + v * cs);
      p.reach = (int)lroundf(p.lamp->reach * sc);
    }
  }
}

// Its colour at (x, y) of the room, or ROOM_WIN_KEY; `glowing` for a lamp's shining part.
static inline uint16_t placedAt(const Placed &p, int x, int y, bool &glowing) {
  if (!p.px || x < p.x0 || y < p.y0 || x >= p.x1 || y >= p.y1) return ROOM_WIN_KEY;
  int u, v;
  if (p.plain) { u = x - p.x0; v = y - p.y0; }
  else {
    int32_t dx = 2 * x + 1 - p.cx2, dy = 2 * y + 1 - p.cy2;   // half pixels
    u = (int)((dx * p.a + dy * p.b + p.w * 65536) >> 17);
    v = (int)((dy * p.a - dx * p.b + p.h * 65536) >> 17);
    if (u < 0 || v < 0 || u >= p.w || v >= p.h) return ROOM_WIN_KEY;
  }
  uint16_t c = p.px[v * p.w + u];
  if (c != ROOM_WIN_KEY) glowing = p.lamp && v >= p.lamp->top && v < p.lamp->bottom;
  return c;
}

bool roomSpotMiddle(int spot, int &x, int &y) {
  const uint16_t *px;
  int w, h, art;
  if (spot < 0 || spot >= ROOM_SPOTS || !spotPicture(spot, px, w, h, x, y, art)) return false;
  x /= 2; y /= 2;
  return true;
}
bool roomSpotBox(int spot, Rect16 &r) {
  if (spot < 0 || spot >= ROOM_SPOTS) return false;
  placeAll();
  const Placed &p = placed[spot];
  if (!p.px) return false;
  r = {(int16_t)p.x0, (int16_t)p.y0, (int16_t)(p.x1 - p.x0), (int16_t)(p.y1 - p.y0)};
  return true;
}

// The furniture's colour at (x, y), or ROOM_WIN_KEY if there is none. `glowing` = part of a
// lamp's shade, which shines rather than taking the room's light.
static uint16_t decorAt(RoomKind kind, int x, int y, bool &glowing) {
  glowing = false;
  if (kind >= ROOM_KINDS) return ROOM_WIN_KEY;
  if (kind == RK_LIVING) {   // the front-most first: floor things, furniture, the wall's, the rug
    static const uint8_t FRONT[ROOM_SPOTS] = {1, 2, 8, 7, 6, 5, 0, 3, SPOT_RUG_K};
    placeAll();
    for (uint8_t s : FRONT) {
      uint16_t c = placedAt(placed[s], x, y, glowing);
      if (c != ROOM_WIN_KEY) return c;
    }
    return ROOM_WIN_KEY;
  }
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

// The Library is one painting, the retro music den (library_data.h), not walls and furniture.
// It takes the room's light like the others, but its neon signs, jukebox and ceiling lamp keep
// their own colours, and at dusk and night they cast a coloured glow round them.
static_assert(LIB_W == ROOM_W && LIB_H == ROOM_H, "the Library painting is a room's size");
static void composeLibrary(Light l, int y0, int y1, uint16_t *dst, int dstY0) {
  const LightLook &k = LOOK[l];
  struct Glow { int x, y, R, r, g, b; };
  static const Glow GLOWS[] = {{40, 120, 60, 255, 70, 210},    // the neon note: pink
                               {200, 160, 78, 255, 110, 190},  // the jukebox: pink and gold
                               {36, 44, 56, 120, 190, 255}};   // the lamp: cool blue
  const int strength = l == LIGHT_NIGHT ? 150 : l == LIGHT_GOLDEN ? 40 : 0;
  for (int y = y0; y < y1; y++) {
    int sy = y < LIB_H ? y : LIB_H - EXTRA + (y - LIB_H) % EXTRA;  // more floor below: its last rows again
    for (int x = 0; x < ROOM_W; x++) {
      int i = sy * LIB_W + x;
      uint16_t c = LIB_PAL[LIB_PX[i]];
      if (l != LIGHT_DAY && !((LIB_GLOW[i >> 3] >> (i & 7)) & 1)) {
        int r, g, b;
        unpack(c, r, g, b);
        r = r * k.mr / 256 + k.ar; g = g * k.mg / 256 + k.ag; b = b * k.mb / 256 + k.ab;
        for (const Glow &o : GLOWS) {
          int dx = x - o.x, dy = (y - o.y) * 5 / 4, dd = dx * dx + dy * dy;
          if (dd >= o.R * o.R) continue;
          int f = 256 - dd * 256 / (o.R * o.R);  // 256 at the light, 0 at the edge
          int a = f * f / 256 * strength / 256;
          r += o.r * a / 256; g += o.g * a / 256; b += o.b * a / 256;
        }
        c = pack(r, g, b);
      }
      dst[(y - dstY0) * ROOM_W + x] = c;
    }
  }
}

// A patterned floor: the tile laid flat, a little darker toward the wall so it still reads as a floor.
static uint16_t floorTile(const uint16_t *pat, int x, int fy) {
  uint16_t c = pat[(fy % PATTERN_T) * PATTERN_T + x % PATTERN_T];
  if (fy >= 24) return c;
  int k = 256 - (24 - fy) * 3;   // up to about 28% darker at the skirting board
  int r, g, b;
  unpack(c, r, g, b);
  return pack(r * k / 256, g * k / 256, b * k / 256);
}

// Rows y0..y1-1 of the room into the room buffer (a miniature needs only its band).
// Into dst, whose first row is room row dstY0 (Home and the zoom: the room buffer, from row 0).
static void compose(Light l, RoomKind kind, int y0, int y1, uint16_t *dst, int dstY0) {
  skyNow = skyClassNow();
  if (kind == RK_LIBRARY) { composeLibrary(l, y0, y1, dst, dstY0); return; }
  const LightLook &k = LOOK[l];
  const RoomLook &look = ROOM_LOOKS[kind];
  int wi = look.wall < 0 ? wallpaper : look.wall, fi = look.floor < 0 ? flooring : look.floor;
  const uint16_t *wpat = wallPattern(wi), *fpat = floorPattern(fi);
  const uint16_t *wpal = ROOM_TILE_PALS[wpat ? 0 : wi], *fpal = ROOM_FLOOR_PALS[fpat ? 0 : fi];
  // the glass's rows, so the light patch can be the window's shape squashed onto the floor
  int gTop = ROOM_WIN_H, gBot = 0;
  for (int v = 0; v < ROOM_WIN_H; v++)
    for (int u = 0; u < ROOM_WIN_W; u++)
      if (glassAt(u, v)) { if (v < gTop) gTop = v; if (v > gBot) gBot = v; }
  // the lit lamps
  struct Light1 { int x, y, R, r, g, b; } lamps[ROOM_SPOTS];
  int nLamps = 0;
  if (l != LIGHT_DAY && kind == RK_LIVING) {
    placeAll();
    for (const Placed &p : placed)
      if (p.px && p.lamp) lamps[nLamps++] = {p.lx, p.ly, p.reach, p.lamp->r, p.lamp->g, p.lamp->b};
  } else if (l != LIGHT_DAY) {
    for (int i = 0; i < look.count && nLamps < ROOM_SPOTS; i++)
      if (look.decor[i].gx >= 0)
        lamps[nLamps++] = {look.decor[i].x + look.decor[i].gx, look.decor[i].y + look.decor[i].gy, 92, 255, 180, 90};
  }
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
      else if (y < ROOM_WAINS_Y && wpat)
        c = wpat[((y - ROOM_WALL_Y) % PATTERN_T) * PATTERN_T + x % PATTERN_T];
      else if (y < ROOM_WAINS_Y)
        c = wpal[ROOM_TILE[((y - ROOM_WALL_Y) % ROOM_TILE_H) * ROOM_TILE_W + x % ROOM_TILE_W]];
      else if (y < ROOM_FLOOR_Y)
        c = ROOM_WAINS[(y - ROOM_WAINS_Y) * ROOM_WAINS_W + (x + PANEL_X0) % ROOM_WAINS_W];
      else if (fpat) c = floorTile(fpat, x, y - ROOM_FLOOR_Y);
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
        for (int i = 0; i < nLamps; i++) {
          const Light1 &o = lamps[i];
          int dx = x - o.x, dy = (y - o.y) * 3 / 2, dd = dx * dx + dy * dy;
          if (dd >= o.R * o.R) continue;
          int f = 256 - dd * 256 / (o.R * o.R);         // 256 at the lamp, 0 at the edge
          int a = f * f / 256 * (l == LIGHT_NIGHT ? 170 : 60) / 256;
          r += o.r * a / 256; g += o.g * a / 256; b += o.b * a / 256;
        }
        c = pack(r, g, b);
      }
      dst[(y - dstY0) * ROOM_W + x] = c;
    }
  }
}

static int64_t roomKey(RoomKind kind, Light l) {
  return (((int64_t)((kind * 32 + wallpaper) * 32 + flooring) * 4 + l) * (1LL << 32) + (kind == RK_LIVING ? decorGen : 0)) * 3 + skyClassNow();
}

// The Living Room's cached picture, all but rows patchY0..patchY1-1, is already as it should be for patchKey.
static Light livingLight = LIGHT_DAY;   // what its cache was composed in
static int64_t patchKey = -1;
static int patchY0 = 0, patchY1 = 0;
static void patchRows(int spot) {   // take in the rows a thing and its light touch
  placeAll();
  const Placed &p = placed[spot];
  if (!p.px) return;
  int a = p.y0, b = p.y1;
  if (p.lamp) {
    int reach = p.reach * 2 / 3 + 2;
    if (p.ly - reach < a) a = p.ly - reach;
    if (p.ly + reach > b) b = p.ly + reach;
  }
  a = a < 0 ? 0 : a; b = b > CACHE_H ? CACHE_H : b;
  if (a < patchY0) patchY0 = a;
  if (b > patchY1) patchY1 = b;
}
static void patchBefore(int spot) {
  int64_t was = roomKey(RK_LIVING, livingLight);
  if (cacheKeys[RK_LIVING] == was) { patchKey = was; patchY0 = CACHE_H; patchY1 = 0; }
  else if (patchKey != was) patchKey = -1;
  if (patchKey >= 0) patchRows(spot);
}
static void patchAfter(int spot) {
  if (patchKey < 0) return;
  patchRows(spot);
  patchKey = roomKey(RK_LIVING, livingLight);
}

// A room's buffer, up to date (what is left of it composed now); null if out of memory.
static uint16_t *roomBuf(RoomKind kind, Light l) {
  if (kind >= ROOM_KINDS) kind = RK_HOME;
  if (!caches[kind]) caches[kind] = (uint16_t *)hal_big_alloc(ROOM_W * CACHE_H * sizeof(uint16_t));
  if (!caches[kind]) return nullptr;
  int64_t key = roomKey(kind, l);
  if (cacheKeys[kind] != key) {
    if (kind == RK_LIVING && patchKey == key) compose(l, kind, patchY0, patchY1, caches[kind], 0);
    else compose(l, kind, partKeys[kind] == key ? partRows[kind] : 0, CACHE_H, caches[kind], 0);
    if (kind == RK_LIVING) { livingLight = l; patchKey = -1; }
    cacheKeys[kind] = key;
    partKeys[kind] = -1;
  }
  return caches[kind];
}

// A slice of composing a room ahead of time (so flying into it doesn't stall); true when ready.
static bool roomStep(RoomKind kind, Light l) {
  if (!caches[kind]) caches[kind] = (uint16_t *)hal_big_alloc(ROOM_W * CACHE_H * sizeof(uint16_t));
  if (!caches[kind]) return true;  // no memory: it is composed when needed, if ever
  int64_t key = roomKey(kind, l);
  if (cacheKeys[kind] == key) return true;
  if (partKeys[kind] != key) {
    partKeys[kind] = key; partRows[kind] = 0;
    cacheKeys[kind] = -1;   // it is being painted over
  }
  if (kind == RK_LIVING) { livingLight = l; patchKey = -1; }
  int y1 = partRows[kind] + 60 < CACHE_H ? partRows[kind] + 60 : CACHE_H;
  compose(l, kind, partRows[kind], y1, caches[kind], 0);
  partRows[kind] = y1;
  if (y1 < CACHE_H) return false;
  cacheKeys[kind] = key;
  partKeys[kind] = -1;
  return true;
}

// The rain or snow on the window, only where the glass shows (not over the curtains or a plant).
static int fxY0 = 0;
static RoomKind fxKind = RK_HOME;
static bool glassOnScreen(int x, int y) {
  int u = x - WIN_X, v = y - fxY0 - WIN_Y;
  if (!glassAt(u, v)) return false;
  bool glowing;
  return decorAt(fxKind, x, y - fxY0, glowing) == ROOM_WIN_KEY;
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
  WeatherKind wk = kind == RK_LIBRARY ? WX_NONE : weatherNow();   // the Library has no window
  if (wk != WX_NONE && wk != WX_CLEAR && wk != WX_PARTLY && wk != WX_CLOUDY) {
    fxY0 = y0;
    fxKind = kind < ROOM_KINDS ? kind : RK_HOME;
    weatherFx(g, wk, WIN_X, y0 + WIN_Y, ROOM_WIN_W, ROOM_WIN_H, hal_millis(), glassOnScreen, l == LIGHT_NIGHT);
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

// ---------------------------------------------------------------- the house (floor plan)
// The storybook cottage (house_data.h, from tools/art/make_house.py) fills the screen between
// the HUD and the hint bar. Each of its six windows shows a live miniature of its room, a third
// of full size. Its sky is repainted for the time of day; the house is shaded like the rooms.
static const int SCALE = 3, SLOT_W = 72, SLOT_H = 36;   // keep the windows in step with make_house.py
static const RoomKind SLOT_KIND[6] = {RK_BEDROOM, RK_BATHROOM, RK_KITCHEN, RK_ATTIC, RK_LIVING, RK_LIBRARY};

Rect16 houseSlot(int i) {
  if (i >= 0 && i < 6) {
    int col = i % 2, row = i / 2;
    return {(int16_t)(36 + col * 96), (int16_t)(HUD_ROW + 74 + row * 50), SLOT_W, SLOT_H};
  }
  return {102, (int16_t)(HUD_ROW + 211), 36, 31};   // the front door
}

// The part of a room (room coordinates) its miniature shows: three times the window's size.
Rect16 houseCrop() { return {12, 136, SLOT_W * SCALE, SLOT_H * SCALE}; }  // wainscot to the pet's feet

static uint16_t *house = nullptr;
static uint16_t *scratch = nullptr;   // one miniature's band of its room, at full size
static int64_t houseKey = -1;             // what the finished house shows
static int64_t buildKey = -1;
static int buildStep = 0;   // the one being built, and its next step
static const int BUILD_STEPS = 7;     // the house, then each room

static inline uint16_t shade(uint16_t c, const LightLook &k, int mul) {  // the room's light, times mul/256
  int r, g, b;
  unpack(c, r, g, b);
  return pack((r * k.mr / 256 + k.ar) * mul / 256, (g * k.mg / 256 + k.ag) * mul / 256, (b * k.mb / 256 + k.ab) * mul / 256);
}

// The sky behind the house at (x, y) of the picture. `cloud`: a cloud pixel, whose painted
// colour `c` gives its brightness. By day the painted sky stays as it is.
static uint16_t houseSky(Light l, int x, int y, bool cloud, uint16_t c) {
  const int n = 232;   // the sky runs down to about here
  int v = y < n ? y : n;
  int r, g, b;
  unpack(c, r, g, b);
  int lum = (r * 3 + g * 6 + b) / 10;   // 0..255
  if (skyNow == 2) {   // grey weather: the painted sky and clouds washed to grey, no sun, moon or stars
    if (l == LIGHT_DAY) return pack(90 + lum * 5 / 8, 98 + lum * 5 / 8, 112 + lum * 5 / 8);
    if (l == LIGHT_GOLDEN) return pack(lerp(120, 185, v, n), lerp(110, 150, v, n), lerp(135, 150, v, n));
    return pack(lerp(22, 48, v, n) + (cloud ? 10 : 0), lerp(26, 52, v, n) + (cloud ? 10 : 0), lerp(40, 72, v, n) + (cloud ? 12 : 0));
  }
  switch (l) {
    case LIGHT_DAY: return c;
    case LIGHT_GOLDEN: {
      if (cloud) return pack(255 * lum / 255, 190 * lum / 255, 175 * lum / 255);
      int dx = x - 224, dy = y - 172;     // the sun, low behind the right of the house
      if (dx * dx + dy * dy < 90) return pack(255, 236, 140);
      if (dx * dx + dy * dy < 200) return pack(255, 214, 140);
      if (v < n / 2) return pack(lerp(120, 240, v, n / 2), lerp(110, 150, v, n / 2), lerp(200, 150, v, n / 2));
      return pack(255, lerp(150, 205, v - n / 2, n / 2), lerp(150, 120, v - n / 2, n / 2));
    }
    default: {
      if (cloud) return pack(60 * lum / 255, 70 * lum / 255, 115 * lum / 255);
      int dx = x - 216, dy = y - 26;      // a crescent moon and stars
      if (dx * dx + dy * dy < 64 && (dx + 4) * (dx + 4) + (dy - 2) * (dy - 2) >= 46) return pack(250, 245, 210);
      uint32_t h = (uint32_t)(x * 73856093u) ^ (uint32_t)(y * 19349663u);
      if (h % 53 == 0) return pack(230, 230, 255);
      if (h % 211 == 1) return pack(255, 250, 200);
      return pack(lerp(10, 44, v, n), lerp(14, 56, v, n), lerp(45, 108, v, n));
    }
  }
}

static bool houseSkyAt(int x, int y) {   // screen (x, y) is sky in the house picture
  int py = y - HUD_ROW;
  if (x < 0 || py < 0 || x >= HOUSE_PIC_W || py >= HOUSE_PIC_H) return false;
  int i = py * HOUSE_PIC_W + x;
  return ((HOUSE_SKY[i >> 2] >> ((i & 3) * 2)) & 3) != 0;
}

// Step 0 draws the house and its sky; steps 1..6 put in one room each.
static void buildHouse(Light l, int shift, int step) {
  (void)shift;
  const LightLook &k = LOOK[l];
  uint16_t *fb = house;   // covers screen rows HUD_ROW .. HINT_ROW-1, the picture's rows
  if (step > 0) {  // a room's miniature: the average of 3x3 pixels
    int i = step - 1;
    Rect16 s = houseSlot(i), c = houseCrop();
    compose(l, SLOT_KIND[i], c.y, c.y + c.h, scratch, c.y);
    for (int y = 0; y < s.h; y++)
      for (int x = 0; x < s.w; x++) {
        const uint16_t *p = scratch + (y * SCALE) * ROOM_W + c.x + x * SCALE;
        int r = 0, g = 0, b = 0;
        for (int j = 0; j < SCALE; j++)
          for (int q = 0; q < SCALE; q++) {
            int rr, gg, bb;
            unpack(p[j * ROOM_W + q], rr, gg, bb);
            r += rr; g += gg; b += bb;
          }
        const int nn = SCALE * SCALE;
        fb[(s.y - HUD_ROW + y) * SCREEN_W + s.x + x] = pack(r / nn, g / nn, b / nn);
      }
    return;
  }
  skyNow = skyClassNow();
  for (int y = 0; y < HOUSE_PIC_H; y++)
    for (int x = 0; x < HOUSE_PIC_W; x++) {
      int i = y * HOUSE_PIC_W + x;
      int m = (HOUSE_SKY[i >> 2] >> ((i & 3) * 2)) & 3;
      uint16_t c = HOUSE_PIX[i];
      int pt = (HOUSE_PAINT[i >> 2] >> ((i & 3) * 2)) & 3;
      if (pt && paintStyle[pt - 1]) c = repaint(c, pt - 1);
      fb[i] = m ? houseSky(l, x, y, m == 2, c) : shade(c, k, 256);
    }
}

static int64_t houseKeyFor(Light l, int shift) {
  return ((((int64_t)(wallpaper * 32 + flooring) * 4 + l) * (1LL << 32) + decorGen) * 1024 + (shift & 1023)) * 3 + skyClassNow();  // Home's look shows in its window
}

static bool houseBuffers() {
  if (!house) house = (uint16_t *)hal_big_alloc(SCREEN_W * (HINT_ROW - HUD_ROW) * sizeof(uint16_t));
  if (!scratch) scratch = (uint16_t *)hal_big_alloc(ROOM_W * SLOT_H * SCALE * sizeof(uint16_t));
  return house && scratch;
}

// One step of bringing the house up to date; true when it is.
static bool houseStep(Light l, int shift) {
  int64_t key = houseKeyFor(l, shift);
  if (key == houseKey) return true;
  if (key != buildKey) { buildKey = key; buildStep = 0; }
  houseKey = -1;   // the buffer is changing: it no longer holds a finished house
  buildHouse(l, shift, buildStep++);
  if (buildStep >= BUILD_STEPS) { houseKey = key; buildKey = -1; return true; }
  return false;
}

static bool readyHouse(Light l, int shift) {
  if (!houseBuffers()) return false;
  while (!houseStep(l, shift)) {}
  return true;
}

void roomsRest() {   // all the composed pictures go; they are composed again when next shown
  for (int k = 0; k < ROOM_KINDS; k++) {
    if (caches[k]) hal_big_free(caches[k]);
    caches[k] = nullptr;
    cacheKeys[k] = partKeys[k] = -1;
    partRows[k] = 0;
  }
  if (house) hal_big_free(house);
  if (scratch) hal_big_free(scratch);
  house = scratch = nullptr;
  houseKey = buildKey = patchKey = -1;
  buildStep = 0;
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
  WeatherKind wk = weatherNow();   // clouds cross the sky; rain and snow fall in front of it all
  if (wk == WX_PARTLY || wk == WX_CLOUDY) weatherFx(g, wk, 0, HUD_ROW, SCREEN_W, 120, hal_millis(), houseSkyAt, l == LIGHT_NIGHT);
  else weatherFx(g, wk, 0, HUD_ROW, SCREEN_W, HINT_ROW - HUD_ROW, hal_millis(), nullptr, l == LIGHT_NIGHT);
}

// ---------------------------------------------------------------- the zoom
// At t the house is magnified z = 1 + 2t, anchored so the room's opening slides from its place in
// the house to where its part of the room sits when the room fills the screen. The room shows through a window
// that starts as that opening and opens out to the whole screen as t nears 1.
struct ZoomGeo { float z, px, py; float wx0, wy0, wx1, wy1; };
static ZoomGeo zoomGeo(float t, int slot) {
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  Rect16 s = houseSlot(slot), c = houseCrop();
  ZoomGeo k;
  k.z = 1 + (SCALE - 1) * t;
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
  scale = k.z / SCALE;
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
    int a = (int)(s.x + (x - k.px) / k.z), b = (int)(c.x + (x - k.px) * SCALE / k.z);
    hx[x] = a < 0 ? 0 : a >= SCREEN_W ? SCREEN_W - 1 : a;
    rx[x] = b < 0 || b >= ROOM_W ? -1 : b;
  }
  for (int y = HUD_ROW; y < HINT_ROW; y++) {
    int a = (int)(s.y + (y - k.py) / k.z), b = (int)(c.y + (y - k.py) * SCALE / k.z);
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
