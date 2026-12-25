#include "tour.h"
#include "screens.h"
#include "reading.h"
#include "reader.h"
#include "library.h"
#include "bestiary.h"
#include "net.h"
#include "music.h"
#include "musicsync.h"
#include "sound.h"
#include "checkin_ui.h"
#include "games.h"
#include "settings.h"
#include "ui.h"
#include "pet.h"
#include "habits.h"
#include "room.h"
#include "market.h"
#include "wear.h"
#include "transition.h"
#include "fresh.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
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
// Blends the whole screen toward colour c (a = 0..256).
// How a room is dimmed behind its menus, and when the zoom starts dimming it (t).
static const uint16_t BACKDROP_COL = 0x0844;
static const float DIM_FROM = 0.7f;
static void washColor(Canvas &g, uint16_t c, int a) {
  if (a <= 0) return;
  if (a >= 256) { g.fillScreen(c); return; }
  int cr = c >> 11, cg = (c >> 5) & 63, cb = c & 31;
  uint16_t *fb = g.getFramebuffer();
  for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
    uint16_t p = fb[i];
    int r = p >> 11, gg = (p >> 5) & 63, b = p & 31;
    r += ((cr - r) * a) >> 8;
    gg += ((cg - gg) * a) >> 8;
    b += ((cb - b) * a) >> 8;
    fb[i] = (uint16_t)(r << 11 | gg << 5 | b);
  }
}
static void washWhite(Canvas &g, int a) { washColor(g, col::WHITE, a); }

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
// A see-through shadow for a lit floor: darkens what is under it.
static void drawSoftShadow(Canvas &g, int cx, int y, int rx) {
  uint16_t *fb = g.getFramebuffer();
  for (int dy = -3; dy <= 3; dy++) {
    int w = rx * (16 - dy * dy) / 16, sy = y + dy;
    if (sy < 0 || sy >= SCREEN_H) continue;
    for (int x = cx - w; x < cx + w; x++) {
      if (x < 0 || x >= SCREEN_W) continue;
      uint16_t p = fb[sy * SCREEN_W + x];
      // each channel times 5/8
      fb[sy * SCREEN_W + x] = (uint16_t)((((p >> 11) * 5 >> 3) << 11) | ((((p >> 5) & 63) * 5 >> 3) << 5) | ((p & 31) * 5 >> 3));
    }
  }
}

static void drawPetShadow(Canvas &g, const Sprite &s, uint8_t a, uint8_t f, int cx, int groundY, bool soft = false) {
  int l, r, lift;
  int sx = cx, rx = 30;
  if (spriteFootprint(s, a, f, l, r, lift)) {
    rx = (r - l) / 2 + 4 - lift / 2;
    if (rx < 8) rx = 8;
    sx = cx + (l + r) / 2;
  }
  if (soft) drawSoftShadow(g, sx, groundY + 1, rx);
  else drawShadow(g, sx, groundY + 1, rx);
}

static void drawGround(Canvas &g, int groundY, int bottom) {
  g.fillRect(0, groundY + 2, SCREEN_W, bottom - groundY - 2, GROUND_COL);
}

// A grimy speckle over the room: tidying is overdue (spec 5.4).
static void drawMessOverlay(Canvas &g) {
  for (int y = HUD_H + 50; y < HINT_Y; y += 7)
    for (int x = (y * 3) % 11; x < SCREEN_W; x += 11) {
      g.drawPixel(x, y, 0x6A20);
      if ((x + y) % 5 == 0) g.fillRect(x, y, 3, 2, 0x4180);
    }
}

static bool cheerPending = false;  // a room log cleared a need: the pet cheers on Home (spec 10)

// ---------------------------------------------------------------- Home
// Home's Decorate bubble (decision 131), drawn by helpers further down
static void homeDecorDraw(Canvas &g, uint32_t now, float pop);

struct HomeScreen : Screen {
  const char *music() const override { return "home"; }
  // Turning picks the Decorate bubble; nothing picked is the clear view. It clears itself after a while.
  static const uint32_t DECOR_MS = 8000;
  bool decor = false;
  uint32_t decorAt = 0, decorNow = 0;
  static const int GROUND = HUD_H + HOME_FEET;  // where the pet's feet are
  static const uint16_t OUTLINE = 0x28A4;  // dark plum, around text on the wallpaper
  static const int MIN_X = 70, MAX_X = 170;
  // what the pet is doing right now
  uint8_t act = ACT_IDLE;
  uint32_t actStart = 0, actUntil = 0, lastT = 0, lastPrep = 0;
  float x = SCREEN_W / 2, targetX = SCREEN_W / 2;
  int lastFrame = -1, lastX = -1, lastWave = -1, lastCloud = -2;

  HomeScreen() : Screen("Home") {}
  bool event(Ev e) override {
    if (e == EV_CW || e == EV_CCW) { decor = !decor && !petAsleep(); decorAt = decorNow; return true; }
    if (e == EV_CLICK) {
      bool d = decor;
      decor = false;
      app_push(d ? scrDecorate : scrStatus);
      return true;
    }
    return false;
  }
  void enter() override { lastFrame = -1; actUntil = 0; decor = false; }

  void start(uint8_t a, uint32_t now, uint32_t ms) {
    act = a;
    actStart = now;
    actUntil = now + ms;
  }
  // Pick the next thing to do: mostly stand about, sometimes wander (not babies) or do a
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
    // the very first time: set up habits and the clock (spec 8.1); a pet from before skips it
    if (!settings.setupDone && !app_asleep()) {
      if (petNamed()) { settings.setupDone = 1; settingsSave(); }
      else { app_push(scrSetup); return true; }
    }
    // a new pet hatches and gets a name; a growing one shows its evolution (not while asleep)
    if (petAlive() && !app_asleep()) {
      if (petFarewell()) { app_push(scrFarewell); return true; }   // the last pet's goodbye comes first
      if (petNeedsHatch()) { app_push(scrHatch); return true; }
      if (!petNamed()) { app_push(scrName); return true; }
      if (petNeedsEvolve() && !petAsleep()) { app_push(scrEvolve); return true; }
    }
    const Sprite &s = petSprite();
    uint32_t dt = lastT ? now - lastT : 0;
    lastT = now;
    bool decorRedraw = false;
    if (decor) {   // the Decorate bubble bobs, then goes by itself
      if (now - decorAt > DECOR_MS) decor = false;
      decorRedraw = now / 110 != decorNow / 110 || !decor;
    }
    decorNow = now;
    if (decorRedraw && !s.loaded) return true;
    // keep the dollhouse ready in the background, a room at a time, so zooming out never stalls
    if (now - lastPrep > 400) { lastPrep = now; housePrepare(app_time_ok() ? lightAt(app_now()) : LIGHT_DAY); }
    if (!s.loaded) return false;
    if (petAsleep()) act = ACT_SLEEP;
    else {
      if (cheerPending && s.has(ACT_HAPPY)) {  // a need was just met: a happy moment (spec 10)
        cheerPending = false;
        start(ACT_HAPPY, now, 1500);
      }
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
    if ((habitSmelly() || habitDue(HABIT_TEETH)) && (int)(now / 120) != lastWave) { lastWave = (int)(now / 120); return true; }  // stink moves
    int cloud = cloudIcon(now);
    if (cloud != lastCloud) { lastCloud = cloud; return true; }   // a cloud comes or goes
    return decorRedraw;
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
  // With no need showing: the check-in nudge after the reminder time (spec 12.3), or now and then
  // (5 s in every 45) the face of today's strongest feeling. -1 = no cloud.
  int cloudIcon(uint32_t now) {
    if (checkinNudgeDue()) return CKI_NUDGE;
    CheckIn c;
    if ((now / 1000) % 45 >= 5 || !checkinToday(c)) return -1;
    PetMood f = checkinFeeling(c);
    return f == MOOD_NONE ? -1 : ckFaceIcon(f);
  }
  // Little green puffs of bad breath drifting up from the pet's head: teeth are due (spec 5.4).
  void drawBreath(Canvas &g, int cx) {
    const int period = 1800;  // each puff takes this long to rise and fade
    for (int k = 0; k < 3; k++) {
      uint32_t age = (lastT + k * period / 3) % period;
      float u = age / (float)period;
      int side = k % 2 ? 1 : -1;
      int px = cx + side * (16 + (int)(u * 10)) + (int)(3 * sinf(u * 12.f));
      int py = GROUND - 58 - (int)(u * 34);
      int r = 3 + (int)(u * 4);
      if (u > 0.8f) r--;   // thinning out
      g.fillCircle(px, py, r + 1, 0x2585);
      g.fillCircle(px, py, r, u < 0.6f ? 0x9FEA : 0x6F2C);
      g.drawPixel(px - r / 2, py - r / 2, 0xDFFB);   // a glint
    }
  }
  // A thought cloud with the most pressing need (spec 10), joined to the pet by little puffs.
  void drawBubble(Canvas &g, int cx, HabitID h, int ckIcon = -1) {
    int ccx = cx + 50, ccy = GROUND - 142 + (int)((lastT / 400) % 2);  // a slow bob
    if (ccx + 34 > SCREEN_W) ccx = SCREEN_W - 34;
    if (ccx - 34 < 0) ccx = 34;
    static const int8_t puff[][3] = {{0, 2, 18}, {-18, 6, 13}, {18, 6, 13}, {-9, -10, 14}, {10, -10, 14}, {0, 13, 13}};
    for (auto &p : puff) g.fillCircle(ccx + p[0], ccy + p[1], p[2] + 1, col::MID);  // outline
    for (auto &p : puff) g.fillCircle(ccx + p[0], ccy + p[1], p[2], col::WHITE);
    // the trail of puffs down toward the pet's head
    int hx = cx + 14, hy = GROUND - 96;
    for (int k = 0; k < 3; k++) {
      int px = hx + (ccx - 22 - hx) * (k + 1) / 4, py = hy + (ccy + 18 - hy) * (k + 1) / 4;
      int r = 2 + k;
      g.fillCircle(px, py, r + 1, col::MID);
      g.fillCircle(px, py, r, col::WHITE);
    }
    if (ckIcon >= 0) drawCkIcon(g, ckIcon, ccx, ccy + 2);
    else drawHabitIcon(g, h, ccx, ccy + 2, 16);  // the big icon
  }

  void draw(Canvas &g) override {
    char line[48];
    // the room, lit for the time of day
    Light light = app_time_ok() ? lightAt(app_now()) : LIGHT_DAY;
    roomDraw(g, HUD_H, light);
    // name, stage and the cycle's progress, outlined so they read on the wallpaper
    if (petAlive()) {
      textCentreOutlined(g, HUD_H + 6, 2, col::WHITE, OUTLINE, petName());
      snprintf(line, sizeof line, "%s - day %d of %d", STAGE_NAMES[petStage()], petDay(), CYCLE_DAYS);
      textCentreOutlined(g, HUD_H + 26, 1, col::WHITE, OUTLINE, line);
      int bx = 20, by = HUD_H + 42, bw = (SCREEN_W - 40) / CYCLE_DAYS;
      g.fillRect(bx - 1, by - 3, bw * CYCLE_DAYS + 1, 10, OUTLINE);
      for (int d = 1; d <= CYCLE_DAYS; d++) {
        uint16_t c = d < petDay() ? col::ACCENT : d == petDay() ? col::WHITE : col::DARK;
        g.fillRect(bx + (d - 1) * bw, by, bw - 1, 4, c);
        if (d == 10 || d == 20) g.fillRect(bx + d * bw - 1, by - 2, 1, 8, col::GREY);  // stage marks
      }
    } else {
      textCentreOutlined(g, HUD_H + 6, 2, col::WHITE, OUTLINE, "An egg");
      textCentreOutlined(g, HUD_H + 26, 1, col::WARN, OUTLINE, "Set the clock and it will hatch");
    }
    const Sprite &s = petSprite();
    if (petAlive() && !petNeedsHatch() && s.loaded) {
      uint8_t fr = s.frameAt(act, lastT - actStart);
      drawPetShadow(g, s, act, fr, (int)x, GROUND, true);
      int tr, tg, tb;
      lightSpriteTint(light, tr, tg, tb);
      spriteTint(tr, tg, tb);
      spriteDraw(g, s, act, fr, (int)x, GROUND, 1);
      spriteTint(256, 256, 256);
      if (wearShows()) wearDraw(g, s, act, fr, (int)x, GROUND, false, tr, tg, tb);
      if (petAsleep() && act != ACT_SLEEP) {  // the art's own sleep animation has its Zs
        textAt(g, (int)x + 30, GROUND - 120, 2, col::GREY, "z");
        textAt(g, (int)x + 42, GROUND - 140, 3, col::GREY, "Z");
      }
      if (habitSmelly()) drawStink(g, (int)x);
      if (habitDue(HABIT_TEETH) && !petAsleep()) drawBreath(g, (int)x);
      if (habitMessy()) drawMessOverlay(g);
      // while it pulls a need face, the cloud shows the need behind that face
      HabitID need = act == habitFaceAction() ? habitFaceNeed() : habitTopNeed();
      if (need == HABIT_NONE && tourBubble()) need = HABIT_WATER;   // Dean is explaining the cloud
      if (need != HABIT_NONE && act != ACT_SLEEP) drawBubble(g, (int)x, need);
      else if (act != ACT_SLEEP && !petAsleep()) {
        int icon = cloudIcon(lastT);
        if (icon >= 0) drawBubble(g, (int)x, HABIT_NONE, icon);
      }
    } else {
      drawEgg(g, SCREEN_W / 2, GROUND, 0, 0);
      if (petAlive() && !petNeedsHatch()) {
        snprintf(line, sizeof line, hal_sd_ok() ? "No picture of #%d on the card" : "No SD card: no pictures",
                 petSpecies());
        textCentre(g, GROUND + 12, 1, col::WARN, line);
      }
    }
    if (decor && !petAsleep()) {
      float pop = decorNow - decorAt > 250 ? 1.f : (decorNow - decorAt) / 250.f;
      homeDecorDraw(g, decorNow, pop);
      drawKeys(g, "turn", "clear view", "click", "decorate");
    } else if (petAsleep()) drawHint(g, "Asleep. Click to wake it");
    else drawKeys(g, "turn", "decorate", "click", "status");
  }
} homeScreen;

// Where the pet's head is on Home, for the dive into it (spec 5.5, Ber's "into the creature's head").
// It looks at the creature's picture as Home shows it now: up from the feet to the first empty row
// (above that is only a mood icon), then the middle of its top rows, which is the head or the ears.
void homeBubbleRect(int &x0, int &y0, int &x1, int &y1) {
  int cx = (int)homeScreen.x + 50;
  if (cx + 34 > SCREEN_W) cx = SCREEN_W - 34;
  x0 = cx - 34; x1 = cx + 34; y0 = HomeScreen::GROUND - 170; y1 = HomeScreen::GROUND - 112;
}
void homePetHead(int &x, int &y) {
  x = (int)homeScreen.x;
  y = HUD_H + HOME_FEET - 40;  // the egg
  const Sprite &s = petSprite();
  if (!petAlive() || petNeedsHatch() || !s.has(homeScreen.act)) return;
  const SpriteAct &a = s.acts[homeScreen.act];
  uint8_t f = s.frameAt(homeScreen.act, homeScreen.lastT - homeScreen.actStart);
  const uint8_t *px = a.data + (uint32_t)(f < a.frames ? f : 0) * a.w * a.h;
  auto painted = [&](int r) { for (int c = 0; c < a.w; c++) if (px[r * a.w + c] != 0xFF) return true; return false; };
  int top = a.base - 1;
  while (top > 0 && painted(top - 1)) top--;
  long sx = 0, n = 0;
  for (int r = top; r < top + 18 && r < a.base; r++)
    for (int c = 0; c < a.w; c++)
      if (px[r * a.w + c] != 0xFF) { sx += c; n++; }
  int ground = HUD_H + HOME_FEET;
  if (n) x = (int)homeScreen.x - a.w / 2 + (int)(sx / n);
  y = ground - a.base + top + 24;   // below the very top: the eyes, not the ear tips
}

// ---------------------------------------------------------------- Status card (click on Home)
struct StatusScreen : Screen {
  int slide = 0, maxSlide = 0;   // px the paper is slid up (only while Dean's box covers its end)
  StatusScreen() : Screen("Status") {}
  void enter() override { slide = maxSlide = 0; }
  bool event(Ev e) override {
    if ((e == EV_CW || e == EV_CCW) && maxSlide > 0) {
      slide += e == EV_CW ? 18 : -18;
      if (slide < 0) slide = 0;
      if (slide > maxSlide) slide = maxSlide;
      return true;
    }
    if (e == EV_CLICK) { app_pop(); return true; }
    return false;
  }
  // A to-do list on lined paper, taped over the dimmed Living Room (menu style E).
  static uint16_t c565(int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }
  static void tint(Canvas &g, int x, int y, int w, int h, uint16_t c, int a) {
    int cr = c >> 11, cg = (c >> 5) & 63, cb = c & 31;
    uint16_t *fb = g.getFramebuffer();
    for (int j = y < 0 ? 0 : y; j < y + h && j < SCREEN_H; j++)
      for (int i = x < 0 ? 0 : x; i < x + w && i < SCREEN_W; i++) {
        uint16_t p = fb[j * SCREEN_W + i];
        int r = p >> 11, gg = (p >> 5) & 63, b = p & 31;
        r += ((cr - r) * a) >> 8; gg += ((cg - gg) * a) >> 8; b += ((cb - b) * a) >> 8;
        fb[j * SCREEN_W + i] = (uint16_t)(r << 11 | gg << 5 | b);
      }
  }
  static void tick(Canvas &g, int x, int y, uint16_t c) {   // a hand-drawn tick in a 10 px box at (x, y)
    for (int k = 0; k < 2; k++) {
      g.drawLine(x + 2, y + 5 + k, x + 4, y + 8 + k, c);
      g.drawLine(x + 4, y + 8 + k, x + 11, y - 2 + k, c);
    }
  }
  void draw(Canvas &g) override {
    drawBackdrop(g, HOME_SLOT, 110);
    const uint16_t PAPER = c565(255, 250, 232), RULE = c565(170, 205, 240), MARGIN = c565(240, 140, 140),
                   INK = c565(50, 40, 60), PEN = c565(200, 70, 90), PENCIL = c565(120, 110, 120),
                   DONE = c565(40, 160, 70), DUE = c565(225, 95, 30);
    char s[48];
    int rows = 0;
    for (int i = 0; i < HABIT_COUNT; i++) rows += habitConfig((HabitID)i).enabled ? 1 : 0;
    if (!petAlive()) rows = 0;
    const int X = 12, W = SCREEN_W - 24, ROW = 18, H = 62 + (rows + 2) * ROW + 4;
    maxSlide = HUD_H + 10 + H - tourBottom(HUD_H + 10 + H);   // with Dean in the way, the paper slides up
    if (slide > maxSlide) slide = maxSlide;
    const int Y = HUD_H + 10 - slide, LIST = Y + 62;
    tint(g, X + 4, Y + 5, W, H, 0, 120);                      // shadow
    g.fillRect(X, Y, W, H, PAPER);
    for (int ly = LIST + ROW - 2; ly < Y + H - 4; ly += ROW) g.fillRect(X + 3, ly, W - 6, 1, RULE);
    g.fillRect(X + 3, LIST - 4, W - 6, 2, RULE);
    g.fillRect(X + 26, Y + 3, 1, H - 6, MARGIN);
    g.drawRect(X, Y, W, H, c565(150, 140, 120));
    tint(g, SCREEN_W / 2 - 26, Y - 7, 52, 15, c565(255, 230, 120), 170);   // tape

    textAt(g, X + 34, Y + 8, 2, PEN, petAlive() ? petName() : "No pet yet");
    if (petAlive()) {
      // the stage goes after the species, or beside the day when the name is long; never off the paper
      const int ROOM = W - 34 - 6;
      const char *stage = STAGE_NAMES[petStage()];
      snprintf(s, sizeof s, "%s, %s", petSpeciesName(), stage);
      bool together = textW(s, 1) <= ROOM;
      textAt(g, X + 34, Y + 28, 1, PENCIL, together ? s : petSpeciesName());
      char day[32];
      if (petMood() != MOOD_NONE) snprintf(day, sizeof day, "day %d of %d - %s", petDay(), CYCLE_DAYS, MOOD_LABELS[petMood()]);
      else snprintf(day, sizeof day, "day %d of %d", petDay(), CYCLE_DAYS);
      snprintf(s, sizeof s, "%s, %s", stage, day);
      if (together || textW(s, 1) > ROOM) { snprintf(s, sizeof s, "%s", day); s[0] = 'D'; }
      textAt(g, X + 34, Y + 43, 1, PENCIL, s);
    }

    int y = LIST;
    if (petAlive())
      for (int i = 0; i < HABIT_COUNT; i++) {
        HabitID h = (HabitID)i;
        const HabitConfig &c = habitConfig(h);
        if (!c.enabled) continue;
        char v[24];
        bool met;
        if (h == HABIT_SHOWER || h == HABIT_TIDY) {
          uint32_t last = habitLastTs(h);
          uint32_t ago = app_time_ok() && last ? (dtSecs(app_now()) - last) / 3600 : 0;
          if (!last) snprintf(v, sizeof v, "never");
          else if (ago < 1) snprintf(v, sizeof v, "just now");
          else if (ago < 48) snprintf(v, sizeof v, "%lu h ago", (unsigned long)ago);
          else snprintf(v, sizeof v, "%lu days ago", (unsigned long)(ago / 24));
          met = last && ago < c.goal;
        } else if (h == HABIT_ENTERTAIN) {
          snprintf(v, sizeof v, "%u game%s", habitToday(h), habitToday(h) == 1 ? "" : "s");
          met = !habitDue(h);
        } else {
          if (h == HABIT_FOCUS) snprintf(v, sizeof v, "%u / %u min", habitToday(h), c.goal);
          else snprintf(v, sizeof v, "%u / %u", habitToday(h), c.goal);
          met = habitToday(h) >= c.goal;
        }
        bool due = habitDue(h);
        g.drawRect(X + 9, y + 2, 11, 11, INK);
        if (met) tick(g, X + 9, y + 2, DONE);
        else if (due) g.fillRect(X + 13, y + 6, 3, 3, DUE);
        drawHabitIcon(g, h, X + 40, y + 7, 6);
        textAt(g, X + 52, y + 2, 1, met ? PENCIL : due ? DUE : INK, HABIT_NAMES[h]);
        if (met) g.fillRect(X + 50, y + 8, textW(HABIT_NAMES[h], 1) + 4, 1, PEN);
        textRight(g, X + W - 8, y + 2, 1, due ? DUE : PENCIL, v);
        y += ROW;
      }

    uint16_t w = petWakeMinute(), sl = petSleepMinute();
    if (petAlive()) {
      if (petAsleep()) snprintf(s, sizeof s, "Asleep, wakes at %02d:%02d", w / 60, w % 60);
      else snprintf(s, sizeof s, "Up %02d:%02d - %02d:%02d", w / 60, w % 60, sl / 60, sl % 60);
      textAt(g, X + 34, y + 2, 1, INK, s);
      if (petSchedule().n) snprintf(s, sizeof s, "learned");
      else snprintf(s, sizeof s, "guessed");
      textRight(g, X + W - 8, y + 2, 1, PENCIL, s);
      y += ROW;
    }
    int pct = hal_battery_pct(), mv = hal_battery_mv();
    if (pct >= 0) snprintf(s, sizeof s, "Battery %d%%", pct);
    else snprintf(s, sizeof s, "Battery unknown");
    textAt(g, X + 34, y + 2, 1, INK, s);
    if (pct >= 0) { if (hal_charging()) snprintf(s, sizeof s, "charging"); else snprintf(s, sizeof s, "%d.%02d V", mv / 1000, mv % 1000 / 10); textRight(g, X + W - 8, y + 2, 1, PENCIL, s); }
    drawKeys(g, "click", "close", "A", "back");
  }
} statusScreen;

// ---------------------------------------------------------------- Hatching (a new pet)
// The egg sits still, then rocks in three bursts (harder each time, cracking after each),
// light bursts out of it, the screen goes white, and the white fades to show the creature
// with bits of shell flying off.
struct HatchScreen : Screen {
  const char *music() const override { return "hatch"; }
  static const int GROUND = HUD_H + HOME_FEET, EGG_CY = GROUND - 40;  // on the Living Room floor (or rug), where Home has the pet
  static const uint16_t OUTLINE = 0x28A4;
  static const uint32_t BURST_MS = 3700, WHITE_MS = 4100, REVEAL_MS = 4300, CLEAR_MS = 5300;
  uint32_t t0 = 0, t = 0;
  int lastKey = -1;
  HatchScreen() : Screen("Hatch") {}
  bool showHud() const override { return false; }
  bool zoomable() const override { return false; }
  void enter() override { t0 = 0; lastKey = -1; }
  bool revealed() const { return t >= CLEAR_MS; }
  int tourState() override { return revealed(); }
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
    roomDrawFull(g, app_time_ok() ? lightAt(app_now()) : LIGHT_DAY, RK_LIVING);   // it hatches at home
    int cx = SCREEN_W / 2;
    if (t < BURST_MS) {
      int cracks = t > 3300 ? 3 : t > 2400 ? 2 : t > 1300 ? 1 : 0;
      drawShadow(g, cx, GROUND + 1, 30);
      drawEgg(g, cx, GROUND, tilt(), cracks);
      textCentreOutlined(g, 50, 2, col::WHITE, OUTLINE, t < 1300 ? "An egg..." : t < 2400 ? "Did it move?" : "It's hatching!");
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
    textCentreOutlined(g, 40, 2, col::WHITE, OUTLINE, "It's a");
    textCentreOutlined(g, 62, 2, col::GOLD, OUTLINE, petSpeciesName());
    if (t > CLEAR_MS + 800) drawKeys(g, "click", "give it a name");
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
    drawKeys(g, "turn", "letter", "click", "add", "A", "delete", "B", "done");
  }
} nameScreen;

// ---------------------------------------------------------------- Evolution (spec 7.3)
// Gold rings pulse out of the pet (faster and faster; a baby also trembles), light bursts
// out of it, the screen goes white, and the white fades to show the new stage with sparkles.
struct EvolveScreen : Screen {
  static const int GROUND = HUD_H + HOME_FEET, MID_Y = GROUND - 45;  // in the Living Room, feet where Home has them
  static const uint16_t OUTLINE = 0x28A4;
  Light light = LIGHT_DAY;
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
    light = app_time_ok() ? lightAt(app_now()) : LIGHT_DAY;
    before.load(petSpecies(), toStage - 1);
    t0 = 0;
    lastKey = -1;
    soundPlay(SFX_EVOLVE);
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
  // the pet in the room's light, with a see-through shadow
  void pet(Canvas &g, const Sprite &s, uint8_t a, uint8_t f, int x, int cx) {
    drawPetShadow(g, s, a, f, cx, GROUND, true);
    if (!s.loaded) return;
    int tr, tg, tb;
    lightSpriteTint(light, tr, tg, tb);
    spriteTint(tr, tg, tb);
    spriteDraw(g, s, a, f, x, GROUND, 1);
    spriteTint(256, 256, 256);
  }
  void draw(Canvas &g) override {
    roomDrawFull(g, light, RK_LIVING);
    int cx = SCREEN_W / 2;
    if (t < BURST_MS) {
      drawRings(g, cx, MID_Y, t, t > BURST_MS / 2);
      int x = cx;
      if (toStage == 1 && t > 800) x += (int)((t / 50) % 2 ? 2 : -2) * (int)(1 + (t - 800) / 400);  // the baby trembles
      pet(g, before, ACT_IDLE, before.frameAt(ACT_IDLE, t), x, cx);
      textCentreOutlined(g, 50, 2, col::WHITE, OUTLINE, t < 900 ? "Hm?" : "What's happening?");
      return;
    }
    if (t < WHITE_MS) {
      pet(g, before, ACT_IDLE, 0, cx, cx);
      drawBurst(g, cx, MID_Y, (t - BURST_MS) / (float)(WHITE_MS - BURST_MS), t);
      return;
    }
    if (t < REVEAL_MS) { g.fillScreen(col::WHITE); return; }
    const Sprite &s = petSprite();
    uint32_t rt = t - REVEAL_MS;
    uint8_t a = s.has(ACT_HAPPY) ? ACT_HAPPY : ACT_IDLE;
    pet(g, s, a, s.frameAt(a, rt), cx, cx);
    if (t < CLEAR_MS) { washWhite(g, 256 - (int)(rt * 256 / (CLEAR_MS - REVEAL_MS))); return; }
    drawSparkles(g, cx, GROUND - 40, t);
    textCentreOutlined(g, 40, 2, col::GOLD, OUTLINE, petName());
    textCentreOutlined(g, 62, 2, col::WHITE, OUTLINE, toStage == 1 ? "is growing up!" : "is nearly grown!");
    if (t > CLEAR_MS + 600) textCentreOutlined(g, 300, 1, col::WHITE, OUTLINE, "Click: continue");
  }
} evolveScreen;

// The pet as it stands on Home, placed for the zoom: t = 0 in the dollhouse's Living Room window,
// t = 1 full size on Home (spec 5.5).
static void drawHomePet(Canvas &g, Light light, float t) {
  const Sprite &s = petSprite();
  if (!petAlive() || petNeedsHatch() || !s.loaded) return;
  uint8_t a = petAsleep() && s.has(ACT_SLEEP) ? ACT_SLEEP : ACT_IDLE;
  int sx, sy;
  float sc;
  Rect16 clip;
  zoomPlace(t, (int)homeScreen.x, HOME_FEET, sx, sy, sc, clip);
  int tr, tg, tb;
  lightSpriteTint(light, tr, tg, tb);
  spriteTint(tr, tg, tb);
  uint8_t f = s.frameAt(a, hal_millis());
  spriteDrawScaled(g, s, a, f, sx, sy, sc, clip.x, clip.y, clip.w, clip.h);
  spriteTint(256, 256, 256);
  if (wearShows()) wearDraw(g, s, a, f, sx, sy, false, tr, tg, tb, sc, clip.x, clip.y, clip.w, clip.h);
}

// Where the pet stands in each room (room coordinates: x, feet), by dollhouse opening. The
// Living Room is Home, where it wanders.
static const int16_t PET_SPOT[6][2] = {{40, 228}, {206, 228}, {200, 228}, {204, 228}, {0, 0}, {128, 236}};

// The pet in a room at zoom t (1 = the room fills the screen). It walks in from the stairs in the
// middle of the house as the camera arrives, and walks back out when `leaving`.
static void drawRoomPet(Canvas &g, Light light, int slot, float t, bool leaving) {
  if (slot == HOME_SLOT) { drawHomePet(g, light, t); return; }
  const Sprite &s = petSprite();
  if (slot < 0 || slot >= 6 || !petAlive() || petNeedsHatch() || !s.loaded || petAsleep()) return;
  float from = slot % 2 == 0 ? SCREEN_W + 70 : -70, to = PET_SPOT[slot][0];  // left rooms: stairs on the right
  float k = (t - 0.3f) / 0.7f;
  k = k < 0 ? 0 : k > 1 ? 1 : k;
  int rx = (int)(from + (to - from) * k), ry = PET_SPOT[slot][1];
  uint8_t a = ACT_IDLE;
  if (k < 1) {
    bool right = (to > from) != leaving;
    a = right ? ACT_WALKR : ACT_WALKL;
    if (!s.has(a)) a = s.has(ACT_HOP) ? ACT_HOP : ACT_IDLE;  // babies have no walk: they hop
  }
  int sx, sy;
  float sc;
  Rect16 clip;
  zoomPlace(t, rx, ry, sx, sy, sc, clip, slot);
  uint8_t f = s.frameAt(a, hal_millis());
  if (t >= 0.999f && k >= 1) drawPetShadow(g, s, a, f, sx, sy, true);
  int tr, tg, tb;
  lightSpriteTint(light, tr, tg, tb);
  spriteTint(tr, tg, tb);
  spriteDrawScaled(g, s, a, f, sx, sy, sc, clip.x, clip.y, clip.w, clip.h);
  spriteTint(256, 256, 256);
  // what it wears, in the rooms and the dollhouse too (Ber: the house didn't show it)
  if (wearShows()) wearDraw(g, s, a, f, sx, sy, false, tr, tg, tb, sc, clip.x, clip.y, clip.w, clip.h);
}

// ---------------------------------------------------------------- In-room menus (style G)
// No list: a bubble floats over each thing in the room (the fridge, the bath...), turning hops
// between them and the chosen one bobs; a caption box at the bottom tells about it.
enum : uint8_t { IC_MOON = 100, IC_SHIRT, IC_BOOK, IC_CLOCK, IC_DECOR, IC_PAW, IC_NOTE };
static inline uint16_t rgb565(int r, int g, int b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }
static const uint16_t INK = 0x0000, BUBBLE_GOLD = 0xFEA9, CAPTION = 0x3A2F, CAPTION_HI = 0x5B37, TAG_PINK = 0xFBD2;

// Icons for things that aren't habits.
static void drawMenuIcon(Canvas &g, uint8_t ic, int cx, int cy) {
  if (ic < IC_MOON) { drawHabitIcon(g, ic, cx, cy, 13); return; }
  switch (ic) {
    case IC_MOON:
      g.fillCircle(cx, cy, 11, 0x3186);
      g.fillCircle(cx, cy, 10, 0xFF2C);
      g.fillCircle(cx + 6, cy - 5, 10, col::WHITE);
      textAt(g, cx + 4, cy + 2, 1, 0x6B5F, "z");
      break;
    case IC_SHIRT:
      g.fillTriangle(cx - 12, cy - 5, cx - 6, cy - 11, cx - 6, cy + 1, 0x2A3F);
      g.fillTriangle(cx + 12, cy - 5, cx + 6, cy - 11, cx + 6, cy + 1, 0x2A3F);
      g.fillRect(cx - 7, cy - 10, 15, 21, 0x2A3F);
      g.fillRect(cx - 6, cy - 9, 13, 19, 0x4CBF);
      g.fillTriangle(cx - 3, cy - 10, cx + 3, cy - 10, cx, cy - 6, col::WHITE);
      break;
    case IC_BOOK:
      g.fillRect(cx - 11, cy - 9, 22, 19, 0x6000);
      g.fillRect(cx - 10, cy - 8, 20, 17, 0xC0E4);
      g.fillRect(cx - 7, cy - 8, 2, 17, 0xFEA0);
      g.fillRect(cx - 9, cy + 7, 19, 2, col::CREAM);
      g.fillRect(cx - 2, cy - 4, 9, 2, 0xFEA0);
      break;
    case IC_DECOR:   // a little framed picture
      g.fillRect(cx - 12, cy - 10, 24, 20, 0x3186);
      g.fillRect(cx - 10, cy - 8, 20, 16, 0xFEA0);
      g.fillRect(cx - 8, cy - 6, 16, 12, 0x7E7F);
      g.fillTriangle(cx - 8, cy + 5, cx - 1, cy - 2, cx + 6, cy + 5, 0x2E6A);
      g.fillCircle(cx + 4, cy - 2, 2, 0xFFE0);
      break;
    case IC_NOTE:   // the music: two quavers joined
      g.fillCircle(cx - 7, cy + 7, 5, 0x3186);
      g.fillCircle(cx + 7, cy + 4, 5, 0x3186);
      g.fillCircle(cx - 7, cy + 7, 4, 0xF2B3);
      g.fillCircle(cx + 7, cy + 4, 4, 0xF2B3);
      g.fillRect(cx - 4, cy - 10, 3, 18, 0x3186);
      g.fillRect(cx + 10, cy - 13, 3, 18, 0x3186);
      g.fillTriangle(cx - 4, cy - 10, cx + 12, cy - 13, cx + 12, cy - 8, 0x3186);
      g.fillTriangle(cx - 4, cy - 10, cx - 4, cy - 5, cx + 12, cy - 8, 0x3186);
      break;
    case IC_PAW:   // the Bestiary: a paw print
      g.fillCircle(cx, cy + 4, 7, 0x3186);
      g.fillCircle(cx, cy + 4, 6, 0xC3A9);
      for (int i = 0; i < 4; i++) {
        int tx = cx - 9 + i * 6, ty = cy - 5 - (i == 1 || i == 2 ? 4 : 0);
        g.fillCircle(tx, ty, 3, 0x3186);
        g.fillCircle(tx, ty, 2, 0xC3A9);
      }
      break;
    case IC_CLOCK:
      g.fillCircle(cx, cy + 1, 11, 0x3186);
      g.fillCircle(cx, cy + 1, 9, col::WHITE);
      g.fillRect(cx - 2, cy - 13, 5, 3, 0x3186);
      g.fillRect(cx, cy - 5, 1, 6, INK);
      g.fillRect(cx, cy + 1, 5, 1, 0xF800);
      break;
  }
}

struct Spot {
  uint8_t icon;
  int16_t x, y;        // room coordinates: where the bubble's tail points (the top of the thing)
  bool due, done;
};

// One bubble (the picked one bobs and is bigger). pop (0..1) grows it in after the zoom lands.
static void drawSpot(Canvas &g, const Spot &s, bool sel, float pop, uint32_t now) {
  int r = (int)((sel ? 24 : 19) * pop);
  if (r < 3) return;
  int bob = sel ? (int)(2.5f * sinf(now / 180.0f)) : 0;
  int cx = s.x, ty = s.y + HUD_H - (sel ? 6 : 2) + bob, cy = ty - 10 - r;  // ty: the tail's tip
  if (cx - r < 2) cx = r + 2;
  if (cx + r > SCREEN_W - 3) cx = SCREEN_W - 3 - r;
  g.fillTriangle(cx - 7, cy + r - 3, cx + 7, cy + r - 3, s.x, ty, INK);
  g.fillTriangle(cx - 4, cy + r - 3, cx + 4, cy + r - 3, s.x, ty - 3, sel ? BUBBLE_GOLD : col::WHITE);
  g.fillCircle(cx, cy, r + 2, INK);
  g.fillCircle(cx, cy, r, sel ? BUBBLE_GOLD : col::WHITE);
  g.fillCircle(cx, cy, r - 3, col::WHITE);
  g.fillRect(cx - r / 2, cy - r + 4, 5, 2, 0xC73F);  // a glint
  if (pop > 0.6f) drawMenuIcon(g, s.icon, cx, cy);
  if (s.done || s.due) {  // a dot: needed (orange) or done (green)
    int dx = cx + r * 7 / 10, dy = cy - r * 7 / 10;
    g.fillCircle(dx, dy, 7, INK);
    g.fillCircle(dx, dy, 5, s.done ? 0x5F0D : 0xFBC7);
    if (s.done) { g.drawLine(dx - 3, dy, dx - 1, dy + 2, col::WHITE); g.drawLine(dx - 1, dy + 2, dx + 3, dy - 2, col::WHITE); }
    else textAt(g, dx - 2, dy - 3, 1, col::WHITE, "!");
  }
}
// The bubbles that are not picked (decision 98): a gold twinkle on each thing, a four-point star
// that glints now and then, each at its own moment, so the art shows. Orange if it's due, green if done.
static void drawTwinkle(Canvas &g, const Spot &s, int idx, float pop, uint32_t now) {
  if (pop < 0.3f) return;
  int x = s.x, cy = s.y + HUD_H - 6;
  int k = (int)((now / 70 + idx * 9) % 30);
  int L = k < 6 ? 3 + k : k < 12 ? 14 - k : 3;
  uint16_t c = s.done ? 0x5F0D : s.due ? 0xFBC7 : BUBBLE_GOLD;
  g.fillRect(x - L - 1, cy - 1, 2 * L + 3, 3, INK);
  g.fillRect(x - 1, cy - L - 1, 3, 2 * L + 3, INK);
  g.drawFastHLine(x - L, cy, 2 * L + 1, c);
  g.drawFastVLine(x, cy - L, 2 * L + 1, c);
  g.fillRect(x - 1, cy - 1, 3, 3, c);
  g.drawPixel(x, cy, col::WHITE);   // a bright heart
}
// The picked one is a full bubble; the rest twinkle. Under the room's name, a dot for each choice
// (gold: the picked one; orange: due; green: done) says how many there are and where you are.
static void drawSpots(Canvas &g, const Spot *s, int n, int sel, float pop, uint32_t now) {
  for (int i = 0; i < n; i++) if (i != sel) drawTwinkle(g, s[i], i, pop, now);
  if (n > 1) {
    int gap = 12, x0 = SCREEN_W / 2 - (n - 1) * gap / 2, y = HUD_H + 40;
    for (int i = 0; i < n; i++) {
      int r = i == sel ? 4 : 3;
      g.fillCircle(x0 + i * gap, y, r + 1, INK);
      g.fillCircle(x0 + i * gap, y, r, i == sel ? BUBBLE_GOLD : s[i].done ? 0x5F0D : s[i].due ? 0xFBC7 : col::WHITE);
    }
  }
  if (sel >= 0 && sel < n) drawSpot(g, s[sel], true, pop, now);
}

// A glossy box with a black outline, a lighter top half and a glint (candy style).
static void candyBox(Canvas &g, int x, int y, int w, int h, int r, uint16_t body, uint16_t top) {
  g.fillRoundRect(x, y, w, h, r, INK);
  g.fillRoundRect(x + 2, y + 2, w - 4, h - 4, r - 2, body);
  g.fillRoundRect(x + 4, y + 4, w - 8, (h - 8) / 2, r - 3, top);
  g.fillRect(x + r, y + 5, 9, 2, col::WHITE);
  g.fillRect(x + r + 12, y + 5, 3, 2, col::WHITE);
}
// The room's name on a pink tag at the top.
static void drawRoomTag(Canvas &g, const char *name) {
  int w = textW(name, 2) + 22, x = (SCREEN_W - w) / 2;
  candyBox(g, x, HUD_H + 6, w, 26, 8, TAG_PINK, 0xFCF6);
  textOutlined(g, x + 11, HUD_H + 12, 2, col::WHITE, INK, name);
}
// Dots that fill toward a goal.
static void drawPips(Canvas &g, int x, int y, int n, int done, uint16_t on) {
  int gap = n > 9 ? 9 : 11;
  for (int i = 0; i < n; i++) {
    g.fillCircle(x + i * gap, y, 3, INK);
    g.fillCircle(x + i * gap, y, 2, i < done ? on : 0x6B4F);
  }
}
static const int CAP_Y = 254, CAP_H = 40;
// The caption box: a name, a tag on the right, and either dots toward a goal or a line of text.
static void drawCaption(Canvas &g, const char *name, const char *tag, uint16_t tagCol, const char *line, int goal = 0,
                        int done = 0) {
  candyBox(g, 6, CAP_Y, SCREEN_W - 12, CAP_H, 10, CAPTION, CAPTION_HI);
  const int W = SCREEN_W - 32;   // the words stay in the box, sliding if long (decision 132)
  if (textW(name, 2) <= W) textBox(g, 16, CAP_Y + 6, W, 2, col::WHITE, name, true, TA_LEFT, INK);
  else textBox(g, 16, CAP_Y + 8, W, 1, col::WHITE, name, true, TA_LEFT, INK);
  int tagW = tag ? textW(tag, 1) : 0;
  if (tag) textOutlined(g, SCREEN_W - 17 - tagW, CAP_Y + 25, 1, tagCol, INK, tag);
  if (goal > 0 && goal <= 12) drawPips(g, 20, CAP_Y + 30, goal, done, done >= goal ? 0x87F0 : 0x7E5F);
  else if (line) textBox(g, 16, CAP_Y + 25, W - (tag ? tagW + 8 : 0), 1, 0xCE7F, line, true, TA_LEFT, INK);
}

static void homeDecorDraw(Canvas &g, uint32_t now, float pop) {
  Spot sp = {IC_DECOR, 72, 112, false, false};   // the wall above the TV
  drawSpots(g, &sp, 1, 0, pop, now);
  drawCaption(g, "Decorate", nullptr, 0, "Wallpaper, flooring, decor");
}

// Redraws for the bobbing bubble, the pet breathing and the bubbles popping in.
struct RoomView {
  uint32_t t0 = 0, now = 0;
  int lastKey = -1;
  void reset() { t0 = 0; lastKey = -1; }
  bool tick(uint32_t n) {
    now = n;
    if (!t0) t0 = n;
    int key = (int)(n / 110);
    if (key == lastKey) return false;
    lastKey = key;
    return true;
  }
  float pop() const {
    float k = t0 ? (now - t0) / 220.0f : 0;
    return k >= 1 ? 1 : k < 0 ? 0 : k * (2 - k);
  }
};

// ---------------------------------------------------------------- Floor plan (zoomed out, spec 14.2)
enum Room : uint8_t { R_BEDROOM, R_BATHROOM, R_KITCHEN, R_ATTIC, R_LIVING, R_LIBRARY, R_DOOR, R_COUNT };
static const char *const ROOM_NAMES[R_COUNT] = {"Bedroom", "Bathroom", "Kitchen", "Attic",
                                                "Living Room", "Library", "Front Door"};
static const char *const ROOM_WHAT[R_COUNT] = {"Sleep, wardrobe, tidy", "Bathe, teeth", "Water, food, coffee", "Settings",
                                               "Home: decorate", "Focus timer", "Carnival, market"};
// clockwise around the house
static const Room RING[R_COUNT] = {R_BEDROOM, R_BATHROOM, R_ATTIC, R_LIBRARY, R_DOOR, R_LIVING, R_KITCHEN};

// The habits logged in each room (only the enabled ones are shown).
static const HabitID ROOM_HABITS[R_COUNT][3] = {
    {HABIT_TIDY, HABIT_NONE, HABIT_NONE},          // Bedroom: tidy (decision 131), with sleep and the wardrobe
    {HABIT_SHOWER, HABIT_TEETH, HABIT_NONE},       // Bathroom
    {HABIT_WATER, HABIT_FOOD, HABIT_COFFEE},       // Kitchen
    {HABIT_NONE, HABIT_NONE, HABIT_NONE},          // Attic: settings
    {HABIT_NONE, HABIT_NONE, HABIT_NONE},          // Living room: Home, with Decorate
    {HABIT_FOCUS, HABIT_NONE, HABIT_NONE},         // Library: focus timer (next)
    {HABIT_ENTERTAIN, HABIT_NONE, HABIT_NONE}};    // Front door: carnival (step 6)
static const char *const LOG_VERB[HABIT_COUNT] = {"Drink water", "Eat", "Have a coffee", "Brush teeth",
                                                 "Bathe", "Tidy up!", "Focus", "Play", "Steps"};
static const char *const LOG_DONE[HABIT_COUNT] = {"Water +1", "Meal +1", "Coffee +1", "Teeth brushed!",
                                                 "Squeaky clean!", "All tidy!", "Focus logged", "Played!", "Steps"};
static bool timedHabit(HabitID h) { return h == HABIT_SHOWER || h == HABIT_TIDY; }
// Where each of ROOM_HABITS' bubbles points (room coordinates).
static const int16_t HABIT_SPOT[R_COUNT][3][2] = {
    {{40, 196}, {0, 0}, {0, 0}},              // Bedroom: the floor by the door
    {{156, 172}, {68, 140}, {0, 0}},          // Bathroom: the bath, the sink
    {{53, 158}, {100, 164}, {146, 164}},      // Kitchen: the fridge, the stove, the kettle
    {{0, 0}, {0, 0}, {0, 0}},
    {{0, 0}, {0, 0}, {0, 0}},
    {{0, 0}, {0, 0}, {0, 0}},
    {{0, 0}, {0, 0}, {0, 0}}};

// "Today", "Yesterday", "2 days ago", "3+ days ago", or "Never" (spec 14.6), by the 4 am day.
static const char *daysAgoText(uint32_t ts) {
  if (!ts || !app_time_ok()) return "Never";
  int32_t d = tamaDay(app_now()) - (int32_t)((ts - DAY_START_HOUR * 3600) / 86400);
  return d <= 0 ? "Today" : d == 1 ? "Yesterday" : d == 2 ? "2 days ago" : "3+ days ago";
}

// A habit's log line: "Today: 4 / 9", or "Last: 5 h ago" for shower and tidy.
static void habitStatusText(HabitID h, char *out, int n) {
  if (timedHabit(h)) {
    uint32_t ts = habitLastTs(h);
    if (!ts || !app_time_ok()) { snprintf(out, n, "Last: never"); return; }
    uint32_t now = dtSecs(app_now()), hrs = now > ts ? (now - ts) / 3600 : 0;
    if (hrs < 1) snprintf(out, n, "Last: just now");
    else if (hrs < 48) snprintf(out, n, "Last: %lu h ago", (unsigned long)hrs);
    else snprintf(out, n, "Last: %s", daysAgoText(ts));
  } else {
    snprintf(out, n, "Today: %u / %u", habitToday(h), habitConfig(h).goal);
  }
}

// Kitchen, Bathroom, Living Room (spec 14.4-14.6). One row per enabled habit.
//   Click   logs +1 at once, with a little effect and an "Undo" prompt for 3 s (A undoes)
//   B       edits the selected habit by hand: today's count, or for shower and tidy how
//           long ago the last one was
// Bathroom and Living Room go back to the floor plan once the prompt has gone (spec).
static Screen *sleepPick();   // further down
static void fmtClockMin(int minuteOfDay, char *out, int n);

// A room's bubbles: its habits, and (Bedroom) sleep and the wardrobe. Decision 131 moved tidying to the
// Bedroom and Decorate to Home; the Living Room on the floor plan is Home.
struct HabitRoomScreen : Screen {
  enum Extra : uint8_t { EX_NONE, EX_DECOR, EX_SLEEP, EX_WARDROBE };
  const char *music() const override {
    return room == R_KITCHEN ? "kitchen" : room == R_BATHROOM ? "bathroom" : room == R_BEDROOM ? "bedroom" : "living";
  }
  static const uint32_t TOAST_MS = 3000, FX_MS = 1400;
  Room room = R_KITCHEN;
  HabitID items[5];
  uint8_t spotOf[5], ex[5];   // ex: not a habit but somewhere to go
  int n = 0, sel = 0;
  RoomView view;
  uint32_t nowMs = 0;
  // the effect and the undo prompt after a log
  HabitID fxH = HABIT_NONE, toastH = HABIT_NONE;
  int lastKey = -1;
  uint32_t fxAt = 0, toastAt = 0;
  bool toastOn = false, undone = false, goalHit = false, cheered = false;
  // editing by hand (B)
  bool editing = false;
  int editVal = 0;

  HabitRoomScreen() : Screen("Room") {}
  int houseRoom() const override { return room; }
  int backdropDim() const override { return 0; }  // the room as it is: the bubbles sit in it
  void addExtra(Extra e) { items[n] = HABIT_NONE; spotOf[n] = 0; ex[n++] = e; }
  void enter() override {
    n = 0;
    view.reset();
    if (room == R_BEDROOM) { addExtra(EX_SLEEP); addExtra(EX_WARDROBE); }
    for (int i = 0; i < 3; i++) {
      HabitID h = ROOM_HABITS[room][i];
      if (h != HABIT_NONE && habitConfig(h).enabled) { spotOf[n] = (uint8_t)i; ex[n] = EX_NONE; items[n++] = h; }
    }
    if (room == R_LIVING) addExtra(EX_DECOR);
    sel = 0;
    toastOn = editing = false;
    fxH = HABIT_NONE;
  }
  int tourState() override { return !n ? 9 : editing ? 2 : toastOn && !undone ? 1 : 0; }
  void tourDo(int what) override {   // the Bedroom: 0 the bed, 1 the nightstand, 2 the broom
    if (what == TOUR_RESET) enter(); else if (what < n) sel = what;
  }
  int total() const { return n; }
  bool onDeco() const { return n && ex[sel] != EX_NONE; }   // on a bubble that goes somewhere
  bool returns() const { return room != R_KITCHEN; }  // one log and done
  HabitID cur() const { return n && !onDeco() ? items[sel] : HABIT_NONE; }

  void logIt() {
    HabitID h = cur();
    bool wasDue = habitDue(h);
    habitLog(h, app_now());
    app_time_changed();  // needs are re-checked straight away
    cheered = wasDue && !habitDue(h);
    if (cheered) cheerPending = true;
    const HabitConfig &c = habitConfig(h);
    goalHit = !timedHabit(h) && habitToday(h) == c.goal;
    fxH = toastH = h; fxAt = toastAt = nowMs;
    toastOn = true; undone = false;
  }
  void undo() {
    habitUndo();
    app_time_changed();
    if (cheered) cheerPending = false;
    undone = true; goalHit = false;
    fxH = HABIT_NONE;
    toastAt = nowMs - TOAST_MS + 1200;  // "Undone" shows a moment, and we stay
  }
  void startEdit() {
    HabitID h = cur();
    editing = true;
    if (timedHabit(h)) {
      uint32_t ts = habitLastTs(h), now = dtSecs(app_now());
      editVal = ts && now > ts ? (int)((now - ts) / 3600) : 0;
    } else editVal = habitToday(h);
  }
  void saveEdit() {
    HabitID h = cur();
    if (timedHabit(h)) habitSetLast(h, dtSecs(app_now()) - (uint32_t)editVal * 3600);
    else habitSetToday(h, (uint16_t)editVal);
    app_time_changed();
    editing = false;
  }

  bool event(Ev e) override {
    if (editing) {
      int maxV = timedHabit(cur()) ? 240 : 99;
      if (e == EV_CW && editVal < maxV) editVal++;
      else if (e == EV_CCW && editVal > 0) editVal--;
      else if (e == EV_CLICK || e == EV_B) saveEdit();
      else if (e == EV_A) editing = false;
      return true;
    }
    if (toastOn && !undone && e == EV_A) { undo(); return true; }
    if (!total()) return false;  // nothing here: A goes back
    if (e == EV_CW || e == EV_CCW) { sel = (sel + total() + (e == EV_CW ? 1 : -1)) % total(); return true; }
    if (onDeco()) {
      if (e != EV_CLICK) return false;
      toastOn = false;
      app_push(ex[sel] == EX_DECOR ? scrDecorate : ex[sel] == EX_SLEEP ? sleepPick() : scrWardrobe);
      return true;
    }
    if (e == EV_CLICK) {
      if (returns() && toastOn && !undone) return true;  // already done: on its way out
      logIt();
      return true;
    }
    if (e == EV_B) { toastOn = false; startEdit(); return true; }
    return false;
  }

  bool animate(uint32_t now) override {
    nowMs = now;
    bool redraw = view.tick(now);
    if (fxH != HABIT_NONE) {
      if (now - fxAt > FX_MS) fxH = HABIT_NONE;
      redraw = true;
    }
    if (toastOn && !undone && tourPractising() && now - toastAt > TOAST_MS / 3) toastAt = now - TOAST_MS / 3;   // Dean is explaining it: it waits
    if (toastOn && now - toastAt > TOAST_MS) {
      toastOn = false;
      redraw = true;
      if (returns() && !undone) { app_pop(); return true; }
    }
    int key = (int)(now / 40);  // the prompt's time bar: 25 frames a second
    if (toastOn && key != lastKey) { lastKey = key; redraw = true; }
    return redraw;
  }

  // ---- drawing
  // Where item i's bubble is drawn (screen), for the effects.
  void spotOn(int i, int &x, int &y) {
    x = HABIT_SPOT[room][spotOf[i]][0];
    y = HABIT_SPOT[room][spotOf[i]][1] + HUD_H - 40;
  }
  Spot spotFor(int i) {
    if (ex[i] == EX_SLEEP) return {IC_MOON, 146, 164, false, false};       // the bed
    if (ex[i] == EX_WARDROBE) return {IC_SHIRT, 87, 176, false, false};    // the nightstand
    if (ex[i] == EX_DECOR) return {IC_DECOR, 72, 112, false, false};       // the wall above the TV
    HabitID h = items[i];
    bool met = !timedHabit(h) && habitToday(h) >= habitConfig(h).goal;
    return {(uint8_t)h, HABIT_SPOT[room][spotOf[i]][0], HABIT_SPOT[room][spotOf[i]][1], habitDue(h), met};
  }

  // The effect after a log: bubbles (bathe), glints (teeth), dust puffs and sparkle (tidy),
  // or "+1" rising out of the bubble (kitchen).
  void drawFx(Canvas &g) {
    uint32_t t = nowMs - fxAt;
    float k = t / (float)FX_MS;
    int bx, by;
    if (onDeco()) return;
    spotOn(sel, bx, by);
    if (fxH == HABIT_SHOWER) {
      for (int i = 0; i < 14; i++) {
        int x = 20 + (i * 37) % (SCREEN_W - 40) + (int)(6 * sinf(t / 150.0f + i));
        int y = CAP_Y - 10 - (int)((t * (0.12f + (i % 4) * 0.03f))) - (i * 13) % 40;
        if (y < HUD_H + 36) continue;
        int r = 3 + i % 4;
        g.drawCircle(x, y, r, col::WHITE);
        g.drawPixel(x - r / 2, y - r / 2, col::WHITE);
      }
    } else if (fxH == HABIT_TEETH) {
      drawSparkles(g, bx, by, t);
    } else if (fxH == HABIT_TIDY) {
      for (int i = 0; i < 8; i++) {  // dust swept off to the side
        int x = (int)(SCREEN_W / 2 + (i - 4) * 14 + k * 200 * ((i % 2) ? 1 : -1));
        int y = 220 - (int)(k * 40) + (i * 7) % 20;
        g.fillCircle(x, y, 5 - (int)(k * 4), col::GREY);
      }
      drawSparkles(g, SCREEN_W / 2, 180, t);
    } else {
      textOutlined(g, bx - 10, by - 34 - (int)(k * 22), 2, col::GOLD, INK, "+1");
    }
  }

  void drawToast(Canvas &g) {
    if (undone) { drawCaption(g, "Undone", nullptr, 0, "Nothing was logged"); return; }
    drawCaption(g, goalHit ? "Goal reached!" : LOG_DONE[toastH], "A: undo", col::GOLD, nullptr);
    int w = (SCREEN_W - 100) * (int)(TOAST_MS - (nowMs - toastAt)) / (int)TOAST_MS;  // time left
    if (w > 0) g.fillRect(20, CAP_Y + 29, w, 3, 0x87F0);
  }

  void drawEdit(Canvas &g) {
    HabitID h = cur();
    g.fillRoundRect(16, 90, SCREEN_W - 32, 130, 10, col::HUD);
    g.drawRoundRect(16, 90, SCREEN_W - 32, 130, 10, col::ACCENT);
    char v[24];
    if (timedHabit(h)) {
      textCentre(g, 102, 1, col::GREY, h == HABIT_SHOWER ? "Last bath or shower" : "Last tidy");
      if (editVal == 0) snprintf(v, sizeof v, "Now");
      else snprintf(v, sizeof v, "%d h ago", editVal);
    } else {
      snprintf(v, sizeof v, "%s today", HABIT_NAMES[h]);
      textCentre(g, 102, 1, col::GREY, v);
      snprintf(v, sizeof v, "%d", editVal);
    }
    textCentre(g, 135, 4, col::WHITE, v);
    textCentre(g, 180, 1, col::GREY, "Turn to change");
    textCentre(g, 196, 1, col::GREY, "Click: save   A: cancel");
  }

  void draw(Canvas &g) override {
    if (room == R_BEDROOM && habitMessy()) drawMessOverlay(g);
    drawRoomTag(g, ROOM_NAMES[room]);
    if (!total()) {
      drawCaption(g, "Nothing to do", nullptr, 0, "Turn habits on in the Attic");
      drawKeys(g, "A", "back");
      return;
    }
    Spot sp[5];
    for (int i = 0; i < n; i++) sp[i] = spotFor(i);
    drawSpots(g, sp, total(), sel, view.pop(), nowMs);
    if (onDeco() && !toastOn) {
      if (ex[sel] == EX_SLEEP) {
        char a[12], b[12], line[40];
        fmtClockMin(petWakeMinute(), a, sizeof a);
        fmtClockMin(petSleepMinute(), b, sizeof b);
        snprintf(line, sizeof line, "Usually awake %s - %s", a, b);
        drawCaption(g, "Put to sleep", nullptr, 0, line);
      } else if (ex[sel] == EX_WARDROBE) drawCaption(g, "Wardrobe", nullptr, 0, "Hats, glasses, neckwear, held");
      else drawCaption(g, "Decorate", nullptr, 0, "Wallpaper, flooring, decor");
      if (total() > 1) drawKeys(g, "turn", "pick", "click", "go", "A", "back");
      else drawKeys(g, "click", "go", "A", "back");
      return;
    }
    if (fxH != HABIT_NONE && !editing) drawFx(g);
    if (editing) {
      drawEdit(g);
      drawKeys(g, "turn", "change", "click", "save", "A", "cancel");
      return;
    }
    if (toastOn) drawToast(g);
    else {
      HabitID h = cur();
      const HabitConfig &c = habitConfig(h);
      char line[32];
      habitStatusText(h, line, sizeof line);
      bool met = !timedHabit(h) && habitToday(h) >= c.goal;
      const char *tag = habitDue(h) ? HABIT_NEED[h] : met ? "Done!" : nullptr;
      uint16_t tc = habitDue(h) ? 0xFE68 : 0x87F0;
      if (timedHabit(h)) drawCaption(g, LOG_VERB[h], tag, tc, line);
      else drawCaption(g, LOG_VERB[h], tag, tc, line, c.goal, habitToday(h));
    }
    if (total() > 1) drawKeys(g, "turn", "pick", "click", "log it", "B", "edit", "A", "back");
    else drawKeys(g, "click", "log it", "B", "edit", "A", "back");
  }
} habitRoomScreen;

// ---------------------------------------------------------------- Bedroom (spec 14.3, 6.4)
static void fmtClockMin(int minuteOfDay, char *out, int n) {
  int h = (minuteOfDay / 60) % 24, m = minuteOfDay % 60;
  if (settings.clock24) snprintf(out, n, "%02d:%02d", h, m);
  else snprintf(out, n, "%d:%02d %s", h % 12 ? h % 12 : 12, m, h < 12 ? "AM" : "PM");
}

// The pet curls up, "Good night", then the screen fades to black and turns off.
// A click later wakes it early (app.cpp); otherwise it wakes when the time is up.
struct GoodnightScreen : Screen {
  static const int GROUND = 230;
  static const uint32_t FADE_AT = 1600, OFF_AT = 2800;
  int minutes = 480;
  uint32_t t0 = 0, t = 0;
  int lastKey = -1;
  GoodnightScreen() : Screen("Good night") {}
  bool showHud() const override { return false; }
  bool zoomable() const override { return false; }
  void enter() override {
    t0 = 0; lastKey = -1;
    petPutToBed(app_now(), minutes);
  }
  bool event(Ev e) override { (void)e; return true; }  // it's falling asleep: let it
  bool animate(uint32_t now) override {
    if (!t0) t0 = now;
    t = now - t0;
    if (t >= OFF_AT) { app_home(); app_sleep_now(); return true; }
    int key = (int)(t / 40);
    if (key == lastKey) return false;
    lastKey = key;
    return true;
  }
  void draw(Canvas &g) override {
    g.fillScreen(0x0006);  // night blue
    for (int i = 0; i < 18; i++) g.drawPixel((i * 53) % SCREEN_W, 30 + (i * 37) % 150, (t / 300 + i) % 3 ? col::GREY : col::WHITE);
    drawGround(g, GROUND, SCREEN_H);
    const Sprite &s = petSprite();
    uint8_t a = s.has(ACT_SLEEP) ? ACT_SLEEP : ACT_IDLE;
    drawPetShadow(g, s, a, s.frameAt(a, t), SCREEN_W / 2, GROUND);
    spriteDraw(g, s, a, s.frameAt(a, t), SCREEN_W / 2, GROUND, 1);
    int zy = (int)(t / 60) % 30;  // Zs drifting up
    if (a != ACT_SLEEP) textAt(g, SCREEN_W / 2 + 34, GROUND - 100 - zy, 2, col::GREY, "z");
    if (a != ACT_SLEEP) textAt(g, SCREEN_W / 2 + 48, GROUND - 130 - zy, 3, col::WHITE, "Z");
    char line[40];
    snprintf(line, sizeof line, "Good night, %s", petName());
    textCentre(g, 50, 2, col::WHITE, line);
    if (app_time_ok()) {
      char hm[12];
      fmtClockMin(app_now().h * 60 + app_now().mi + minutes, hm, sizeof hm);
      snprintf(line, sizeof line, "Wakes at %s", hm);
      textCentre(g, 74, 1, col::GREY, line);
    }
    if (t > FADE_AT) washColor(g, 0x0000, (int)((t - FADE_AT) * 256 / (OFF_AT - FADE_AT)));
  }
} goodnightScreen;

// How long to sleep: 15 min steps, 15 min to 12 h, starting from the last one (8 h the first time).
struct SleepPickScreen : Screen {
  int minutes = 480;
  SleepPickScreen() : Screen("Sleep") {}
  void enter() override {
    int last = petSchedule().lastSleepDurMin;
    minutes = last >= 15 && last <= 720 ? last : 480;
  }
  bool event(Ev e) override {
    if (e == EV_CW || e == EV_CCW) {
      minutes += e == EV_CW ? 15 : -15;
      if (minutes < 15) minutes = 15;
      if (minutes > 720) minutes = 720;
      return true;
    }
    if (e == EV_CLICK) {
      goodnightScreen.minutes = minutes;
      app_pop();
      app_push(&goodnightScreen);
      return true;
    }
    return false;
  }
  void draw(Canvas &g) override {
    drawTitle(g, "Put to sleep");
    textCentre(g, 80, 1, col::GREY, "Sleep for");
    char v[24];
    snprintf(v, sizeof v, "%dh %02dm", minutes / 60, minutes % 60);
    textCentre(g, 104, 4, col::WHITE, v);
    if (app_time_ok()) {
      char hm[12];
      fmtClockMin(app_now().h * 60 + app_now().mi + minutes, hm, sizeof hm);
      snprintf(v, sizeof v, "Wakes at %s", hm);
      textCentre(g, 156, 2, col::GOLD, v);
    }
    textCentre(g, 200, 1, col::GREY, "Click the knob to wake it early");
    drawKeys(g, "turn", "15 min", "click", "good night", "A", "back");
  }
} sleepPickScreen;

static Screen *sleepPick() { return &sleepPickScreen; }

// ---------------------------------------------------------------- Library: focus timer (spec 14.7)
// Stopwatch counts up, Timer counts down from a target. Click starts / pauses / resumes.
// A paused session is saved with a long click (stopwatch) or when the timer reaches 0;
// A asks before throwing a session away. The screen stays on while it runs.
struct FocusScreen : Screen {
  const char *music() const override { return "focus"; }
  bool timerMode = false;
  int target = 25;           // minutes, timer mode
  bool running = false;
  uint32_t acc = 0, startedAt = 0;   // ms banked before this run, and when this run started
  bool confirmExit = false, resumeAfter = false;
  uint32_t doneAt = 0;
  int doneMin = -1;          // the last session's minutes (shown for 2 s; 0 = too short)
  int lastKey = -1;
  FocusScreen() : Screen("Focus") {}
  uint32_t elapsed() const { return acc + (running ? hal_millis() - startedAt : 0); }
  bool fresh() const { return !running && acc == 0; }
  int tourState() override { return confirmExit ? 9 : running ? 1 : acc ? 2 : timerMode ? 3 : 0; }
  void tourDo(int what) override { if (what == TOUR_RESET) { reset(); timerMode = false; doneMin = -1; } }
  void start() { startedAt = hal_millis(); running = true; app_block_sleep(true); }
  void pause() { acc = elapsed(); running = false; app_block_sleep(false); }
  void reset() { running = false; acc = 0; confirmExit = false; app_block_sleep(false); }
  void finish(int minutes) {
    if (minutes >= 1) {
      bool wasDue = habitDue(HABIT_FOCUS);
      habitLog(HABIT_FOCUS, app_now(), (uint16_t)minutes);
      app_time_changed();
      if (wasDue) cheerPending = true;
    }
    doneMin = minutes;
    doneAt = hal_millis();
    reset();
  }
  void leave() override { if (running) pause(); }  // kept, paused, for when Ber comes back
  bool event(Ev e) override {
    if (confirmExit) {
      if (e == EV_CLICK || e == EV_LONG_CLICK) { reset(); app_pop(); }
      else if (e == EV_A) { confirmExit = false; if (resumeAfter) start(); }
      return true;
    }
    switch (e) {
      case EV_CLICK:
        if (running) pause(); else start();
        return true;
      case EV_LONG_CLICK:
        if (!running && acc > 0) finish((int)(acc / 60000));
        else if (running) pause();
        else start();
        return true;
      case EV_B:
        if (fresh()) timerMode = !timerMode;
        return true;  // B is this screen's own button
      case EV_CW: case EV_CCW:
        if (timerMode && fresh()) {
          target += e == EV_CW ? 5 : -5;
          if (target < 5) target = 5;
          if (target > 180) target = 180;
        }
        return true;
      case EV_A:
        if (fresh()) return false;  // nothing going: back to the Library
        resumeAfter = running;
        if (running) pause();
        confirmExit = true;
        return true;
      default: return false;
    }
  }
  bool animate(uint32_t now) override {
    if (running && timerMode && elapsed() >= (uint32_t)target * 60000) { finish(target); return true; }
    int key = (int)(elapsed() / 500) + (doneMin >= 0 ? 100000 : 0);
    if (doneMin >= 0 && now - doneAt > 2500) { doneMin = -1; key = -2; }
    if (key == lastKey) return false;
    lastKey = key;
    return true;
  }
  void draw(Canvas &g) override {
    drawTitle(g, "Focus timer");
    // the mode, as two tabs
    const char *modes[2] = {"Stopwatch", "Timer"};
    for (int i = 0; i < 2; i++) {
      bool on = timerMode == (i == 1);
      int x = 20 + i * 104;
      g.fillRoundRect(x, BODY_Y + 10, 96, 22, 6, on ? col::ACCENT : col::DARK);
      textAt(g, x + (96 - textW(modes[i], 1)) / 2, BODY_Y + 17, 1, on ? col::BLACK : col::GREY, modes[i]);
    }
    uint32_t el = elapsed();
    uint32_t show = timerMode ? ((uint32_t)target * 60000 > el ? (uint32_t)target * 60000 - el : 0) : el;
    if (timerMode && show % 1000) show += 1000 - show % 1000;  // a countdown rounds up
    uint32_t s = show / 1000;
    char v[24];
    snprintf(v, sizeof v, "%02lu:%02lu:%02lu", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60),
             (unsigned long)(s % 60));
    bool blink = !running && acc > 0 && (hal_millis() / 500) % 2;  // paused: the time blinks
    textCentre(g, 100, 3, blink ? col::MID : col::WHITE, v);
    // progress: the timer drains a bar; the stopwatch fills one each minute
    float k = timerMode ? (target ? el / (target * 60000.0f) : 0) : (el % 60000) / 60000.0f;
    if (k > 1) k = 1;
    g.fillRect(30, 146, SCREEN_W - 60, 4, col::DARK);
    g.fillRect(30, 146, (int)((SCREEN_W - 60) * k), 4, running ? col::GOOD : col::ACCENT);
    const char *state = running ? "Focusing..." : acc ? "Paused" : timerMode ? "Turn to set the minutes" : "Ready";
    textCentre(g, 162, 1, running ? col::GOOD : col::GREY, state);
    snprintf(v, sizeof v, "Today: %u min", habitToday(HABIT_FOCUS));
    textCentre(g, 200, 2, col::WHITE, v);
    if (habitDue(HABIT_FOCUS)) textCentre(g, 222, 1, col::WARN, "No focus yet today");
    else if (uint16_t rm = readingMinutesToday()) {   // docs/ereader.md §8
      snprintf(v, sizeof v, "(incl. %u min reading)", rm);
      textCentre(g, 222, 1, col::GREY, v);
    }
    if (doneMin >= 0) {  // "Session complete"
      g.fillRoundRect(16, 240, SCREEN_W - 32, 40, 8, col::HUD);
      g.drawRoundRect(16, 240, SCREEN_W - 32, 40, 8, doneMin ? col::GOLD : col::MID);
      if (doneMin) {
        textCentre(g, 248, 1, col::GOLD, "Session complete!");
        snprintf(v, sizeof v, "%d minute%s logged", doneMin, doneMin == 1 ? "" : "s");
        textCentre(g, 262, 1, col::WHITE, v);
      } else textCentre(g, 256, 1, col::GREY, "Under a minute: not logged");
    }
    if (confirmExit) {
      g.fillRoundRect(16, 90, SCREEN_W - 32, 100, 10, col::HUD);
      g.drawRoundRect(16, 90, SCREEN_W - 32, 100, 10, col::WARN);
      textCentre(g, 110, 2, col::WHITE, "Exit without");
      textCentre(g, 130, 2, col::WHITE, "saving?");
      textCentre(g, 162, 1, col::GREY, "Click: exit   A: keep going");
      drawKeys(g, "click", "exit, don't save", "A", "keep going");
    } else if (running) drawKeys(g, "click", "pause", "A", "stop");
    else if (acc) drawKeys(g, "click", "resume", "click", "hold: save", "A", "stop");
    else if (timerMode) drawKeys(g, "click", "start", "turn", "minutes", "B", "mode", "A", "back");
    else drawKeys(g, "click", "start", "B", "timer", "A", "back");
  }
} focusScreen;

// Focus timer / today's focus minutes (edit by hand) / books / Bestiary / music.
struct LibraryScreen : Screen {
  const char *music() const override { return "library"; }
  int sel = 0;
  bool editing = false;
  int editVal = 0;
  RoomView view;
  LibraryScreen() : Screen("Library") {}
  int houseRoom() const override { return R_LIBRARY; }
  int backdropDim() const override { return 0; }
  void enter() override { sel = 0; editing = false; view.reset(); }
  int tourState() override { return editing; }
  bool animate(uint32_t now) override { return view.tick(now); }
  bool event(Ev e) override {
    if (editing) {
      if (e == EV_CW && editVal < 600) editVal += 5;
      else if (e == EV_CCW) editVal = editVal > 5 ? editVal - 5 : 0;
      else if (e == EV_CLICK || e == EV_B) { habitSetToday(HABIT_FOCUS, (uint16_t)editVal); app_time_changed(); editing = false; }
      else if (e == EV_A) editing = false;
      return true;
    }
    if (e == EV_CW || e == EV_CCW) { sel = (sel + 5 + (e == EV_CW ? 1 : -1)) % 5; return true; }
    if (e == EV_CLICK) {
      if (sel == 0) app_push(&focusScreen);
      else if (sel == 3) app_push(scrBestiary);
      else if (sel == 4) app_push(scrMusic);
      else if (sel == 2) app_push(scrMyBooks);
      else if (sel == 1) { editing = true; editVal = habitToday(HABIT_FOCUS); }
      return true;
    }
    return false;
  }
  void draw(Canvas &g) override {
    drawRoomTag(g, "Library");
    bool due = habitDue(HABIT_FOCUS);
    // on the den's things: the armchair, the shelves (twice), the records up top, the jukebox
    Spot sp[5] = {{HABIT_FOCUS, 46, 188, due, false}, {IC_CLOCK, 104, 98, false, false}, {IC_BOOK, 148, 146, false, false},
                  {IC_PAW, 208, 80, false, false}, {IC_NOTE, 198, 136, false, false}};
    drawSpots(g, sp, 5, sel, view.pop(), view.now);
    char v[32];
    if (sel == 0) drawCaption(g, "Focus timer", focusScreen.acc ? "Paused" : due ? "To do" : nullptr,
                              focusScreen.acc ? 0xCE7F : 0xFE68, "Stopwatch or countdown");
    else if (sel == 1) {
      if (editing) snprintf(v, sizeof v, "< %d min >", editVal);
      else snprintf(v, sizeof v, "%d min so far", habitToday(HABIT_FOCUS));
      drawCaption(g, "Focus today", editing ? "Editing" : nullptr, col::GOLD, v);
    } else if (sel == 2) drawCaption(g, "Books", nullptr, 0, "Your books and the library");
    else if (sel == 3) {
      char n[32];
      snprintf(n, sizeof n, "%d pet%s so far", bestiaryCount(), bestiaryCount() == 1 ? "" : "s");
      drawCaption(g, "Bestiary", nullptr, 0, n);
    } else {
      char n[40];
      const Song *s = playerSong();
      if (s) snprintf(n, sizeof n, "%.36s", s->title);
      drawCaption(g, "Music", s ? (playerPlaying() ? "Playing" : "Paused") : nullptr, col::GOLD,
                  s ? n : "Your playlists");
    }
    if (editing) drawKeys(g, "turn", "5 min", "click", "save", "A", "cancel");
    else drawKeys(g, "turn", "pick", "click", sel == 1 ? "edit" : "go", "A", "back");
  }
} libraryScreen;

struct FloorPlanScreen : Screen {
  const char *music() const override { return "floorplan"; }
  int pos = 0;  // index into RING
  FloorPlanScreen() : Screen("Floor plan") {}
  bool event(Ev e) override {
    if (e == EV_CW || e == EV_CCW) { pos = (pos + R_COUNT + (e == EV_CW ? 1 : -1)) % R_COUNT; return true; }
    if (e == EV_CLICK) {
      Room r = RING[pos];
      if (r == R_DOOR) { transStart(TR_DIP); app_push(scrOutdoor); return true; }  // out of the front door
      if (r == R_ATTIC) app_push(scrSettings);
      if (r == R_LIVING) { app_zoom_to(1); return true; }   // the Living Room is Home (decision 131)
      else if (r == R_KITCHEN || r == R_BATHROOM || r == R_BEDROOM) { habitRoomScreen.room = r; app_push(&habitRoomScreen); }
      else if (r == R_LIBRARY) app_push(&libraryScreen);
      zoomRoom(r, true, app_top()->backdropDim());  // fly in over it
      return true;
    }
    return false;
  }
  // a gold frame round the chosen room, and its due needs in the top right corner (spec 14.2)
  void cell(Canvas &g, Room r) {
    Rect16 s = houseSlot(r);
    bool sel = RING[pos] == r;
    if (sel)
      for (int i = 1; i <= 3; i++) g.drawRect(s.x - i, s.y - i, s.w + 2 * i, s.h + 2 * i, i == 2 ? col::GOLD : col::GOLD_DK);
    int ix = s.x + s.w - 9;
    for (int i = 2; i >= 0; i--) {
      HabitID hb = ROOM_HABITS[r][i];
      if (hb == HABIT_NONE || !habitDue(hb)) continue;
      g.fillCircle(ix, s.y + 9, 8, col::WHITE);
      g.drawCircle(ix, s.y + 9, 8, col::MID);
      drawHabitIcon(g, hb, ix, s.y + 9, 6);
      ix -= 18;
    }
  }
  int lastFrame = -1;
  uint32_t lastPrep = 0;
  bool animate(uint32_t now) override {  // the pet breathes in its window
    // get the rooms ready to fly into, a slice at a time
    if (now - lastPrep > 300) { lastPrep = now; housePrepare(app_time_ok() ? lightAt(app_now()) : LIGHT_DAY); }
    const Sprite &s = petSprite();
    int f = s.loaded ? s.frameAt(petAsleep() ? ACT_SLEEP : ACT_IDLE, now) : -1;
    if (f == lastFrame) return false;
    lastFrame = f;
    return true;
  }
  void draw(Canvas &g) override {
    Light light = app_time_ok() ? lightAt(app_now()) : LIGHT_DAY;
    houseDraw(g, light);
    drawHomePet(g, light, 0);
    for (int r = 0; r < R_COUNT; r++) cell(g, (Room)r);
    drawRoomTag(g, ROOM_NAMES[RING[pos]]);  // over the roof: the chosen room, and what it's for
    textCentreOutlined(g, HUD_H + 38, 1, col::WHITE, INK, ROOM_WHAT[RING[pos]]);
    drawKeys(g, "turn", "room", "click", "go in", "A", "home");
  }
} floorPlan;

// ---------------------------------------------------------------- the zoom between them
// Flies into the dollhouse's Living Room window (Home) or back out of it. t: 0 = the dollhouse,
// 1 = Home. Either held where the knob put it (a step per click), or gliding to a place and then
// leaving itself. It sits on top of the zoom level; other input waits.
struct ZoomScreen : Screen {
  static const uint32_t FULL_MS = 650;  // the whole way
  int slot = HOME_SLOT;  // which room's opening
  bool dim = false;      // into a room's menu (not Home): the room dims at the end, as behind it
  int dimTo = 0;
  bool gliding = false;
  float t = 0, from = 0, to = 0;
  // Held by the knob: t slides to `aim` over STEP_MS after each click, rather than jumping.
  static const uint32_t STEP_MS = 200;
  bool chasing = false;
  float aim = 0, chaseFrom = 0;
  uint32_t c0 = 0;
  void chase(float target) {
    aim = target;
    chaseFrom = t;
    c0 = 0;
    chasing = true;
  }
  uint32_t t0 = 0, ms = 0;
  int frames = 0;  // drawn, for the log: how smooth it is on the board
  uint32_t drawMs = 0;
  ZoomScreen() : Screen("Zoom") {}
  bool zoomable() const override { return false; }
  bool coversScreen() const override { return true; }
  void enter() override { frames = 0; drawMs = 0; }
  bool event(Ev e) override { (void)e; return true; }
  void glideTo(float target) {
    chasing = false;
    gliding = true;
    from = t;
    to = target;
    t0 = 0;
    float d = to > from ? to - from : from - to;
    ms = (uint32_t)(FULL_MS * d);
    if (ms < 120) ms = 120;
  }
  bool animate(uint32_t now) override {
    if (chasing) {
      if (!c0) c0 = now;
      float u = (now - c0) / (float)STEP_MS;
      if (u >= 1) { t = aim; chasing = false; return true; }
      float e = 1 - (1 - u) * (1 - u);  // quick, then settling
      t = chaseFrom + (aim - chaseFrom) * e;
      return true;
    }
    if (!gliding) return false;
    if (!t0) t0 = now;
    float u = (now - t0) / (float)ms;
    if (u >= 1) {
      hal_log("[zoom] %d frames, drawing took %u ms\n", frames, (unsigned)drawMs);
      gliding = false;
      app_pop();
      return true;
    }
    float e = u * u * (3 - 2 * u);  // ease in and out
    t = from + (to - from) * e;
    return true;
  }
  void draw(Canvas &g) override {
    Light light = app_time_ok() ? lightAt(app_now()) : LIGHT_DAY;
    frames++;
    uint32_t d0 = hal_millis();
    zoomDraw(g, light, t, slot);
    drawRoomPet(g, light, slot, t, gliding && to < from);  // walks in, or back out
    if (dim && t > DIM_FROM) washColor(g, BACKDROP_COL, (int)(dimTo * (t - DIM_FROM) / (1 - DIM_FROM)));
    drawMs += hal_millis() - d0;
    drawKeys(g, nullptr, nullptr);
  }
} zoomScreen;

bool zoomBusy() { return app_top() == &zoomScreen; }
bool zoomGliding() { return zoomBusy() && zoomScreen.gliding; }

void zoomShow(float t) {
  if (!zoomBusy()) {  // the first click: start from the level we're on (a quarter step from it)
    app_push(&zoomScreen);
    zoomScreen.t = t < 0.5f ? 0 : 1;
  }
  zoomScreen.slot = HOME_SLOT;
  zoomScreen.dim = false;
  zoomScreen.gliding = false;
  zoomScreen.chase(t);
  app_dirty();
}

void zoomGlide(float from, float to) {
  if (!zoomBusy()) { app_push(&zoomScreen); zoomScreen.t = from; }
  zoomScreen.slot = HOME_SLOT;
  zoomScreen.dim = false;
  zoomScreen.glideTo(to);
}

void zoomRoom(int slot, bool in, int dimA) {
  if (slot < 0 || slot >= 6) return;  // the front door has no room to fly into (yet)
  if (zoomBusy()) zoomHide();
  app_push(&zoomScreen);
  zoomScreen.slot = slot;
  zoomScreen.dim = true;
  zoomScreen.dimTo = dimA;
  zoomScreen.t = in ? 0 : 1;
  zoomScreen.glideTo(in ? 1 : 0);
}
bool zoomInRoom() { return zoomBusy() && zoomScreen.dim; }

// Behind a room's menus: the room itself, dimmed (the Living Room with the pet in it).
void drawBackdrop(Canvas &g, int slot, int dimA) {
  static const RoomKind KIND[6] = {RK_BEDROOM, RK_BATHROOM, RK_KITCHEN, RK_ATTIC, RK_LIVING, RK_LIBRARY};
  if (slot < 0 || slot >= 6) return;
  Light light = app_time_ok() ? lightAt(app_now()) : LIGHT_DAY;
  roomDrawFull(g, light, KIND[slot]);
  drawRoomPet(g, light, slot, 1, false);
  washColor(g, BACKDROP_COL, dimA);
}

void zoomHide() {
  if (zoomBusy()) { zoomScreen.gliding = false; app_pop(); }
}

void zoomTransition(bool in) { zoomGlide(in ? 0 : 1, in ? 1 : 0); }

// ---------------------------------------------------------------- Settings > Habits
// ---- The wooden sign (menu style D), for the Attic and its pages: planks hung from a hook by a
// rope, one plank a row. The board is longer than the screen and slides up as the choice moves down.
struct WoodSign {
  static const int BOARD_Y = 54, BX = 14, BW = SCREEN_W - 28;
  int headH = 46, rowH = 34, rows = 0, footH = 0;
  float scroll = 0;
  uint32_t lastT = 0;
  WoodSign(int n, int rh, int fh) : rowH(rh), rows(n), footH(fh) {}
  static uint16_t ink() { return rgb565(70, 34, 10); }
  void reset() { scroll = 0; lastT = 0; }
  int contentH() const { return headH + rows * rowH + footH; }
  int target(int sel) const {
    int maxS = contentH() + 6 - (HINT_Y - BOARD_Y);
    if (maxS < 0) maxS = 0;   // it all fits: stays put
    int t = headH + sel * rowH + rowH / 2 + BOARD_Y - 170;
    return t < 0 ? 0 : t > maxS ? maxS : t;
  }
  bool animate(uint32_t now, int sel) {
    uint32_t dt = lastT ? now - lastT : 16;
    lastT = now;
    float d = target(sel) - scroll;
    if (d > -0.5f && d < 0.5f) {
      if (scroll != (float)target(sel)) { scroll = target(sel); return true; }
      return false;
    }
    float k = dt / 70.0f;
    scroll += d * (k > 1 ? 1 : k);
    return true;
  }
  static void plank(Canvas &g, int y, int h, int tone, bool sel) {
    static const uint8_t T[3][3] = {{196, 130, 72}, {182, 116, 62}, {208, 144, 84}};
    int r = T[tone % 3][0], gg = T[tone % 3][1], b = T[tone % 3][2];
    if (sel) { r = 238; gg = 196; b = 132; }
    uint16_t base = rgb565(r, gg, b), hi = rgb565(r + (255 - r) / 4, gg + (255 - gg) / 4, b + (255 - b) / 4),
             grain = rgb565(r * 3 / 4, gg * 3 / 4, b * 3 / 4);
    g.fillRect(BX + 2, y, BW - 4, h, base);
    g.fillRect(BX + 2, y, BW - 4, 1, hi);
    g.fillRect(BX + 2, y + h - 1, BW - 4, 1, rgb565(100, 56, 26));
    for (int k = 0; k < 5; k++) {  // grain, the same each time for a plank
      int gx = BX + 12 + (k * 47 + tone * 29) % (BW - 50), gy = y + 5 + (k * 11 + tone * 5) % (h > 12 ? h - 10 : 1);
      g.fillRect(gx, gy, 16 + (k % 3) * 7, 1, grain);
    }
    for (int k = 0; k < 2; k++) {  // nails
      int nx = k ? BX + BW - 9 : BX + 7, ny = y + h / 2;
      g.fillCircle(nx, ny, 2, rgb565(80, 80, 92));
      g.drawPixel(nx - 1, ny - 1, col::WHITE);
    }
  }
  // The rope, the board and its heading; returns where the first row goes.
  int begin(Canvas &g, const char *title, const char *sub) const {
    int top = BOARD_Y - (int)(scroll + 0.5f);
    const uint16_t ROPE = rgb565(150, 110, 60), ROPE_DK = rgb565(90, 60, 30);
    int hy = top - 26;
    g.drawLine(SCREEN_W / 2, hy, BX + 26, top + 2, ROPE_DK); g.drawLine(SCREEN_W / 2 + 1, hy, BX + 27, top + 2, ROPE);
    g.drawLine(SCREEN_W / 2, hy, BX + BW - 26, top + 2, ROPE_DK); g.drawLine(SCREEN_W / 2 - 1, hy, BX + BW - 27, top + 2, ROPE);
    g.fillCircle(SCREEN_W / 2, hy, 4, col::GOLD);
    g.drawCircle(SCREEN_W / 2, hy, 4, INK);
    int H = contentH() + 60;  // runs on past the last plank, off the screen
    g.fillRect(BX + 4, top + 5, BW, H, rgb565(40, 26, 20));
    g.fillRoundRect(BX, top, BW, H, 6, INK);
    plank(g, top + 2, headH - 2, 2, false);
    int tw = BW - 16;   // the words stay on the board (decision 132)
    if (textW(title, 2) <= tw) textBox(g, BX + 8, top + 9, tw, 2, col::CREAM, title, true, TA_CENTRE, ink());
    else textBox(g, BX + 8, top + 11, tw, 1, col::CREAM, title, true, TA_CENTRE, ink());
    textBox(g, BX + 8, top + 29, tw, 1, col::CREAM, sub, true, TA_CENTRE, ink());
    return top + headH;
  }
  // One plank: a label (with a habit's icon, if given) and its value on the right. `ed`: being
  // changed, shown as < value >. `done`: already set (the clock's earlier fields).
  void row(Canvas &g, int y, int i, bool s, bool ed, const char *label, const char *value, int icon = -1,
           bool dim = false, bool done = false) const {
    plank(g, y, rowH, i, s);
    char v[80] = "";
    if (value) snprintf(v, sizeof v, ed ? "< %s >" : "%s", value);
    int lx = BX + 14;
    if (icon >= 0) { drawHabitIcon(g, icon, BX + 22, y + rowH / 2, 7); lx = BX + 34; }
    int ty = y + (rowH - 8) / 2;
    // dimmed (off, or not reached yet): carved into the wood, unless it's the chosen one
    const uint16_t CARVED = rgb565(112, 62, 26);
    bool carved = dim && !s;
    // the label and the value share the plank: the value gets what it needs (half, if both are long);
    // what doesn't fit slides on the chosen row and is cut with ".." on the others (decision 132)
    int right = BX + BW - 13, span = right - lx, gap = 8;
    int vw = value ? textW(v, 1) : 0, lw = textW(label, 1);
    if (value && lw + gap + vw > span) {
      int half = (span - gap) / 2;
      if (vw > span - gap - lw) vw = lw < half ? span - gap - lw : vw < half ? vw : half;
    }
    int lbox = value ? span - gap - vw : span;
    if (carved) textBox(g, lx, ty, lbox, 1, CARVED, label, s);
    else textBox(g, lx, ty, lbox, 1, s ? col::WHITE : col::CREAM, label, s, TA_LEFT, ink());
    if (value) {
      uint16_t vc = ed ? col::GOLD : done ? rgb565(150, 240, 120) : col::WHITE;
      if (carved) textBox(g, right - vw, ty, vw, 1, CARVED, v, s, TA_RIGHT);
      else textBox(g, right - vw, ty, vw, 1, vc, v, s, TA_RIGHT, ink());
    }
    if (s) {  // the pointer
      int px = 3, py = y + rowH / 2;
      g.fillTriangle(px - 1, py - 9, px - 1, py + 9, px + 11, py, INK);
      g.fillTriangle(px + 1, py - 6, px + 1, py + 6, px + 8, py, col::WHITE);
      g.drawRect(BX + 1, y, BW - 2, rowH, col::GOLD);
    }
  }
  // The last plank with a line or two of notes, then more board running off the bottom.
  void foot(Canvas &g, int y, const char *l1, const char *l2) const {
    if (footH) {
      plank(g, y, footH, 1, false);
      if (l1 && l2) {
        textBox(g, BX + 8, y + 9, BW - 16, 1, col::CREAM, l1, true, TA_CENTRE, ink());
        textBox(g, BX + 8, y + 23, BW - 16, 1, col::CREAM, l2, true, TA_CENTRE, ink());
      } else if (l1) textBox(g, BX + 8, y + footH / 2 - 4, BW - 16, 1, col::CREAM, l1, true, TA_CENTRE, ink());
      y += footH;
    }
    for (int k = 0; k < 4; k++) plank(g, y + k * 34, 34, k + 1, false);
  }
};

static const char *const HABIT_ABOUT[HABIT_COUNT] = {
    "Glasses, spread over your day", "Meals, spread over your day", "Cups, spread over your day",
    "Brushes, spread over your day", "Due this long after the last", "Due this long after the last",
    "Reminded mid-day if none yet", "Bored at random times a day", "Counted only, no reminder"};

struct HabitEditScreen : Screen {
  HabitID h = HABIT_WATER;
  enum { ON, REMIND, GOAL, COUNT };
  int sel = 0;
  bool editing = false;
  WoodSign sign{COUNT, 34, 40};
  HabitEditScreen() : Screen("Habit") {}
  int backdropDim() const override { return 90; }
  void enter() override { sel = 0; editing = false; sign.reset(); }
  bool animate(uint32_t now) override { return sign.animate(now, sel); }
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
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    const HabitConfig &c = habitConfig(h);
    const HabitGoalRange &r = habitGoalRange(h);
    char v[24];
    habitGoalText(h, c.goal, v, sizeof v);
    int y = sign.begin(g, HABIT_NAMES[h], "Habit");
    sign.row(g, y, 0, sel == ON, false, "Habit", c.enabled ? "On" : "Off", h);
    sign.row(g, y += sign.rowH, 1, sel == REMIND, false, "Reminders", c.reminders ? "On" : "Off", -1, !c.enabled);
    sign.row(g, y += sign.rowH, 2, sel == GOAL, editing, r.every ? "How often" : "Amount", v, -1, !c.enabled);
    const char *note = !c.enabled ? "Off: no reminders, not scored"
                       : !c.reminders ? "Logged and scored, never nags" : nullptr;
    sign.foot(g, y + sign.rowH, HABIT_ABOUT[h], note);
    if (editing) drawKeys(g, "turn", "change", "click", "done");
    else drawKeys(g, "turn", "move", "click", "change", "A", "back");
  }
} habitEditScreen;

struct HabitListScreen : Screen {
  int sel = 0;
  WoodSign sign{HABIT_COUNT, 30, 0};
  HabitListScreen() : Screen("Habits") {}
  int backdropDim() const override { return 90; }
  void enter() override { sign.reset(); sign.scroll = sign.target(sel); }
  bool animate(uint32_t now) override { return sign.animate(now, sel); }
  bool event(Ev e) override {
    if (e == EV_CW || e == EV_CCW) { sel = (sel + HABIT_COUNT + (e == EV_CW ? 1 : -1)) % HABIT_COUNT; return true; }
    if (e == EV_CLICK) { habitEditScreen.h = (HabitID)sel; app_push(&habitEditScreen); return true; }
    return false;
  }
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    int y = sign.begin(g, "Habits", "Click one to change it");
    for (int i = 0; i < HABIT_COUNT; i++, y += sign.rowH) {
      HabitID h = (HabitID)i;
      const HabitConfig &c = habitConfig(h);
      char v[24];
      if (!c.enabled) snprintf(v, sizeof v, "off");
      else habitGoalText(h, c.goal, v, sizeof v);
      if (textW(HABIT_NAMES[h], 1) + 48 + textW(v, 1) > WoodSign::BW - 16) {  // too tight: "up to 2 a day" -> "up to 2"
        char *d = strstr(v, " a day");
        if (d) *d = 0;
      }
      sign.row(g, y, i, i == sel, false, HABIT_NAMES[h], v, h, !c.enabled);
    }
    sign.foot(g, y, nullptr, nullptr);
    drawKeys(g, "turn", "move", "click", "change", "A", "back");
  }
} habitListScreen;

// ---------------------------------------------------------------- Attic > About (spec 14.8: About, Storage)
struct AboutScreen : Screen {
  enum { VERSION, BATTERY, CARD, BOOKS, DICT, COUNT };
  WoodSign sign{COUNT, 34, 40};
  AboutScreen() : Screen("About") {}
  int backdropDim() const override { return 90; }
  void enter() override { sign.reset(); }
  bool event(Ev e) override { return e == EV_CW || e == EV_CCW || e == EV_CLICK; }  // nothing to choose
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    char bat[32], card[32];
    int mv = hal_battery_mv(), pct = hal_battery_pct();
    if (mv > 0) snprintf(bat, sizeof bat, "%d%%, %d.%02d V%s", pct, mv / 1000, mv % 1000 / 10, hal_charging() ? " +" : "");
    else snprintf(bat, sizeof bat, "unknown");
    uint32_t used, total;
    if (hal_sd_space(used, total)) snprintf(card, sizeof card, "%lu.%lu of %lu.%lu GB", (unsigned long)(used / 1024),
                                            (unsigned long)(used % 1024 * 10 / 1024), (unsigned long)(total / 1024),
                                            (unsigned long)(total % 1024 * 10 / 1024));
    else snprintf(card, sizeof card, "no card");
    int y = sign.begin(g, "About", "ApPal");
    sign.row(g, y, 0, false, false, "Version", TAMA_VERSION);
    sign.row(g, y += sign.rowH, 1, false, false, "Battery", bat);
    sign.row(g, y += sign.rowH, 2, false, false, "SD card", card);
    char ids[32][13], nb[24];
    int books = libBooksOnCard(ids, 32);
    snprintf(nb, sizeof nb, "%d on the card", books);
    sign.row(g, y += sign.rowH, 3, false, false, "Books", nb);
    sign.row(g, y += sign.rowH, 4, false, false, "Dictionary", "WordNet, CC BY");   // Open English WordNet
    sign.foot(g, y + sign.rowH, "Forked from Tamanimals", "Credits: CREDITS.md");
    drawKeys(g, "A", "back");
  }
} aboutScreen;

// ---------------------------------------------------------------- Attic > Reset settings (spec 14.8)
struct ResetScreen : Screen {
  int sel = 0;  // 0 = no (the safe default), 1 = yes
  WoodSign sign{2, 34, 40};
  ResetScreen() : Screen("Reset settings") {}
  int backdropDim() const override { return 90; }
  void enter() override { sel = 0; sign.reset(); }
  bool event(Ev e) override {
    if (e == EV_CW || e == EV_CCW) { sel ^= 1; return true; }
    if (e == EV_CLICK) {
      if (sel) {
        settingsDefaults();
        settingsSave();
        hal_backlight(settingsBacklight());
        hal_log("[settings] reset to defaults\n");
      }
      app_pop();
      return true;
    }
    return false;
  }
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    int y = sign.begin(g, "Reset?", "Settings back to the start");
    sign.row(g, y, 0, sel == 0, false, "No, keep them", nullptr);
    sign.row(g, y + sign.rowH, 1, sel == 1, false, "Yes, reset", nullptr);
    sign.foot(g, y + 2 * sign.rowH, "Your pet and habits stay", nullptr);
    drawKeys(g, "turn", "choose", "click", "ok", "A", "back");
  }
} resetScreen;

// ---------------------------------------------------------------- Attic > Fresh start (decision 130)
// Everything as new except the check-ins, Wi-Fi, the sync settings, the songs and the books. Asked twice, "No" first both times.
struct FreshScreen : Screen {
  int sel = 0, step = 0;   // step 0: what it does; 1: sure?; 2: wiping
  bool shown = false;      // "Starting fresh..." is on the screen: wipe on the next frame
  WoodSign sign{2, 34, 40};
  FreshScreen() : Screen("Fresh start") {}
  int backdropDim() const override { return 90; }
  bool zoomable() const override { return false; }
  void enter() override { sel = 0; step = 0; shown = false; sign.reset(); }
  bool animate(uint32_t) override {
    if (step == 2 && shown) { step = 3; freshStart(); }
    return step == 2;
  }
  bool event(Ev e) override {
    if (step >= 2) return true;
    if (e == EV_CW || e == EV_CCW) { sel ^= 1; return true; }
    if (e == EV_A || (e == EV_CLICK && !sel)) { app_pop(); return true; }
    if (e == EV_CLICK) {
      if (step == 0) { step = 1; sel = 0; return true; }
      step = 2;   // drawn first, then wiped (animate)
    }
    return true;
  }
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    if (step >= 2) {
      int y = sign.begin(g, "Fresh start", "Starting fresh...");
      sign.foot(g, y, "The Tama restarts", "into its setup");
      shown = true;
      return;
    }
    char who[40];
    snprintf(who, sizeof who, "%s and the Bestiary go", petAlive() ? petName() : "The pet");
    int y = step == 0 ? sign.begin(g, "Fresh start?", "As new, for a new start")
                      : sign.begin(g, "Are you sure?", "This can't be undone");
    sign.row(g, y, 0, sel == 0, false, "No, keep everything", nullptr);
    sign.row(g, y + sign.rowH, 1, sel == 1, false, step == 0 ? "Yes, start fresh" : "Yes, wipe it all", nullptr);
    if (step == 0) sign.foot(g, y + 2 * sign.rowH, "Kept: cycle, Wi-Fi, songs, books", "Gone: pet, coins, habits, reading");
    else sign.foot(g, y + 2 * sign.rowH, who, "Coins, items, habits too");
    drawKeys(g, "turn", "choose", "click", "ok", "A", "back");
  }
} freshScreen;

// ---------------------------------------------------------------- Attic > Tutorials (decision 136)
struct TutorialsScreen : Screen {
  static const int COUNT = 1 + TOUR_COUNT;   // the switch, then every tour
  int sel = 0;
  const char *why = nullptr;   // why a tour can't be given now, over the rows
  WoodSign sign{COUNT, 30, 0};
  TutorialsScreen() : Screen("Tutorials") {}
  int backdropDim() const override { return 90; }
  void enter() override { sel = 0; why = nullptr; sign.reset(); }
  bool animate(uint32_t now) override { return sign.animate(now, sel); }
  bool event(Ev e) override {
    if (e == EV_CW || e == EV_CCW) { sel = (sel + COUNT + (e == EV_CW ? 1 : -1)) % COUNT; why = nullptr; return true; }
    if (e != EV_CLICK) return false;
    if (!sel) { tourSetAuto(!tourAutoOn()); return true; }
    why = tourReplay(sel - 1);
    return true;
  }
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    int y = sign.begin(g, "Tutorials", "Take any tour again");
    sign.row(g, y, 0, sel == 0, false, "In new rooms", tourAutoOn() ? "On" : "Off");
    for (int i = 0; i < TOUR_COUNT; i++)
      sign.row(g, y += sign.rowH, i + 1, sel == i + 1, false, TOUR_NAMES[i], ">");
    sign.foot(g, y + sign.rowH, nullptr, nullptr);
    if (why) {
      g.fillRoundRect(20, 140, SCREEN_W - 40, 34, 6, INK);
      g.fillRoundRect(21, 141, SCREEN_W - 42, 32, 5, rgb565(255, 246, 226));
      textCentre(g, 153, 1, INK, why);
    }
    drawKeys(g, "turn", "move", "click", sel ? "take it" : "on / off", "A", "back");
  }
} tutorialsScreen;
Screen *scrTutorials = &tutorialsScreen;

// ---------------------------------------------------------------- Attic > Cycle (spec 12.2, 12.3, 13.1)
struct CycleSettingsScreen : Screen {
  enum { FERTILE, REMIND, HISTORY, COUNT };
  int sel = 0;
  bool editing = false;
  WoodSign sign{COUNT, 34, 40};
  CycleSettingsScreen() : Screen("Cycle settings") {}
  int backdropDim() const override { return 90; }
  void enter() override { sel = 0; editing = false; sign.reset(); }
  void leave() override { cycleCfgSave(); }
  bool animate(uint32_t now) override { return sign.animate(now, sel); }
  bool event(Ev e) override {
    CycleCfg &c = cycleCfg();
    if (editing) {
      if (e == EV_CW || e == EV_CCW) {   // Off, then 17:00 .. 23:00 in half hours
        int m = c.remindMin == 0xFFFF ? 16 * 60 + 30 : c.remindMin;
        m += e == EV_CW ? 30 : -30;
        c.remindMin = m < 17 * 60 ? 0xFFFF : m > 23 * 60 ? 23 * 60 : m;
        return true;
      }
      if (e == EV_CLICK || e == EV_A) { editing = false; cycleCfgSave(); return true; }
      return e == EV_B;
    }
    if (e == EV_CW || e == EV_CCW) { sel = (sel + COUNT + (e == EV_CW ? 1 : -1)) % COUNT; return true; }
    if (e == EV_CLICK) {
      if (sel == FERTILE) { c.fertility = !c.fertility; cycleCfgSave(); }
      else if (sel == REMIND) editing = true;
      else app_push(scrCkHistory);
      return true;
    }
    return false;
  }
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    const CycleCfg &c = cycleCfg();
    char v[16];
    if (c.remindMin == 0xFFFF) snprintf(v, sizeof v, "off");
    else snprintf(v, sizeof v, "%02d:%02d", c.remindMin / 60, c.remindMin % 60);
    int y = sign.begin(g, "Cycle", "Check-in and dashboard");
    sign.row(g, y, FERTILE, sel == FERTILE, false, "Fertility info", c.fertility ? "on" : "off");
    sign.row(g, y += sign.rowH, REMIND, sel == REMIND, editing, "Reminder", v);
    sign.row(g, y += sign.rowH, HISTORY, sel == HISTORY, false, "History", ">");
    sign.foot(g, y + sign.rowH, "Check-ins stay on", "this device");
    if (editing) drawKeys(g, "turn", "change", "click", "done");
    else drawKeys(g, "turn", "move", "click", "change", "A", "back");
  }
} cycleSettingsScreen;

// ---------------------------------------------------------------- Settings > Wi-Fi (spec 20.1, decision 94)
// Joining and syncing take a few seconds and block: each screen first draws "Joining..." and
// only then does the work, on its next animate.
static char wifiNote[48] = "";   // what the last join or sync said, under the Wi-Fi sign

static void wifiSyncNow() {
  bool clockSet = false;
  SyncResult r = netSync(app_now(), app_time_ok(), clockSet);
  if (clockSet) app_time_changed();
  snprintf(wifiNote, sizeof wifiNote, "%s", syncResultText(r));
}

// Typing a password with the knob (spec 8.3): B changes the set, click adds, A deletes, a long click joins.
struct WifiPassScreen : Screen {
  static const int SETS = 4;
  const char *const SET[SETS] = {"abcdefghijklmnopqrstuvwxyz", "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "0123456789 ",
                                 "!@#$%^&*()-_=+.,:;?/\\|'\"<>[]{}~`"};
  const char *const SET_NAME[SETS] = {"abc", "ABC", "123", "#@!"};
  char ssid[33] = "", buf[65] = "";
  int len = 0, set = 0, cur = 0;
  bool joining = false, drawn = false, failed = false;
  WifiPassScreen() : Screen("Wi-Fi password") {}
  bool zoomable() const override { return false; }
  void open(const char *s) { snprintf(ssid, sizeof ssid, "%s", s); }
  void enter() override { memset(buf, 0, sizeof buf); len = 0; set = 0; cur = 0; joining = drawn = failed = false; }
  int n() const { return (int)strlen(SET[set]); }
  bool event(Ev e) override {
    if (joining) return true;
    failed = false;
    if (e == EV_CW || e == EV_CCW) { cur = (cur + n() + (e == EV_CW ? 1 : -1)) % n(); return true; }
    if (e == EV_CLICK) { if (len < 64) buf[len++] = SET[set][cur]; return true; }
    if (e == EV_B) { set = (set + 1) % SETS; cur = 0; return true; }
    if (e == EV_A) { if (len) buf[--len] = 0; else app_pop(); return true; }
    if (e == EV_LONG_CLICK) { joining = true; drawn = false; return true; }
    return true;
  }
  bool animate(uint32_t) override {
    if (!joining || !drawn) return false;
    bool ok = netTryJoin(ssid, buf);
    joining = false;
    if (!ok) { failed = true; return true; }
    netSetWifi(ssid, buf);
    wifiSyncNow();   // straight away: the clock and the weather
    app_pop();       // the list
    app_pop();       // back to Settings > Wi-Fi
    return true;
  }
  void draw(Canvas &g) override {
    g.fillScreen(rgb565(52, 30, 22));
    textCentreOutlined(g, HUD_H + 16, 1, col::CREAM, INK, "Password for");
    textCentreOutlined(g, HUD_H + 32, 2, col::GOLD, INK, ssid);
    // the password so far (its end, when long), with the next character
    char shown[24];
    const int MAXC = 18;
    int from = len > MAXC - 1 ? len - (MAXC - 1) : 0;
    snprintf(shown, sizeof shown, "%s%s", from ? ".." : "", buf + from + (from ? 2 : 0));
    int y = HUD_H + 70;
    g.fillRoundRect(12, y, SCREEN_W - 24, 30, 6, rgb565(250, 236, 210));
    int x = 20;
    textAt(g, x, y + 11, 1, INK, shown);
    x += textW(shown, 1);
    if (len < 64) {
      char c[2] = {SET[set][cur], 0};
      if (c[0] == ' ') c[0] = '_';
      g.fillRect(x + 1, y + 22, textW(c, 1) + 2, 2, col::GOLD_DK);
      textAt(g, x + 2, y + 11, 1, col::GOLD_DK, c);
    }
    char cnt[24];
    snprintf(cnt, sizeof cnt, "%d character%s", len, len == 1 ? "" : "s");
    textCentreOutlined(g, y + 42, 1, col::CREAM, INK, cnt);
    // the set's tabs, then its wheel
    for (int s = 0; s < SETS; s++) {
      int tx = 22 + s * 50;
      bool on = s == set;
      g.fillRoundRect(tx, y + 60, 46, 20, 8, on ? col::GOLD : rgb565(120, 80, 50));
      textMid(g, tx + 23, y + 70, 1, on ? INK : col::CREAM, SET_NAME[s]);
    }
    int wy = y + 104;
    for (int k = -3; k <= 3; k++) {
      char c[2] = {SET[set][(cur + k + n() * 4) % n()], 0};
      if (c[0] == ' ') c[0] = '_';
      int sz = k == 0 ? 3 : 2;
      textMid(g, SCREEN_W / 2 + k * 30, wy, sz, k == 0 ? col::GOLD : rgb565(190, 150, 110), c);
    }
    if (joining) { textCentreOutlined(g, wy + 44, 1, col::WHITE, INK, "Joining..."); drawn = true; }
    else if (failed) textCentreOutlined(g, wy + 44, 1, rgb565(255, 140, 120), INK, "Couldn't join: check the password");
    else textCentreOutlined(g, wy + 44, 1, col::CREAM, INK, "Hold the knob down when it's all in");
    drawKeys(g, "click", "add", "B", "abc/123", "A", "delete", "hold", "join");
  }
} wifiPassScreen;

// The networks around, strongest first. Click one: an open one joins at once, the rest ask for the password.
struct WifiListScreen : Screen {
  static const int MAXN = 12;
  WifiAp aps[MAXN];
  int n = 0, sel = 0;
  bool scanning = false, drawn = false, joining = false;
  WoodSign sign{1, 30, 0};
  WifiListScreen() : Screen("Wi-Fi networks") {}
  int houseRoom() const override { return R_ATTIC; }
  int backdropDim() const override { return 90; }
  void enter() override { n = 0; sel = 0; scanning = true; drawn = false; joining = false; sign.reset(); }
  bool event(Ev e) override {
    if (scanning || joining) return true;
    int rows = n + 1;   // the last row looks again
    if (e == EV_CW || e == EV_CCW) { sel = (sel + rows + (e == EV_CW ? 1 : -1)) % rows; return true; }
    if (e == EV_CLICK) {
      if (sel == n) { scanning = true; drawn = false; }
      else if (aps[sel].open) { joining = true; drawn = false; }
      else { wifiPassScreen.open(aps[sel].ssid); app_push(&wifiPassScreen); }
      return true;
    }
    if (e == EV_A) { app_pop(); return true; }
    return false;
  }
  bool animate(uint32_t now) override {
    if ((scanning || joining) && drawn) {
      if (scanning) {
        n = hal_wifi_scan(aps, MAXN);
        hal_wifi_off();
        scanning = false;
        sel = 0;
        sign.rows = n + 1;
      } else {
        joining = false;
        if (netTryJoin(aps[sel].ssid, "")) {
          netSetWifi(aps[sel].ssid, "");
          wifiSyncNow();
          app_pop();
        } else snprintf(wifiNote, sizeof wifiNote, "Couldn't join %s", aps[sel].ssid);
      }
      return true;
    }
    return sign.animate(now, sel);
  }
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    int y = sign.begin(g, "Wi-Fi", scanning ? "Looking around..." : joining ? "Joining..." : "Pick yours");
    if (scanning || joining) { sign.foot(g, y, nullptr, nullptr); drawn = true; drawKeys(g, "A", "back"); return; }
    char v[8];
    for (int i = 0; i < n; i++, y += sign.rowH) {
      int bars = aps[i].rssi > -55 ? 4 : aps[i].rssi > -65 ? 3 : aps[i].rssi > -75 ? 2 : 1;
      snprintf(v, sizeof v, "%s%.*s", aps[i].open ? "open " : "", bars, "||||");
      sign.row(g, y, i, sel == i, false, aps[i].ssid, v);
    }
    sign.row(g, y, n, sel == n, false, n ? "Look again" : "None found: look again", ">");
    sign.foot(g, y + sign.rowH, nullptr, nullptr);   // more board, off the bottom
    drawKeys(g, "turn", "move", "click", sel == n ? "look" : "pick", "A", "back");
  }
} wifiListScreen;

// ---------------------------------------------------------------- Settings > Wi-Fi > Music sync (spec 20.4)
// Off until Ber turns it on. Check asks the server what a sync would do and changes nothing.
struct MusicSyncScreen : Screen {
  enum { NIGHTLY, BATTERY, CHECK, SYNC, COUNT };
  int sel = 0;
  int running = 0;          // 0, or CHECK / SYNC once "..." is on the screen
  bool drawn = false;
  char busy[48] = "";       // the progress line while it runs
  WoodSign sign{COUNT, 34, 62};
  MusicSyncScreen() : Screen("Music sync") {}
  int houseRoom() const override { return R_ATTIC; }
  int backdropDim() const override { return 90; }
  void enter() override { sel = 0; running = 0; sign.reset(); }
  static MusicSyncScreen *self;
  static bool progress(const char *what, uint64_t done, uint64_t total) {   // the screen, every half second
    static uint32_t lastAt = 0;
    if (hal_millis() - lastAt > 500) {
      lastAt = hal_millis();
      if (total > 100000) snprintf(self->busy, sizeof self->busy, "%s: %u of %u MB", what, (unsigned)(done >> 20), (unsigned)(total >> 20));
      else if (total) snprintf(self->busy, sizeof self->busy, "%s: %u of %u", what, (unsigned)done, (unsigned)total);
      else snprintf(self->busy, sizeof self->busy, "%s...", what);
      Canvas &g = hal_canvas();
      self->draw(g);
      hal_present();
    }
    return !(hal_buttons() & BTN_A);   // hold A to stop
  }
  bool event(Ev e) override {
    if (running) return true;
    if (e == EV_CW || e == EV_CCW) { sel = (sel + COUNT + (e == EV_CW ? 1 : -1)) % COUNT; return true; }
    if (e == EV_CLICK) {
      if (sel == NIGHTLY) musicSyncSetNightly(!musicSyncCfg().nightly);
      else if (sel == BATTERY) { static const int B[4] = {30, 50, 70, 90}; int k = 0; while (k < 4 && B[k] <= musicSyncCfg().minBattery) k++; musicSyncSetMinBattery(B[k % 4]); }
      else if (netHasWifi() && !playerActive()) { running = sel; drawn = false; snprintf(busy, sizeof busy, "Joining Wi-Fi..."); }
      return true;
    }
    if (e == EV_A) { app_pop(); return true; }
    return false;
  }
  bool animate(uint32_t now) override {
    if (running && drawn) {
      self = this;
      musicSyncRun(running == CHECK, app_now(), progress);
      running = 0;
      return true;
    }
    return sign.animate(now, sel);
  }
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    const MusicSyncCfg &c = musicSyncCfg();
    int y = sign.begin(g, "Music sync", "From the music server");
    const int R = sign.rowH;
    char b[12];
    snprintf(b, sizeof b, "%d%%", c.minBattery);
    bool can = netHasWifi() && !running;
    sign.row(g, y, NIGHTLY, sel == NIGHTLY, false, "Each night", c.nightly ? "on" : "off");
    sign.row(g, y += R, BATTERY, sel == BATTERY, false, "Battery at least", b);
    sign.row(g, y += R, CHECK, sel == CHECK, false, "Check now", running == CHECK ? "..." : ">", -1, !can);
    sign.row(g, y += R, SYNC, sel == SYNC, false, "Sync now", running == SYNC ? "..." : ">", -1, !can);
    char l1[48], l2[48];
    const MusicSyncReport &r = musicSyncLast();
    l2[0] = 0;
    if (running) { snprintf(l1, sizeof l1, "%s", busy); snprintf(l2, sizeof l2, "Hold A to stop"); drawn = true; }
    else if (!netHasWifi()) snprintf(l1, sizeof l1, "Pick a Wi-Fi network first");
    else if (playerActive()) snprintf(l1, sizeof l1, "Not while music plays");
    else {
      snprintf(l1, sizeof l1, "%s", musicSyncResultText(r.result));
      if (r.result == MS_CHECKED)
        snprintf(l2, sizeof l2, "%d new (%u MB), %d gone", (int)r.toGet, (unsigned)(r.bytesToGet >> 20), (int)r.toDelete);
      else if (r.result == MS_DONE || r.result == MS_PARTLY || r.result == MS_STOPPED)
        snprintf(l2, sizeof l2, "+%d songs, -%d%s", (int)r.got, (int)r.deleted, r.failed ? ", some missed" : "");
      else if (r.result == MS_NEVER) snprintf(l2, sizeof l2, "%s", c.url + (strncmp(c.url, "http://", 7) ? 0 : 7));
    }
    sign.foot(g, y + R, l1, l2[0] ? l2 : nullptr);
    if (running) drawKeys(g, "A", "hold: stop");
    else drawKeys(g, "turn", "move", "click", "pick", "A", "back");
  }
} musicSyncScreen;
MusicSyncScreen *MusicSyncScreen::self = nullptr;
Screen *scrMusicSync = &musicSyncScreen;

struct WifiScreen : Screen {
  enum { NETWORK, SYNC, MUSIC, FORGET, COUNT };
  int sel = 0;
  bool syncing = false, drawn = false;
  WoodSign sign{COUNT, 34, 62};
  WifiScreen() : Screen("Wi-Fi") {}
  int houseRoom() const override { return R_ATTIC; }
  int backdropDim() const override { return 90; }
  void enter() override { sel = 0; syncing = false; wifiNote[0] = 0; sign.reset(); }
  bool event(Ev e) override {
    if (syncing) return true;
    if (e == EV_CW || e == EV_CCW) { sel = (sel + COUNT + (e == EV_CW ? 1 : -1)) % COUNT; return true; }
    if (e == EV_CLICK) {
      if (sel == NETWORK) { wifiNote[0] = 0; app_push(&wifiListScreen); }
      else if (sel == SYNC) {
        if (netHasWifi()) { syncing = true; drawn = false; }
        else snprintf(wifiNote, sizeof wifiNote, "Pick a network first");
      } else if (sel == MUSIC) app_push(&musicSyncScreen);
      else if (sel == FORGET && netHasWifi()) { netForget(); snprintf(wifiNote, sizeof wifiNote, "Forgotten"); }
      return true;
    }
    if (e == EV_A) { app_pop(); return true; }
    return false;
  }
  bool animate(uint32_t now) override {
    if (syncing && drawn) { wifiSyncNow(); syncing = false; return true; }
    return sign.animate(now, sel);
  }
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    int y = sign.begin(g, "Wi-Fi", "Clock and weather");
    const int R = sign.rowH;
    sign.row(g, y, NETWORK, sel == NETWORK, false, "Network", netHasWifi() ? netSsid() : "none >");
    sign.row(g, y += R, SYNC, sel == SYNC, false, "Sync now", syncing ? "..." : ">", -1, !netHasWifi());
    sign.row(g, y += R, MUSIC, sel == MUSIC, false, "Music sync", musicSyncCfg().nightly ? "on >" : "off >");
    sign.row(g, y += R, FORGET, sel == FORGET, false, "Forget network", nullptr, -1, !netHasWifi());
    // what it knows: the last sync, where, and the weather
    const NetState &ns = netState();
    char l1[48], l2[48];
    if (syncing) { snprintf(l1, sizeof l1, "Syncing..."); l2[0] = 0; drawn = true; }
    else {
      if (wifiNote[0]) snprintf(l1, sizeof l1, "%s", wifiNote);
      else if (ns.lastSync) {
        DateTime t = dtFromSecs(ns.lastSync);
        char hm[12];
        dtFormatTime(t, settings.clock24, hm, sizeof hm);
        snprintf(l1, sizeof l1, "Synced %s %d, %s", monthName(t.mo), t.d, hm);
      } else snprintf(l1, sizeof l1, netHasWifi() ? "Not synced yet" : "Wi-Fi stays off except to sync");
      WeatherKind wk = netWeather(app_now(), app_time_ok());
      if (wk != WX_NONE)
        snprintf(l2, sizeof l2, "%s: %s, %d F", ns.city[0] ? ns.city : "Here", weatherName(wk),
                 (ns.tempF10 + (ns.tempF10 < 0 ? -5 : 5)) / 10);
      else snprintf(l2, sizeof l2, "%s", ns.haveLocation ? ns.city : "");
    }
    sign.foot(g, y + R, l1, l2[0] ? l2 : nullptr);
    if (syncing) drawKeys(g, "A", "wait");
    else drawKeys(g, "turn", "move", "click", "pick", "A", "back");
  }
} wifiScreen;

// ---------------------------------------------------------------- Library > Music (spec 20.3, decision 96)
static void fmtTime(char *out, int cap, uint32_t secs) { snprintf(out, cap, "%lu:%02lu", (unsigned long)(secs / 60), (unsigned long)(secs % 60)); }

// Turning fast through a long list: each click goes further while they come quickly.
struct FastTurn {
  uint32_t last = 0;
  int run = 0;
  int step(Ev e) {
    uint32_t t = hal_millis();
    run = t - last < 90 ? run + 1 : 0;
    last = t;
    int s = run < 6 ? 1 : run < 14 ? 4 : 12;
    return e == EV_CW ? s : -s;
  }
};

static void drawNote(Canvas &g, int cx, int cy, int s, uint16_t c) {   // a quaver, s = 1 small .. 2 big
  g.fillCircle(cx - 2 * s, cy + 4 * s, 2 * s + 1, c);
  g.fillRect(cx, cy - 6 * s, s + 1, 10 * s, c);
  g.fillTriangle(cx + s, cy - 6 * s, cx + 5 * s, cy - 2 * s, cx + s, cy - 2 * s, c);
}


// ---- The jukebox (decisions 99-100): the music is one tall jukebox, after the one in the Library den,
// and the screen is a camera on it. Up top, the pink and yellow neon arch (the song's name in its amber
// sunburst) over a glass window with a turntable: the record turns with the album art on its label,
// and the needle creeps toward the middle as the song goes on; a new song slides the old record out
// and the next one in. Further down, behind a second window, two columns of title cards to pick from,
// and an amber readout under them. Holding the knob slides the camera between the two.
// Bubbles rise up the side tubes while music plays. The frame is drawn once into a buffer and laid
// over what's behind its windows, so things scrolling past a window's edge are hidden by the frame.
namespace jb {
const int TOP = HUD_H, VIEW = HINT_Y - HUD_H;                     // the screen shows VIEW rows of it
const int PAN = 240, FH = VIEW + PAN;                             // the camera's travel; the whole height
const int CX = SCREEN_W / 2, CY = 74, RX = 118, RY = 74;          // the arch
const int GX0 = 36, GX1 = SCREEN_W - 36, GY0 = CY + 8, GY1 = 258; // the glass with the turntable
const int DIV = 263, DIVH = 18;                                   // the chrome band between the windows
const int SX0 = 36, SX1 = SCREEN_W - 36, SY0 = 286, SY1 = 474;    // the window with the cards
const int RO0 = 479, RO1 = 497;                                   // the readout under it
const uint16_t KEY = 0xF81F;                                      // see-through in the frame
static uint16_t *frame = nullptr;
// How far in from the tube's outer edge (x, y) is, in pixels; below 0 outside the jukebox.
static float depth(int x, int y) {
  if (y >= CY) return x < CX ? x - (CX - RX) : (CX + RX) - x;
  float dx = x - CX, dy = y - CY;
  if (dx * dx / (RX * RX) + dy * dy / (RY * RY) > 1) return -1;
  float lo = 0, hi = RY;
  for (int i = 0; i < 12; i++) {
    float m = (lo + hi) / 2, a = RX - m, b = RY - m;
    if (b > 0 && dx * dx / (a * a) + dy * dy / (b * b) <= 1) lo = m; else hi = m;
  }
  return lo;
}
static uint16_t tube(int d) {   // across the two tubes: ink, pink, ink, yellow, ink
  static const uint8_t C[27][3] = {
      {0, 0, 0}, {0, 0, 0}, {190, 30, 100}, {190, 30, 100}, {240, 80, 155}, {240, 80, 155}, {255, 190, 225},
      {255, 235, 245}, {250, 120, 180}, {250, 110, 175}, {240, 80, 155}, {200, 40, 110}, {190, 30, 100},
      {0, 0, 0}, {0, 0, 0}, {215, 150, 40}, {240, 190, 70}, {255, 225, 110}, {255, 250, 215}, {255, 240, 160},
      {255, 215, 90}, {245, 195, 70}, {225, 160, 45}, {210, 140, 35}, {200, 130, 30}, {0, 0, 0}, {0, 0, 0}};
  if (d < 0) d = 0;
  if (d > 26) d = 26;
  return rgb565(C[d][0], C[d][1], C[d][2]);
}
static uint16_t chrome(int y) {
  static const uint8_t C[5][3] = {{20, 16, 30}, {240, 240, 252}, {205, 200, 228}, {155, 150, 185}, {110, 104, 140}};
  int k = ((y % 5) + 5) % 5;
  return rgb565(C[k][0], C[k][1], C[k][2]);
}
// How far outside the rectangle (x, y) is (0 inside), counting the larger of the two directions.
static int outside(int x, int y, int x0, int y0, int x1, int y1) {
  int ox = x < x0 ? x0 - x : x >= x1 ? x - x1 + 1 : 0, oy = y < y0 ? y0 - y : y >= y1 ? y - y1 + 1 : 0;
  return ox > oy ? ox : oy;
}
static void build() {
  frame = (uint16_t *)hal_big_alloc(SCREEN_W * FH * 2);
  if (!frame) return;
  const uint16_t BODY = rgb565(92, 28, 52), BODY_DK = rgb565(70, 20, 40);
  for (int y = 0; y < FH; y++)
    for (int x = 0; x < SCREEN_W; x++) {
      float df = depth(x, y);
      int d = (int)df;
      uint16_t c;
      bool band = (y >= CY - 3 && y < CY + 12) || (y >= DIV && y < DIV + DIVH) || y >= FH - 13;
      if (df < 0) c = KEY;
      else if (d <= 26) c = band ? (d < 2 ? INK : chrome(y)) : tube(d);
      else if (outside(x, y, GX0, GY0, GX1, GY1) == 0 || outside(x, y, SX0, SY0, SX1, SY1) == 0) c = KEY;   // the windows
      else {
        int o = y < (GY1 + SY0) / 2 ? outside(x, y, GX0, GY0, GX1, GY1) : outside(x, y, SX0, SY0, SX1, SY1);
        int r = outside(x, y, SX0, RO0, SX1, RO1);
        if (o >= 1 && o <= 4) c = o == 4 ? INK : chrome(o == 1 ? 3 : o == 2 ? 1 : 2);   // a window's chrome rim
        else if (r == 0) c = rgb565(28, 16, 22);                                          // the readout's dark face
        else if (r <= 2) c = r == 2 ? INK : chrome(3);
        else if (y >= DIV && y < DIV + DIVH) c = chrome(y);                               // the band across
        else if (y < GY0) {   // the sunburst over the glass
          float a = atan2f((float)(y - GY0), (float)(x - CX));
          int k = (int)((a + 3.1416f) * 14 / 3.1416f);
          c = k & 1 ? rgb565(255, 196, 80) : rgb565(250, 160, 60);
          if (df < 30) c = rgb565(200, 110, 40);
        } else c = (x * 7 + y / 3) % 23 == 0 ? BODY_DK : BODY;
      }
      frame[y * SCREEN_W + x] = c;
    }
}
// A window's dark glass, with a few slanting glints (frame rows y0..y1, camera at cam).
static void glass(Canvas &g, int cam, int x0, int y0, int x1, int y1) {
  uint16_t *fb = g.getFramebuffer();
  const uint16_t DARK = rgb565(22, 22, 38), GLINT = rgb565(34, 36, 58);
  for (int fy = y0; fy < y1; fy++) {
    int sy = TOP + fy - cam;
    if (sy < TOP || sy >= HINT_Y) continue;
    for (int x = x0; x < x1; x++) fb[sy * SCREEN_W + x] = ((x + fy) % 70) < 7 || ((x + fy) % 70) == 10 ? GLINT : DARK;
  }
}
// The frame over everything (the rows the camera sees), and the bubbles in the tubes.
static void over(Canvas &g, int cam) {
  if (!frame) build();
  uint16_t *fb = g.getFramebuffer();
  if (frame)
    for (int y = 0; y < VIEW; y++) {
      const uint16_t *src = frame + (y + cam) * SCREEN_W;
      uint16_t *dst = fb + (TOP + y) * SCREEN_W;
      for (int x = 0; x < SCREEN_W; x++) if (src[x] != KEY) dst[x] = src[x];
    }
  if (playerPlaying()) {   // bubbles rise in the four tubes
    uint32_t t = hal_millis();
    const int y0 = CY + 12, run = FH - 13 - y0 - 6;
    for (int k = 0; k < 4; k++) {
      int d = k % 2 ? 19 : 8, x = k < 2 ? CX - RX + d : CX + RX - d;
      for (int b = 0; b < 6; b++) {
        int fy = FH - 16 - (int)((t / 28 + b * run / 6 + k * 23) % run);
        if ((fy >= DIV - 1 && fy < DIV + DIVH + 2)) continue;   // behind the chrome band
        int sy = TOP + fy - cam;
        if (sy < TOP + 2 || sy >= HINT_Y - 2) continue;
        g.fillCircle(x, sy, 2, k % 2 ? rgb565(255, 255, 230) : rgb565(255, 225, 245));
        g.drawPixel(x - 1, sy - 1, col::WHITE);
      }
    }
  }
}
}  // namespace jb

// The search's letter wheel (a space shows as _)
static const char JB_WHEEL[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789'&-.!";
struct JukeboxScreen : Screen {
  const char *music() const override { return ""; }   // none: the jukebox plays only what's picked
  enum Level : uint8_t { L_MAIN, L_LISTS, L_ARTISTS, L_ALBUMS, L_SONGS, L_SEARCH, L_QUEUE, L_COUNT };
  enum MainItem : uint8_t { M_LISTS, M_ARTISTS, M_ALBUMS, M_SONGS, M_SEARCH, M_QUEUE, M_EXIT, M_COUNT };
  // The pop-up (decision 104): a little card of choices over the jukebox
  enum Act : uint8_t { X_PLAY_NOW, X_PLAY_NEXT, X_ADD, X_PLAY, X_SHUFFLE, X_JUMP, X_UP, X_DOWN, X_REMOVE,
                       X_SHUFFLE_TOGGLE, X_REPEAT, X_SEE_QUEUE, X_GO_ARTIST, X_GO_ALBUM, X_CANCEL };
  bool menuOn = false;
  bool leaving = false;   // "Back to the Library?" is up
  int outSteps = 0;       // hold + turn back: clicks so far
  uint8_t mAct[8];
  int mN = 0, mSel = 0, mCard = 0;   // mCard: the card it's for
  char mTitle[48] = "";
  char toast[40] = "";               // "Added to the queue", in the readout for a moment
  uint32_t toastAt = 0;
  Level level = L_MAIN;
  Level songsFrom = L_MAIN;      // where the open songs were opened from (A goes back there)
  Level songsOf = L_MAIN;        // what they are: a playlist (L_LISTS / L_MAIN for All songs), an artist, an album
  int sel = 0, list = 0, allList = -1;
  int selAt[L_COUNT] = {};       // where each level was left
  char songsName[40] = "";
  bool have = false;
  FastTurn fast;
  // the camera: 0 = the turntable, PAN = the cards
  float cam = 0, camTo = 0;
  float scroll = 0;              // the cards' scroll, in pixels
  uint32_t lastT = 0;
  // the record: its art, the one before (sliding out), and the slide
  uint16_t *art = nullptr, *oldArt = nullptr;
  bool haveArt = false, haveOld = false;
  char artFor[24] = "";
  uint32_t slideAt = 0;          // when a record change began (0: none)
  float spin = 0;                // the label's turn, in radians
  uint32_t volShownAt = 0;
  // hold A + turn: a jump to the next letter, shown big for a moment
  uint32_t letterAt = 0;
  char letter = 0;
  // search: the letters typed, the wheel, and what they found
  char query[20] = "";
  int wheel = 0;
  bool typing = true;            // the wheel has the knob (false: the results do)
  MusicHit *hits = nullptr;
  int nHits = 0;
  char plate[48];
  static const int CARD_H = 34, CARD_W = 82, COLS = 2, SLIDE_MS = 900, MAX_HITS = 150, LETTER_MS = 800;

  JukeboxScreen() : Screen("Music") {}
  int houseRoom() const override { return R_LIBRARY; }
  int backdropDim() const override { return 120; }
  bool zoomable() const override { return false; }
  bool richButtons() const override { return true; }   // A on release, hold A + turn, hold B (decision 103)
  bool picking() const { return camTo > 0; }
  int tourState() override { return !have ? 4 : cam != camTo ? -1 : leaving ? 5 : menuOn ? 3 : picking() ? 0 : playerActive() ? 1 : 2; }
  int tourSel() override { return level; }
  void tourDo(int what) override {
    if (what < 0) return;
    menuOn = leaving = false;
    slideTo(true);
    go(L_MAIN, what == 1 && musicPlaylistCount() <= (allList >= 0 ? 1 : 0) ? M_SONGS : M_LISTS);
  }

  int count() const {
    switch (level) {
      case L_MAIN: return M_COUNT;
      case L_LISTS: return musicPlaylistCount() - (allList >= 0 ? 1 : 0);
      case L_ARTISTS: return musicArtistCount();
      case L_ALBUMS: return musicAlbumCount();
      case L_SONGS: return musicSongCount() + 2;   // Play all, Shuffle, then the songs
      case L_QUEUE: return playerActive() ? 1 + playerUpCount() + playerLaterCount() : 0;   // now, Up next, Later
      default: return nHits;
    }
  }
  int rowOff() const { return level == L_SEARCH ? 1 : 0; }   // search: the letter wheel is the first row
  void go(Level l, int s) {   // the place remembered may be past the end now: a sync can shorten a list
    level = l;
    sel = s < count() ? s : 0;
    letterAt = 0;
    scroll = target();
  }
  void enter() override {
    if (!musicPlaylistCount()) app_make_room(1600 * 1024);   // the song index is the biggest piece
    musicHold(true);
    have = musicLoad();
    allList = -1;
    for (int i = 0; i < musicPlaylistCount(); i++) if (!strcmp(musicPlaylist(i).slug, "*all")) allList = i;
    level = L_MAIN;
    sel = 0;
    scroll = 0;
    if (have && !playerActive()) playerResume();   // the last song again, from the same list (decision 112)
    cam = camTo = playerActive() ? 0 : jb::PAN;   // playing: the record; otherwise the cards
    lastT = 0;
    volShownAt = letterAt = 0;
    query[0] = 0;   // a fresh search each visit
    wheel = 0;
    nHits = 0;
    menuOn = leaving = false;
    outSteps = 0;
    toastAt = 0;
    if (int news = musicSyncTakeNews()) {   // the nightly sync brought songs: say so (spec 20.4)
      char t[40];
      snprintf(t, sizeof t, "+%d new song%s", news, news == 1 ? "" : "s");
      say(t);
      toastAt = (hal_millis() + 2500) | 1;   // shown a little longer than the usual
    }
  }
  // The music plays only in here (decision 102): leaving the jukebox stops it, so it can't be
  // forgotten and run the battery down. The screen going dark doesn't leave it.
  void leave() override { if (!settings.jukeAll) playerStop(); musicHold(false); }   // Jukebox everywhere: it plays on (decision 114)
  void slideTo(bool down) { camTo = down ? jb::PAN : 0; }
  int listAt(int i) const { return allList >= 0 && i >= allList ? i + 1 : i; }   // the Playlists level skips "All songs"
  void runSearch() {
    if (!hits) hits = (MusicHit *)hal_big_alloc(sizeof(MusicHit) * MAX_HITS);
    nHits = hits && query[0] ? musicSearch(query, hits, MAX_HITS) : 0;
    if (sel >= nHits) sel = 0;
  }
  void openSongs(Level of, int idx) {   // a playlist's, an artist's or an album's songs
    selAt[level] = sel;
    songsFrom = level;
    songsOf = of;
    if (of == L_ARTISTS) { musicOpenArtist(idx); snprintf(songsName, sizeof songsName, "%s", musicArtistName(idx)); }
    else if (of == L_ALBUMS) { musicOpenAlbum(idx); snprintf(songsName, sizeof songsName, "%s", musicAlbumName(idx)); }
    else { list = idx; musicOpen(idx); snprintf(songsName, sizeof songsName, "%s", musicPlaylist(idx).name); }
    go(L_SONGS, 0);
  }
  void open() {   // a click on a card
    switch (level) {
      case L_MAIN:
        selAt[L_MAIN] = sel;
        if (sel == M_LISTS) go(L_LISTS, selAt[L_LISTS]);
        else if (sel == M_ARTISTS) go(L_ARTISTS, selAt[L_ARTISTS]);
        else if (sel == M_ALBUMS) go(L_ALBUMS, selAt[L_ALBUMS]);
        else if (sel == M_SONGS && allList >= 0) openSongs(L_MAIN, allList);
        else if (sel == M_SEARCH) { typing = true; level = L_SEARCH; runSearch(); go(L_SEARCH, 0); }
        else if (sel == M_QUEUE) go(L_QUEUE, 0);
        else if (sel == M_EXIT) app_pop();
        return;
      case L_LISTS: openSongs(L_LISTS, listAt(sel)); return;
      case L_ARTISTS: openSongs(L_ARTISTS, sel); return;
      case L_ALBUMS: openSongs(L_ALBUMS, sel); return;
      case L_QUEUE:
        if (sel == 0) slideTo(false);   // what's playing: up to the record
        else menuFor(sel);
        return;
      case L_SEARCH: {
        const MusicHit h = hits[sel];
        if (h.kind == HIT_SONG) {   // the songs found, from this one (playing already: ask how)
          if (playerActive()) menuFor(sel); else { playerStartBrowse(h.idx, false); slideTo(false); }
          return;
        }
        openSongs(h.kind == HIT_ARTIST ? L_ARTISTS : h.kind == HIT_ALBUM ? L_ALBUMS : L_LISTS, h.idx);
        return;
      }
      default:
        if (sel >= 2 && playerActive()) { menuFor(sel); return; }   // a song, with music on: now, next or later?
        if (sel == 0) playerStartBrowse(0, false);
        else if (sel == 1) playerStartBrowse(-1, true);
        else playerStartBrowse(sel - 2, false);
        slideTo(false);   // something specific was picked: up to the record
    }
  }
  void back() {
    if (level == L_SONGS) {
      if (songsFrom == L_SEARCH) { typing = false; level = L_SEARCH; runSearch(); }   // the songs found are browsed again
      go(songsFrom, selAt[songsFrom]);
    } else if (level != L_MAIN) go(L_MAIN, selAt[L_MAIN]);
    else leaving = true;   // the top of the cards: out to the Library?
  }
  // ---- the pop-up
  bool songCard(int i) const {
    return (level == L_SONGS && i >= 2) || (level == L_SEARCH && i < nHits && hits[i].kind == HIT_SONG);
  }
  void menuOpen(const char *title) { snprintf(mTitle, sizeof mTitle, "%s", title); mSel = 0; menuOn = true; letterAt = 0; }
  void menuFor(int i) {   // a card's choices
    char l1[64], l2[64];
    bool lit;
    mN = 0;
    mCard = i;
    bool on = playerActive();
    if (level == L_QUEUE) {
      if (i == 0) return;
      mAct[mN++] = X_JUMP; mAct[mN++] = X_UP; mAct[mN++] = X_DOWN; mAct[mN++] = X_REMOVE;
    } else if (songCard(i)) {
      mAct[mN++] = X_PLAY_NOW;
      if (on) { mAct[mN++] = X_PLAY_NEXT; mAct[mN++] = X_ADD; }
    } else if (level == L_LISTS || level == L_ARTISTS || level == L_ALBUMS || level == L_SEARCH || level == L_SONGS) {
      mAct[mN++] = X_PLAY;
      mAct[mN++] = X_SHUFFLE;
      if (on) { mAct[mN++] = X_PLAY_NEXT; mAct[mN++] = X_ADD; }
    } else return;
    mAct[mN++] = X_CANCEL;
    cardText(i, l1, sizeof l1, l2, sizeof l2, lit);
    if (level == L_SONGS && i < 2) snprintf(l1, sizeof l1, "%s", songsName);   // Play all / Shuffle: the whole list
    menuOpen(l1);
  }
  void recordMenu() {   // hold B on the record
    mN = 0;
    mCard = -1;
    mAct[mN++] = X_SHUFFLE_TOGGLE;
    mAct[mN++] = X_REPEAT;
    mAct[mN++] = X_SEE_QUEUE;
    const Song *s = playerSong();
    if (s && musicArtistOf(s->id) >= 0) mAct[mN++] = X_GO_ARTIST;
    if (s && musicAlbumOf(s->id) >= 0) mAct[mN++] = X_GO_ALBUM;
    mAct[mN++] = X_CANCEL;
    menuOpen("Playing");
  }
  void label(uint8_t a, char *t, int n) const {
    static const char *const R[3] = {"all", "one song", "off"};
    switch (a) {
      case X_PLAY_NOW: snprintf(t, n, "Play now"); break;
      case X_PLAY_NEXT: snprintf(t, n, "Play next"); break;
      case X_ADD: snprintf(t, n, "Add to the queue"); break;
      case X_PLAY: snprintf(t, n, "Play"); break;
      case X_SHUFFLE: snprintf(t, n, "Shuffle"); break;
      case X_JUMP: snprintf(t, n, "Play now"); break;
      case X_UP: snprintf(t, n, "Move up"); break;
      case X_DOWN: snprintf(t, n, "Move down"); break;
      case X_REMOVE: snprintf(t, n, "Take it out"); break;
      case X_SHUFFLE_TOGGLE: snprintf(t, n, "Shuffle: %s", playerShuffle() ? "on" : "off"); break;
      case X_REPEAT: snprintf(t, n, "Repeat: %s", R[playerRepeat() % 3]); break;
      case X_SEE_QUEUE: snprintf(t, n, "The queue (%d next)", playerUpCount()); break;
      case X_GO_ARTIST: snprintf(t, n, "Go to the artist"); break;
      case X_GO_ALBUM: snprintf(t, n, "Go to the album"); break;
      default: snprintf(t, n, "Cancel"); break;
    }
  }
  void say(const char *t) { snprintf(toast, sizeof toast, "%s", t); toastAt = hal_millis() | 1; }
  // The songs a card stands for, as the browsed list's from..from+n (a group is read into it)
  bool loadCard(int i, int &from, int &n) {
    from = 0;
    if (level == L_SONGS) { if (i >= 2) { from = i - 2; n = 1; } else n = musicSongCount(); return n > 0; }
    if (level == L_SEARCH) {
      const MusicHit h = hits[i];
      if (h.kind == HIT_SONG) { from = h.idx; n = 1; return true; }
      n = h.kind == HIT_ARTIST ? musicOpenArtist(h.idx) : h.kind == HIT_ALBUM ? musicOpenAlbum(h.idx) : musicOpen(h.idx);
      return n > 0;
    }
    n = level == L_LISTS ? musicOpen(listAt(i)) : level == L_ARTISTS ? musicOpenArtist(i) : level == L_ALBUMS ? musicOpenAlbum(i) : 0;
    return n > 0;
  }
  void menuDo(uint8_t a) {
    menuOn = false;
    int i = mCard, from, n;
    switch (a) {
      case X_SHUFFLE_TOGGLE: playerSetShuffle(!playerShuffle()); menuOn = true; return;   // stays open: see it change
      case X_REPEAT: playerSetRepeat((playerRepeat() + 1) % 3); menuOn = true; return;
      case X_SEE_QUEUE: selAt[L_MAIN] = M_QUEUE; go(L_QUEUE, 0); slideTo(true); return;
      case X_GO_ARTIST: case X_GO_ALBUM: {   // its songs, down in the cards; A goes back to that list, there
        const Song *s = playerSong();
        int g = !s ? -1 : a == X_GO_ARTIST ? musicArtistOf(s->id) : musicAlbumOf(s->id);
        if (g < 0) return;
        selAt[L_MAIN] = a == X_GO_ARTIST ? M_ARTISTS : M_ALBUMS;
        level = a == X_GO_ARTIST ? L_ARTISTS : L_ALBUMS;
        sel = g;
        openSongs(level, g);
        slideTo(true);
        return;
      }
      case X_JUMP: playerQueueJump(i - 1); go(L_QUEUE, 0); slideTo(false); return;
      case X_UP: case X_DOWN:
        if (playerQueueMove(i - 1, a == X_UP ? -1 : 1)) sel = i + (a == X_UP ? -1 : 1);
        return;
      case X_REMOVE: playerQueueRemove(i - 1); if (sel >= count()) sel = count() - 1; return;
      case X_CANCEL: return;
      default: break;
    }
    if (!loadCard(i, from, n)) return;
    if (a == X_PLAY_NOW || a == X_PLAY) { playerStartBrowse(from, false); slideTo(false); }
    else if (a == X_SHUFFLE) { playerStartBrowse(n == 1 ? from : -1, true); slideTo(false); }
    else {
      int k = playerQueueBrowse(from, n, a == X_PLAY_NEXT);
      char t[40];
      if (!k) snprintf(t, sizeof t, "The queue is full");
      else if (a == X_PLAY_NEXT) snprintf(t, sizeof t, k == 1 ? "Playing next" : "%d songs next", k);
      else snprintf(t, sizeof t, k == 1 ? "Added to the queue" : "%d songs added", k);
      say(t);
    }
    if (level == L_SEARCH) runSearch();   // a group was read over the songs found: find them again
  }
  bool menuEvent(Ev e) {
    if (e == EV_CW || e == EV_CCW) { mSel = (mSel + (e == EV_CW ? 1 : -1) + mN) % mN; return true; }
    if (e == EV_CLICK) { menuDo(mAct[mSel]); return true; }
    if (e == EV_A || e == EV_B || e == EV_A_LONG || e == EV_B_LONG || e == EV_LONG_CLICK) { menuOn = false; return true; }
    return true;
  }
  void drawMenu(Canvas &g) {
    char t[48];
    int w = 176, rowH = 18, h = 30 + mN * rowH, x = (SCREEN_W - w) / 2, y = jb::TOP + (tourBottom(jb::TOP + jb::VIEW) - jb::TOP - h) / 2;
    g.fillRoundRect(x - 2, y - 2, w + 4, h + 4, 7, INK);
    g.fillRoundRect(x, y, w, h, 6, rgb565(255, 246, 226));
    g.fillRect(x + 4, y + 3, w - 8, 3, rgb565(240, 90, 150));
    g.fillRect(x + 4, y + h - 6, w - 8, 3, rgb565(240, 90, 150));
    g.fillRect(x + 3, y + 7, 4, h - 14, rgb565(190, 30, 50));
    textBox(g, x + 12, y + 10, w - 20, 1, rgb565(150, 40, 70), mTitle, true);
    for (int k = 0; k < mN; k++) {
      int ry = y + 24 + k * rowH;
      if (k == mSel) {
        g.fillRoundRect(x + 9, ry - 2, w - 16, rowH - 2, 4, INK);
        g.fillRoundRect(x + 10, ry - 1, w - 18, rowH - 4, 3, rgb565(255, 210, 80));
      }
      label(mAct[k], t, sizeof t);
      textBox(g, x + 16, ry + 3, w - 26, 1, INK, t, k == mSel);
    }
  }
  // The letter a card is filed under ("The" skipped), for hold A + turn; 0 = none, '#' = not a letter.
  char keyOf(int i) const {
    const char *t;
    switch (level) {
      case L_LISTS: t = musicPlaylist(listAt(i)).name; break;
      case L_ARTISTS: t = musicArtistName(i); break;
      case L_ALBUMS: t = musicAlbumName(i); break;
      case L_SONGS:
        if (i < 2) return 0;
        t = songsOf == L_MAIN ? musicSong(i - 2).artist : songsOf == L_ARTISTS ? musicSongAlbum(i - 2) : musicSong(i - 2).title;
        break;
      default: return 0;
    }
    if (!strncasecmp(t, "the ", 4) && t[4]) t += 4;
    char ch = (char)toupper((unsigned char)*t);
    return ch >= 'A' && ch <= 'Z' ? ch : '#';
  }
  void jump(int dir) {   // to the first card of the next (or this, or the last) letter
    int n = count(), i = sel;
    if (n < 2 || level == L_MAIN || level == L_SEARCH) return;
    char k = keyOf(sel);
    if (dir > 0) {
      while (i < n && keyOf(i) == k) i++;
      if (i >= n) i = 0;   // past Z: round to the top
    } else {
      while (i > 0 && keyOf(i - 1) == k) i--;   // the start of this letter...
      if (i == sel) {                            // ...or, already there, of the one before
        i = i == 0 ? n - 1 : i - 1;
        char k2 = keyOf(i);
        while (i > 0 && keyOf(i - 1) == k2) i--;
      }
    }
    sel = i;
    letter = keyOf(i);
    letterAt = hal_millis() | 1;
  }
  bool typeEvent(Ev e) {   // search, with the wheel: turn = letter, click = type it, A = rub out, B = the results
    int nw = (int)strlen(JB_WHEEL), len = (int)strlen(query);
    if (e == EV_CW || e == EV_CCW) { wheel = (wheel + (e == EV_CW ? 1 : -1) + nw) % nw; return true; }
    if (e == EV_CLICK && len < (int)sizeof query - 1) {
      if (JB_WHEEL[wheel] == ' ' && (!len || query[len - 1] == ' ')) return true;   // no leading or double spaces
      query[len] = JB_WHEEL[wheel];
      query[len + 1] = 0;
      sel = 0;
      runSearch();
      return true;
    }
    if (e == EV_A) {
      if (len) { query[len - 1] = 0; sel = 0; runSearch(); }
      else go(L_MAIN, selAt[L_MAIN]);
      return true;
    }
    if (e == EV_B && nHits) { typing = false; sel = 0; return true; }
    return true;
  }
  // Ways out (Ber): A, pressed until there's nothing left to go back from, asks; hold + turn back just leaves, as from a room.
  bool ownsZoomSteps() const override { return true; }
  bool leaveEvent(Ev e) {
    if (e == EV_CLICK || e == EV_LONG_CLICK) { leaving = false; app_pop(); }
    else if (e == EV_A || e == EV_B || e == EV_A_LONG || e == EV_B_LONG) leaving = false;
    return true;
  }
  void drawLeave(Canvas &g) {
    int w = 184, h = 74, x = (SCREEN_W - w) / 2, y = jb::TOP + (jb::VIEW - h) / 2;
    g.fillRoundRect(x - 2, y - 2, w + 4, h + 4, 7, INK);
    g.fillRoundRect(x, y, w, h, 6, rgb565(255, 246, 226));
    g.fillRect(x + 4, y + 3, w - 8, 3, rgb565(240, 90, 150));
    g.fillRect(x + 4, y + h - 6, w - 8, 3, rgb565(240, 90, 150));
    textCentre(g, y + 20, 1, INK, "Back to the Library?");
    textCentre(g, y + 42, 1, rgb565(150, 40, 70), !playerActive() ? "Come again soon!" : settings.jukeAll ? "The music plays on" : "The music will stop");
  }
  bool event(Ev e) override {
    if (e == EV_ZOOM_END) { outSteps = 0; return true; }
    if (e == EV_ZOOM_STEP_IN) { if (outSteps) outSteps--; return true; }
    if (e == EV_ZOOM_OUT || (e == EV_ZOOM_STEP_OUT && ++outSteps >= InputDecoder::ZOOM_CLICKS)) { app_pop(); return true; }
    if (e == EV_ZOOM_STEP_OUT) return true;
    if (leaving) return leaveEvent(e);
    if (menuOn) return menuEvent(e);
    if (e == EV_LONG_CLICK) { if (picking() || playerActive()) slideTo(!picking()); return true; }
    if (!picking()) {   // the record (Ber's controls): A = back a song, B = on a song
      if (e == EV_CW || e == EV_CCW) { playerSetVolume(playerVolume() + (e == EV_CW ? 1 : -1)); volShownAt = hal_millis() | 1; }
      else if (e == EV_CLICK) playerToggle();
      else if (e == EV_A) leaving = true;
      else if (e == EV_B && playerActive()) recordMenu();   // shuffle, repeat, the queue, go to...
      else if (e == EV_A_LONG) playerPrev();   // held: to the start, or the song before in its first 3 s
      else if (e == EV_B_LONG) playerNext();   // held: the next song
      return true;
    }
    if (level == L_SEARCH && typing) return typeEvent(e);
    int n = count();   // the cards
    if (e == EV_A_CW || e == EV_A_CCW) { jump(e == EV_A_CW ? 1 : -1); return true; }
    if ((e == EV_CW || e == EV_CCW) && n) {
      int st = sel + fast.step(e);
      sel = st < 0 ? (sel == 0 ? n - 1 : 0) : st >= n ? (sel == n - 1 ? 0 : n - 1) : st;
      return true;
    }
    if (e == EV_CLICK && n) { open(); return true; }
    if ((e == EV_B || e == EV_B_LONG) && n) { menuFor(sel); return true; }   // the card's choices
    if (e == EV_A) { if (level == L_SEARCH) typing = true; else back(); return true; }
    return true;
  }
  // the cards' scroll that keeps the picked one's row in view
  int target() const {
    if (level == L_SEARCH && typing) return 0;   // the wheel in view
    int rows = (count() + COLS - 1) / COLS + rowOff(), view = jb::SY1 - jb::SY0 - 8;
    int maxS = rows * CARD_H - view;
    if (maxS <= 0) return 0;
    int t = (sel / COLS + rowOff()) * CARD_H + CARD_H / 2 - view / 2;
    return t < 0 ? 0 : t > maxS ? maxS : t;
  }
  static bool ease(float &v, float to, float k) {   // moves v toward to; true while it moves
    float d = to - v;
    if (d > -0.5f && d < 0.5f) { if (v != to) { v = to; return true; } return false; }
    v += d * (k > 1 ? 1 : k);
    return true;
  }
  bool animate(uint32_t now) override {
    uint32_t dt = lastT ? now - lastT : 16;
    lastT = now;
    bool r = false;
    if (count() == 0 && sel) sel = 0;
    r |= ease(cam, camTo, dt / 90.0f);
    r |= ease(scroll, (float)target(), dt / 70.0f);
    const Song *s = playerSong();
    const char *id = s ? s->id : "";
    if (strcmp(id, artFor)) {   // a new song: the old record slides out, the new one in
      if (!art) art = (uint16_t *)hal_big_alloc(120 * 120 * 2);
      if (!oldArt) oldArt = (uint16_t *)hal_big_alloc(120 * 120 * 2);
      bool had = artFor[0] != 0;
      if (had && art && oldArt) { memcpy(oldArt, art, 120 * 120 * 2); haveOld = haveArt; }
      snprintf(artFor, sizeof artFor, "%s", id);
      haveArt = s && art && musicArt(s->id, art);
      slideAt = had && s ? (now | 1) : 0;
      r = true;
    }
    if (slideAt && (int32_t)(now - slideAt) > SLIDE_MS) { slideAt = 0; r = true; }
    if (volShownAt && (int32_t)(now - volShownAt) > 1500) { volShownAt = 0; r = true; }
    if (letterAt && (int32_t)(now - letterAt) > LETTER_MS) { letterAt = 0; r = true; }
    if (toastAt && (int32_t)(now - toastAt) > 1500) { toastAt = 0; r = true; }
    if (level == L_QUEUE && sel >= count() && sel) { sel = count() ? count() - 1 : 0; r = true; }
    static uint32_t lastFrame;
    if (playerPlaying()) {   // 33 1/3 turns a minute; drawn about 12 times a second up top
      spin += dt * (2 * 3.14159f * 33.3f / 60000.0f);
      if (spin > 6.2832f) spin -= 6.2832f;
      if (now - lastFrame > (cam < jb::PAN / 2 ? 80u : 200u)) { lastFrame = now; r = true; }
    }
    if (slideAt) r = true;
    return r;
  }

  // ---- the turntable
  void record(Canvas &g, int cx, int cy, const uint16_t *a, bool hasArt, float turn) {
    const int R = 66, LR = 30;
    g.fillCircle(cx, cy, R + 2, INK);
    g.fillCircle(cx, cy, R, rgb565(26, 22, 32));
    for (int r = LR + 6; r < R - 2; r += 5) g.drawCircle(cx, cy, r, rgb565(48, 42, 58));
    g.drawCircle(cx, cy, R - 1, rgb565(70, 62, 84));
    // the shine on the vinyl stays put while it turns
    for (int k = 0; k < 2; k++)
      for (float t = 3.6f; t < 4.4f; t += 0.02f) {
        int rr = LR + 12 + k * 14;
        g.drawPixel(cx + (int)(rr * cosf(t)), cy + (int)(rr * sinf(t)), rgb565(110, 100, 130));
      }
    // the label: the album art, turning
    uint16_t *fb = g.getFramebuffer();
    float cs = cosf(-turn), sn = sinf(-turn);
    for (int v = -LR; v <= LR; v++) {
      int sy = cy + v;
      if (sy < jb::TOP || sy >= HINT_Y) continue;
      for (int u = -LR; u <= LR; u++) {
        int d2 = u * u + v * v;
        if (d2 > LR * LR) continue;
        int sx = cx + u;
        if (sx < 0 || sx >= SCREEN_W) continue;
        uint16_t c;
        if (d2 <= 4) c = INK;   // the spindle
        else if (d2 > (LR - 1) * (LR - 1)) c = rgb565(200, 190, 210);
        else {
          float ru = u * cs - v * sn, rv = u * sn + v * cs;
          if (hasArt) {
            int ax = 60 + (int)(ru * 60 / LR), ay = 60 + (int)(rv * 60 / LR);
            if (ax < 0) ax = 0; if (ax > 119) ax = 119; if (ay < 0) ay = 0; if (ay > 119) ay = 119;
            c = a[ay * 120 + ax];
          } else c = (rv < -LR / 2 && ru > -4 && ru < 4) ? col::CREAM : rgb565(240, 110, 165);   // pink, with a mark to see it turn
        }
        fb[sy * SCREEN_W + sx] = c;
      }
    }
  }
  // Where the needle sits for a groove r from the middle (the arm swings from its pivot).
  static void needleAt(float r, int cx, int cy, int px, int py, int L, int &nx, int &ny) {
    float dx = cx - px, dy = cy - py, d = sqrtf(dx * dx + dy * dy);
    float a = (d * d + L * L - r * r) / (2 * d), h2 = L * L - a * a, h = h2 > 0 ? sqrtf(h2) : 0;
    float ux = dx / d, uy = dy / d;
    nx = px + (int)(a * ux + h * uy);   // the meeting point on the record's lower right
    ny = py + (int)(a * uy - h * ux);
  }
  void arm(Canvas &g, int px, int py, int nx, int ny) {
    float dx = nx - px, dy = ny - py, d = sqrtf(dx * dx + dy * dy);
    int bx = px - (int)(dx / d * 12), by = py - (int)(dy / d * 12);   // the counterweight behind the pivot
    g.fillCircle(bx, by, 5, INK);
    g.fillCircle(bx, by, 4, rgb565(120, 115, 150));
    for (int o = -2; o <= 2; o++) { g.drawLine(px + o, py, nx + o, ny, INK); g.drawLine(px, py + o, nx, ny + o, INK); }
    for (int o = -1; o <= 1; o++) g.drawLine(px + o, py, nx + o, ny, rgb565(215, 212, 235));
    g.drawLine(px, py - 1, nx, ny - 1, col::WHITE);
    g.fillRect(nx - 4, ny - 3, 9, 7, INK);   // the head
    g.fillRect(nx - 3, ny - 2, 7, 5, rgb565(240, 90, 160));
    g.fillCircle(px, py, 9, INK);   // the pivot
    g.fillCircle(px, py, 7, rgb565(205, 200, 228));
    g.fillCircle(px - 2, py - 2, 2, col::WHITE);
  }
  void turntable(Canvas &g, int c) {
    const Song *s = playerSong();
    int ox = 0, oy = jb::TOP - c;   // frame to screen
    int RCX = 106, RCY = jb::GY0 + 78, PX = 186, PY = jb::GY0 + 20, L = 96;
    uint32_t now = hal_millis();
    // the record (or two, while one slides out and the next in)
    if (slideAt) {
      float t = (int32_t)(now - slideAt) / (float)SLIDE_MS;
      if (t > 1) t = 1;
      if (t < 0.5f) { float k = t * 2; record(g, RCX + ox - (int)(k * k * 190), RCY + oy, oldArt, haveOld, spin); }
      else { float k = 1 - (t - 0.5f) * 2; record(g, RCX + ox + (int)(k * k * 190), RCY + oy, art, haveArt, spin); }
    } else if (s) record(g, RCX + ox, RCY + oy, art, haveArt, spin);
    else record(g, RCX + ox, RCY + oy, nullptr, false, 0);
    // the arm: at rest while nothing plays or a record changes; else on the groove for how far in it is
    int nx, ny;
    if (!s || slideAt) { nx = PX + 6; ny = PY + L - 4; }
    else {
      uint32_t pos = playerPosMs() / 1000, len = s->secs ? s->secs : 1;
      float k = pos >= len ? 1 : (float)pos / len;
      needleAt(62 - k * 29, RCX, RCY, PX, PY, L, nx, ny);
    }
    arm(g, PX + ox, PY + oy, nx + ox, ny + oy);
    // under it: the time, the volume while it's turned, or Paused
    int by = jb::GY1 - 16 + oy, bx = jb::GX0 + 10, bw = jb::GX1 - jb::GX0 - 20;
    if (volShownAt) {
      int v = playerVolume();
      for (int k = 0; k < VOLUME_MAX; k++) {
        int x = SCREEN_W / 2 - VOLUME_MAX * 7 / 2 + k * 7 + 3;
        g.fillCircle(x, by + 3, 3, INK);
        g.fillCircle(x, by + 3, 2, k < v ? (k < VOLUME_MAX * 3 / 4 ? rgb565(255, 210, 80) : rgb565(255, 90, 160)) : rgb565(70, 50, 80));
      }
    } else if (s) {
      uint32_t pos = playerPosMs() / 1000, len = s->secs;
      char a[12], b[12];
      fmtTime(a, sizeof a, pos);
      fmtTime(b, sizeof b, len);
      int tw = textW(a, 1) + 6, mw = textW(b, 1) + 6;
      textOutlined(g, bx, by - 1, 1, col::CREAM, INK, a);
      textOutlined(g, bx + bw - textW(b, 1), by - 1, 1, col::CREAM, INK, b);
      int x0 = bx + tw, w = bw - tw - mw;
      g.fillRoundRect(x0 - 1, by, w + 2, 7, 3, INK);
      g.fillRoundRect(x0, by + 1, w, 5, 2, rgb565(70, 40, 70));
      int fw = len ? (int)((uint64_t)w * (pos < len ? pos : len) / len) : 0;
      if (fw > 0) g.fillRoundRect(x0, by + 1, fw < 5 ? 5 : fw, 5, 2, rgb565(255, 90, 180));
      if (!playerPlaying()) textOutlined(g, jb::GX1 - 46 - textW("Paused", 1), jb::GY0 + 6 + oy, 1, col::CREAM, INK, "Paused");
      // shuffle and repeat, when they're not the usual, at the glass's top left (the arm is on the right)
      int ly = jb::GY0 + 6 + oy;
      if (playerShuffle()) { textOutlined(g, jb::GX0 + 6, ly, 1, rgb565(255, 210, 80), INK, "shuffle"); ly += 12; }
      const char *rp = playerRepeat() == REPEAT_ONE ? "repeat 1" : playerRepeat() == REPEAT_OFF ? "no repeat" : nullptr;
      if (rp) textOutlined(g, jb::GX0 + 6, ly, 1, rgb565(255, 210, 80), INK, rp);
    }
  }

  // ---- the cards
  void card(Canvas &g, int x, int y, int i, bool on, bool lit, const char *l1, const char *l2) {
    const int w = CARD_W, h = CARD_H;
    uint16_t face = on ? rgb565(255, 236, 140) : rgb565(255, 246, 226), stripe = lit ? rgb565(250, 170, 40) : on ? rgb565(250, 120, 60) : rgb565(240, 90, 150);
    g.fillRect(x, y + 1, w, h - 2, INK);
    g.fillRect(x + 1, y + 2, w - 2, h - 4, face);
    g.fillRect(x + 1, y + 2, w - 2, 2, stripe);
    g.fillRect(x + 1, y + h - 4, w - 2, 2, stripe);
    // a red edge down the left, like a jukebox's song cards
    g.fillRect(x + 1, y + 4, 4, h - 8, on ? rgb565(220, 40, 60) : rgb565(190, 30, 50));
    int tx = x + 8, tw = w - 11;   // the picked card's words slide to show all of them (decision 132)
    textBox(g, tx, y + 7, tw, 1, INK, l1, on);
    if (l2) textBox(g, tx, y + 19, tw, 1, rgb565(150, 40, 70), l2, on);
  }
  static const char *plural(int n) { return n == 1 ? "" : "s"; }
  void cardText(int i, char *l1, int n1, char *l2, int n2, bool &lit) const {
    lit = false;
    l2[0] = 0;
    const Song *now = playerSong();
    switch (level) {
      case L_MAIN: {
        static const char *const T[M_COUNT] = {"Playlists", "Artists", "Albums", "All songs", "Search", "Queue", "Exit"};
        snprintf(l1, n1, "%s", T[i]);
        int c = i == M_LISTS ? musicPlaylistCount() - (allList >= 0 ? 1 : 0) : i == M_ARTISTS ? musicArtistCount()
              : i == M_ALBUMS ? musicAlbumCount() : i == M_SONGS && allList >= 0 ? musicPlaylist(allList).count : 0;
        static const char *const U[M_COUNT] = {"list", "artist", "album", "song", "", "", ""};
        if (i <= M_SONGS) snprintf(l2, n2, "%d %s%s", c, U[i], plural(c));
        else if (i == M_SEARCH) snprintf(l2, n2, "%s", query[0] ? query : "any name");
        else if (i == M_QUEUE) {
          if (!playerActive()) snprintf(l2, n2, "nothing on");
          else snprintf(l2, n2, "%d up next", playerUpCount());
        }
        else snprintf(l2, n2, "music off");
        return;
      }
      case L_LISTS: {
        const Playlist &p = musicPlaylist(listAt(i));
        snprintf(l1, n1, "%s", p.name);
        snprintf(l2, n2, "%d song%s", p.count, plural(p.count));
        lit = playerActive() && !strcmp(playerPlaylistName(), p.name);
        return;
      }
      case L_ARTISTS:
        snprintf(l1, n1, "%s", musicArtistName(i));
        snprintf(l2, n2, "%d song%s", musicArtistSongs(i), plural(musicArtistSongs(i)));
        lit = now && !strcmp(now->artist, musicArtistName(i));
        return;
      case L_ALBUMS:
        snprintf(l1, n1, "%s", musicAlbumName(i)[0] ? musicAlbumName(i) : "(no album)");
        snprintf(l2, n2, "%s", musicAlbumArtist(i));
        lit = playerActive() && !strcmp(playerPlaylistName(), musicAlbumName(i));
        return;
      case L_QUEUE: {
        const Song &s = i == 0 ? *playerSong() : i <= playerUpCount() ? playerUpSong(i - 1) : playerLaterSong(i - 1 - playerUpCount());
        snprintf(l1, n1, "%s", s.title);
        if (i == 0) snprintf(l2, n2, "now: %s", s.artist);
        else if (i <= playerUpCount()) snprintf(l2, n2, "next: %s", s.artist);
        else snprintf(l2, n2, "%s", s.artist);
        lit = i == 0;
        return;
      }
      case L_SEARCH: {
        const MusicHit &h = hits[i];
        if (h.kind == HIT_ARTIST) { snprintf(l1, n1, "%s", musicArtistName(h.idx)); snprintf(l2, n2, "artist, %d", musicArtistSongs(h.idx)); }
        else if (h.kind == HIT_ALBUM) { snprintf(l1, n1, "%s", musicAlbumName(h.idx)); snprintf(l2, n2, "album: %s", musicAlbumArtist(h.idx)); }
        else if (h.kind == HIT_LIST) { snprintf(l1, n1, "%s", musicPlaylist(h.idx).name); snprintf(l2, n2, "playlist"); }
        else {
          const Song &s = musicSong(h.idx);
          snprintf(l1, n1, "%s", s.title);
          snprintf(l2, n2, "%s", s.artist);
          lit = now && !strcmp(now->id, s.id);
        }
        return;
      }
      default: break;
    }
    if (i == 0) { snprintf(l1, n1, "Play all"); snprintf(l2, n2, "%d song%s", musicSongCount(), plural(musicSongCount())); return; }
    if (i == 1) { snprintf(l1, n1, "Shuffle"); snprintf(l2, n2, "any order"); return; }
    const Song &s = musicSong(i - 2);
    snprintf(l1, n1, "%s", s.title);
    snprintf(l2, n2, "%s", songsOf == L_ARTISTS && musicSongAlbum(i - 2)[0] ? musicSongAlbum(i - 2) : s.artist);   // an artist's: the album
    lit = now && !strcmp(now->id, s.id);
  }
  const char *levelName() {
    switch (level) {
      case L_MAIN: return "Pick a song";
      case L_LISTS: return "Playlists";
      case L_ARTISTS: return "Artists";
      case L_ALBUMS: return "Albums";
      case L_QUEUE: return "Queue";
      case L_SEARCH: snprintf(plate, sizeof plate, "Search: %s%s", query, typing ? "_" : ""); return plate;
      default: return songsName;
    }
  }
  // search's first row: a wheel of letters, the one in the middle typed by a click
  void wheelRow(Canvas &g, int y) {
    int x0 = jb::SX0 + 1, w = CARD_W * COLS + 4, cx = x0 + w / 2, nw = (int)strlen(JB_WHEEL);
    g.fillRect(x0, y + 1, w, CARD_H - 2, INK);
    g.fillRect(x0 + 1, y + 2, w - 2, CARD_H - 4, typing ? rgb565(255, 246, 226) : rgb565(205, 190, 185));
    g.fillRect(x0 + 1, y + 2, w - 2, 2, rgb565(240, 90, 150));
    g.fillRect(x0 + 1, y + CARD_H - 4, w - 2, 2, rgb565(240, 90, 150));
    for (int d = -5; d <= 5; d++) {
      char ch = JB_WHEEL[((wheel + d) % nw + nw) % nw], t[2] = {ch == ' ' ? '_' : ch, 0};
      if (d == 0) {
        g.fillRoundRect(cx - 10, y + 5, 20, 24, 4, INK);
        g.fillRoundRect(cx - 9, y + 6, 18, 22, 3, typing ? rgb565(255, 210, 80) : rgb565(230, 220, 200));
        textAt(g, cx - textW(t, 2) / 2 + 1, y + 10, 2, INK, t);
      } else {
        int ad = d < 0 ? -d : d;
        textAt(g, cx + d * 14 + (d > 0 ? 4 : -4) - textW(t, 1) / 2, y + 14, 1, ad > 3 ? rgb565(200, 150, 170) : rgb565(150, 40, 70), t);
      }
    }
  }
  void cards(Canvas &g, int c) {
    int n = count(), y0 = jb::SY0 + 4 - (int)(scroll + 0.5f) + jb::TOP - c + rowOff() * CARD_H;
    int top = jb::TOP + jb::SY0 - c, bot = jb::TOP + jb::SY1 - c;
    char l1[64], l2[64];
    if (level == L_SEARCH && y0 - CARD_H + CARD_H >= top && y0 - CARD_H < bot) wheelRow(g, y0 - CARD_H);
    for (int i = 0; i < n; i++) {
      int y = y0 + (i / COLS) * CARD_H;
      if (y + CARD_H < top || y > bot) continue;   // only what's in the window
      if (y + CARD_H < jb::TOP || y > HINT_Y) continue;
      bool lit;
      cardText(i, l1, sizeof l1, l2, sizeof l2, lit);
      card(g, jb::SX0 + 1 + (i % COLS) * (CARD_W + 4), y, i, i == sel && !(level == L_SEARCH && typing), lit, l1, l2[0] ? l2 : nullptr);
    }
    if (!have) {
      int y = jb::TOP + jb::SY0 + 90 - c;
      textCentreOutlined(g, y, 1, col::CREAM, INK, "Copy the server's music");
      textCentreOutlined(g, y + 14, 1, col::CREAM, INK, "folder onto the card");
      textCentreOutlined(g, y + 28, 1, col::CREAM, INK, "as /music");
    } else if (level == L_SEARCH && query[0] && !nHits) {
      textCentreOutlined(g, y0 + 30, 1, col::CREAM, INK, "Nothing found");
    }
    if (letterAt && letter) {   // the letter just jumped to, big in the middle of the window
      int selY = y0 + (sel / COLS) * CARD_H + CARD_H / 2;   // away from the card it picked
      int cy = selY < (top + bot) / 2 ? bot - 36 : top + 36;
      char t[2] = {letter, 0};
      g.fillRoundRect(SCREEN_W / 2 - 24, cy - 24, 48, 48, 8, INK);
      g.fillRoundRect(SCREEN_W / 2 - 22, cy - 22, 44, 44, 7, rgb565(255, 210, 80));
      textAt(g, SCREEN_W / 2 - textW(t, 4) / 2 + 1, cy - 15, 4, INK, t);
    }
  }

  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_LIBRARY, backdropDim());
    int c = (int)(cam + 0.5f);
    // behind the windows: the cards, then the glass and the turntable (over any card that slid up)
    if (jb::TOP + jb::SY1 - c > jb::TOP) { jb::glass(g, c, jb::SX0, jb::SY0, jb::SX1, jb::SY1); cards(g, c); }
    if (jb::GY0 - c < jb::VIEW) { jb::glass(g, c, jb::GX0, jb::GY0, jb::GX1, jb::GY1); turntable(g, c); }
    jb::over(g, c);
    // the words on the jukebox: the song in the sunburst, the level on the band, the card in the readout
    const Song *s = playerSong();
    int sy = jb::TOP - c;
    if (sy + 70 > jb::TOP) {
      const char *title = s ? s->title : "Jukebox", *sub = s ? s->artist : (have ? "Hold the knob to pick" : "No songs yet");
      // big if it fits; else small, sliding to show all of it
      if (textW(title, 2) <= 130) textBox(g, CX_() - 65, sy + 30, 130, 2, col::WHITE, title, true, TA_CENTRE, INK);
      else textBox(g, CX_() - 70, sy + 36, 140, 1, col::WHITE, title, true, TA_CENTRE, INK);
      textBox(g, CX_() - 85, sy + 54, 170, 1, rgb565(255, 240, 200), sub, true, TA_CENTRE, INK);
    }
    int py = jb::TOP + jb::DIV - c;
    if (py > jb::TOP - 18 && py < HINT_Y) {   // the plate on the band
      const char *t = levelName();
      int tw = textW(t, 1) < 150 ? textW(t, 1) : 150, w = tw + 16;
      g.fillRoundRect(CX_() - w / 2, py + 2, w, 14, 4, INK);
      g.fillRoundRect(CX_() - w / 2 + 1, py + 3, w - 2, 12, 3, col::CREAM);
      textBox(g, CX_() - tw / 2, py + 4, tw + 1, 1, INK, t, true, TA_CENTRE);
    }
    int ry = jb::TOP + jb::RO0 - c;
    if (ry < HINT_Y) {   // the readout: the picked card in full, in amber
      char l1[64], l2[64], t[130] = "";
      bool lit;
      if (toastAt) snprintf(t, sizeof t, "%s", toast);
      else if (level == L_SEARCH && typing) {
        if (!query[0]) snprintf(t, sizeof t, "Turn and click to spell");
        else if (nHits) snprintf(t, sizeof t, "%d found%s", nHits, nHits >= MAX_HITS ? " (the first)" : "");
      } else if (count()) {
        cardText(sel, l1, sizeof l1, l2, sizeof l2, lit);
        bool join = l2[0] && ((level == L_SONGS && sel >= 2) || level == L_ALBUMS || level == L_QUEUE || (level == L_SEARCH && hits[sel].kind >= HIT_ALBUM));
        if (join) snprintf(t, sizeof t, "%s - %s", l1, l2); else snprintf(t, sizeof t, "%s", l1);
      }
      int rw = jb::SX1 - jb::SX0 - 10;
      textBox(g, CX_() - rw / 2, ry + 4, rw, 1, rgb565(255, 190, 60), t, true, TA_CENTRE);
    }
    if (menuOn) { drawMenu(g); drawKeys(g, "turn", "move", "click", "pick", "A", "close"); return; }
    if (leaving) { drawLeave(g); drawKeys(g, "click", "yes, leave", "A", "stay"); return; }
    if (!picking()) drawKeys(g, "click", playerPlaying() ? "pause" : "play", "hold", "pick", "B", "menu", "A", "exit");
    else if (level == L_SEARCH && typing) drawKeys(g, "click", "type", "A", query[0] ? "rub out" : "back", "B", "results");
    else {
      const char *act = level == L_SONGS || (level == L_SEARCH && nHits && hits[sel].kind == HIT_SONG) ? "play" : "open";
      const char *a = level == L_SEARCH ? "spell" : "back";
      if (level == L_QUEUE) drawKeys(g, "turn", "move", "click", sel ? "change" : "record", "A", "back");
      else if (level != L_MAIN) drawKeys(g, "turn", "move", "click", act, "A", a, "B", "more");
      else if (playerActive()) drawKeys(g, "turn", "move", "click", act, "hold", "record", "A", "exit");
      else drawKeys(g, "turn", "move", "click", act, "A", "exit");
    }
  }
  static int CX_() { return SCREEN_W / 2; }
} jukeboxScreen;
Screen *scrMusic = &jukeboxScreen;
Screen *scrNowPlaying = &jukeboxScreen;

// ---------------------------------------------------------------- Attic > Settings > Books (docs/ereader.md §11)
// The reader's settings for every book. Layout stays in a book's own menu, where its effect shows.
struct BooksSettingsScreen : Screen {
  enum { MAXB, FONT, SIZE, COLOURS, RULER, WIDE, FOCUS, DICT, COUNT };
  int sel = 0;
  bool editing = false;
  std::vector<std::string> faces;
  int onCard = 0;
  uint32_t dictBytes = 0;
  WoodSign sign{COUNT, 34, 40};
  BooksSettingsScreen() : Screen("Books settings") {}
  int houseRoom() const override { return R_ATTIC; }
  int backdropDim() const override { return 90; }
  void enter() override {
    sel = 0;
    editing = false;
    sign.reset();
    readerPrefsLoad();
    readerFaces(faces);
    char ids[32][13];
    onCard = libBooksOnCard(ids, 32);
    dictBytes = 0;
    if (HalFile *f = hal_fopen("/books/dict/en.tdx")) { dictBytes = hal_fsize(f); hal_fclose(f); }
  }
  void leave() override { readerPrefsSave(); }
  void change(int dir) {
    ReaderPrefs &p = readerPrefs;
    switch (sel) {
      case MAXB: { int m = readerMaxBooks + dir; readerMaxBooks = m < 1 ? 1 : m > 10 ? 10 : m; break; }
      case FONT: {   // the next face that has a size on the card
        int i = 0, n = faces.size();
        for (int k = 0; k < n; k++) if (faces[k] == p.face) i = k;
        for (int step = 1; step <= n; step++) {
          const std::string &f = faces[((i + dir * step) % n + n) % n];
          int sz = readerHasSize(f.c_str(), p.size) ? p.size : readerNearestSize(f.c_str(), p.size);
          if (!readerHasSize(f.c_str(), sz)) continue;
          snprintf(p.face, sizeof p.face, "%s", f.c_str());
          p.size = sz;
          break;
        }
        break;
      }
      case SIZE:   // the next size this face has
        for (int s = p.size + dir; s >= 10 && s <= 40; s += dir)
          if (readerHasSize(p.face, s)) { p.size = s; break; }
        break;
      case COLOURS: {   // the presets, then Custom if one was made
        int n = THEME_PRESETS + (p.customSet ? 1 : 0);
        p.theme = ((p.theme + dir) % n + n) % n;
        break;
      }
    }
  }
  bool event(Ev e) override {
    if (editing) {
      if (e == EV_CW || e == EV_CCW) { change(e == EV_CW ? 1 : -1); return true; }
      if (e == EV_CLICK || e == EV_A) { editing = false; readerPrefsSave(); return true; }
      return e == EV_B;
    }
    if (e == EV_CW || e == EV_CCW) { sel = (sel + COUNT + (e == EV_CW ? 1 : -1)) % COUNT; return true; }
    if (e == EV_CLICK) {
      ReaderPrefs &p = readerPrefs;
      if (sel == RULER) p.ruler = p.ruler == RULER_LINES ? RULER_SENTENCES : RULER_LINES;
      else if (sel == WIDE) p.sideways = !p.sideways;
      else if (sel == FOCUS) p.focus = !p.focus;
      else if (sel == DICT) return true;   // only says what's there
      else { editing = true; return true; }
      readerPrefsSave();
      return true;
    }
    if (e == EV_A) { app_pop(); return true; }
    return false;
  }
  bool animate(uint32_t now) override { return sign.animate(now, sel); }
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    const ReaderPrefs &p = readerPrefs;
    int y = sign.begin(g, "Books", "For every book");
    const int R = sign.rowH;
    char v[32];
    snprintf(v, sizeof v, "%d", (int)readerMaxBooks);
    sign.row(g, y, MAXB, sel == MAXB, editing, "Max books", v);
    const char *fn = readerFaceName(p.face);
    sign.row(g, y += R, FONT, sel == FONT, editing, "Font", !strcmp(p.face, "atkinson") ? "Atkinson" : fn);
    snprintf(v, sizeof v, "%d px", p.size);
    sign.row(g, y += R, SIZE, sel == SIZE, editing, "Size", v);
    sign.row(g, y += R, COLOURS, sel == COLOURS, editing, "Colours", readerTheme().name);
    sign.row(g, y += R, RULER, sel == RULER, false, "Ruler", p.ruler == RULER_SENTENCES ? "sentences" : "lines");
    sign.row(g, y += R, WIDE, sel == WIDE, false, "Wide pictures", p.sideways ? "sideways" : "as they are");
    sign.row(g, y += R, FOCUS, sel == FOCUS, false, "Counts as Focus", p.focus ? "on" : "off");
    if (dictBytes && dictBytes < 1000000) snprintf(v, sizeof v, "%u KB", (unsigned)(dictBytes / 1000));
    else if (dictBytes) snprintf(v, sizeof v, "%u.%u MB", (unsigned)(dictBytes / 1000000), (unsigned)(dictBytes / 100000 % 10));
    else snprintf(v, sizeof v, "not yet");
    sign.row(g, y += R, DICT, sel == DICT, false, "Dictionary", v);
    char l1[40];
    snprintf(l1, sizeof l1, "%d of %d books on the Tama", onCard, (int)readerMaxBooks);
    sign.foot(g, y + R, l1, "Layout: in a book's menu");
    if (editing) drawKeys(g, "turn", "change", "click", "done", "A", "done");
    else drawKeys(g, "turn", "move", "click", "change", "A", "back");
  }
} booksSettingsScreen;

// ---------------------------------------------------------------- Settings
struct SettingsScreen : Screen {
  const char *music() const override { return "attic"; }
  enum { NAME, HABITS, BRIGHT, SOUND, MUSIC, JUKE, SLEEP, BKEY, CLOCK, SETTIME, WIFI, CYCLE, BOOKS, TUTORIALS, ABOUT, RESET, FRESH, COUNT };
  int sel = 0;
  bool editing = false;
  SettingsScreen() : Screen("Attic: Settings") {}
  int houseRoom() const override { return R_ATTIC; }
  int backdropDim() const override { return 90; }
  void enter() override { sel = 0; editing = false; sign.reset(); }
  void leave() override { settingsSave(); }

  void change(int dir) {
    switch (sel) {
      case BRIGHT: {
        int b = settings.brightness + dir * 10;
        settings.brightness = b < 10 ? 10 : b > 100 ? 100 : b;
        hal_backlight(settingsBacklight());  // see it change straight away
        break;
      }
      case SOUND: {
        int s = settings.sound + dir;
        settings.sound = s < 0 ? 0 : s > 10 ? 10 : s;
        soundPlay(SFX_LOG);   // hear how loud
        break;
      }
      case MUSIC: {   // the Attic's own music gets louder or quieter as it turns
        int m = settings.music + dir;
        settings.music = m < 0 ? 0 : m > 10 ? 10 : m;
        break;
      }
      case SLEEP: settings.sleepIdx = (settings.sleepIdx + SLEEP_COUNT + dir) % SLEEP_COUNT; break;
      case BKEY: settings.bAction = (settings.bAction + B_ACTION_COUNT + dir) % B_ACTION_COUNT; break;
      case CLOCK: settings.clock24 = !settings.clock24; break;
      case JUKE:
        settings.jukeAll = !settings.jukeAll;
        if (!settings.jukeAll) playerStop();   // back to the jukebox only: what's playing out here stops
        break;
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
      else if (sel == WIFI) app_push(&wifiScreen);
      else if (sel == NAME) { if (petAlive()) { nameRenaming = true; app_push(scrName); } }
      else if (sel == HABITS) app_push(&habitListScreen);
      else if (sel == CYCLE) app_push(&cycleSettingsScreen);
      else if (sel == BOOKS) app_push(&booksSettingsScreen);
      else if (sel == TUTORIALS) app_push(scrTutorials);
      else if (sel == ABOUT) app_push(&aboutScreen);
      else if (sel == RESET) app_push(&resetScreen);
      else if (sel == FRESH) app_push(&freshScreen);
      else editing = true;
      return true;
    }
    return false;
  }
  WoodSign sign{COUNT, 34, 40};
  bool animate(uint32_t now) override { return sign.animate(now, sel); }
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    char v[16];
    int y = sign.begin(g, "ATTIC", "Settings");
    const int R = sign.rowH;
    snprintf(v, sizeof v, "%d%%", settings.brightness);
    sign.row(g, y, NAME, sel == NAME, false, "Pet name", petAlive() ? petName() : "-");
    sign.row(g, y += R, HABITS, sel == HABITS, false, "Habits", ">");
    sign.row(g, y += R, BRIGHT, sel == BRIGHT, editing, "Brightness", v);
    char snd[8];
    if (settings.sound) snprintf(snd, sizeof snd, "%d", settings.sound); else snprintf(snd, sizeof snd, "off");
    sign.row(g, y += R, SOUND, sel == SOUND, editing, "Sounds", snd);
    if (settings.music) snprintf(snd, sizeof snd, "%d", settings.music); else snprintf(snd, sizeof snd, "off");
    sign.row(g, y += R, MUSIC, sel == MUSIC, editing, "Music", snd);
    sign.row(g, y += R, JUKE, sel == JUKE, editing, "Jukebox plays", settings.jukeAll ? "everywhere" : "in jukebox");
    sign.row(g, y += R, SLEEP, sel == SLEEP, editing, "Screen off", SLEEP_NAMES[settings.sleepIdx]);
    sign.row(g, y += R, BKEY, sel == BKEY, editing, "B button", B_ACTION_NAMES[settings.bAction]);
    sign.row(g, y += R, CLOCK, sel == CLOCK, editing, "Clock", settings.clock24 ? "24 h" : "12 h");
    sign.row(g, y += R, SETTIME, sel == SETTIME, false, "Date & time", ">");
    sign.row(g, y += R, WIFI, sel == WIFI, false, "Wi-Fi", netHasWifi() ? netSsid() : "off >");
    sign.row(g, y += R, CYCLE, sel == CYCLE, false, "Cycle", ">");
    sign.row(g, y += R, BOOKS, sel == BOOKS, false, "Books", ">");
    sign.row(g, y += R, TUTORIALS, sel == TUTORIALS, false, "Tutorials", ">");
    sign.row(g, y += R, ABOUT, sel == ABOUT, false, "About", ">");
    sign.row(g, y += R, RESET, sel == RESET, false, "Reset settings", ">");
    sign.row(g, y += R, FRESH, sel == FRESH, false, "Fresh start", ">");
    char bat[32];
    int mv = hal_battery_mv();
    if (mv > 0) snprintf(bat, sizeof bat, "Battery %d.%02d V", mv / 1000, mv % 1000 / 10);
    else snprintf(bat, sizeof bat, "Battery: unknown");
    sign.foot(g, y + R, bat, "Tama v" TAMA_VERSION);
    if (editing) drawKeys(g, "turn", "change", "click", "done", "A", "done");
    else drawKeys(g, "turn", "move", "click", "change", "A", "back");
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
    sign.reset();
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
  WoodSign sign{COUNT, 34, 30};
  int backdropDim() const override { return 90; }
  bool animate(uint32_t now) override { return sign.animate(now, field); }
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, R_ATTIC, backdropDim());
    static const char *names[] = {"Year", "Month", "Day", "Hour", "Minute"};
    int vals[] = {t.y, t.mo, t.d, t.h, t.mi};
    int y = sign.begin(g, "Date & time", "Click moves to the next");
    for (int i = 0; i < COUNT; i++, y += sign.rowH) {
      char v[12];
      if (i == MONTH) snprintf(v, sizeof v, "%s", monthName(t.mo));
      else if (i == YEAR) snprintf(v, sizeof v, "%d", vals[i]);
      else snprintf(v, sizeof v, "%02d", vals[i]);
      sign.row(g, y, i, i == field, i == field, names[i], v, -1, i > field, i < field);
    }
    char d[24], line[40];
    dtFormatDate(t, d, sizeof d);
    snprintf(line, sizeof line, "%s, %02d:%02d", d, t.h, t.mi);
    sign.foot(g, y, line, nullptr);
    drawKeys(g, "turn", "change", "click", field == COUNT - 1 ? "save" : "next", "A", "cancel");
  }
} setClockScreen;

// ---------------------------------------------------------------- First setup (spec 8.1)
// Welcome -> check the clock -> choose habits -> set their goals -> waking hours -> the egg.
// Click does the thing on each page (toggle, edit, set the clock); B goes on; A goes back.
// Cycle tracking is asked when it's built (step 5).
struct SetupScreen : Screen {
  const char *music() const override { return "setup"; }
  enum Page { WELCOME, TIME, HABITS, GOALS, HOURS, PAGES };
  int page = WELCOME, sel = 0, firstRow = 0;
  bool editing = false;
  uint32_t nowMs = 0;
  int lastKey = -1;
  SetupScreen() : Screen("Setup") {}
  bool showHud() const override { return false; }
  bool zoomable() const override { return false; }
  int tourState() override { return page; }
  void enter() override { page = WELCOME; sel = 0; editing = false; }
  void go(int p) { page = p; sel = 0; editing = false; }
  int enabledList(HabitID *out) const {
    int n = 0;
    for (int i = 0; i < HABIT_COUNT; i++)
      if (habitConfig((HabitID)i).enabled) out[n++] = (HabitID)i;
    return n;
  }
  void finish() {
    settings.setupDone = 1;
    settingsSave();
    app_time_changed();
    app_pop();  // Home: the egg hatches next
  }
  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    if (e == EV_A) {
      if (editing) editing = false;
      else if (page > WELCOME) go(page - 1);
      return true;  // nowhere to go back to before setup
    }
    switch (page) {
      case WELCOME:
        if (e == EV_CLICK || e == EV_B) go(TIME);
        return true;
      case TIME:
        if (e == EV_CLICK || (e == EV_B && !app_time_ok())) app_push(scrSetClock);
        else if (e == EV_B) go(HABITS);
        return true;
      case HABITS:
        if (e == EV_CW || e == EV_CCW) sel = (sel + HABIT_COUNT + (e == EV_CW ? 1 : -1)) % HABIT_COUNT;
        else if (e == EV_CLICK) {
          HabitConfig c = habitConfig((HabitID)sel);
          c.enabled = !c.enabled;
          c.reminders = c.enabled;
          habitSetConfig((HabitID)sel, c);
        } else if (e == EV_B) go(GOALS);
        return true;
      case GOALS: {
        HabitID list[HABIT_COUNT];
        int n = enabledList(list);
        if (!n) { if (e == EV_B) go(HOURS); return true; }
        if (sel >= n) sel = n - 1;
        HabitID h = list[sel];
        if (editing && (e == EV_CW || e == EV_CCW)) {
          HabitConfig c = habitConfig(h);
          const HabitGoalRange &r = habitGoalRange(h);
          int v = (int)c.goal + (e == EV_CW ? r.step : -(int)r.step);
          c.goal = v < r.min ? r.min : v > r.max ? r.max : v;
          habitSetConfig(h, c);
        } else if (e == EV_CW || e == EV_CCW) sel = (sel + n + (e == EV_CW ? 1 : -1)) % n;
        else if (e == EV_CLICK) editing = !editing;
        else if (e == EV_B) go(HOURS);
        return true;
      }
      case HOURS:
        if (e == EV_CLICK || e == EV_B) finish();
        return true;
    }
    return true;
  }
  bool animate(uint32_t now) override {
    nowMs = now;
    if (page != WELCOME && page != TIME) return false;
    int key = (int)(now / 100);  // the egg wobbles; the clock ticks
    if (key == lastKey) return false;
    lastKey = key;
    return true;
  }
  // The rows on show: all that fit, fewer over Dean's box; the list moves along with the chosen one.
  int window(int n, int rh, int y0, int &shown) {
    shown = (tourBottom(HINT_Y) - y0) / rh;
    if (shown > n) shown = n;
    if (firstRow > sel) firstRow = sel;
    if (sel >= firstRow + shown) firstRow = sel - shown + 1;
    if (firstRow > n - shown) firstRow = n - shown;
    if (firstRow < 0) firstRow = 0;
    return firstRow;
  }
  static void more(Canvas &g, int first, int shown, int n, int rh) {   // how far down the list this is
    if (shown >= n) return;
    int h = shown * rh - 2, y = BODY_Y + 2;
    g.fillRect(SCREEN_W - 5, y, 3, h, col::DARK);
    g.fillRect(SCREEN_W - 5, y + h * first / n, 3, h * shown / n, col::GOLD);
  }
  void dots(Canvas &g) {  // which page of how many
    for (int i = 0; i < PAGES; i++)
      g.fillCircle(SCREEN_W / 2 - (PAGES - 1) * 7 + i * 14, HINT_Y - 10, i == page ? 4 : 2, i == page ? col::GOLD : col::MID);
  }
  void draw(Canvas &g) override {
    char v[40];
    if (page == WELCOME) {
      textCentre(g, 46, 3, col::GOLD, "ApPal");
      textCentre(g, 84, 1, col::WHITE, "A little creature that lives");
      textCentre(g, 98, 1, col::WHITE, "on your real habits.");
      g.fillRect(0, 232, SCREEN_W, HINT_Y - 232, GROUND_COL);
      drawShadow(g, SCREEN_W / 2, 231, 30);
      drawEgg(g, SCREEN_W / 2, 230, 4 * sinf(nowMs / 300.0f), 0);
      dots(g);
      drawHint(g, "Click: let's set it up");
      return;
    }
    if (page == TIME) {
      drawTitle(g, "The clock");
      if (app_time_ok()) {
        const DateTime &t = app_now();
        dtFormatTime(t, settings.clock24, v, sizeof v);
        textCentre(g, 100, 4, col::WHITE, v);
        dtFormatDate(t, v, sizeof v);
        snprintf(v + strlen(v), sizeof v - strlen(v), " %d", t.y);
        textCentre(g, 146, 2, col::GREY, v);
        textCentre(g, 190, 1, col::WHITE, "Is this right?");
        dots(g);
        drawKeys(g, "B", "yes, next", "click", "change", "A", "back");
      } else {
        textCentre(g, 110, 2, col::WARN, "Not set yet");
        textCentre(g, 140, 1, col::GREY, "The egg hatches once it knows");
        textCentre(g, 154, 1, col::GREY, "the date and time.");
        dots(g);
        drawKeys(g, "click", "set the clock", "A", "back");
      }
      return;
    }
    if (page == HABITS) {
      drawTitle(g, "Your habits");
      const int RH = 24;
      int y = BODY_Y + 2, shown = 0, first = window(HABIT_COUNT, RH, y, shown);
      for (int i = first; i < first + shown; i++, y += RH) {
        HabitID h = (HabitID)i;
        bool on = habitConfig(h).enabled, s = i == sel;
        g.fillRect(0, y, SCREEN_W, RH - 2, s ? col::ACCENT : col::BLACK);
        drawHabitIcon(g, h, 14, y + RH / 2 - 1, 7);
        textAt(g, 28, y + 7, 1, s ? col::BLACK : on ? col::WHITE : col::MID, HABIT_NAMES[h]);
        // a switch: on = green, knob right
        int sx = SCREEN_W - 40, sy = y + 4;
        g.fillRoundRect(sx, sy, 30, 14, 7, on ? col::GOOD : col::MID);
        g.fillCircle(on ? sx + 22 : sx + 7, sy + 7, 5, col::WHITE);
      }
      more(g, first, shown, HABIT_COUNT, RH);
      drawKeys(g, "click", "on/off", "B", "next", "A", "back");
      return;
    }
    if (page == GOALS) {
      drawTitle(g, "Goals");
      HabitID list[HABIT_COUNT];
      int n = enabledList(list);
      if (!n) textCentre(g, 130, 1, col::GREY, "No habits on: B goes on");
      const int RH = 26;
      int y = BODY_Y + 2, shown = 0, first = window(n, RH, y, shown);
      for (int i = first; i < first + shown; i++, y += RH) {
        HabitID h = list[i];
        bool s = i == sel;
        uint16_t bg = s && editing ? col::WARN : s ? col::ACCENT : col::BLACK;
        g.fillRect(0, y, SCREEN_W, RH - 2, bg);
        uint16_t fg = s ? col::BLACK : col::WHITE;
        drawHabitIcon(g, h, 14, y + RH / 2 - 1, 7);
        habitGoalText(h, habitConfig(h).goal, v, sizeof v);
        bool tight = textW(HABIT_NAMES[h], 1) + 34 + textW(v, 1) > SCREEN_W - 8;
        if (tight) { char *d = strstr(v, " a day"); if (d) *d = 0; }
        textAt(g, 28, y + 8, 1, fg, HABIT_NAMES[h]);
        textRight(g, SCREEN_W - 8, y + 9, 1, fg, v);
      }
      more(g, first, shown, n, RH);
      if (editing) drawKeys(g, "turn", "change", "click", "done");
      else drawKeys(g, "click", "change", "B", "next", "A", "back");
      return;
    }
    // HOURS
    drawTitle(g, "Waking hours");
    textCentre(g, 90, 2, col::WHITE, "07:00-23:00");
    textCentre(g, 136, 1, col::GREY, "Reminders only come while you're up.");
    textCentre(g, 156, 1, col::GREY, "When you put the pet to bed in the");
    textCentre(g, 170, 1, col::GREY, "Bedroom, it learns your real hours.");
    textCentre(g, 210, 2, col::GOLD, "Ready for an egg?");
    dots(g);
    drawKeys(g, "B", "let's go!", "A", "back");
  }
} setupScreen;

Screen *scrHome = &homeScreen;
Screen *scrFloorPlan = &floorPlan;
Screen *scrSettings = &settingsScreen;
Screen *scrSetClock = &setClockScreen;
Screen *scrStatus = &statusScreen;
Screen *scrHatch = &hatchScreen;
Screen *scrName = &nameScreen;
Screen *scrEvolve = &evolveScreen;
Screen *scrHabits = &habitListScreen;
Screen *scrHabitEdit = &habitEditScreen;
Screen *scrHabitRoom = &habitRoomScreen;
Screen *scrBedroom = &habitRoomScreen;
Screen *scrSleepPick = &sleepPickScreen;
Screen *scrGoodnight = &goodnightScreen;
Screen *scrLibrary = &libraryScreen;
Screen *scrFocus = &focusScreen;
Screen *scrSetup = &setupScreen;
int habitRoomSlot() { return habitRoomScreen.room; }
int habitRoomSlotOf(int k) { return k == 0 ? R_KITCHEN : k == 1 ? R_BATHROOM : R_BEDROOM; }
void habitRoomOpen(int slot) { habitRoomScreen.room = (Room)slot; app_push(&habitRoomScreen); }
const char *habitRoomName() { return ROOM_NAMES[habitRoomScreen.room]; }
