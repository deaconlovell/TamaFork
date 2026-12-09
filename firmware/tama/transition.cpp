// Screen transitions: see transition.h. Two whole-screen pictures (150 KB each, in PSRAM on the
// board), blended a frame at a time straight into the canvas.
#include "transition.h"
#include <string.h>

static const int N = SCREEN_W * SCREEN_H;
static uint16_t *picOld = nullptr, *picNew = nullptr;
static enum { T_OFF, T_WANT, T_RUN } state = T_OFF;
static TransKind kind;
static int zx, zy;
static uint32_t t0;
static int frames;  // drawn, for the log: how smooth it is on the board

static uint32_t lengthMs(TransKind k) {
  switch (k) {
    case TR_FADE_BLACK: return 320;
    case TR_FADE: return 300;
    case TR_SLIDE_LEFT: case TR_SLIDE_RIGHT: return 400;
    case TR_ZOOM_IN: case TR_ZOOM_OUT: return 380;
    default: return 900;   // into the head: slow enough to feel it
  }
}

void transStart(TransKind k, int cx, int cy) {
  if (!picOld) {
    picOld = (uint16_t *)hal_big_alloc(N * 2);
    picNew = (uint16_t *)hal_big_alloc(N * 2);
  }
  if (!picOld || !picNew) return;  // no memory: screens just change
  memcpy(picOld, hal_canvas().getFramebuffer(), N * 2);
  kind = k;
  zx = cx < 0 ? 0 : cx >= SCREEN_W ? SCREEN_W - 1 : cx;
  zy = cy < 0 ? 0 : cy >= SCREEN_H ? SCREEN_H - 1 : cy;
  state = T_WANT;
}

bool transBusy() { return state != T_OFF; }
bool transWantsPicture() { return state == T_WANT; }
void transEnd() { state = T_OFF; }

void transKeep(Canvas &g) {
  if (state != T_WANT) return;
  memcpy(picNew, g.getFramebuffer(), N * 2);
  state = T_RUN;
  t0 = 0;
  frames = 0;
}

// RGB565 blending, all three channels at once: spread them apart in 32 bits, mix, pack back.
static inline uint32_t spread(uint16_t c) { return (c | ((uint32_t)c << 16)) & 0x07E0F81F; }
static inline uint16_t pack(uint32_t v) { v &= 0x07E0F81F; return (uint16_t)(v | (v >> 16)); }
static inline uint16_t mix(uint16_t a, uint16_t b, int k) {  // k = 0 (a) .. 32 (b)
  return pack((spread(a) * (32 - k) + spread(b) * k) >> 5);
}

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float smooth(float u) { u = clamp01(u); return u * u * (3 - 2 * u); }

// dst = src grown by s (>= 1) around (zx, zy), blended with `over` by k (0..32): k = 0 is all the
// grown picture. `grownFirst` false swaps which picture is under.
static void zoomBlend(uint16_t *dst, const uint16_t *grow, const uint16_t *other, float s, int k, bool growUnder) {
  static int16_t mapX[SCREEN_W];
  float inv = 1.0f / s;
  for (int x = 0; x < SCREEN_W; x++) {
    int sx = (int)(zx + (x - zx) * inv);
    mapX[x] = sx < 0 ? 0 : sx >= SCREEN_W ? SCREEN_W - 1 : sx;
  }
  for (int y = 0; y < SCREEN_H; y++) {
    int sy = (int)(zy + (y - zy) * inv);
    if (sy < 0) sy = 0;
    if (sy >= SCREEN_H) sy = SCREEN_H - 1;
    const uint16_t *src = grow + sy * SCREEN_W;
    const uint16_t *oth = other + y * SCREEN_W;
    uint16_t *row = dst + y * SCREEN_W;
    if (k <= 0 && growUnder) { for (int x = 0; x < SCREEN_W; x++) row[x] = src[mapX[x]]; continue; }
    if (k >= 32 && growUnder) { memcpy(row, oth, SCREEN_W * 2); continue; }
    for (int x = 0; x < SCREEN_W; x++)
      row[x] = growUnder ? mix(src[mapX[x]], oth[x], k) : mix(oth[x], src[mapX[x]], k);
  }
}

bool transDraw(Canvas &g, uint32_t now) {
  if (state != T_RUN) return false;
  if (!t0) t0 = now;
  float u = (now - t0) / (float)lengthMs(kind);
  uint16_t *fb = g.getFramebuffer();
  if (u >= 1) {
    memcpy(fb, picNew, N * 2);
    hal_log("[transition] %d frames in %u ms\n", frames, (unsigned)lengthMs(kind));
    state = T_OFF;
    return false;
  }
  frames++;
  switch (kind) {
    case TR_FADE_BLACK: {   // the old one darkens to black, then the new one comes up out of it
      bool first = u < 0.5f;
      int k = (int)(32 * (first ? 1 - u * 2 : u * 2 - 1));   // how much picture shows
      const uint16_t *p = first ? picOld : picNew;
      for (int i = 0; i < N; i++) fb[i] = mix(0, p[i], k);
      break;
    }
    case TR_FADE: {
      int k = (int)(32 * smooth(u));
      for (int i = 0; i < N; i++) fb[i] = mix(picOld[i], picNew[i], k);
      break;
    }
    case TR_SLIDE_LEFT:
    case TR_SLIDE_RIGHT: {
      int off = (int)(SCREEN_W * smooth(u));
      bool left = kind == TR_SLIDE_LEFT;
      for (int y = 0; y < SCREEN_H; y++) {
        uint16_t *row = fb + y * SCREEN_W;
        const uint16_t *a = picOld + y * SCREEN_W, *b = picNew + y * SCREEN_W;
        if (left) {   // old moves left by off; new follows on its right
          memcpy(row, a + off, (SCREEN_W - off) * 2);
          memcpy(row + SCREEN_W - off, b, off * 2);
        } else {      // old moves right; new comes in from the left
          memcpy(row, b + SCREEN_W - off, off * 2);
          memcpy(row + off, a, (SCREEN_W - off) * 2);
        }
      }
      break;
    }
    case TR_ZOOM_IN: {
      float s = 1 + 0.8f * u * u;
      zoomBlend(fb, picOld, picNew, s, (int)(32 * smooth(u)), true);
      break;
    }
    case TR_ZOOM_OUT: {
      float v = 1 - u;
      float s = 1 + 0.8f * v * v;
      zoomBlend(fb, picNew, picOld, s, (int)(32 * smooth(v)), true);
      break;
    }
    case TR_HEAD_IN: {   // speeds up into the head; the brain fades in over the second half
      float s = 1 + 9.0f * u * u;
      zoomBlend(fb, picOld, picNew, s, (int)(32 * smooth((u - 0.6f) / 0.4f)), true);
      break;
    }
    case TR_HEAD_OUT: {  // the brain fades away first, then the camera backs out of the head
      float v = 1 - u;
      float s = 1 + 9.0f * v * v;
      zoomBlend(fb, picNew, picOld, s, (int)(32 * smooth((v - 0.6f) / 0.4f)), true);
      break;
    }
  }
  return true;
}
