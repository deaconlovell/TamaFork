#include "weather_fx.h"
#include "app.h"

static int forced = -1;
void weatherForce(int k) { forced = k; }
WeatherKind weatherNow() {
  if (forced >= 0 && forced < WX_COUNT) return (WeatherKind)forced;
  return netWeather(app_now(), app_time_ok());
}
int weatherSky(WeatherKind k) {
  switch (k) {
    case WX_PARTLY: return 1;
    case WX_CLOUDY: case WX_FOG: case WX_DRIZZLE: case WX_RAIN: case WX_SNOW: case WX_STORM: return 2;
    default: return 0;
  }
}

static inline uint16_t mixk(uint16_t a, uint16_t b, int k) {
  if (k <= 0) return a;
  if (k >= 256) return b;
  int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31, br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
  return (uint16_t)(((ar + (br - ar) * k / 256) << 11) | ((ag + (bg - ag) * k / 256) << 5) | (ab + (bb - ab) * k / 256));
}
static inline uint32_t hsh(uint32_t a) { a ^= a >> 16; a *= 0x7feb352dU; a ^= a >> 15; a *= 0x846ca68bU; a ^= a >> 16; return a; }

void weatherFx(Canvas &g, WeatherKind k, int x0, int y0, int w, int h, uint32_t t, bool (*inside)(int, int), bool night) {
  if (k == WX_NONE || k == WX_CLEAR || w <= 0 || h <= 0) return;
  uint16_t *fb = g.getFramebuffer();
  const int W = g.width(), H = g.height();
  const bool small = w < 120;   // a window: packed closer so it still reads
  auto put = [&](int x, int y, uint16_t c, int a) {
    if (x < x0 || y < y0 || x >= x0 + w || y >= y0 + h || x < 0 || y < 0 || x >= W || y >= H) return;
    if (inside && !inside(x, y)) return;
    uint16_t &d = fb[y * W + x];
    d = mixk(d, c, a);
  };
  const uint16_t DROP = night ? 0xA53F : 0xEFFF, DARK = 0x3166, FLAKE = 0xFFFF;
  switch (k) {
    case WX_DRIZZLE: case WX_RAIN: case WX_STORM: {
      // streaks falling a little slanted, in columns so they never bunch up
      int n = k == WX_DRIZZLE ? 1 : k == WX_RAIN ? 2 : 3;   // drops per column
      int len = k == WX_DRIZZLE ? 4 : 9, speed = k == WX_DRIZZLE ? 9 : 16;   // px per 100 ms
      int step = small ? 4 : 7;
      for (int cx = x0 - h / 4; cx < x0 + w; cx += step) {
        for (int j = 0; j < n; j++) {
          uint32_t r = hsh((uint32_t)(cx * 31 + j * 977));
          int period = h + 20;
          int y = (int)((r % period + t * speed / 100) % period) + y0 - 10;
          int x = cx + (int)(r >> 8) % 7 + (y - y0) / 4;
          for (int i = 0; i < len; i++) {   // a bright streak with a dark edge, so it reads on any sky
            put(x - i / 4 + 1, y - i, DARK, 90 - i * 6);
            put(x - i / 4, y - i, DROP, 235 - i * 14);
          }
        }
      }
      if (k == WX_STORM) {   // now and then, lightning: the whole view flashes
        uint32_t ph = t % 6000;
        if (ph < 90 || (ph > 180 && ph < 240))
          for (int y = y0; y < y0 + h; y++)
            for (int x = x0; x < x0 + w; x++) put(x, y, 0xFFFF, 110);
      }
      break;
    }
    case WX_SNOW: {
      for (int cx = x0; cx < x0 + w; cx += small ? 6 : 9) {
        for (int j = 0; j < 3; j++) {
          uint32_t r = hsh((uint32_t)(cx * 53 + j * 1543));
          int period = h + 10;
          int y = (int)((r % period + t * 3 / 100) % period) + y0 - 4;
          int sway = (int)((((t / 120 + (r >> 4)) % 12) < 6 ? ((t / 120 + (r >> 4)) % 6) : 6 - ((t / 120 + (r >> 4)) % 6)));
          int x = cx + (int)(r >> 9) % 9 + sway - 3;
          int big = (r >> 20) & 1;
          put(x + 1, y + 2, DARK, 70);   // a soft shadow under it
          put(x, y, FLAKE, 255);
          put(x + 1, y, FLAKE, 255);
          put(x, y + 1, FLAKE, 255);
          put(x + 1, y + 1, FLAKE, 230);
          if (big) { put(x - 1, y, FLAKE, 160); put(x + 2, y + 1, FLAKE, 160); put(x, y - 1, FLAKE, 160); put(x + 1, y + 2, FLAKE, 160); }
        }
      }
      break;
    }
    case WX_FOG: {   // pale bands drifting sideways
      for (int y = y0; y < y0 + h; y++) {
        int band = (y - y0) / 6;
        int a = 90 + (int)(hsh((uint32_t)band) % 50);
        int drift = (int)(t / 60 + band * 17);
        for (int x = x0; x < x0 + w; x++) {
          int wave = ((x + drift) / 12 + band) % 5;
          put(x, y, 0xEF7D, a + wave * 8);
        }
      }
      break;
    }
    case WX_PARTLY: case WX_CLOUDY: {   // a few soft clouds drifting across the top
      int n = k == WX_PARTLY ? 2 : 3;
      uint16_t c = k == WX_PARTLY ? 0xFFFF : 0xC618;
      for (int i = 0; i < n; i++) {
        int cw = 34 + i * 10, chh = 10 + i * 2;
        int span = w + cw * 2;
        int cx = x0 - cw + (int)((t / (90 + i * 40) + (uint32_t)i * 97) % (uint32_t)span);
        int cy = y0 + 8 + i * 13;
        for (int yy = -chh; yy <= chh; yy++)
          for (int xx = -cw; xx <= cw; xx++) {
            int d = xx * xx * chh * chh / (cw * cw) + yy * yy;
            int bump = (xx / 9) % 2 ? 2 : 0;
            if (d <= (chh - bump) * (chh - bump)) put(cx + xx, cy + yy, c, night ? 90 : 170);
          }
      }
      break;
    }
    default: break;
  }
}
