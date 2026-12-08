#include "screens.h"
#include "settings.h"
#include "ui.h"
#include "pet.h"
#include "habits.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

static const uint16_t GROUND_COL = 0x0961;
// ---------------------------------------------------------------- shared drawing
// ---------------------------------------------------------------- shared drawing: egg and effects
// An egg standing on its bottom at (cx, groundY), tilted as one solid piece by `deg`
// (pivoting on the point it stands on), with 0-3 stages of cracks.
static void drawEgg(Canvas &g, int cx, int groundY, float deg, int cracks) {
  const float H = 40, R = 30;            // half height, half width
  float a = deg * 3.14159f / 180.0f, cs = cosf(a), sn = sinf(a);
  auto inside = [&](float u, float v, float grow) {  // egg-local: u across, v up from the base (negative)
    float t = (v + H) / H;               // -1 at the top, +1 at the base
    if (t < -1 - grow / H || t > 1 + grow / H) return false;
    float tt = t < -1 ? -1 : t > 1 ? 1 : t;
    float w = R * sqrtf(1 - tt * tt) * (1 + 0.14f * tt) + grow;  // wider toward the base
    return fabsf(u) <= w;
  };
  static const int8_t spots[][3] = {{-12, -12, 5}, {11, 6, 6}, {-5, 22, 4}, {13, -21, 3}, {-17, 10, 3}};
  for (int py = groundY - 2 * (int)H - 14; py <= groundY + 2; py++) {
    for (int px = cx - 56; px <= cx + 56; px++) {
      float dx = px - cx, dy = py - groundY;
      float u = dx * cs + dy * sn, v = -dx * sn + dy * cs;
      if (!inside(u, v, 0)) {
        if (inside(u, v, 1.6f)) g.drawPixel(px, py, 0x8C51);  // outline
        continue;
      }
      float vc = v + H;                  // from the egg's centre
      uint16_t c = col::CREAM;
      float w = R * sqrtf(fmaxf(0, 1 - (vc / H) * (vc / H)));
      if (w > 1 && u / w > 0.55f) c = 0xEE74;                       // shade on the right
      if ((u + 11) * (u + 11) + (vc + 20) * (vc + 20) < 30) c = 0xFFFF;  // shine
      for (auto &s : spots)
        if ((u - s[0]) * (u - s[0]) + (vc - s[1]) * (vc - s[1]) < s[2] * s[2]) c = c == 0xEE74 ? 0xC54D : 0xDD8E;
      g.drawPixel(px, py, c);
    }
  }
  if (cracks <= 0) return;
  // a zigzag crack across the top half, in egg-local points (u, from-centre v)
  static const int8_t zig[][2] = {{-27, -4}, {-18, -13}, {-9, -3}, {0, -14}, {9, -3}, {18, -12}, {27, -5}};
  int segs = cracks == 1 ? 2 : cracks == 2 ? 4 : 6;
  auto toScreen = [&](float u, float vc, int &x, int &y) {
    float v = vc - H;
    x = cx + (int)lroundf(u * cs - v * sn);
    y = groundY + (int)lroundf(u * sn + v * cs);
  };
  for (int i = 0; i < segs; i++) {
    int x0, y0, x1, y1;
    toScreen(zig[i][0], zig[i][1], x0, y0);
    toScreen(zig[i + 1][0], zig[i + 1][1], x1, y1);
    g.drawLine(x0, y0, x1, y1, 0x5140);
    g.drawLine(x0, y0 + 1, x1, y1 + 1, 0x5140);
  }
  if (cracks >= 3) {  // little branches
    int x0, y0, x1, y1;
    toScreen(-18, -13, x0, y0); toScreen(-15, -22, x1, y1); g.drawLine(x0, y0, x1, y1, 0x5140);
    toScreen(9, -3, x0, y0);    toScreen(13, 6, x1, y1);    g.drawLine(x0, y0, x1, y1, 0x5140);
  }
}

// Blend the whole screen toward white: a = 0 (as is) .. 256 (all white).
static void washWhite(Canvas &g, int a) {
  if (a <= 0) return;
  if (a >= 256) { g.fillScreen(col::WHITE); return; }
  uint16_t *fb = g.getFramebuffer();
  for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
    uint16_t p = fb[i];
    int r = p >> 11, gg = (p >> 5) & 63, b = p & 31;
    r += ((31 - r) * a) >> 8;
    gg += ((63 - gg) * a) >> 8;
    b += ((31 - b) * a) >> 8;
    fb[i] = (uint16_t)(r << 11 | gg << 5 | b);
  }
}

// Light bursting out of (cx, cy): rays, then a white disc of radius r (k = 0..1 of the way).
static void drawBurst(Canvas &g, int cx, int cy, float k, uint32_t t) {
  float spin = t * 0.002f;
  int len = (int)(40 + 360 * k);
  for (int i = 0; i < 16; i++) {
    float a = spin + i * 3.14159f / 8;
    int x1 = cx + (int)(cosf(a) * len), y1 = cy + (int)(sinf(a) * len);
    uint16_t c = i % 2 ? col::GOLD : col::WHITE;
    g.drawLine(cx, cy, x1, y1, c);
    g.drawLine(cx + 1, cy, x1 + 1, y1, c);
  }
  int r = (int)(k * k * 420);
  if (r > 0) g.fillCircle(cx, cy, r, col::WHITE);
}

// Gold rings pulsing out from (cx, cy), faster when `urgent`.
static void drawRings(Canvas &g, int cx, int cy, uint32_t t, bool urgent) {
  static const uint16_t ring[] = {col::GOLD, col::GOLD_DK, 0x8200, 0x4100};
  uint32_t period = urgent ? 260 : 420;
  for (int k = 0; k < 4; k++) {
    int r = 20 + (int)(((t + k * period / 4) % period) * 60 / period);
    int fade = r < 40 ? 0 : r < 55 ? 1 : r < 70 ? 2 : 3;
    g.drawCircle(cx, cy, r, ring[fade]);
    g.drawCircle(cx, cy, r + 1, ring[fade]);
  }
}

// Twinkling four-point stars around (cx, cy).
static void drawSparkles(Canvas &g, int cx, int cy, uint32_t t) {
  static const int8_t at[][2] = {{-52, -30}, {48, -46}, {-36, -78}, {56, 2}, {-60, 14}, {20, -92}, {38, -70}};
  for (int i = 0; i < 7; i++) {
    int ph = (int)((t / 90 + i * 3) % 8);   // each star grows and shrinks on its own beat
    int s = ph < 4 ? ph : 8 - ph;
    if (s == 0) continue;
    int x = cx + at[i][0], y = cy + at[i][1];
    uint16_t c = i % 2 ? col::GOLD : col::WHITE;
    g.drawFastHLine(x - s * 2, y, s * 4 + 1, c);
    g.drawFastVLine(x, y - s * 2, s * 4 + 1, c);
    if (s >= 2) { g.drawPixel(x - 1, y - 1, c); g.drawPixel(x + 1, y - 1, c); g.drawPixel(x - 1, y + 1, c); g.drawPixel(x + 1, y + 1, c); }
  }
}

// Bits of shell flying out and falling, `t` ms after the egg burst at (cx, cy).
static void drawShellBits(Canvas &g, int cx, int cy, uint32_t t, int groundY) {
  static const int16_t vel[][2] = {{-90, -150}, {80, -170}, {-150, -60}, {140, -90}, {-40, -200}, {30, -120}};
  float s = t / 1000.0f;
  for (int i = 0; i < 6; i++) {
    int x = cx + (int)(vel[i][0] * s);
    int y = cy + (int)(vel[i][1] * s + 400 * s * s);
    if (y > groundY - 3) y = groundY - 3;
    int sz = 4 + i % 3;
    int sp = (int)(t / 80 + i) % 2;
    g.fillTriangle(x - sz, y + sz, x + sz, y + (sp ? -sz : sz), x + (sp ? -sz : sz) / 2, y - sz, col::CREAM);
    g.drawLine(x - sz, y + sz, x + sz, y + (sp ? -sz : sz), 0x8C51);
  }
}

static void drawShadow(Canvas &g, int cx, int y, int rx) {
  for (int dy = -3; dy <= 3; dy++) {
    int w = rx * (16 - dy * dy) / 16;  // a squashed ellipse
    g.drawFastHLine(cx - w, y + dy, 2 * w, col::MID);
  }
}

// A shadow fitted to the frame's feet: as wide as what touches the ground, under it, and
// smaller and fainter while the pet is in the air. Falls back to a plain oval.
static void drawPetShadow(Canvas &g, const Sprite &s, uint8_t a, uint8_t f, int cx, int groundY) {
  int l, r, lift;
  if (!spriteFootprint(s, a, f, l, r, lift)) { drawShadow(g, cx, groundY + 1, 30); return; }
  int rx = (r - l) / 2 + 4 - lift / 2;
  if (rx < 8) rx = 8;
  drawShadow(g, cx + (l + r) / 2, groundY + 1, rx);
}

static void drawGround(Canvas &g, int groundY, int bottom) {
  g.fillRect(0, groundY + 2, SCREEN_W, bottom - groundY - 2, GROUND_COL);
}

// ---------------------------------------------------------------- Home
struct HomeScreen : Screen {
  static const int GROUND = 262;      // where the pet's feet are
  static const int MIN_X = 70, MAX_X = 170;
  // what the pet is doing right now
  uint8_t act = ACT_IDLE;
  uint32_t actStart = 0, actUntil = 0, lastT = 0;
  float x = SCREEN_W / 2, targetX = SCREEN_W / 2;
  int lastFrame = -1, lastX = -1, lastWave = -1;

  HomeScreen() : Screen("Home") {}
  bool event(Ev e) override {
    if (e == EV_CLICK) { app_push(scrStatus); return true; }
    return false;
  }
  void enter() override { lastFrame = -1; actUntil = 0; }

  void start(uint8_t a, uint32_t now, uint32_t ms) {
    act = a;
    actStart = now;
    actUntil = now + ms;
  }
  // Pick the next thing to do: mostly stand about, sometimes wander (not cubs) or do a
  // little move. A logged mood shows now and then; the pet has no needs of its own.
  void decide(uint32_t now) {
    const Sprite &s = petSprite();
    bool canWalk = petStage() > 0 && s.has(ACT_WALKL);
    // a due habit shows first (dirty / hungry / tired); the logged mood only when nothing is due
    uint8_t needAct = habitFaceAction();
    uint8_t moodAct = petMood() != MOOD_NONE && !habitDueCount() ? moodAction(petMood()) : ACT_IDLE;
    uint32_t r = hal_random(100);
    if (needAct != 0xFF && r < 50 && s.has(needAct)) {
      start(needAct, now, s.loopMs(needAct) * 2);
    } else if (moodAct != ACT_IDLE && r < 35 && s.has(moodAct)) {
      start(moodAct, now, s.loopMs(moodAct) * 2);
    } else if (r < 60) {
      start(ACT_IDLE, now, 2000 + hal_random(3000));
    } else if (r < 82 && canWalk) {
      targetX = MIN_X + hal_random(MAX_X - MIN_X);
      start(targetX < x ? ACT_WALKL : ACT_WALKR, now, 8000);
    } else {
      static const uint8_t moves[] = {ACT_POSE, ACT_NOD, ACT_HOP, ACT_BREATH, ACT_SIT};
      uint8_t a = moves[hal_random(sizeof moves)];
      if (!s.has(a)) a = ACT_IDLE;
      start(a, now, s.loopMs(a) * (1 + hal_random(2)));
    }
  }

  bool animate(uint32_t now) override {
    // a new pet hatches and gets a name; a growing one shows its evolution (not while asleep)
    if (petAlive() && !app_asleep()) {
      if (petNeedsHatch()) { app_push(scrHatch); return true; }
      if (!petNamed()) { app_push(scrName); return true; }
      if (petNeedsEvolve() && !petAsleep()) { app_push(scrEvolve); return true; }
    }
    const Sprite &s = petSprite();
    uint32_t dt = lastT ? now - lastT : 0;
    lastT = now;
    if (!s.loaded) return false;
    if (petAsleep()) act = ACT_SLEEP;
    else {
      if (act == ACT_SLEEP || (int32_t)(now - actUntil) >= 0) decide(now);
      if (act == ACT_WALKL || act == ACT_WALKR) {
        float step = dt * 0.04f;  // 40 pixels a second
        if (act == ACT_WALKL) x = x - step < targetX ? targetX : x - step;
        else x = x + step > targetX ? targetX : x + step;
        if (x == targetX) start(ACT_IDLE, now, 1500 + hal_random(2500));
      }
    }
    if (!s.has(act)) act = ACT_IDLE;
    int f = s.frameAt(act, now - actStart) + act * 32;
    if (f != lastFrame || (int)x != lastX) { lastFrame = f; lastX = (int)x; return true; }
    if (habitSmelly() && (int)(now / 120) != lastWave) { lastWave = (int)(now / 120); return true; }  // stink lines move
    return false;
  }

  // Wavy green lines rising from the pet: the shower is overdue (spec 5.4).
  void drawStink(Canvas &g, int cx) {
    int phase = (int)(lastT / 120);
    for (int k = -1; k <= 1; k++) {
      int bx = cx + k * 26;
      for (int y = 0; y < 46; y++) {
        int wob = ((y + phase * 2 + k * 5) / 4) % 4;
        int dx = wob == 0 ? 0 : wob == 1 ? 2 : wob == 2 ? 0 : -2;
        g.drawPixel(bx + dx, GROUND - 70 - y, 0x47E8);
        g.drawPixel(bx + dx + 1, GROUND - 70 - y, 0x2585);
      }
    }
  }
  // A grimy speckle over the room: tidying is overdue (spec 5.4).
  void drawMess(Canvas &g) {
    for (int y = HUD_H + 50; y < HINT_Y; y += 7)
      for (int x = (y * 3) % 11; x < SCREEN_W; x += 11) {
        g.drawPixel(x, y, 0x6A20);
        if ((x + y) % 5 == 0) g.fillRect(x, y, 3, 2, 0x4180);
      }
  }
  // A thought cloud with the most pressing need (spec 10), joined to the pet by little puffs.
  void drawBubble(Canvas &g, int cx, HabitID h) {
    int ccx = cx + 46, ccy = GROUND - 150 + (int)((lastT / 400) % 2);  // a slow bob
    if (ccx + 26 > SCREEN_W) ccx = SCREEN_W - 26;
    if (ccx - 26 < 0) ccx = 26;
    static const int8_t puff[][3] = {{0, 2, 14}, {-14, 5, 10}, {14, 5, 10}, {-7, -8, 11}, {8, -8, 11}, {0, 10, 10}};
    for (auto &p : puff) g.fillCircle(ccx + p[0], ccy + p[1], p[2] + 1, col::MID);  // outline
    for (auto &p : puff) g.fillCircle(ccx + p[0], ccy + p[1], p[2], col::WHITE);
    // the trail of puffs down toward the pet's head
    int hx = cx + 14, hy = GROUND - 96;
    for (int k = 0; k < 3; k++) {
      int px = hx + (ccx - 16 - hx) * (k + 1) / 4, py = hy + (ccy + 14 - hy) * (k + 1) / 4;
      int r = 2 + k;
      g.fillCircle(px, py, r + 1, col::MID);
      g.fillCircle(px, py, r, col::WHITE);
    }
    drawHabitIcon(g, h, ccx, ccy + 2, 10);
  }

  void draw(Canvas &g) override {
    char line[48];
    // name, stage and the cycle's progress
    if (petAlive()) {
      textCentre(g, HUD_H + 6, 2, col::WHITE, petName());
      snprintf(line, sizeof line, "%s - day %d of %d", STAGE_NAMES[petStage()], petDay(), CYCLE_DAYS);
      textCentre(g, HUD_H + 26, 1, col::GREY, line);
      int bx = 20, by = HUD_H + 38, bw = (SCREEN_W - 40) / CYCLE_DAYS;
      for (int d = 1; d <= CYCLE_DAYS; d++) {
        uint16_t c = d < petDay() ? col::ACCENT : d == petDay() ? col::WHITE : col::DARK;
        g.fillRect(bx + (d - 1) * bw, by, bw - 1, 4, c);
        if (d == 10 || d == 20) g.fillRect(bx + d * bw - 1, by - 2, 1, 8, col::GREY);  // stage marks
      }
    } else {
      textCentre(g, HUD_H + 6, 2, col::WHITE, "An egg");
      textCentre(g, HUD_H + 26, 1, col::WARN, "Set the clock and it will hatch");
    }
    drawGround(g, GROUND, HINT_Y);
    const Sprite &s = petSprite();
    if (petAlive() && !petNeedsHatch() && s.loaded) {
      uint8_t fr = s.frameAt(act, lastT - actStart);
      drawPetShadow(g, s, act, fr, (int)x, GROUND);
      spriteDraw(g, s, act, fr, (int)x, GROUND, 1);
      if (act == ACT_SLEEP) {
        textAt(g, (int)x + 30, GROUND - 120, 2, col::GREY, "z");
        textAt(g, (int)x + 42, GROUND - 140, 3, col::GREY, "Z");
      }
      if (habitSmelly()) drawStink(g, (int)x);
      if (habitMessy()) drawMess(g);
      // while it pulls a need face, the cloud shows the need behind that face
      HabitID need = act == habitFaceAction() ? habitFaceNeed() : habitTopNeed();
      if (need != HABIT_NONE && act != ACT_SLEEP) drawBubble(g, (int)x, need);
    } else {
      drawEgg(g, SCREEN_W / 2, GROUND, 0, 0);
      if (petAlive() && !petNeedsHatch()) {
        snprintf(line, sizeof line, hal_sd_ok() ? "No picture of #%d on the card" : "No SD card: no pictures",
                 petSpecies());
        textCentre(g, GROUND + 12, 1, col::WARN, line);
      }
    }
    drawHint(g, "Click: status", "Hold click + turn: zoom");
  }
} homeScreen;

// ---------------------------------------------------------------- Status card (click on Home)
struct StatusScreen : Screen {
  StatusScreen() : Screen("Status") {}
  bool event(Ev e) override {
    if (e == EV_CLICK) { app_pop(); return true; }
    return false;
  }
  void draw(Canvas &g) override {
    drawTitle(g, petAlive() ? petName() : "No pet yet");
    char s[48];
    int y = BODY_Y + 10;
    auto line = [&](uint16_t c, const char *t) { textAt(g, 10, y, 1, c, t); y += 14; };
    if (petAlive()) {
      snprintf(s, sizeof s, "%s, %s", petSpeciesName(), STAGE_NAMES[petStage()]);
      line(col::WHITE, s);
      snprintf(s, sizeof s, "Day %d of %d", petDay(), CYCLE_DAYS);
      line(col::WHITE, s);
      if (petMood() != MOOD_NONE) snprintf(s, sizeof s, "Mood: %s", MOOD_LABELS[petMood()]);
      else snprintf(s, sizeof s, "Mood: none logged yet");
      line(col::WHITE, s);
      y += 4;
      line(col::GREY, "Today");
      y -= 4;
      for (int i = 0; i < HABIT_COUNT; i++) {
        HabitID h = (HabitID)i;
        const HabitConfig &c = habitConfig(h);
        if (!c.enabled) continue;
        char v[24];
        if (h == HABIT_SHOWER || h == HABIT_TIDY) {
          uint32_t ago = app_time_ok() ? (dtSecs(app_now()) - habitLastTs(h)) / 3600 : 0;
          if (ago < 1) snprintf(v, sizeof v, "just now");
          else if (ago < 48) snprintf(v, sizeof v, "%lu h ago", (unsigned long)ago);
          else snprintf(v, sizeof v, "%lu days ago", (unsigned long)(ago / 24));
        } else if (h == HABIT_ENTERTAIN) snprintf(v, sizeof v, "%u game%s", habitToday(h), habitToday(h) == 1 ? "" : "s");
        else if (h == HABIT_FOCUS) snprintf(v, sizeof v, "%u / %u min", habitToday(h), c.goal);
        else snprintf(v, sizeof v, "%u / %u", habitToday(h), c.goal);
        bool d = habitDue(h);
        drawHabitIcon(g, h, 16, y + 3, 5);
        textAt(g, 26, y, 1, d ? col::WARN : col::WHITE, HABIT_NAMES[h]);
        textRight(g, SCREEN_W - 10, y, 1, d ? col::WARN : col::GREY, v);
        y += 12;
      }
      y += 6;
      uint16_t w = petWakeMinute(), sl = petSleepMinute();
      snprintf(s, sizeof s, "Awake %02d:%02d - %02d:%02d", w / 60, w % 60, sl / 60, sl % 60);
      line(col::WHITE, s);
      snprintf(s, sizeof s, petSchedule().n ? "  learned from %d night%s" : "  (default until it sleeps in bed)",
               petSchedule().n, petSchedule().n == 1 ? "" : "s");
      line(col::MID, s);
      if (petAsleep()) line(col::ACCENT, "Asleep in the bedroom");
    }
    y += 8;
    int pct = hal_battery_pct(), mv = hal_battery_mv();
    if (pct >= 0) snprintf(s, sizeof s, "Battery %d%% (%d.%02d V)%s", pct, mv / 1000, mv % 1000 / 10,
                           hal_charging() ? ", charging" : "");
    else snprintf(s, sizeof s, "Battery: unknown");
    line(col::GREY, s);
    drawHint(g, "Click or A: back");
  }
} statusScreen;

// ---------------------------------------------------------------- Hatching (a new pet)
// The egg sits still, then rocks in three bursts (harder each time, cracking after each),
// light bursts out of it, the screen goes white, and the white fades to show the creature
// with bits of shell flying off.
struct HatchScreen : Screen {
  static const int GROUND = 230, EGG_CY = GROUND - 40;
  static const uint32_t BURST_MS = 3700, WHITE_MS = 4100, REVEAL_MS = 4300, CLEAR_MS = 5300;
  uint32_t t0 = 0, t = 0;
  int lastKey = -1;
  HatchScreen() : Screen("Hatch") {}
  bool showHud() const override { return false; }
  bool zoomable() const override { return false; }
  void enter() override { t0 = 0; lastKey = -1; }
  bool revealed() const { return t >= CLEAR_MS; }
  bool event(Ev e) override {
    if (e == EV_CLICK && revealed()) {
      petHatchShown();
      app_pop();  // Home asks for a name next
    } else if (e == EV_CLICK && t < BURST_MS) {
      t0 -= BURST_MS - t;  // impatient: skip to the burst
    }
    return true;  // nothing else to do while hatching
  }
  bool animate(uint32_t now) override {
    if (!t0) t0 = now;
    t = now - t0;
    int key = (int)(t / 40);  // 25 frames a second
    if (key == lastKey) return false;
    lastKey = key;
    return true;
  }
  // The egg's tilt: three rocking bursts, each bigger and quicker than the last.
  float tilt() const {
    static const struct { uint32_t from, to; float deg, hz; } bursts[] = {
        {600, 1300, 5, 3.0f}, {1700, 2400, 9, 3.5f}, {2800, BURST_MS, 15, 5.0f}};
    for (auto &b : bursts)
      if (t >= b.from && t < b.to) {
        float s = (t - b.from) / 1000.0f;
        float env = sinf(3.14159f * (t - b.from) / (b.to - b.from));  // swell in, settle out
        return b.deg * env * sinf(2 * 3.14159f * b.hz * s);
      }
    return 0;
  }
  void draw(Canvas &g) override {
    drawGround(g, GROUND, SCREEN_H);
    int cx = SCREEN_W / 2;
    if (t < BURST_MS) {
      int cracks = t > 3300 ? 3 : t > 2400 ? 2 : t > 1300 ? 1 : 0;
      drawShadow(g, cx, GROUND + 1, 30);
      drawEgg(g, cx, GROUND, tilt(), cracks);
      textCentre(g, 60, 2, col::WHITE, t < 1300 ? "An egg..." : t < 2400 ? "Did it move?" : "It's hatching!");
      return;
    }
    if (t < WHITE_MS) {  // light bursts out of the cracks
      drawShadow(g, cx, GROUND + 1, 30);
      drawEgg(g, cx, GROUND, 0, 3);
      drawBurst(g, cx, EGG_CY, (t - BURST_MS) / (float)(WHITE_MS - BURST_MS), t);
      return;
    }
    if (t < REVEAL_MS) { g.fillScreen(col::WHITE); return; }
    // the creature, with the white fading away and the shell flying off
    const Sprite &s = petSprite();
    uint32_t rt = t - REVEAL_MS;
    uint8_t a = s.has(ACT_HAPPY) ? ACT_HAPPY : ACT_IDLE;
    drawPetShadow(g, s, a, s.frameAt(a, rt), cx, GROUND);
    if (s.loaded) spriteDraw(g, s, a, s.frameAt(a, rt), cx, GROUND, 1);
    else drawEgg(g, cx, GROUND, 0, 3);
    if (rt < 1300) drawShellBits(g, cx, EGG_CY, rt, GROUND);
    if (t < CLEAR_MS) { washWhite(g, 256 - (int)(rt * 256 / (CLEAR_MS - REVEAL_MS))); return; }
    drawSparkles(g, cx, GROUND - 40, t);
    textCentre(g, 40, 2, col::WHITE, "It's a");
    textCentre(g, 62, 2, col::GOLD, petSpeciesName());
    if (t > CLEAR_MS + 800) textCentre(g, 290, 1, col::GREY, "Click: give it a name");
  }
} hatchScreen;

// ---------------------------------------------------------------- Naming (letter picker, spec 8.3)
static const char NAME_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ";
static const int NAME_NCH = sizeof(NAME_CHARS) - 1;
static bool nameRenaming = false;  // from Settings (A on an empty name cancels) vs. a new pet

struct NameScreen : Screen {
  char buf[NAME_MAX + 1];
  int len = 0, cur = 0;
  bool warnEmpty = false;
  NameScreen() : Screen("Name") {}
  bool showHud() const override { return nameRenaming; }
  bool animate(uint32_t) override {  // named some other way (the serial console): nothing left to do here
    if (!nameRenaming && petNamed()) { app_pop(); return true; }
    return false;
  }
  bool zoomable() const override { return false; }
  void enter() override {
    memset(buf, 0, sizeof buf);
    len = 0;
    cur = 0;
    warnEmpty = false;
    if (nameRenaming && petNamed()) {
      strncpy(buf, petName(), NAME_MAX);
      len = (int)strlen(buf);
    }
  }
  bool event(Ev e) override {
    warnEmpty = false;
    if (e == EV_CW || e == EV_CCW) { cur = (cur + NAME_NCH + (e == EV_CW ? 1 : -1)) % NAME_NCH; return true; }
    if (e == EV_CLICK) {
      if (len < NAME_MAX) buf[len++] = NAME_CHARS[cur];
      return true;
    }
    if (e == EV_A) {
      if (len) buf[--len] = 0;
      else if (nameRenaming) app_pop();
      return true;
    }
    if (e == EV_B) {  // B confirms the name
      while (len && buf[len - 1] == ' ') buf[--len] = 0;  // no trailing spaces
      int start = 0;
      while (buf[start] == ' ') start++;
      if (!buf[start]) { warnEmpty = true; return true; }
      petSetName(buf + start);
      nameRenaming = false;
      app_pop();
      return true;
    }
    return true;  // nothing else (no shortcut, no zoom) while typing
  }
  void draw(Canvas &g) override {
    int top = nameRenaming ? HUD_H : 0;
    textCentre(g, top + 14, 2, col::WHITE, nameRenaming ? "Rename your pet" : "Name your pet");
    const Sprite &s = petSprite();
    if (s.loaded) spriteDraw(g, s, ACT_IDLE, 0, SCREEN_W / 2, top + 156, 1);
    // the name so far, with the letter being chosen in the next box
    const int BW = 26, x0 = (SCREEN_W - NAME_MAX * BW) / 2, y = top + 172;
    for (int i = 0; i < NAME_MAX; i++) {
      int x = x0 + i * BW;
      bool here = i == len;
      g.fillRect(x + 2, y + 26, BW - 4, 2, here ? col::GOLD : col::MID);
      char c[2] = {(char)(i < len ? buf[i] : here ? NAME_CHARS[cur] : 0), 0};
      if (c[0] == ' ' && here) c[0] = '_';
      if (c[0]) textAt(g, x + 7, y + 4, 2, here ? col::GOLD : col::WHITE, c);
    }
    // the letter wheel
    if (len < NAME_MAX) {
      int wy = y + 44;
      for (int k = -3; k <= 3; k++) {
        char c[2] = {NAME_CHARS[(cur + k + NAME_NCH) % NAME_NCH], 0};
        if (c[0] == ' ') c[0] = '_';
        int sz = k == 0 ? 3 : 2;
        textAt(g, SCREEN_W / 2 + k * 28 - 3 * sz, wy + (k == 0 ? 0 : 4), sz, k == 0 ? col::GOLD : col::MID, c);
      }
    } else {
      textCentre(g, y + 48, 1, col::GREY, "That's the most letters a name can have");
    }
    if (warnEmpty) textCentre(g, y + 76, 1, col::WARN, "Add at least one letter first");
    drawHint(g, "Turn: letter  Click: add  A: delete", "B: done");
  }
} nameScreen;

// ---------------------------------------------------------------- Evolution (spec 7.3)
// Gold rings pulse out of the pet (faster and faster; a cub also trembles), light bursts
// out of it, the screen goes white, and the white fades to show the new stage with sparkles.
struct EvolveScreen : Screen {
  static const int GROUND = 230, MID_Y = GROUND - 45;
  static const uint32_t BURST_MS = 1800, WHITE_MS = 2200, REVEAL_MS = 2350, CLEAR_MS = 3150;
  Sprite before;  // the stage it grew out of
  uint8_t toStage = 1;
  uint32_t t0 = 0, t = 0;
  int lastKey = -1;
  EvolveScreen() : Screen("Evolve") {}
  bool showHud() const override { return false; }
  bool zoomable() const override { return false; }
  void enter() override {
    toStage = petStage();
    before.load(petSpecies(), toStage - 1);
    t0 = 0;
    lastKey = -1;
  }
  void leave() override { before.unload(); }
  bool event(Ev e) override {
    if (e == EV_CLICK && t > CLEAR_MS + 600) {
      petEvolveShown();
      app_pop();
    }
    return true;
  }
  bool animate(uint32_t now) override {
    if (!t0) t0 = now;
    t = now - t0;
    int key = (int)(t / 40);
    if (key == lastKey) return false;
    lastKey = key;
    return true;
  }
  void draw(Canvas &g) override {
    drawGround(g, GROUND, SCREEN_H);
    int cx = SCREEN_W / 2;
    if (t < BURST_MS) {
      drawRings(g, cx, MID_Y, t, t > BURST_MS / 2);
      int x = cx;
      if (toStage == 1 && t > 800) x += (int)((t / 50) % 2 ? 2 : -2) * (int)(1 + (t - 800) / 400);  // the cub trembles
      drawPetShadow(g, before, ACT_IDLE, before.frameAt(ACT_IDLE, t), cx, GROUND);
      if (before.loaded) spriteDraw(g, before, ACT_IDLE, before.frameAt(ACT_IDLE, t), x, GROUND, 1);
      textCentre(g, 50, 2, col::WHITE, t < 900 ? "Hm?" : "What's happening?");
      return;
    }
    if (t < WHITE_MS) {
      drawPetShadow(g, before, ACT_IDLE, 0, cx, GROUND);
      if (before.loaded) spriteDraw(g, before, ACT_IDLE, 0, cx, GROUND, 1);
      drawBurst(g, cx, MID_Y, (t - BURST_MS) / (float)(WHITE_MS - BURST_MS), t);
      return;
    }
    if (t < REVEAL_MS) { g.fillScreen(col::WHITE); return; }
    const Sprite &s = petSprite();
    uint32_t rt = t - REVEAL_MS;
    uint8_t a = s.has(ACT_HAPPY) ? ACT_HAPPY : ACT_IDLE;
    drawPetShadow(g, s, a, s.frameAt(a, rt), cx, GROUND);
    if (s.loaded) spriteDraw(g, s, a, s.frameAt(a, rt), cx, GROUND, 1);
    if (t < CLEAR_MS) { washWhite(g, 256 - (int)(rt * 256 / (CLEAR_MS - REVEAL_MS))); return; }
    drawSparkles(g, cx, GROUND - 40, t);
    textCentre(g, 40, 2, col::GOLD, petName());
    textCentre(g, 62, 2, col::WHITE, toStage == 1 ? "is growing up!" : "is nearly grown!");
    if (t > CLEAR_MS + 600) textCentre(g, 290, 1, col::GREY, "Click: continue");
  }
} evolveScreen;

// ---------------------------------------------------------------- Floor plan (zoomed out, spec 14.2)
enum Room : uint8_t { R_BEDROOM, R_BATHROOM, R_KITCHEN, R_ATTIC, R_LIVING, R_LIBRARY, R_DOOR, R_COUNT };
static const char *const ROOM_NAMES[R_COUNT] = {"Bedroom", "Bathroom", "Kitchen", "Attic",
                                                "Living Room", "Library", "Front Door"};
static const char *const ROOM_WHAT[R_COUNT] = {"Wardrobe, sleep", "Bathe, teeth", "Water, coffee", "Settings",
                                               "Tidy up", "Focus timer", "Carnival, market"};
// clockwise around the house
static const Room RING[R_COUNT] = {R_BEDROOM, R_BATHROOM, R_ATTIC, R_LIBRARY, R_DOOR, R_LIVING, R_KITCHEN};

// A room that isn't built yet.
struct RoomScreen : Screen {
  Room room = R_BEDROOM;
  RoomScreen() : Screen("Room") {}
  void draw(Canvas &g) override {
    drawTitle(g, ROOM_NAMES[room]);
    textCentre(g, 120, 2, col::WHITE, ROOM_WHAT[room]);
    textCentre(g, 150, 2, col::GREY, "(coming in step 4)");
    drawHint(g, "A: back to the floor plan");
  }
} roomScreen;

struct FloorPlanScreen : Screen {
  int pos = 0;  // index into RING
  FloorPlanScreen() : Screen("Floor plan") {}
  bool event(Ev e) override {
    if (e == EV_CW || e == EV_CCW) { pos = (pos + R_COUNT + (e == EV_CW ? 1 : -1)) % R_COUNT; return true; }
    if (e == EV_CLICK) {
      Room r = RING[pos];
      if (r == R_ATTIC) app_push(scrSettings);
      else { roomScreen.room = r; app_push(&roomScreen); }
      return true;
    }
    return false;
  }
  void cell(Canvas &g, Room r, int x, int y, int w, int h) {
    bool sel = RING[pos] == r;
    g.fillRect(x + 2, y + 2, w - 4, h - 4, col::DARK);
    if (sel) for (int i = 0; i < 3; i++) g.drawRect(x + i, y + i, w - 2 * i, h - 2 * i, col::GOLD);
    else g.drawRect(x + 2, y + 2, w - 4, h - 4, col::MID);
    int cy = y + h / 2;
    textAt(g, x + (w - textW(ROOM_NAMES[r], 1)) / 2, cy - 10, 1, sel ? col::GOLD : col::WHITE, ROOM_NAMES[r]);
    textAt(g, x + (w - textW(ROOM_WHAT[r], 1)) / 2, cy + 4, 1, col::GREY, ROOM_WHAT[r]);
  }
  void draw(Canvas &g) override {
    const int top = HUD_H + 4, cw = SCREEN_W / 2, ch = 68;
    cell(g, R_BEDROOM, 0, top, cw, ch);
    cell(g, R_BATHROOM, cw, top, cw, ch);
    cell(g, R_KITCHEN, 0, top + ch, cw, ch);
    cell(g, R_ATTIC, cw, top + ch, cw, ch);
    cell(g, R_LIVING, 0, top + 2 * ch, cw, ch);
    cell(g, R_LIBRARY, cw, top + 2 * ch, cw, ch);
    cell(g, R_DOOR, 0, top + 3 * ch, SCREEN_W, HINT_Y - top - 3 * ch - 2);
    drawHint(g, "Turn: room   Click: go in", "A or hold click + turn: home");
  }
} floorPlan;

// ---------------------------------------------------------------- zoomed in (step 5)
struct PlaceholderScreen : Screen {
  const char *what, *when;
  PlaceholderScreen(const char *t, const char *w, const char *n) : Screen(t), what(w), when(n) {}
  void draw(Canvas &g) override {
    drawTitle(g, title);
    textCentre(g, 120, 2, col::WHITE, what);
    textCentre(g, 150, 2, col::GREY, when);
    drawHint(g, "Hold click + turn: zoom", "A: home");
  }
};
static PlaceholderScreen mood("Mood & cycle", "Forms go here", "(step 5)");

// ---------------------------------------------------------------- Settings > Habits
static const char *const HABIT_ABOUT[HABIT_COUNT] = {
    "Glasses, spread over your day", "Meals, spread over your day", "Cups, spread over your day",
    "Brushes, spread over your day", "Due this long after the last", "Due this long after the last",
    "Reminded mid-day if none yet", "Bored at random times a day", "Counted only, no reminder"};

struct HabitEditScreen : Screen {
  HabitID h = HABIT_WATER;
  enum { ON, REMIND, GOAL, COUNT };
  int sel = 0;
  bool editing = false;
  HabitEditScreen() : Screen("Habit") {}
  void enter() override { sel = 0; editing = false; }
  bool event(Ev e) override {
    HabitConfig c = habitConfig(h);
    if (editing) {
      if (e == EV_CW || e == EV_CCW) {
        const HabitGoalRange &r = habitGoalRange(h);
        int v = (int)c.goal + (e == EV_CW ? r.step : -(int)r.step);
        c.goal = v < r.min ? r.min : v > r.max ? r.max : v;
        habitSetConfig(h, c);
        return true;
      }
      if (e == EV_CLICK || e == EV_A) { editing = false; app_time_changed(); return true; }
      return true;
    }
    if (e == EV_CW || e == EV_CCW) { sel = (sel + COUNT + (e == EV_CW ? 1 : -1)) % COUNT; return true; }
    if (e == EV_CLICK) {
      if (sel == ON) c.enabled = !c.enabled;
      else if (sel == REMIND) c.reminders = !c.reminders;
      else editing = true;
      if (sel != GOAL) habitSetConfig(h, c);
      app_time_changed();  // re-check what's due straight away
      return true;
    }
    return false;
  }
  void draw(Canvas &g) override {
    drawTitle(g, HABIT_NAMES[h]);
    const HabitConfig &c = habitConfig(h);
    const HabitGoalRange &r = habitGoalRange(h);
    char v[24];
    habitGoalText(h, c.goal, v, sizeof v);
    int y = BODY_Y + 8;
    drawRow(g, y, sel == ON, false, "Habit", c.enabled ? "On" : "Off");
    drawRow(g, y += ROW_H, sel == REMIND, false, "Reminders", c.reminders ? "On" : "Off");
    drawRow(g, y += ROW_H, sel == GOAL, editing, r.every ? "How often" : "Amount", v);
    y += ROW_H + 10;
    textCentre(g, y, 1, col::GREY, HABIT_ABOUT[h]);
    if (!c.enabled) textCentre(g, y + 14, 1, col::MID, "Off: no reminders, not scored");
    else if (!c.reminders) textCentre(g, y + 14, 1, col::MID, "Still logged and scored, never nags");
    if (editing) drawHint(g, "Turn: change", "Click or A: done");
    else drawHint(g, "Turn: move   Click: change", "A: back");
  }
} habitEditScreen;

struct HabitListScreen : Screen {
  int sel = 0;
  HabitListScreen() : Screen("Habits") {}
  bool event(Ev e) override {
    if (e == EV_CW || e == EV_CCW) { sel = (sel + HABIT_COUNT + (e == EV_CW ? 1 : -1)) % HABIT_COUNT; return true; }
    if (e == EV_CLICK) { habitEditScreen.h = (HabitID)sel; app_push(&habitEditScreen); return true; }
    return false;
  }
  void draw(Canvas &g) override {
    drawTitle(g, "Habits");
    const int RH = 26;
    int y = BODY_Y + 2;
    for (int i = 0; i < HABIT_COUNT; i++, y += RH) {
      HabitID h = (HabitID)i;
      const HabitConfig &c = habitConfig(h);
      bool s = i == sel;
      g.fillRect(0, y, SCREEN_W, RH - 2, s ? col::ACCENT : col::BLACK);
      drawHabitIcon(g, h, 12, y + RH / 2 - 1, 7);
      uint16_t fg = s ? col::BLACK : c.enabled ? col::WHITE : col::MID;
      textAt(g, 26, y + 5, 2, fg, HABIT_NAMES[h]);
      char v[24];
      if (!c.enabled) snprintf(v, sizeof v, "off");
      else habitGoalText(h, c.goal, v, sizeof v);
      if (textW(HABIT_NAMES[h], 2) + 30 + textW(v, 1) > SCREEN_W - 6) {  // too tight: "up to 2 a day" -> "up to 2"
        char *d = strstr(v, " a day");
        if (d) *d = 0;
      }
      textRight(g, SCREEN_W - 6, y + 8, 1, fg, v);
    }
    drawHint(g, "Turn: move   Click: change", "A: back");
  }
} habitListScreen;

// ---------------------------------------------------------------- Settings
struct SettingsScreen : Screen {
  enum { NAME, HABITS, BRIGHT, SLEEP, BKEY, CLOCK, SETTIME, COUNT };
  int sel = 0;
  bool editing = false;
  SettingsScreen() : Screen("Attic: Settings") {}
  void enter() override { sel = 0; editing = false; }
  void leave() override { settingsSave(); }

  void change(int dir) {
    switch (sel) {
      case BRIGHT: {
        int b = settings.brightness + dir * 10;
        settings.brightness = b < 10 ? 10 : b > 100 ? 100 : b;
        hal_backlight(settingsBacklight());  // see it change straight away
        break;
      }
      case SLEEP: settings.sleepIdx = (settings.sleepIdx + SLEEP_COUNT + dir) % SLEEP_COUNT; break;
      case BKEY: settings.bAction = (settings.bAction + B_ACTION_COUNT + dir) % B_ACTION_COUNT; break;
      case CLOCK: settings.clock24 = !settings.clock24; break;
    }
  }
  bool event(Ev e) override {
    if (editing) {
      if (e == EV_CW || e == EV_CCW) { change(e == EV_CW ? 1 : -1); return true; }
      if (e == EV_CLICK || e == EV_A) { editing = false; settingsSave(); return true; }
      return e == EV_B;  // B does nothing while a value is being changed
    }
    if (e == EV_CW || e == EV_CCW) { sel = (sel + COUNT + (e == EV_CW ? 1 : -1)) % COUNT; return true; }
    if (e == EV_CLICK) {
      if (sel == SETTIME) app_push(scrSetClock);
      else if (sel == NAME) { if (petAlive()) { nameRenaming = true; app_push(scrName); } }
      else if (sel == HABITS) app_push(&habitListScreen);
      else editing = true;
      return true;
    }
    return false;
  }
  void draw(Canvas &g) override {
    drawTitle(g, title);
    char v[16];
    int y = BODY_Y + 8;
    snprintf(v, sizeof v, "%d%%", settings.brightness);
    drawRow(g, y, sel == NAME, false, "Pet name", petAlive() ? petName() : "-");
    drawRow(g, y += ROW_H, sel == HABITS, false, "Habits", ">");
    drawRow(g, y += ROW_H, sel == BRIGHT, editing && sel == BRIGHT, "Brightness", v);
    drawRow(g, y += ROW_H, sel == SLEEP, editing && sel == SLEEP, "Screen off", SLEEP_NAMES[settings.sleepIdx]);
    drawRow(g, y += ROW_H, sel == BKEY, editing && sel == BKEY, "B button", B_ACTION_NAMES[settings.bAction]);
    drawRow(g, y += ROW_H, sel == CLOCK, editing && sel == CLOCK, "Clock", settings.clock24 ? "24 h" : "12 h");
    drawRow(g, y += ROW_H, sel == SETTIME, false, "Date & time", ">");
    char bat[32];
    int mv = hal_battery_mv();
    if (mv > 0) snprintf(bat, sizeof bat, "Battery %d.%02d V", mv / 1000, mv % 1000 / 10);
    else snprintf(bat, sizeof bat, "Battery: unknown");
    textCentre(g, 260, 1, col::GREY, bat);
    textCentre(g, 274, 1, col::MID, "Tama v0.3");
    if (editing) drawHint(g, "Turn: change value", "Click or A: done");
    else drawHint(g, "Turn: move   Click: change", "A: back");
  }
} settingsScreen;

// ---------------------------------------------------------------- Set date & time
struct SetClockScreen : Screen {
  enum { YEAR, MONTH, DAY, HOUR, MIN, COUNT };
  DateTime t;
  int field = 0;
  SetClockScreen() : Screen("Date & time") {}
  void enter() override {
    field = 0;
    t = app_time_ok() ? app_now() : DateTime{2026, 1, 1, 12, 0, 0};
    t.s = 0;
  }
  static int wrap(int v, int lo, int hi) { return v < lo ? hi : v > hi ? lo : v; }
  bool event(Ev e) override {
    if (e == EV_CW || e == EV_CCW) {
      int d = e == EV_CW ? 1 : -1;
      switch (field) {
        case YEAR: t.y = wrap(t.y + d, 2024, 2099); break;
        case MONTH: t.mo = wrap(t.mo + d, 1, 12); break;
        case DAY: t.d = wrap(t.d + d, 1, daysInMonth(t.y, t.mo)); break;
        case HOUR: t.h = wrap(t.h + d, 0, 23); break;
        case MIN: t.mi = wrap(t.mi + d, 0, 59); break;
      }
      if (t.d > daysInMonth(t.y, t.mo)) t.d = daysInMonth(t.y, t.mo);
      return true;
    }
    if (e == EV_CLICK) {
      if (++field == COUNT) {
        t.s = 0;
        if (hal_rtc_write(t)) hal_log("[clock] set to %04d-%02d-%02d %02d:%02d\n", t.y, t.mo, t.d, t.h, t.mi);
        else hal_log("[clock] could not write the clock chip\n");
        app_time_changed();
        app_pop();
      }
      return true;
    }
    return e == EV_B;  // no shortcut in the middle of setting the time
  }
  void draw(Canvas &g) override {
    drawTitle(g, title);
    static const char *names[] = {"Year", "Month", "Day", "Hour", "Minute"};
    int vals[] = {t.y, t.mo, t.d, t.h, t.mi};
    int y = BODY_Y + 10;
    for (int i = 0; i < COUNT; i++, y += 34) {
      bool sel = i == field;
      g.fillRect(0, y, SCREEN_W, 30, sel ? col::WARN : col::BLACK);
      uint16_t fg = sel ? col::BLACK : (i < field ? col::GOOD : col::WHITE);
      textAt(g, 10, y + 8, 2, fg, names[i]);
      char v[12];
      if (i == MONTH) snprintf(v, sizeof v, "%s", monthName(t.mo));
      else if (i == YEAR) snprintf(v, sizeof v, "%d", vals[i]);
      else snprintf(v, sizeof v, "%02d", vals[i]);
      textRight(g, SCREEN_W - 12, y + 4, 3, fg, v);
    }
    char d[24];
    dtFormatDate(t, d, sizeof d);
    textCentre(g, y + 6, 2, col::GREY, d);
    drawHint(g, "Turn: change   Click: next (last saves)", "A: cancel");
  }
} setClockScreen;

Screen *scrHome = &homeScreen;
Screen *scrFloorPlan = &floorPlan;
Screen *scrMood = &mood;
Screen *scrSettings = &settingsScreen;
Screen *scrSetClock = &setClockScreen;
Screen *scrStatus = &statusScreen;
Screen *scrHatch = &hatchScreen;
Screen *scrName = &nameScreen;
Screen *scrEvolve = &evolveScreen;
Screen *scrHabits = &habitListScreen;
Screen *scrHabitEdit = &habitEditScreen;
