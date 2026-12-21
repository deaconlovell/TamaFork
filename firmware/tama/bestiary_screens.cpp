// The Bestiary in the Library (spec 19) and the end-of-cycle goodbye (spec 11.6).
//
//   My Pets: the pet being raised ("In progress"), then every pet that moved out, newest first.
//            The one picked stands on the stage at the top, with its overlays and its mood.
//   Species: every creature: raised ones by name, with who was raised; the rest as silhouettes.
//   Pet overview: scrolls; B flips the mood chart to check-ins a week; click: compare.
//   Compare: two pets side by side; turn picks the other pet; the better number is gold.
//   Farewell: a pet that moved out says goodbye at the next screen-on, then the egg hatches.
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "sound.h"
#include "bestiary.h"
#include "checkin.h"
#include "checkin_items.h"
#include "checkin_ui.h"
#include "checkin_icons.h"
#include "cycle_score.h"
#include "games.h"
#include "hal.h"
#include "items.h"
#include "overlay.h"
#include "pet.h"
#include "screens.h"
#include "species.h"
#include "sprite.h"
#include "ui.h"
#include "wear.h"

static const uint16_t PAPER = 0xFF7A, PAPER_DK = 0xEE73, INK = 0x3007, INK_SOFT = 0x7A8D, EDGE = 0x8A0A,
                      HILITE = 0xFEA9, ROW = 0xFFDC, STAGE_TOP = 0xA6DF, STAGE_BOT = 0xEF5F, FLOOR = 0xC5B1;

static void paperCard(Canvas &g, int x, int y, int w, int h, uint16_t fill = PAPER) {
  g.fillRoundRect(x, y, w, h, 8, EDGE);
  g.fillRoundRect(x + 2, y + 2, w - 4, h - 4, 7, fill);
}

// The feelings' colours (spec 19.2: happy yellow, anxious orange, calm blue; the rest are ours)
static uint16_t moodColour(int m) {
  static const uint16_t C[MOOD_COUNT] = {0xFEA0, 0x4C9F, 0xE8E4, 0xFC60, 0x6E7F, 0xFB56,
                                         0x9C9F, 0x9CF3, 0x5EE9, 0xC8AE, 0xFA8E, 0xBD96};
  return m >= 0 && m < MOOD_COUNT ? C[m] : col::GREY;
}

static const char *const MONTHS[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static void dayShort(int32_t day, char *buf, size_t n) {   // "Dec 3"
  char iso[16];
  dayIso(day, iso, sizeof iso);
  int y, m, d;
  if (sscanf(iso, "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12) { snprintf(buf, n, "?"); return; }
  snprintf(buf, n, "%s %d", MONTHS[m - 1], d);
}
static void datesOf(const BestiaryEntry &e, bool live, char *buf, size_t n) {   // "Dec 3 - Jan 1"
  char a[12], b[12];
  dayShort(e.born, a, sizeof a);
  if (live) { snprintf(buf, n, "%s - now", a); return; }
  dayShort(e.born + e.days - 1, b, sizeof b);
  snprintf(buf, n, "%s - %s", a, b);
}
// Small text in maxW pixels; right-aligned at x when right. Slides when live, else cut with ".." (decision 132).
static void textFit(Canvas &g, int x, int y, uint16_t c, const char *s, int maxW, bool right = false, bool live = false) {
  if (right) textBox(g, x - maxW, y, maxW, 1, c, s, live, TA_RIGHT);
  else textBox(g, x, y, maxW, 1, c, s, live);
}
static const char *speciesName(int d) { return d >= 1 && d <= SPECIES_COUNT ? SPECIES_NAME[d] : "?"; }

// The pet being raised, as an entry (scored so far). Worked out when a Bestiary screen opens.
static BestiaryEntry liveCache;
static bool liveOk = false;
static bool scoreLive(BestiaryEntry &e) {
  memset(&e, 0, sizeof e);
  if (!petAlive() || petNeedsHatch()) return false;
  CycleScores cs;
  cycleScore(habitState(), petBornDay(), petDay(), cs);
  e.days = (uint8_t)petDay();
  e.mood = cs.mood;
  e.nOverlays = cs.nOverlays;
  e.species = (int16_t)petSpecies();
  e.born = petBornDay();
  memcpy(e.overlay, cs.overlay, sizeof e.overlay);
  memcpy(e.score, cs.score, sizeof e.score);
  strncpy(e.name, petName(), NAME_MAX);
  return true;
}
static void refreshLive() { liveOk = scoreLive(liveCache); }
static bool liveEntry(BestiaryEntry &e) {
  if (liveOk) e = liveCache;
  return liveOk;
}

// ---------------------------------------------------------------- a pet on a little stage
// Loads the creature's art when asked for a different one; draws it with its overlays.
struct PetStage {
  Sprite own;
  int dex = -1, stage = -1;
  bool tried = false;
  void unload() { own.unload(); dex = -1; stage = -1; tried = false; }
  const Sprite *get(int d, int st) {
    if (petAlive() && d == petSpecies() && st == petStage() && petSprite().loaded) return &petSprite();
    if (d != dex || st != stage) {
      own.unload();
      dex = d;
      stage = st;
      tried = false;
    }
    if (!own.loaded && !tried) { tried = true; own.load((int16_t)d, (uint8_t)st); }
    return own.loaded ? &own : nullptr;
  }
  // Draws it standing at (cx, ground), `scale` big. act: what it does (falls back to idle).
  // nOv overlays, each faded in by fade[i] (0..256); silhouette: unraised species.
  void draw(Canvas &g, int d, int st, uint8_t act, int cx, int ground, float scale, const uint8_t *ov, int nOv,
            const int *fade, bool silhouette, uint32_t t, int head = 0, int eyes = 0, int neck = 0, int held = 0) {
    const Sprite *s = get(d, st);
    if (!s) {   // no art (no card): a round placeholder
      g.fillCircle(cx, ground - 24, 22, silhouette ? 0x31A6 : 0xFD20);
      textMid(g, cx, ground - 24, 2, col::WHITE, "?");
      return;
    }
    uint8_t a = s->has(act) ? act : ACT_IDLE;
    if (!s->has(a)) return;
    bool flip = spriteFacesLeft(*s, a);   // they all face right on the stage
    uint8_t f = s->frameAt(a, t);
    float sc = flip ? -scale : scale;
    OverlayPlace p = {s, a, f, cx, ground, sc};
    if (!silhouette)
      for (int i = 0; i < nOv; i++) overlayBehind(g, p, ov[i], t, fade ? fade[i] : 256);
    if (silhouette) spriteTint(40, 40, 70);
    spriteDrawScaled(g, *s, a, f, cx, ground, sc, 0, 0, SCREEN_W, SCREEN_H);
    if (silhouette) { spriteTint(256, 256, 256); return; }
    if (head || eyes || neck || held) {
      wearShowItems(head, eyes, neck, held);
      wearDraw(g, *s, a, f, cx, ground, flip, 256, 256, 256, scale);
      wearShowItems(-1, -1, -1);
    }
    for (int i = 0; i < nOv; i++) overlayFront(g, p, ov[i], t, fade ? fade[i] : 256);
  }
};

static void stageBox(Canvas &g, int x, int y, int w, int h) {
  g.fillRoundRect(x, y, w, h, 8, EDGE);
  for (int j = 2; j < h - 2; j++) {   // a soft sky, then a floor
    int k = j * 256 / h;
    uint16_t c = j < h - 18 ? (uint16_t)(((((STAGE_TOP >> 11) * (256 - k) + (STAGE_BOT >> 11) * k) >> 8) << 11) |
                                         (((((STAGE_TOP >> 5) & 63) * (256 - k) + ((STAGE_BOT >> 5) & 63) * k) >> 8) << 5) |
                                         (((STAGE_TOP & 31) * (256 - k) + (STAGE_BOT & 31) * k) >> 8))
                            : FLOOR;
    int inset = (j < 6 || j > h - 7) ? 4 : 2;
    g.fillRect(x + inset, y + j, w - 2 * inset, 1, c);
  }
  g.fillRect(x + 4, y + h - 18, w - 8, 1, 0xA48D);
}

// ---------------------------------------------------------------- the pet overview (spec 19.2)
static PetSummary sumA, sumB;
static Screen *compareScreen();
static int petListCount();
static bool petListAt(int i, BestiaryEntry &e, int &id);   // i 0 = the newest; id 0 = the pet being raised

struct OverviewScreen : Screen {
  int id = 0;
  int scroll = 0, total = 0;
  bool perWeek = false;   // the mood chart shows check-ins a week
  bool ok = false;
  PetStage stage;
  uint32_t t0 = 0;
  OverviewScreen() : Screen("Pet overview") {}
  void open(int petId) { id = petId; }
  void enter() override {
    refreshLive();
    scroll = 0;
    perWeek = false;
    t0 = hal_millis();
    ok = bestiarySummary(id, sumA);
  }
  void leave() override { stage.unload(); }
  bool canCompare() const { return petListCount() > 1; }
  bool event(Ev e) override {
    int view = HINT_Y - (HUD_H + 4);
    int maxS = total > view ? total - view : 0;
    if (e == EV_CW) { scroll = scroll + 28 > maxS ? maxS : scroll + 28; return true; }
    if (e == EV_CCW) { scroll = scroll > 28 ? scroll - 28 : 0; return true; }
    if (e == EV_B) { perWeek = !perWeek; return true; }
    if (e == EV_CLICK && canCompare()) { app_push(compareScreen()); return true; }
    if (e == EV_A) { app_pop(); return true; }
    return false;
  }
  bool animate(uint32_t now) override { (void)now; return true; }   // the pet walks in place

  // sections: each draws at y (screen) and returns its height; y < -1000: only measure
  int header(Canvas &g, int y, bool draw) {
    const int h = 118;
    if (!draw) return h;
    const BestiaryEntry &e = sumA.e;
    paperCard(g, 8, y, SCREEN_W - 16, h);
    stageBox(g, 14, y + 8, 104, h - 16);
    int st = sumA.live ? petStage() : 2;
    uint8_t act = e.mood < MOOD_COUNT && !sumA.live ? moodAction((PetMood)e.mood) : ACT_WALKR;
    if (sumA.live) act = ACT_IDLE;
    stage.draw(g, e.species, st, act, 66, y + h - 20, 0.75f, sumA.live ? nullptr : e.overlay,
               sumA.live ? 0 : e.nOverlays, nullptr, false, hal_millis() - t0, sumA.head, sumA.eyes, sumA.neck, sumA.held);
    char buf[40];
    const int W = SCREEN_W - 16 - 126;   // the card's right edge
    if (textW(e.name, 2) <= W) textAt(g, 126, y + 14, 2, INK, e.name);
    else textBox(g, 126, y + 18, W, 1, INK, e.name, true);
    textBox(g, 126, y + 36, W, 1, INK_SOFT, speciesName(e.species), true);
    datesOf(e, sumA.live, buf, sizeof buf);
    textBox(g, 126, y + 52, W, 1, INK, buf, true);
    if (sumA.live) snprintf(buf, sizeof buf, "Day %d of 30", e.days);
    else snprintf(buf, sizeof buf, "Lived %d days", e.days);
    textAt(g, 126, y + 68, 1, INK_SOFT, buf);
    if (sumA.live) textAt(g, 126, y + 86, 1, 0xC0E4, "In progress");
    return h;
  }
  int summary(Canvas &g, int y, bool draw) {
    const BestiaryEntry &e = sumA.e;
    int n = sumA.live ? 0 : e.nOverlays;
    int h = 58 + (n ? n * 16 : 14);
    if (!draw) return h;
    paperCard(g, 8, y, SCREEN_W - 16, h);
    textAt(g, 18, y + 12, 1, EDGE, "SUMMARY");
    char buf[48];
    if (e.mood < MOOD_COUNT) {
      drawCkIcon(g, CKI_FACE0 + e.mood, 34, y + 36);
      snprintf(buf, sizeof buf, "Mostly %s", MOOD_LABELS[e.mood]);
      textAt(g, 56, y + 30, 1, INK, buf);
      textAt(g, 56, y + 43, 1, INK_SOFT, sumA.checkins ? "its dominant mood" : "no check-ins");
    }
    int yy = y + 62;
    if (sumA.live) textAt(g, 18, yy, 1, INK_SOFT, "Overlays come at day 30");
    else if (!n) textAt(g, 18, yy, 1, INK_SOFT, "No overlays: all in the middle");
    for (int i = 0; i < n; i++, yy += 16) {
      overlayBadge(g, e.overlay[i], 24, yy + 3, 5);
      textAt(g, 36, yy, 1, INK, overlayName(e.overlay[i]));
    }
    return h;
  }
  int habits(Canvas &g, int y, bool draw) {
    const BestiaryEntry &e = sumA.e;
    int n = 0;
    for (int hb = 0; hb < HABIT_COUNT; hb++) if (e.score[hb] != SCORE_NONE) n++;
    int h = 28 + (n ? n * 18 : 14);
    if (!draw) return h;
    paperCard(g, 8, y, SCREEN_W - 16, h);
    textAt(g, 18, y + 12, 1, EDGE, "HABITS");
    int yy = y + 28;
    if (!n) textAt(g, 18, yy, 1, INK_SOFT, "No habits were on");
    char buf[8];
    for (int hb = 0; hb < HABIT_COUNT; hb++) {
      int s = e.score[hb];
      if (s == SCORE_NONE) continue;
      drawHabitIcon(g, (uint8_t)hb, 22, yy + 3, 7);
      textAt(g, 34, yy, 1, INK, HABIT_NAMES[hb]);
      int bx = 104, bw = 70;
      g.fillRoundRect(bx, yy - 3, bw, 9, 4, PAPER_DK);
      uint16_t c = s >= OVERLAY_GOOD_AT ? 0x4E89 : s <= OVERLAY_BAD_AT ? 0xF2AB : 0xFDA0;
      if (s > 0) g.fillRoundRect(bx, yy - 3, 4 + (bw - 4) * s / 100, 9, 4, c);
      snprintf(buf, sizeof buf, "%d%%", s);
      textRight(g, 208, yy, 1, INK, buf);
      if (!sumA.live) {   // + good, x bad, - in between
        if (s >= OVERLAY_GOOD_AT) { g.fillRect(213, yy + 1, 7, 2, 0x2C85); g.fillRect(215, yy - 1, 3, 6, 0x2C85); }
        else if (s <= OVERLAY_BAD_AT) { for (int k = 0; k < 6; k++) { g.fillRect(213 + k, yy - 1 + k, 2, 1, 0xC0E4); g.fillRect(218 - k, yy - 1 + k, 2, 1, 0xC0E4); } }
        else g.fillRect(213, yy + 1, 7, 2, INK_SOFT);
      }
      yy += 18;
    }
    return h;
  }
  int moods(Canvas &g, int y, bool draw) {
    const int h = 100;
    if (!draw) return h;
    paperCard(g, 8, y, SCREEN_W - 16, h);
    int days = sumA.e.days < SUMMARY_DAYS ? sumA.e.days : SUMMARY_DAYS;
    char buf[40];
    if (perWeek) {   // the month's check-ins: 3 rows of 10 days, each in the colour of its feeling
      int n = 0;
      for (int d = 0; d < days; d++) n += sumA.moodDay[d] < MOOD_COUNT;
      snprintf(buf, sizeof buf, "CHECK-INS  %d OF %d", n, days);
      textAt(g, 18, y + 12, 1, EDGE, buf);
      textRight(g, 222, y + 12, 1, INK_SOFT, "B: flip");
      for (int d = 0; d < SUMMARY_DAYS; d++) {
        int x = 20 + (d % 10) * 20, yy = y + 26 + (d / 10) * 22;
        if (d >= days) { g.drawRoundRect(x, yy, 18, 18, 4, PAPER_DK); continue; }   // still to come
        uint8_t m = sumA.moodDay[d];
        if (m < MOOD_COUNT) {
          g.fillRoundRect(x, yy, 18, 18, 4, moodColour(m));
          g.fillRect(x + 5, yy + 9, 2, 2, INK);   // a tick
          g.fillRect(x + 7, yy + 11, 2, 2, INK);
          g.fillRect(x + 9, yy + 9, 2, 2, INK);
          g.fillRect(x + 11, yy + 7, 2, 2, INK);
        } else {
          g.fillRoundRect(x, yy, 18, 18, 4, PAPER_DK);
        }
      }
      return h;
    }
    textAt(g, 18, y + 12, 1, EDGE, "MOOD BY WEEK");
    textRight(g, 222, y + 12, 1, INK_SOFT, "B: flip");
    for (int w = 0; w < 5; w++) {
      int cx = 40 + w * 40;
      int n[MOOD_COUNT] = {}, best = -1;
      for (int d = w * 7; d < w * 7 + 7 && d < days; d++)
        if (sumA.moodDay[d] < MOOD_COUNT) n[sumA.moodDay[d]]++;
      for (int m = 0; m < MOOD_COUNT; m++) if (n[m] && (best < 0 || n[m] >= n[best])) best = m;   // a tie: the later mood in the list
      snprintf(buf, sizeof buf, "W%d", w + 1);
      textMid(g, cx, y + 88, 1, w * 7 < days ? INK : PAPER_DK, buf);
      if (best >= 0) {
        g.fillCircle(cx, y + 54, 17, moodColour(best));
        drawCkIcon(g, CKI_FACE0 + best, cx, y + 54);
      } else {
        g.drawCircle(cx, y + 54, 12, PAPER_DK);
      }
    }
    return h;
  }
  // a day's square in a strip: how much of the goal was done
  static uint16_t dayColour(int hb, uint16_t done, uint16_t goal) {
    if (!goal) return 0xDEDB;                                   // off that day
    float want = (hb == HABIT_SHOWER || hb == HABIT_TIDY) ? 24.0f / goal : goal;
    if (done >= want) return 0x4E89;
    return done ? 0xFDA0 : 0xF2AB;
  }
  int detail(Canvas &g, int y, bool draw) {
    int n = 0;
    int days = sumA.e.days < SUMMARY_DAYS ? sumA.e.days : SUMMARY_DAYS;
    bool on[HABIT_COUNT] = {};
    for (int hb = 0; hb < HABIT_COUNT; hb++)
      for (int d = 0; d < days; d++) if (sumA.goal[hb][d]) { on[hb] = true; n++; break; }
    int h = 28 + (n ? n * 14 : 14);
    if (!draw) return h;
    paperCard(g, 8, y, SCREEN_W - 16, h);
    textAt(g, 18, y + 12, 1, EDGE, "EVERY DAY");
    int yy = y + 28;
    if (!n) textAt(g, 18, yy, 1, INK_SOFT, "No habits were on");
    for (int hb = 0; hb < HABIT_COUNT; hb++) {
      if (!on[hb]) continue;
      drawHabitIcon(g, (uint8_t)hb, 22, yy + 3, 6);
      for (int d = 0; d < SUMMARY_DAYS; d++) {
        int x = 34 + d * 6;
        if (d < days) g.fillRect(x, yy - 2, 5, 10, dayColour(hb, sumA.daily[hb][d], sumA.goal[hb][d]));
        else g.drawRect(x, yy - 2, 5, 10, PAPER_DK);
      }
      yy += 14;
    }
    return h;
  }
  int moments(Canvas &g, int y, bool draw) {
    char lines[6][44];
    int n = 0;
    if (sumA.bestGame >= 0) snprintf(lines[n++], 44, "Best game: %s %d", gameName((GameID)sumA.bestGame), sumA.bestScore);
    else snprintf(lines[n++], 44, "No games played");
    snprintf(lines[n++], 44, "Coins earned: %ld", (long)sumA.coins);
    snprintf(lines[n++], 44, "Focus: %ldh %02ldm", (long)(sumA.focusMin / 60), (long)(sumA.focusMin % 60));
    if (sumA.bestWaterDay >= 0) {
      char d[12];
      dayShort(sumA.e.born + sumA.bestWaterDay, d, sizeof d);
      snprintf(lines[n++], 44, "Best water day: %d on %s", sumA.bestWater, d);
    }
    bool steps = false;
    for (int d = 0; d < SUMMARY_DAYS; d++) if (sumA.goal[HABIT_STEPS][d]) steps = true;
    if (steps) snprintf(lines[n++], 44, "Steps: %ld", (long)sumA.steps);
    snprintf(lines[n++], 44, "Showers %ld, tidies %ld", (long)sumA.showers, (long)sumA.tidies);
    int h = 28 + n * 15;
    if (!draw) return h;
    paperCard(g, 8, y, SCREEN_W - 16, h);
    textAt(g, 18, y + 12, 1, EDGE, "TOP MOMENTS");
    for (int i = 0; i < n; i++) textAt(g, 18, y + 28 + i * 15, 1, INK, lines[i]);
    return h;
  }
  int cycle(Canvas &g, int y, bool draw) {
    if (!sumA.checkins) return 0;
    int painDays = 0, painSum = 0;
    for (int d = 0; d < SUMMARY_DAYS; d++) if (sumA.pain[d]) { painDays++; painSum += sumA.pain[d]; }
    int h = 28 + 20 + sumA.nSymptoms * 15 + 15;
    if (!draw) return h;
    paperCard(g, 8, y, SCREEN_W - 16, h);
    textAt(g, 18, y + 12, 1, EDGE, "CYCLE");
    static const uint16_t FLOW[6] = {0xFF1B, 0xFD96, 0xFB8E, 0xE1C7, 0xB0C4, 0x7802};
    int days = sumA.e.days < SUMMARY_DAYS ? sumA.e.days : SUMMARY_DAYS;
    for (int d = 0; d < SUMMARY_DAYS; d++) {
      int x = 34 + d * 6;
      if (d < days && sumA.flow[d] < 6) g.fillRect(x, y + 26, 5, 10, FLOW[sumA.flow[d]]);
      else g.drawRect(x, y + 26, 5, 10, PAPER_DK);
    }
    g.fillCircle(22, y + 31, 4, FLOW[3]);
    int yy = y + 48;
    char buf[48];
    for (int i = 0; i < sumA.nSymptoms; i++, yy += 15) {
      snprintf(buf, sizeof buf, "%s (%d day%s)", CK_ITEMS[sumA.symptom[i]].label, sumA.symptomDays[i],
               sumA.symptomDays[i] == 1 ? "" : "s");
      textAt(g, 18, yy, 1, INK, buf);
    }
    if (painDays) snprintf(buf, sizeof buf, "Pain: about %d/10 on %d day%s", (painSum + painDays / 2) / painDays, painDays,
                           painDays == 1 ? "" : "s");
    else snprintf(buf, sizeof buf, "No pain logged");
    textAt(g, 18, yy, 1, INK_SOFT, buf);
    return h;
  }
  int room(Canvas &g, int y, bool draw) {
    const int h = 58;
    if (!draw) return h;
    paperCard(g, 8, y, SCREEN_W - 16, h);
    textAt(g, 18, y + 12, 1, EDGE, sumA.live ? "ITS ROOMS" : "ITS ROOMS, MOVING DAY");
    const Item *w = itemById(sumA.wallpaper), *f = itemById(sumA.flooring);
    char buf[48];
    snprintf(buf, sizeof buf, "Walls: %s", w ? w->name : "the first ones");
    textAt(g, 18, y + 28, 1, INK, buf);
    snprintf(buf, sizeof buf, "Floor: %s", f ? f->name : "the first one");
    textAt(g, 18, y + 43, 1, INK, buf);
    return h;
  }
  int compare(Canvas &g, int y, bool draw) {
    if (!canCompare()) return 0;
    const int h = 30;
    if (!draw) return h;
    g.fillRoundRect(40, y + 2, SCREEN_W - 80, 24, 12, EDGE);
    g.fillRoundRect(42, y + 4, SCREEN_W - 84, 20, 10, HILITE);
    textMid(g, SCREEN_W / 2, y + 14, 1, INK, "Compare pets >");
    return h;
  }
  int layout(Canvas &g, int y0, bool draw) {
    int y = y0;
    int (OverviewScreen::*secs[])(Canvas &, int, bool) = {&OverviewScreen::header, &OverviewScreen::summary,
                                                          &OverviewScreen::habits, &OverviewScreen::moods,
                                                          &OverviewScreen::detail, &OverviewScreen::moments,
                                                          &OverviewScreen::cycle, &OverviewScreen::room,
                                                          &OverviewScreen::compare};
    for (auto s : secs) {
      int h = (this->*s)(g, y, false);
      if (!h) continue;
      if (draw && y + h > HUD_H && y < HINT_Y) (this->*s)(g, y, true);
      y += h + 6;
    }
    return y - y0;
  }
  void draw(Canvas &g) override {
    if (!app_backdrop()) g.fillScreen(0x4A2B);
    if (!ok) {
      textCentreOutlined(g, 150, 1, col::WHITE, INK, "This pet's record is missing");
      drawKeys(g, "A", "back");
      return;
    }
    total = layout(g, 0, false);
    layout(g, HUD_H + 4 - scroll, true);
    if (canCompare()) drawKeys(g, "turn", "scroll", "B", "flip", "click", "compare", "A", "back");
    else drawKeys(g, "turn", "scroll", "B", "flip chart", "A", "back");
  }
} overviewScreen;

// ---------------------------------------------------------------- compare (spec 19.3)
struct CompareScreen : Screen {
  int bIdx = 0;      // the other pet: its place in the list
  int aIdx = 0;
  bool okB = false;
  CompareScreen() : Screen("Compare") {}
  void pickB() {
    BestiaryEntry e;
    int id;
    okB = petListAt(bIdx, e, id) && bestiarySummary(id, sumB);
  }
  void enter() override {
    refreshLive();
    aIdx = 0;
    BestiaryEntry e;
    int id;
    for (int i = 0; i < petListCount(); i++)
      if (petListAt(i, e, id) && id == overviewScreen.id) aIdx = i;
    bIdx = (aIdx + 1) % petListCount();   // the next most recent (or the newest, from the oldest)
    pickB();
  }
  bool event(Ev e) override {
    int n = petListCount();
    if (n < 2) return e == EV_A ? (app_pop(), true) : false;
    if (e == EV_CW || e == EV_CCW || e == EV_CLICK) {
      do bIdx = (bIdx + (e == EV_CCW ? n - 1 : 1)) % n; while (bIdx == aIdx);
      pickB();
      return true;
    }
    if (e == EV_A) { app_pop(); return true; }
    return false;
  }
  // a row: label, A's value and B's; the higher number (when both have one) goes gold
  void row(Canvas &g, int y, const char *label, const char *a, const char *b, long va, long vb, bool cmp) {
    textAt(g, 16, y, 1, INK, label);
    bool aWin = cmp && va > vb, bWin = cmp && vb > va;
    if (aWin) g.fillRoundRect(110, y - 5, 54, 14, 5, HILITE);
    if (bWin) g.fillRoundRect(170, y - 5, 54, 14, 5, HILITE);
    textRight(g, 160, y, 1, aWin ? INK : INK_SOFT, a);
    textRight(g, 220, y, 1, bWin ? INK : INK_SOFT, b);
  }
  void draw(Canvas &g) override {
    if (!app_backdrop()) g.fillScreen(0x4A2B);
    const PetSummary &A = sumA, &B = sumB;
    int y = HUD_H + 4;
    paperCard(g, 8, y, SCREEN_W - 16, HINT_Y - y - 4);
    textAt(g, 16, y + 12, 1, EDGE, "COMPARE");
    textFit(g, 160, y + 12, INK, A.e.name, 52, true, true);
    textFit(g, 220, y + 12, INK, okB ? B.e.name : "-", 52, true, true);
    textFit(g, 160, y + 25, INK_SOFT, speciesName(A.e.species), 52, true, true);
    if (okB) textFit(g, 220, y + 25, INK_SOFT, speciesName(B.e.species), 52, true, true);
    g.fillRect(14, y + 34, SCREEN_W - 28, 1, PAPER_DK);
    y += 46;
    char a[24], b[24];
    for (int hb = 0; hb < HABIT_COUNT; hb++) {
      int sa = A.e.score[hb], sb = okB ? B.e.score[hb] : SCORE_NONE;
      if (sa == SCORE_NONE && sb == SCORE_NONE) continue;
      snprintf(a, sizeof a, sa == SCORE_NONE ? "-" : "%d%%", sa);
      snprintf(b, sizeof b, sb == SCORE_NONE ? "-" : "%d%%", sb);
      row(g, y, HABIT_NAMES[hb], a, b, sa, sb, sa != SCORE_NONE && sb != SCORE_NONE);
      y += 15;
    }
    y += 3;
    row(g, y, "Mood", A.e.mood < MOOD_COUNT ? MOOD_LABELS[A.e.mood] : "-",
        okB && B.e.mood < MOOD_COUNT ? MOOD_LABELS[B.e.mood] : "-", 0, 0, false);
    y += 15;
    snprintf(a, sizeof a, A.bestScore >= 0 ? "%d" : "-", A.bestScore);
    snprintf(b, sizeof b, okB && B.bestScore >= 0 ? "%d" : "-", B.bestScore);
    row(g, y, "Best game", a, b, A.bestScore, B.bestScore, okB);
    y += 15;
    snprintf(a, sizeof a, "%ld", (long)A.coins);
    snprintf(b, sizeof b, okB ? "%ld" : "-", (long)B.coins);
    row(g, y, "Coins earned", a, b, A.coins, B.coins, okB);
    y += 15;
    snprintf(a, sizeof a, "%ldh %02ldm", (long)(A.focusMin / 60), (long)(A.focusMin % 60));
    if (okB) snprintf(b, sizeof b, "%ldh %02ldm", (long)(B.focusMin / 60), (long)(B.focusMin % 60));
    else snprintf(b, sizeof b, "-");
    row(g, y, "Focus", a, b, A.focusMin, B.focusMin, okB);
    drawKeys(g, "turn", "other pet", "A", "back");
  }
} compareScreenObj;
static Screen *compareScreen() { return &compareScreenObj; }

// ---------------------------------------------------------------- the list (spec 19.1)
static int petListCount() {
  BestiaryEntry e;
  return bestiaryCount() + (liveEntry(e) ? 1 : 0);
}
static bool petListAt(int i, BestiaryEntry &e, int &id) {
  BestiaryEntry live;
  bool hasLive = liveEntry(live);
  if (hasLive && i == 0) { e = live; id = 0; return true; }
  int k = bestiaryCount() - 1 - (i - (hasLive ? 1 : 0));   // newest first
  if (!bestiaryAt(k, e)) return false;
  id = e.id;
  return true;
}

struct BestiaryScreen : Screen {
  const char *music() const override { return "bestiary"; }
  static const int ROWS_Y = HUD_H + 130, ROW_H = 36, ROWS = 4, STAGE_H = 96;
  int tab = 0;                       // 0 My Pets, 1 Species
  int sel[2] = {0, 0}, top[2] = {0, 0};
  int shown = -1;                    // the row whose pet is on the stage
  uint32_t movedAt = 0, t0 = 0;
  PetStage stage;
  BestiaryEntry cur;
  int curId = 0;
  bool hasCur = false;
  // the species tab: how many of each were raised, and the count raised
  static uint8_t raised[SPECIES_COUNT + 1];
  int nRaised = 0;
  BestiaryScreen() : Screen("Bestiary") {}

  int count() const { return tab == 0 ? petListCount() : SPECIES_COUNT; }
  void tally() {
    memset(raised, 0, sizeof raised);
    BestiaryEntry e;
    for (int i = 0; i < bestiaryCount(); i++)
      if (bestiaryAt(i, e) && e.species >= 1 && e.species <= SPECIES_COUNT && raised[e.species] < 255) raised[e.species]++;
    if (liveEntry(e) && raised[e.species] < 255) raised[e.species]++;
    nRaised = 0;
    for (int d = 1; d <= SPECIES_COUNT; d++) if (raised[d]) nRaised++;
  }
  void enter() override {
    refreshLive();
    tally();
    for (int t = 0; t < 2; t++) { if (sel[t] >= (t ? SPECIES_COUNT : petListCount())) sel[t] = top[t] = 0; }
    shown = -1;
    movedAt = 0;
    t0 = hal_millis();
  }
  void leave() override { stage.unload(); }
  void moved() { movedAt = hal_millis(); }
  bool event(Ev e) override {
    int n = count();
    int &s = sel[tab], &tp = top[tab];
    if ((e == EV_CW || e == EV_CCW) && n) {
      s = (s + (e == EV_CW ? 1 : n - 1)) % n;
      if (s < tp) tp = s;
      if (s >= tp + ROWS) tp = s - ROWS + 1;
      moved();
      return true;
    }
    if (e == EV_B) { tab ^= 1; shown = -1; moved(); return true; }
    if (e == EV_CLICK) {
      if (tab == 0 && n) {
        BestiaryEntry en;
        int id;
        if (petListAt(s, en, id)) { overviewScreen.open(id); app_push(&overviewScreen); }
      } else if (tab == 1) {   // a raised species: its newest pet
        int d = s + 1;
        for (int i = 0; i < petListCount(); i++) {
          BestiaryEntry en;
          int id;
          if (petListAt(i, en, id) && en.species == d) { overviewScreen.open(id); app_push(&overviewScreen); break; }
        }
      }
      return true;
    }
    if (e == EV_A) { app_pop(); return true; }
    return false;
  }
  bool animate(uint32_t now) override { (void)now; return true; }

  void drawTabs(Canvas &g, int y) {
    const char *L[2] = {"My Pets", "Species"};
    for (int t = 0; t < 2; t++) {
      int x = 10 + t * 112, w = 108;
      bool on = t == tab;
      g.fillRoundRect(x, y, w, 22, 10, on ? EDGE : 0x6A4D);
      g.fillRoundRect(x + 2, y + 2, w - 4, 18, 9, on ? HILITE : 0x9C51);
      textMid(g, x + w / 2, y + 11, 1, on ? INK : 0x4208, L[t]);
    }
  }
  void draw(Canvas &g) override {
    if (!app_backdrop()) g.fillScreen(0x4A2B);
    uint32_t now = hal_millis();
    int y = HUD_H + 4;
    drawTabs(g, y);
    y += 26;
    // the stage: the picked pet (once the knob rests, so a fast turn doesn't load every creature on the way)
    stageBox(g, 10, y, SCREEN_W - 20, STAGE_H);
    int n = count();
    int s = sel[tab];
    bool settle = now - movedAt > 220;
    if (settle) shown = s;
    char buf[48];
    if (tab == 0) {
      BestiaryEntry e;
      int id = 0;
      if (shown >= 0 && n && petListAt(shown, e, id)) {
        bool live = id == 0;
        stage.draw(g, e.species, live ? petStage() : 2, live ? ACT_IDLE : ACT_WALKR, SCREEN_W / 2, y + STAGE_H - 16, 0.7f,
                   live ? nullptr : e.overlay, live ? 0 : e.nOverlays, nullptr, false, now - t0);
        if (!live && e.mood < MOOD_COUNT) drawCkIcon(g, CKI_FACE0 + e.mood, SCREEN_W - 36, y + 22);
      }
      if (!n) textCentre(g, y + 44, 1, INK, "No pets yet");
    } else {
      int d = (shown >= 0 ? shown : s) + 1;
      if (shown >= 0) stage.draw(g, d, 2, ACT_IDLE, SCREEN_W / 2, y + STAGE_H - 16, 0.7f, nullptr, 0, nullptr, !raised[d], now - t0);
      snprintf(buf, sizeof buf, "Raised %d / %d", nRaised, SPECIES_COUNT);
      textOutlined(g, 18, y + 10, 1, col::WHITE, INK, buf);
    }
    // the rows
    y = ROWS_Y;
    for (int r = 0; r < ROWS; r++) {
      int i = top[tab] + r;
      if (i >= n) break;
      int ry = y + r * ROW_H;
      bool on = i == s;
      g.fillRoundRect(10, ry, SCREEN_W - 20, ROW_H - 3, 7, on ? EDGE : 0x7A8D);
      g.fillRoundRect(12, ry + 2, SCREEN_W - 24, ROW_H - 7, 6, on ? HILITE : ROW);
      if (tab == 0) {
        BestiaryEntry e;
        int id;
        if (!petListAt(i, e, id)) continue;
        textFit(g, 20, ry + 8, INK, e.name, SCREEN_W - 44 - e.nOverlays * 12, false, on);
        if (id == 0) snprintf(buf, sizeof buf, "%s, in progress", speciesName(e.species));
        else {
          char d[24];
          datesOf(e, false, d, sizeof d);
          snprintf(buf, sizeof buf, "%s, %s", speciesName(e.species), d);
        }
        textFit(g, 20, ry + 21, INK_SOFT, buf, SCREEN_W - 44, false, on);
        if (id)
          for (int k = 0; k < e.nOverlays; k++) overlayBadge(g, e.overlay[k], SCREEN_W - 26 - k * 12, ry + 9, 4);
      } else {
        int d = i + 1;
        snprintf(buf, sizeof buf, "#%03d %s", d, raised[d] ? speciesName(d) : "???");
        textAt(g, 20, ry + 8, 1, raised[d] ? INK : INK_SOFT, buf);
        if (raised[d]) {   // who was raised
          buf[0] = 0;
          size_t len = 0;
          for (int k = 0; k < petListCount() && len < 30; k++) {
            BestiaryEntry e;
            int id;
            if (!petListAt(k, e, id) || e.species != d) continue;
            len += snprintf(buf + len, sizeof buf - len, "%s%s", len ? ", " : "", e.name);
          }
          textFit(g, 20, ry + 21, INK_SOFT, buf, SCREEN_W - 44, false, on);
        } else textAt(g, 20, ry + 21, 1, INK_SOFT, "Not raised yet");
      }
    }
    if (n > ROWS) {   // where we are in the list
      int bh = ROWS * ROW_H - 4, th = bh * ROWS / n;
      if (th < 8) th = 8;
      int ty = ROWS_Y + (bh - th) * top[tab] / (n - ROWS);
      g.fillRoundRect(SCREEN_W - 7, ROWS_Y, 4, bh, 2, 0x4208);
      g.fillRoundRect(SCREEN_W - 7, ty, 4, th, 2, HILITE);
    }
    bool canOpen = tab == 0 ? n > 0 : raised[s + 1] != 0;
    drawKeys(g, "turn", "pick", "click", canOpen ? "open" : "-", "B", tab ? "my pets" : "species", "A", "back");
  }
} bestiaryScreen;
uint8_t BestiaryScreen::raised[SPECIES_COUNT + 1];

// ---------------------------------------------------------------- the goodbye (spec 11.6)
struct FarewellScreen : Screen {
  const char *music() const override { return "farewell"; }
  enum Phase { GROWN, OVERLAYS, CARD, MOVE_OUT, WALK, MOVED, DONE };
  int phase = GROWN;
  uint32_t at = 0, t0 = 0;
  BestiaryEntry e;
  int id = 0;
  bool ok = false;
  PetStage stage;
  PetSummary *sum = &sumB;
  FarewellScreen() : Screen("Farewell") {}
  bool showHud() const override { return false; }
  bool zoomable() const override { return false; }
  bool coversScreen() const override { return true; }

  uint32_t phaseMs() const {
    switch (phase) {
      case GROWN: return 2600;
      case OVERLAYS: return 700 + 1100 * e.nOverlays + 1300;   // each overlay, then the mood
      case CARD: return 5000;
      case MOVE_OUT: return 2800;
      case WALK: return 2600;
      case MOVED: return 3200;
      default: return 0;
    }
  }
  void go(int p, uint32_t now) { phase = p; at = now; }
  void enter() override {
    id = petFarewell();
    ok = false;
    memset(&e, 0, sizeof e);
    for (int i = 0; i < bestiaryCount(); i++) {
      BestiaryEntry x;
      if (bestiaryAt(i, x) && x.id == id) { e = x; ok = true; }
    }
    if (ok) bestiarySummary(id, *sum);
    t0 = hal_millis();
    soundPlay(SFX_CYCLE_END);
    go(ok ? GROWN : DONE, t0);
    app_block_sleep(true);   // it plays to the end without a touch
  }
  void leave() override { stage.unload(); app_block_sleep(false); }
  void finish() {
    petFarewellShown();
    app_pop();   // home: the new egg hatches next
  }
  bool event(Ev ev) override {
    if (ev == EV_CLICK || ev == EV_B || ev == EV_A) {   // on to the next part
      uint32_t now = hal_millis();
      if (phase >= MOVED) finish();
      else go(phase + 1, now);
    }
    return true;
  }
  bool animate(uint32_t now) override {
    if (phase == DONE) { finish(); return true; }
    if (now - at >= phaseMs()) {
      if (phase == MOVED) { finish(); return true; }
      go(phase + 1, now);
    }
    return true;
  }
  void sky(Canvas &g) {
    for (int y = 0; y < SCREEN_H; y++) {
      int k = y * 256 / SCREEN_H;
      int r = 70 + (250 - 70) * k / 256, gg = 60 + (170 - 60) * k / 256, b = 150 + (190 - 150) * k / 256;
      g.fillRect(0, y, SCREEN_W, 1, (uint16_t)(((r & 0xF8) << 8) | ((gg & 0xFC) << 3) | (b >> 3)));
    }
    for (int i = 0; i < 22; i++) g.fillRect((i * 53 + 17) % SCREEN_W, (i * 37 + 11) % 150, 1 + (i % 3 == 0), 1 + (i % 3 == 0), 0xFFDF);
    g.fillRect(0, 236, SCREEN_W, SCREEN_H - 236, 0x6D29);
    g.fillRect(0, 236, SCREEN_W, 3, 0x9EAD);
  }
  void words(Canvas &g, int y, const char *fmt) {
    char buf[64];
    snprintf(buf, sizeof buf, fmt, e.name);
    // two lines when long
    if (textW(buf, 1) <= SCREEN_W - 24) { textCentreOutlined(g, y, 1, col::WHITE, INK, buf); return; }
    char *sp = buf + strlen(buf) / 2;
    while (sp > buf && *sp != ' ') sp--;
    if (sp == buf) { textCentreOutlined(g, y, 1, col::WHITE, INK, buf); return; }
    *sp = 0;
    textCentreOutlined(g, y - 8, 1, col::WHITE, INK, buf);
    textCentreOutlined(g, y + 8, 1, col::WHITE, INK, sp + 1);
  }
  void draw(Canvas &g) override {
    sky(g);
    if (!ok) return;
    uint32_t now = hal_millis(), k = now - at, t = now - t0;
    int fade[OVERLAY_MAX] = {};
    int shownOv = 0;
    uint8_t act = ACT_IDLE;
    int cx = SCREEN_W / 2;
    if (phase >= OVERLAYS) {
      shownOv = e.nOverlays;
      for (int i = 0; i < e.nOverlays; i++) {
        long f = phase > OVERLAYS ? 256 : ((long)k - 700 - 1100 * i) * 256 / 900;
        fade[i] = f < 0 ? 0 : f > 256 ? 256 : (int)f;
      }
      bool moodOn = phase > OVERLAYS || k >= 700 + 1100u * e.nOverlays;
      if (moodOn && e.mood < MOOD_COUNT) act = moodAction((PetMood)e.mood);
    }
    if (phase == WALK || phase == MOVED) {
      act = ACT_WALKR;
      cx = SCREEN_W / 2 + (int)(phase == MOVED ? 400 : k * 80 / 1000);   // an easy stroll off to the right
    }
    int alpha = phase == GROWN ? (int)(k > 800 ? 256 : k * 256 / 800) : 256;
    if (phase != CARD && cx < SCREEN_W + 80) {
      if (alpha < 256) {   // it fades in: draw it over the sky, then let the sky back in
        stage.draw(g, e.species, 2, act, cx, 232, 1.0f, e.overlay, shownOv, fade, false, t, sum->head, sum->eyes, sum->neck);
        uint16_t *fb = g.getFramebuffer();
        for (int y = 100; y < 236; y++)
          for (int x = 40; x < 200; x++) {
            int kk = y * 256 / SCREEN_H;
            int r = 70 + (250 - 70) * kk / 256, gg = 60 + (170 - 60) * kk / 256, b = 150 + (190 - 150) * kk / 256;
            uint16_t skyc = (uint16_t)(((r & 0xF8) << 8) | ((gg & 0xFC) << 3) | (b >> 3));
            uint16_t &d = fb[y * SCREEN_W + x];
            if (d == skyc) continue;
            int dr = d >> 11, dg = (d >> 5) & 63, db = d & 31, sr = skyc >> 11, sg = (skyc >> 5) & 63, sb = skyc & 31;
            d = (uint16_t)(((sr + (dr - sr) * alpha / 256) << 11) | ((sg + (dg - sg) * alpha / 256) << 5) |
                           (sb + (db - sb) * alpha / 256));
          }
      } else {
        stage.draw(g, e.species, 2, act, cx, 232, 1.0f, e.overlay, shownOv, fade, false, t, sum->head, sum->eyes, sum->neck);
      }
    }
    switch (phase) {
      case GROWN:
        words(g, 60, "%s has finally grown up!");
        for (int i = 0; i < 14; i++) {   // confetti
          int x = (i * 47 + (int)(t / 9) * (i % 3 + 1)) % SCREEN_W, y = (i * 29 + (int)(t / 6) * (i % 2 + 1)) % 236;
          static const uint16_t C[4] = {0xFEA0, 0xFB56, 0x6E7F, 0x5EE9};
          g.fillRect(x, y, 3, 3, C[i % 4]);
        }
        break;
      case OVERLAYS: {
        words(g, 50, "%s has finally grown up!");
        int y = 262;
        for (int i = 0; i < e.nOverlays; i++)
          if (fade[i] > 128) {
            overlayBadge(g, e.overlay[i], 20 + (i % 2) * 112, y + (i / 2) * 16 + 3, 5);
            textBox(g, 30 + (i % 2) * 112, y + (i / 2) * 16, 104, 1, col::WHITE, overlayName(e.overlay[i]), true, TA_LEFT, INK);
          }
        if (!e.nOverlays) textCentreOutlined(g, y, 1, col::WHITE, INK, "No overlays: a balanced month");
        if (act != ACT_IDLE && e.mood < MOOD_COUNT) {
          char buf[32];
          snprintf(buf, sizeof buf, "Mostly %s", MOOD_LABELS[e.mood]);
          textCentreOutlined(g, 300, 1, HILITE, INK, buf);
        }
        break;
      }
      case CARD: {   // the habit scores, as bars
        int n = 0;
        for (int hb = 0; hb < HABIT_COUNT; hb++) if (e.score[hb] != SCORE_NONE) n++;
        int h = 40 + (n ? n * 18 : 16), y = (SCREEN_H - h) / 2;
        paperCard(g, 16, y, SCREEN_W - 32, h);
        char title[40];
        snprintf(title, sizeof title, "%s's 30 days", e.name);
        textMid(g, SCREEN_W / 2, y + 16, 1, INK, title);
        int yy = y + 36;
        if (!n) textMid(g, SCREEN_W / 2, yy, 1, INK_SOFT, "No habits were on");
        char buf[8];
        for (int hb = 0; hb < HABIT_COUNT; hb++) {
          int s = e.score[hb];
          if (s == SCORE_NONE) continue;
          drawHabitIcon(g, (uint8_t)hb, 32, yy + 3, 7);
          textAt(g, 44, yy, 1, INK, HABIT_NAMES[hb]);
          long grow = (long)k * 100 / 1200;   // the bars fill up
          int shownS = grow < s ? (int)grow : s;
          g.fillRoundRect(110, yy - 3, 64, 9, 4, PAPER_DK);
          uint16_t c = s >= OVERLAY_GOOD_AT ? 0x4E89 : s <= OVERLAY_BAD_AT ? 0xF2AB : 0xFDA0;
          if (shownS > 0) g.fillRoundRect(110, yy - 3, 4 + 60 * shownS / 100, 9, 4, c);
          snprintf(buf, sizeof buf, "%d%%", shownS);
          textRight(g, 214, yy, 1, INK, buf);
          yy += 18;
        }
        textCentreOutlined(g, 304, 1, col::WHITE, INK, "click: next");
        break;
      }
      case MOVE_OUT: words(g, 60, "I think it's time for %s to move out..."); break;
      case WALK: words(g, 60, "I think it's time for %s to move out..."); break;
      case MOVED:
        words(g, 120, "%s has moved into the Bestiary!");
        textCentreOutlined(g, 150, 1, HILITE, INK, "Library > Bestiary");
        break;
      default: break;
    }
  }
} farewellScreen;

Screen *scrBestiary = &bestiaryScreen;
Screen *scrFarewell = &farewellScreen;
