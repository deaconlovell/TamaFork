#include "tour.h"
// The daily check-in (spec 12) and the cycle dashboard (spec 13).
#include "checkin_ui.h"
#include "checkin_icons.h"
#include "cycle_tips.h"
#include "screens.h"
#include "room.h"
#include "ui.h"
#include "pet.h"
#include "games.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

static uint16_t c565(int r, int g, int b) { return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)); }
static const uint16_t PLUM = 0x28A4;  // outlines and ink
static const uint16_t TILE = 0xFF7E, TILE_ON = 0xFDFB, TILE_FOCUS = 0xFFDA, INK = 0x3109, INK_SOFT = 0x7310;

// ---------------------------------------------------------------- shared bits
int32_t checkinTodayDay() { return app_time_ok() ? tamaDay(app_now()) : -1; }
bool checkinToday(CheckIn &c) {
  int32_t d = checkinTodayDay();
  return d >= 0 && checkinGet(d, c);
}
bool checkinNudgeDue() {
  if (!app_time_ok() || cycleCfg().remindMin == 0xFFFF) return false;
  const DateTime &t = app_now();
  int m = t.h * 60 + t.mi;
  if (t.h < DAY_START_HOUR) m += 24 * 60;   // after midnight still counts as the evening before
  CheckIn c;
  return m >= cycleCfg().remindMin && !checkinToday(c);
}

void drawCkIcon(Canvas &g, int icon, int cx, int cy, int scale) {
  if (icon < 0 || icon >= CKI_TOTAL) return;
  const uint8_t *p = CK_ICON_DATA + CK_ICON_OFF[icon];
  int n = *p++;
  const uint8_t *pal = p, *px = p + 2 * n;
  int x0 = cx - 16 * scale, y0 = cy - 16 * scale;
  for (int y = 0; y < 32; y++)
    for (int x = 0; x < 32; x++) {
      int i = px[y * 32 + x];
      if (!i) continue;
      uint16_t c = pal[2 * (i - 1)] | pal[2 * (i - 1) + 1] << 8;
      if (scale == 1) g.drawPixel(x0 + x, y0 + y, c);
      else g.fillRect(x0 + x * scale, y0 + y * scale, scale, scale, c);
    }
}

int ckFaceIcon(PetMood m) { return CKI_FACE0 + m; }

uint16_t phaseColour(uint8_t ph) {
  switch (ph) {
    case PH_MENSTRUAL: return c565(240, 84, 110);
    case PH_FOLLICULAR: return c565(110, 205, 135);
    case PH_OVULATORY: return c565(255, 200, 60);
    case PH_LUTEAL: return c565(170, 130, 235);
  }
  return col::GREY;
}

void drawPhaseRing(Canvas &g, int cx, int cy, int rOut, int rIn, const CycleInfo &c) {
  int len = c.ring[3] > 0 ? c.ring[3] : 28;
  int cd = c.cycleDay > len ? len : c.cycleDay;
  for (int y = -rOut; y <= rOut; y++)
    for (int x = -rOut; x <= rOut; x++) {
      int d2 = x * x + y * y;
      if (d2 > rOut * rOut || d2 < rIn * rIn) continue;
      // clockwise from the top: which cycle day is this angle?
      float a = atan2f((float)x, (float)-y);
      if (a < 0) a += 6.2831853f;
      int day = 1 + (int)(a / 6.2831853f * len);
      uint8_t ph = !c.known ? PH_NONE : day < c.ring[0] ? PH_MENSTRUAL : day < c.ring[1] ? PH_FOLLICULAR
                   : day < c.ring[2] ? PH_OVULATORY : PH_LUTEAL;
      uint16_t col_ = phaseColour(ph);
      bool edge = d2 > (rOut - 1) * (rOut - 1) || (rIn && d2 < (rIn + 1) * (rIn + 1));
      if (c.known && day > cd) col_ = (col_ >> 1) & 0x7BEF;   // days still to come: darker
      g.drawPixel(cx + x, cy + y, edge ? PLUM : col_);
    }
  if (!c.known) return;
  // a marker at today
  float a = ((cd - 0.5f) / len) * 6.2831853f;
  int mr = rIn ? (rOut + rIn) / 2 : rOut * 2 / 3;
  int mx = cx + (int)(sinf(a) * mr), my = cy - (int)(cosf(a) * mr);
  int s = rOut >= 20 ? 5 : 2;
  g.fillCircle(mx, my, s + 1, PLUM);
  g.fillCircle(mx, my, s, col::WHITE);
}

// A day number back to its date
static DateTime dayDate(int32_t day) {
  DateTime t = {2000, 1, 1, 12, 0, 0};
  while (dayNumber(t.y + 1, 1, 1) <= day) t.y++;
  while (t.mo < 12 && dayNumber(t.y, t.mo + 1, 1) <= day) t.mo++;
  t.d = (int8_t)(day - dayNumber(t.y, t.mo, 1) + 1);
  return t;
}
static void dayLabel(int32_t day, char *buf, size_t n) {
  int32_t today = checkinTodayDay();
  if (day == today) snprintf(buf, n, "Today");
  else if (day == today - 1) snprintf(buf, n, "Yesterday");
  else { DateTime t = dayDate(day); dtFormatDate(t, buf, n); }
}

// Word-wrapped text; returns the lines used.
static int wrapText(Canvas &g, int x, int y, int w, int lineH, uint16_t c, const char *s, int maxLines, bool centre) {
  char line[64];
  int lines = 0;
  while (*s && lines < maxLines) {
    int n = 0, lastSpace = -1;
    while (s[n] && n < 63) {
      line[n] = s[n];
      line[n + 1] = 0;
      if (textW(line, 1) > w) break;
      if (s[n] == ' ') lastSpace = n;
      n++;
    }
    int take = n;
    if (s[n] && lastSpace > 0) take = lastSpace;
    if (lines == maxLines - 1 && s[take]) {   // the last line: the rest of it, sliding (decision 132)
      textBox(g, x, y, w, 1, c, s, true, centre ? TA_CENTRE : TA_LEFT);
      return lines + 1;
    } else {
      memcpy(line, s, take);
      line[take] = 0;
    }
    if (centre) textAt(g, x + (w - textW(line, 1)) / 2, y, 1, c, line);
    else textAt(g, x, y, 1, c, line);
    y += lineH;
    lines++;
    s += take;
    while (*s == ' ') s++;
  }
  return lines;
}

static void card(Canvas &g, int x, int y, int w, int h, uint16_t fill, uint16_t border, int bw = 2) {
  g.fillRoundRect(x, y, w, h, 7, border);
  g.fillRoundRect(x + bw, y + bw, w - 2 * bw, h - 2 * bw, 6, fill);
}

// Zoomed in we are inside the pet's head: a cute brain behind the cards (Ber, 2026-12-09).
static void backdrop(Canvas &g) { gameBg(g, GBG_BRAIN); }

// ---------------------------------------------------------------- the check-in walk (spec 12.1)
enum { ST_BLEED = 0, ST_DIS = 1, ST_BODY = 2, ST_MIND = 3, ST_CAT = 100 };
enum TileKind : uint8_t { T_FLOW, T_DIS, T_CAT, T_ITEM, T_NEXT };
struct Tile { TileKind kind; uint8_t idx; };

struct CheckinScreen : Screen {
  const char *music() const override { return "checkin"; }
  static const int COLS = 3, TW = 70, TH = 50, GAP = 4, GRID_Y = 76, ROWS = 4, X0 = (SCREEN_W - (COLS * TW + (COLS - 1) * GAP)) / 2;
  int32_t day = 0;
  CheckIn c;
  CheckInMore more;
  int steps[40], nSteps = 0, step = 0;
  // the follow-up card of an item (Ber: "sub-menus that pop up"): its answers as chips
  static const int MAXCHIPS = 48, POP_X = 8, POP_W = SCREEN_W - 16, POP_Y = HUD_H + 56, POP_H = HINT_Y - 4 - (HUD_H + 56);
  int pop = -1;                 // the item whose card is open
  bool popWasOn = false;        // it was ticked before: the card offers Remove
  int nChips = 0, chipFocus = 0, popScroll = 0;
  struct Chip { int16_t x, y, w; int8_t q, opt; };   // opt -1 Done, -2 Remove
  Chip chips[MAXCHIPS];
  int16_t qTitleY[4];
  Tile tiles[24];
  int nTiles = 0, focus = 0, top = 0;   // top = first row on screen
  uint32_t doneAt = 0;                  // saved: the "Checked in!" card until this time
  PetMood feeling = MOOD_NONE;
  CheckinScreen() : Screen("Check-in") {}
  bool zoomable() const override { return false; }
  bool coversScreen() const override { return true; }

  void begin(int32_t d) {
    day = d;
    checkinGet(d, c);
    checkinGetMore(d, more);
    pop = -1;
    step = 0;
    focus = 0;
    top = 0;
    doneAt = 0;
    buildSteps();
    buildTiles();
  }
  int tourState() override { return doneAt ? -1 : pop >= 0; }
  int tourSel() override { return tiles[focus].kind == T_NEXT; }
  bool tourSpot(int &x0, int &y0, int &x1, int &y1) override {
    if (!tourSel()) return false;
    x0 = X0 + focus % COLS * (TW + GAP) - 4; y0 = GRID_Y + (focus / COLS - top) * (TH + GAP) - 4;
    x1 = x0 + TW + 8; y1 = y0 + TH + 8;
    return true;
  }
  void tourDo(int what) override {
    if (what == TOUR_RESET) begin(day);
    else if (what == 0 && tourSel()) { focus--; keepVisible(); }
    else if (what == 1) { focus = nTiles - 1; keepVisible(); }
    else if (what == 2) { ckSet(c, CK_CRAMPS, true); openPop(CK_CRAMPS, false); }
  }
  void buildSteps() {
    nSteps = 0;
    steps[nSteps++] = ST_BLEED;
    steps[nSteps++] = ST_DIS;
    steps[nSteps++] = ST_BODY;
    steps[nSteps++] = ST_MIND;
    for (int scr = CK_SCR_BODY; scr <= CK_SCR_MIND; scr++)
      for (int k = 0; k < CK_CAT_COUNT; k++)
        if (CK_CATS[k].screen == scr && ckCat(c, k)) steps[nSteps++] = ST_CAT + k;
  }
  void buildTiles() {
    nTiles = 0;
    int s = steps[step];
    if (s == ST_BLEED) {
      for (int i = 0; i < CK_FLOW_COUNT; i++) tiles[nTiles++] = {T_FLOW, (uint8_t)i};
      if (c.flow)
        for (int i = 0; i < CK_ITEM_COUNT; i++)
          if (CK_ITEMS[i].cat == CK_CAT_BLEED) tiles[nTiles++] = {T_ITEM, (uint8_t)i};
    } else if (s == ST_DIS) {
      for (int i = 0; i < CK_DIS_COUNT; i++) tiles[nTiles++] = {T_DIS, (uint8_t)i};
    } else if (s == ST_BODY || s == ST_MIND) {
      for (int k = 0; k < CK_CAT_COUNT; k++)
        if (CK_CATS[k].screen == (s == ST_BODY ? CK_SCR_BODY : CK_SCR_MIND)) tiles[nTiles++] = {T_CAT, (uint8_t)k};
    } else {
      for (int i = 0; i < CK_ITEM_COUNT; i++)
        if (CK_ITEMS[i].cat == s - ST_CAT) tiles[nTiles++] = {T_ITEM, (uint8_t)i};
    }
    tiles[nTiles++] = {T_NEXT, 0};
    if (focus >= nTiles) focus = nTiles - 1;
    keepVisible();
  }
  void keepVisible() {
    int row = focus / COLS;
    if (row < top) top = row;
    int rows = (tourBottom(GRID_Y + ROWS * (TH + GAP)) - GRID_Y) / (TH + GAP);   // fewer over Dean's box
    if (row >= top + rows) top = row - rows + 1;
  }
  bool lastStep() const { return step == nSteps - 1 && steps[step] >= ST_CAT; }
  bool isOn(const Tile &t) const {
    switch (t.kind) {
      case T_FLOW: return c.flow == t.idx;
      case T_DIS: return c.discharge == t.idx;
      case T_CAT: return ckCat(c, t.idx);
      case T_ITEM: return ckHas(c, t.idx);
      default: return false;
    }
  }
  void goStep(int s) {
    if (steps[step] == ST_BODY || steps[step] == ST_MIND) buildSteps();
    step = s;
    focus = 0;
    top = 0;
    buildTiles();
  }
  void save() {
    // tidy up: items of categories no longer picked, and bleeding extras with no bleeding
    for (int i = 0; i < CK_ITEM_COUNT; i++) {
      int k = CK_ITEMS[i].cat;
      bool keep = k == CK_CAT_BLEED ? c.flow != 0 : ckCat(c, k);
      if (!keep) ckSet(c, i, false);
      if (!ckHas(c, i)) ckDetailDrop(more, i);
    }
    checkinPut(day, c, &more);
    feeling = checkinFeeling(c, &more);
    if (day == checkinTodayDay() && feeling != MOOD_NONE) petLogMood(feeling);
    hal_log("[checkin] saved day %ld: flow %d, discharge %d, feeling %s\n", (long)day, c.flow, c.discharge,
            feeling == MOOD_NONE ? "-" : MOOD_NAMES[feeling]);
    doneAt = hal_millis() + 1600;
  }
  static bool hasQs(int item) { return CK_ITEM_QS[item][0] != 0xFF; }
  // lays the card out: each question's title, then its answers as chips that wrap; Done (and Remove) last
  void layoutPop() {
    nChips = 0;
    int y = 22;   // from the card's top, after the item's name
    for (int q = 0; q < 4; q++) {
      uint8_t k = CK_ITEM_QS[pop][q];
      if (k == 0xFF) break;
      qTitleY[q] = (int16_t)y;
      y += 13;
      const CkQ &Q = CK_QS[k];
      int x = 8;
      for (int o = 0; o < Q.n && nChips < MAXCHIPS; o++) {
        int w = Q.kind == CKQ_DIAL ? 17 : textW(Q.opt[o], 1) + 12;
        if (x + w > POP_W - 8) { x = 8; y += 22; }
        chips[nChips++] = {(int16_t)x, (int16_t)y, (int16_t)w, (int8_t)q, (int8_t)o};
        x += w + 4;
      }
      y += 26;
    }
    chips[nChips++] = {(int16_t)(POP_W - 8 - 56), (int16_t)y, 56, -1, -1};
    if (popWasOn) chips[nChips++] = {8, (int16_t)y, 64, -1, -2};
  }
  void openPop(int item, bool wasOn) {
    pop = item;
    popWasOn = wasOn;
    chipFocus = 0;
    popScroll = 0;
    layoutPop();
  }
  bool chipOn(const Chip &ch) const {
    if (ch.q < 0) return false;
    const CkDetail *d = ckDetail(more, pop);
    if (!d) return false;
    const CkQ &Q = CK_QS[CK_ITEM_QS[pop][ch.q]];
    if (Q.kind == CKQ_SEV || Q.kind == CKQ_DIAL) return d->sev == ch.opt + 1;
    return d->bits >> (ckQBit0(pop, ch.q) + ch.opt) & 1;
  }
  void chipClick(const Chip &ch) {
    if (ch.opt == -1) { pop = -1; return; }
    if (ch.opt == -2) { ckSet(c, pop, false); ckDetailDrop(more, pop); pop = -1; return; }
    CkDetail *d = ckDetail(more, pop, true);
    if (!d) return;
    const CkQ &Q = CK_QS[CK_ITEM_QS[pop][ch.q]];
    int b0 = ckQBit0(pop, ch.q);
    if (Q.kind == CKQ_SEV || Q.kind == CKQ_DIAL) {
      d->sev = d->sev == ch.opt + 1 ? 0 : (uint8_t)(ch.opt + 1);
      chipFocus = nextQuestion(chipFocus);   // a strength is one answer: on to the next question
    } else if (Q.kind == CKQ_ONE) {
      bool was = d->bits >> (b0 + ch.opt) & 1;
      for (int o = 0; o < Q.n; o++) d->bits &= ~(1u << (b0 + o));
      if (!was) { d->bits |= 1u << (b0 + ch.opt); chipFocus = nextQuestion(chipFocus); }
    } else {
      d->bits ^= 1u << (b0 + ch.opt);
    }
    if (!d->sev && !d->bits) ckDetailDrop(more, pop);
  }
  int nextQuestion(int from) const {
    for (int i = from + 1; i < nChips; i++) if (chips[i].q != chips[from].q) return i;
    return from;
  }
  void keepChipVisible() {
    const Chip &ch = chips[chipFocus];
    int top = ch.q >= 0 && chips[chipFocus].opt == 0 ? qTitleY[ch.q] - 4 : ch.y - 4;
    if (top - popScroll < 18) popScroll = top - 18;
    if (ch.y + 22 - popScroll > POP_H - 4) popScroll = ch.y + 22 - (POP_H - 4);
    if (popScroll < 0) popScroll = 0;
  }
  bool popEvent(Ev e) {
    switch (e) {
      case EV_CW: if (chipFocus < nChips - 1) chipFocus++; keepChipVisible(); return true;
      case EV_CCW: if (chipFocus > 0) chipFocus--; keepChipVisible(); return true;
      case EV_CLICK: chipClick(chips[chipFocus]); if (pop >= 0) keepChipVisible(); return true;
      case EV_A: pop = -1; return true;
      case EV_B: pop = -1; save(); return true;
      default: return false;
    }
  }
  void drawPop(Canvas &g) {
    // the grid behind goes dim
    uint16_t *fb = g.getFramebuffer();
    for (int y = HUD_H + 36; y < HINT_Y; y++)
      for (int x = 0; x < SCREEN_W; x++) { uint16_t &p = fb[y * SCREEN_W + x]; p = (p >> 1) & 0x7BEF; }
    card(g, POP_X, POP_Y, POP_W, POP_H, c565(255, 248, 236), PLUM, 3);
    drawCkIcon(g, CK_ITEMS[pop].icon, POP_X + 18, POP_Y + 12);
    char title[40];
    snprintf(title, sizeof title, "%s", CK_ITEMS[pop].label);
    textAt(g, POP_X + 36, POP_Y + 8, 2, c565(190, 40, 100), title);
    int clipTop = POP_Y + 30, clipBot = POP_Y + POP_H - 4;
    for (int q = 0; q < 4; q++) {
      uint8_t k = CK_ITEM_QS[pop][q];
      if (k == 0xFF) break;
      int y = POP_Y + qTitleY[q] - popScroll + 10;
      if (y >= clipTop && y + 8 < clipBot) textAt(g, POP_X + 8, y, 1, INK_SOFT, CK_QS[k].title);
    }
    for (int i = 0; i < nChips; i++) {
      const Chip &ch = chips[i];
      int x = POP_X + ch.x, y = POP_Y + ch.y - popScroll + 10;
      if (y < clipTop || y + 18 > clipBot) continue;
      bool on = chipOn(ch), f = i == chipFocus;
      const char *t = ch.opt == -1 ? "Done" : ch.opt == -2 ? "Remove" : CK_QS[CK_ITEM_QS[pop][ch.q]].opt[ch.opt];
      uint16_t fill = ch.opt == -1 ? c565(200, 245, 205) : ch.opt == -2 ? c565(255, 215, 210) : on ? c565(242, 80, 143) : TILE;
      if (f) g.fillRoundRect(x - 2, y - 2, ch.w + 4, 22, 9, col::GOLD);
      g.fillRoundRect(x, y, ch.w, 18, 7, PLUM);
      g.fillRoundRect(x + 1, y + 1, ch.w - 2, 16, 6, fill);
      textAt(g, x + (ch.w - textW(t, 1)) / 2, y + 5, 1, on ? col::WHITE : INK, t);
    }
    // more below or above
    int last = chips[nChips - 1].y + 22 + 10;
    if (last > POP_H) {
      int track = POP_H - 36, h = track * (POP_H - 30) / last, y = POP_Y + 30 + track * popScroll / last;
      g.fillRect(POP_X + POP_W - 6, y, 3, h, col::GOLD);
    }
  }

  bool event(Ev e) override {
    if (doneAt) return true;   // the "Checked in!" card: wait for it
    if (pop >= 0) return popEvent(e);
    switch (e) {
      case EV_CW: if (focus < nTiles - 1) { focus++; keepVisible(); } return true;
      case EV_CCW: if (focus > 0) { focus--; keepVisible(); } return true;
      case EV_A:
        if (step == 0) app_pop();
        else goStep(step - 1);
        return true;
      case EV_B: save(); return true;
      case EV_CLICK: {
        Tile t = tiles[focus];
        if (t.kind == T_NEXT) {
          if (steps[step] == ST_BODY || steps[step] == ST_MIND) buildSteps();
          if (step + 1 >= nSteps) save();
          else goStep(step + 1);
        } else if (t.kind == T_FLOW) {
          c.flow = t.idx;
          buildTiles();   // the extras come and go
        } else if (t.kind == T_DIS) {
          c.discharge = t.idx;
        } else if (t.kind == T_CAT) {
          c.cats ^= 1UL << t.idx;
        } else if (hasQs(t.idx)) {   // tick it and ask more; ticked already: change the answers, or remove it
          bool was = ckHas(c, t.idx);
          ckSet(c, t.idx, true);
          openPop(t.idx, was);
        } else {
          ckSet(c, t.idx, !ckHas(c, t.idx));
        }
        return true;
      }
      default: return false;
    }
  }
  bool animate(uint32_t now) override {
    if (doneAt && (int32_t)(now - doneAt) >= 0) {
      doneAt = 0;
      app_pop();
      return true;
    }
    return false;
  }
  const char *stepTitle() const {
    int s = steps[step];
    if (s == ST_BLEED) return "Bleeding";
    if (s == ST_DIS) return "Discharge";
    if (s == ST_BODY) return "Body today";
    if (s == ST_MIND) return "Mind today";
    return CK_CATS[s - ST_CAT].full;
  }
  const char *stepHint() const {
    int s = steps[step];
    if (s == ST_BLEED) return "Pick one";
    if (s == ST_DIS) return "Pick one";
    if (s == ST_BODY || s == ST_MIND) return "Pick any that apply";
    return "Tick all that apply";
  }
  void tileText(const Tile &t, const char *&label, const char *&full, int &icon) const {
    switch (t.kind) {
      case T_FLOW: label = CK_FLOW[t.idx].label; full = CK_FLOW[t.idx].full; icon = CK_FLOW[t.idx].icon; break;
      case T_DIS: label = CK_DIS[t.idx].label; full = CK_DIS[t.idx].full; icon = CK_DIS[t.idx].icon; break;
      case T_CAT: label = CK_CATS[t.idx].label; full = CK_CATS[t.idx].full; icon = CK_CATS[t.idx].icon; break;
      case T_ITEM: label = CK_ITEMS[t.idx].label; full = CK_ITEMS[t.idx].full; icon = CK_ITEMS[t.idx].icon; break;
      default:
        label = lastStep() || step + 1 >= nSteps ? "Save" : "Next";
        full = lastStep() || step + 1 >= nSteps ? "Save the check-in" : "On to the next screen";
        icon = lastStep() || step + 1 >= nSteps ? CKI_SAVE : CKI_NEXT;
    }
  }
  void draw(Canvas &g) override {
    backdrop(g);
    if (doneAt) { drawDone(g); return; }
    char buf[48];
    // heading: which screen, how far, which day
    textCentreOutlined(g, HUD_H + 4, 2, col::WHITE, PLUM, stepTitle());
    snprintf(buf, sizeof buf, "%d of %d", step + 1, nSteps);
    textOutlined(g, SCREEN_W - 8 - textW(buf, 1), HUD_H + 25, 1, col::GOLD, PLUM, buf);
    if (day != checkinTodayDay()) {
      char d[24];
      dayLabel(day, d, sizeof d);
      snprintf(buf, sizeof buf, "For %s", d);
      textOutlined(g, 8, HUD_H + 25, 1, col::GOLD, PLUM, buf);
    } else {
      textOutlined(g, 8, HUD_H + 25, 1, 0xDEFB, PLUM, stepHint());
    }
    // the focused tile's full text
    const char *label, *full;
    int icon;
    tileText(tiles[focus], label, full, icon);
    g.fillRoundRect(6, HUD_H + 37, SCREEN_W - 12, 16, 4, PLUM);
    wrapText(g, 10, HUD_H + 41, SCREEN_W - 20, 11, col::WHITE, full, 1, true);
    // the tiles
    for (int i = top * COLS; i < nTiles && i < (top + ROWS) * COLS; i++) {
      int r = i / COLS - top, cc = i % COLS;
      int x = X0 + cc * (TW + GAP), y = GRID_Y + r * (TH + GAP);
      tileText(tiles[i], label, full, icon);
      bool on = isOn(tiles[i]), f = i == focus, next = tiles[i].kind == T_NEXT;
      uint16_t fill = next ? c565(200, 245, 205) : on ? TILE_ON : f ? TILE_FOCUS : TILE;
      card(g, x, y, TW, TH, fill, f ? col::GOLD : PLUM, f ? 3 : 2);
      drawCkIcon(g, icon, x + TW / 2, y + 19);
      textAt(g, x + (TW - textW(label, 1)) / 2, y + TH - 13, 1, on ? c565(190, 40, 100) : INK, label);
      if (on) {   // a tick badge, or how strong it was
        const CkDetail *d = tiles[i].kind == T_ITEM ? ckDetail(more, tiles[i].idx) : nullptr;
        g.fillCircle(x + TW - 9, y + 9, 7, PLUM);
        g.fillCircle(x + TW - 9, y + 9, 6, c565(90, 200, 110));
        bool dial = tiles[i].kind == T_ITEM && hasQs(tiles[i].idx) && CK_QS[CK_ITEM_QS[tiles[i].idx][0]].kind == CKQ_DIAL;
        if (d && d->sev && dial) {   // pain: its number
          char n[4];
          snprintf(n, sizeof n, "%d", d->sev);
          textAt(g, x + TW - 9 - textW(n, 1) / 2 + 1, y + 6, 1, col::WHITE, n);
        } else {
          if (d && d->sev) for (int k = 0; k < d->sev && k < 3; k++) g.fillCircle(x + 7 + k * 7, y + 7, 2, c565(242, 80, 143));
          g.drawLine(x + TW - 12, y + 9, x + TW - 10, y + 11, col::WHITE);
          g.drawLine(x + TW - 10, y + 11, x + TW - 6, y + 6, col::WHITE);
        }
      }
    }
    // more rows below or above
    int rows = (nTiles + COLS - 1) / COLS;
    if (rows > ROWS) {
      int h = 212 * ROWS / rows, y = GRID_Y + 212 * top / rows;
      g.fillRect(SCREEN_W - 4, GRID_Y, 3, 212, c565(60, 40, 70));
      g.fillRect(SCREEN_W - 4, y, 3, h, col::GOLD);
    }
    if (pop >= 0) {
      drawPop(g);
      drawKeys(g, "click", "pick", "A", "done", "B", "save");
    } else {
      drawKeys(g, "click", "tick", "A", "back", "B", "save");
    }
  }
  void drawDone(Canvas &g) {
    card(g, 30, 90, 180, 150, c565(255, 248, 230), PLUM, 3);
    textCentre(g, 104, 2, INK, "Checked in!");
    if (feeling != MOOD_NONE) {
      drawCkIcon(g, CKI_FACE0 + feeling, SCREEN_W / 2, 168, 2);
      textCentre(g, 212, 1, INK_SOFT, MOOD_LABELS[feeling]);
    } else {
      drawCkIcon(g, CKI_SAVE, SCREEN_W / 2, 168, 2);
    }
  }
} checkinScreen;

Screen *scrCheckin = &checkinScreen;
void checkinOpen(int32_t day) {
  checkinScreen.begin(day);
  app_push(&checkinScreen);
}

// ---------------------------------------------------------------- past days (spec 12.2)
struct PastDaysScreen : Screen {
  int sel = 0;
  PastDaysScreen() : Screen("Past days") {}
  bool coversScreen() const override { return true; }
  void enter() override { sel = 0; }
  bool event(Ev e) override {
    if (e == EV_CW && sel < 6) { sel++; return true; }
    if (e == EV_CCW && sel > 0) { sel--; return true; }
    if (e == EV_CLICK) { checkinOpen(checkinTodayDay() - sel); return true; }
    return false;
  }
  void draw(Canvas &g) override {
    backdrop(g);
    textCentreOutlined(g, HUD_H + 6, 2, col::WHITE, PLUM, "Past days");
    textCentreOutlined(g, HUD_H + 30, 1, 0xDEFB, PLUM, "Older ones: Attic > Cycle > History");
    int32_t today = checkinTodayDay();
    const int Y0 = HUD_H + 44, fit = (tourBottom(HINT_Y) - Y0) / 33;   // over Dean's box they scroll
    int first = fit < 7 && sel >= fit ? sel - fit + 1 : 0;
    for (int i = first; i < 7; i++) {
      int y = Y0 + (i - first) * 33;
      bool s = i == sel;
      CheckIn c;
      bool got = checkinGet(today - i, c);
      card(g, 10, y, SCREEN_W - 20, 29, s ? TILE_FOCUS : TILE, s ? col::GOLD : PLUM, s ? 3 : 2);
      char d[24];
      dayLabel(today - i, d, sizeof d);
      textAt(g, 20, y + 10, 1, INK, d);
      if (got) {
        if (c.flow) drawCkIcon(g, CK_FLOW[c.flow].icon, SCREEN_W - 78, y + 14);
        PetMood f = checkinFeeling(c);
        if (f != MOOD_NONE) drawCkIcon(g, CKI_FACE0 + f, SCREEN_W - 50, y + 14);
        drawCkIcon(g, CKI_SAVE, SCREEN_W - 26, y + 14);
      } else {
        textRight(g, SCREEN_W - 20, y + 10, 1, INK_SOFT, "not yet");
      }
    }
    drawKeys(g, "click", "open", "A", "back");
  }
} pastDays;
Screen *scrPastDays = &pastDays;

// ---------------------------------------------------------------- the dashboard (spec 13.1)
struct CycleScreen : Screen {
  const char *music() const override { return "cycle"; }
  enum { C_CHECKIN, C_PAST, C_TODAY, C_NEXT, C_COMING, C_TIP, C_PATTERNS, C_FERTILE, C_COUNT };
  int sel = 0, scroll = 0;
  int tipIdx = 0, tipCount = 0;
  uint32_t tipAt = 0;
  int tips[CYCLE_TIP_COUNT];
  CycleScreen() : Screen("Cycle") {}
  bool coversScreen() const override { return true; }
  void enter() override { sel = 0; scroll = 0; tipIdx = 0; tipAt = 0; }
  int tourState() override { return checkinTodayDay() < 0 ? 9 : 0; }
  void tourDo(int what) override { static const uint8_t AT[4] = {C_CHECKIN, C_PAST, C_TODAY, C_PATTERNS}; if (what >= 0) sel = AT[what]; }
  static int patternsShown() { return tourTop(0) ? 5 : 6; }   // what fits under Dean's box
  int count() const { return cycleCfg().fertility ? C_COUNT : C_COUNT - 1; }
  int cardH(int k) const {
    int32_t today = checkinTodayDay();
    switch (k) {
      case C_CHECKIN: return 40;
      case C_PAST: return 30;
      case C_TODAY: return 104;
      case C_NEXT: return today >= 0 && cycleInfo(today).bySymptoms ? 60 : 46;
      case C_COMING: {
        Pattern p[3];
        int n = today < 0 ? 0 : cycleComingUp(today, p, 3);
        return 28 + (n ? n : 1) * 22;
      }
      case C_TIP: return 104;
      case C_PATTERNS: {
        const Pattern *p;
        int n = today < 0 ? 0 : cyclePatterns(today, p);
        if (n > patternsShown()) n = patternsShown();
        return 28 + (n ? n * 30 : 26);
      }
      default: return 46;
    }
  }
  void pickTips() {
    int32_t today = checkinTodayDay();
    tipCount = 0;
    if (today < 0) return;
    const CycleInfo &ci = cycleInfo(today);
    CheckIn a, b;
    bool ga = checkinGet(today, a), gb = checkinGet(today - 1, b);
    Pattern up[8];
    int nu = cycleComingUp(today, up, 8);
    for (int i = 0; i < CYCLE_TIP_COUNT; i++) {
      const CycleTip &t = CYCLE_TIPS[i];
      if (t.phase && t.phase != ci.phase) continue;
      if (t.item >= 0) {
        bool hit = (ga && ckHas(a, t.item)) || (gb && ckHas(b, t.item));
        for (int k = 0; k < nu && !hit; k++) hit = up[k].item == t.item;
        if (!hit) continue;
      }
      tips[tipCount++] = i;
    }
    // the item tips first: they are about today
    int w = 0;
    for (int pass = 0; pass < 2; pass++)
      for (int i = 0; i < tipCount; i++) {
        bool item = CYCLE_TIPS[tips[i]].item >= 0;
        if (item == (pass == 0)) { int v = tips[i]; tips[i] = tips[w]; tips[w] = v; w++; }
      }
  }
  bool event(Ev e) override {
    int32_t today = checkinTodayDay();
    if (e == EV_CW && sel < count() - 1) { sel++; return true; }
    if (e == EV_CCW && sel > 0) { sel--; return true; }
    if ((e == EV_CLICK && sel == C_CHECKIN) || e == EV_B) { if (today >= 0) checkinOpen(today); return true; }
    if (e == EV_CLICK && sel == C_PAST) { if (today >= 0) app_push(&pastDays); return true; }
    if (e == EV_CLICK && sel == C_TIP) { tipIdx++; tipAt = hal_millis(); return true; }
    return false;
  }
  bool animate(uint32_t now) override {
    if (!tipAt) tipAt = now;
    if (now - tipAt > 7000) { tipAt = now; tipIdx++; return true; }   // the tip card flips by itself
    return false;
  }
  void draw(Canvas &g) override {
    backdrop(g);
    int32_t today = checkinTodayDay();
    if (today < 0) {
      textCentreOutlined(g, 140, 2, col::WHITE, PLUM, "Set the clock");
      textCentreOutlined(g, 166, 1, col::WHITE, PLUM, "The check-in needs the date");
      drawKeys(g, "A", "home");
      return;
    }
    pickTips();
    // lay the cards out and scroll so the chosen one shows
    const int TOP = tourTop(HUD_H + 6), BOT = tourBottom(294);
    int ys[C_COUNT], y = 0;
    for (int k = 0; k < count(); k++) { ys[k] = y; y += cardH(k) + 6; }
    if (ys[sel] + cardH(sel) - scroll > BOT - TOP) scroll = ys[sel] + cardH(sel) - (BOT - TOP);
    if (ys[sel] - scroll < 0) scroll = ys[sel];
    for (int k = 0; k < count(); k++) {
      int cy = TOP + ys[k] - scroll, h = cardH(k);
      if (cy + h < HUD_H || cy > 294) continue;
      drawCard(g, k, 10, cy, SCREEN_W - 20, h, k == sel, today);
    }
    drawKeys(g, "turn", "scroll", "click", "open", "A", "home");
  }
  void drawCard(Canvas &g, int k, int x, int y, int w, int h, bool s, int32_t today) {
    const CycleInfo &ci = cycleInfo(today);
    char buf[64];
    uint16_t fill = s ? TILE_FOCUS : TILE;
    card(g, x, y, w, h, fill, s ? col::GOLD : PLUM, s ? 3 : 2);
    switch (k) {
      case C_CHECKIN: {
        CheckIn c;
        bool done = checkinGet(today, c);
        PetMood f = done ? checkinFeeling(c) : MOOD_NONE;
        drawCkIcon(g, f != MOOD_NONE ? CKI_FACE0 + f : done ? CKI_SAVE : CKI_CHECKIN, x + 22, y + h / 2);
        textAt(g, x + 44, y + 8, 2, INK, done ? "Checked in" : "Check in");
        textAt(g, x + 44, y + 26, 1, INK_SOFT, done ? "click to change it" : "how's today going?");
        break;
      }
      case C_PAST: {
        drawCkIcon(g, CKI_PASTDAYS, x + 22, y + h / 2);
        textAt(g, x + 44, y + 10, 1, INK, "Past days");
        for (int i = 6; i >= 1; i--) {   // a little box per day, filled when checked in
          CheckIn c;
          bool got = checkinGet(today - i, c);
          int bx = x + w - 14 - i * 13, by = y + 9;
          g.fillRect(bx, by, 10, 12, PLUM);
          g.fillRect(bx + 1, by + 1, 8, 10, got ? (c.flow >= 2 ? phaseColour(PH_MENSTRUAL) : c565(90, 200, 110)) : col::WHITE);
        }
        break;
      }
      case C_TODAY: {
        drawPhaseRing(g, x + 44, y + h / 2, 38, 23, ci);
        if (!ci.known) {
          wrapText(g, x + 90, y + 18, w - 98, 12, INK, "Check in on the days you bleed and the phases will appear here.", 6, false);
          break;
        }
        drawCkIcon(g, CKI_PH_MENSTRUAL + ci.phase - 1, x + 44, y + h / 2);
        {
          const char *nm = PHASE_NAMES[ci.phase];
          uint16_t pc = ci.phase == PH_OVULATORY ? c565(200, 140, 0) : ci.phase == PH_FOLLICULAR ? c565(40, 150, 70) : phaseColour(ci.phase);
          int sz = textW(nm, 2) <= w - 96 ? 2 : 1;
          textAt(g, x + 90, y + 14, sz, pc, nm);
        }
        snprintf(buf, sizeof buf, "day %d of ~%d", ci.phaseDay, ci.phaseLen);
        textAt(g, x + 90, y + 40, 1, INK, buf);
        snprintf(buf, sizeof buf, "Cycle day %d", ci.cycleDay);
        textAt(g, x + 90, y + 56, 1, INK_SOFT, buf);
        if (ci.cycles) snprintf(buf, sizeof buf, "%d cycle%s learned", ci.cycles, ci.cycles == 1 ? "" : "s");
        else snprintf(buf, sizeof buf, "still learning");
        textAt(g, x + 90, y + 72, 1, INK_SOFT, buf);
        break;
      }
      case C_NEXT: {
        if (!ci.known) { textAt(g, x + 12, y + 16, 1, INK_SOFT, "Predictions start after a period"); break; }
        if (ci.lateBy > 0) snprintf(buf, sizeof buf, "Period: %d day%s late", ci.lateBy, ci.lateBy == 1 ? "" : "s");
        else if (ci.phase == PH_MENSTRUAL) snprintf(buf, sizeof buf, "Period: day %d", ci.phaseDay);
        else if (ci.periodHi <= 1) snprintf(buf, sizeof buf, "Period: any day now");
        else snprintf(buf, sizeof buf, "Period in %d-%d days", ci.periodLo, ci.periodHi);
        drawCkIcon(g, CKI_PH_MENSTRUAL, x + 22, y + h / 2);
        textAt(g, x + 44, y + 10, 1, INK, buf);
        snprintf(buf, sizeof buf, "%s in %d day%s", PHASE_NAMES[ci.nextPhase], ci.nextIn, ci.nextIn == 1 ? "" : "s");
        if (ci.nextIn <= 0) snprintf(buf, sizeof buf, "%s next", PHASE_NAMES[ci.nextPhase]);
        textAt(g, x + 44, y + 26, 1, INK_SOFT, buf);
        if (ci.bySymptoms) {   // the symptoms moved it: say so, and what the calendar alone said
          if (ci.calIn > 0) snprintf(buf, sizeof buf, "Symptoms; dates said %d", ci.calIn);
          else snprintf(buf, sizeof buf, "Symptoms; dates said due");
          textAt(g, x + 44, y + 42, 1, c565(190, 40, 100), buf);
        }
        break;
      }
      case C_COMING: {
        textAt(g, x + 12, y + 9, 1, INK, "Coming up");
        Pattern p[3];
        int n = cycleComingUp(today, p, 3);
        if (!n) textAt(g, x + 12, y + 30, 1, INK_SOFT, ci.cycles >= 3 ? "Nothing from your patterns" : "Needs 3 cycles of check-ins");
        for (int i = 0; i < n; i++) {
          int ly = y + 26 + i * 22;
          int icon = p[i].item >= PAT_FEELING ? CKI_FACE0 + p[i].item - PAT_FEELING : CK_ITEMS[p[i].item].icon;
          drawCkIcon(g, icon, x + 24, ly + 9);
          int sw = 0;
          if (patternStrength(p[i], buf, sizeof buf)) {   // how bad it usually gets
            sw = textW(buf, 1) + 6;
            textRight(g, x + w - 10, ly + 5, 1, c565(190, 40, 100), buf);
          }
          wrapText(g, x + 44, ly + 5, w - 52 - sw, 11, INK, patternName(p[i]), 1, false);
        }
        break;
      }
      case C_TIP: {
        drawCkIcon(g, CKI_TIP, x + 20, y + 18);
        textAt(g, x + 38, y + 9, 1, INK, "Why you might feel this way");
        if (!tipCount) break;
        const CycleTip &t = CYCLE_TIPS[tips[tipIdx % tipCount]];
        wrapText(g, x + 12, y + 32, w - 24, 12, INK_SOFT, t.text, 5, false);
        for (int i = 0; i < tipCount && i < 14; i++) {   // which tip of how many
          int dx = x + w / 2 - (tipCount < 14 ? tipCount : 14) * 4 + i * 8;
          g.fillCircle(dx, y + h - 8, 2, i == tipIdx % tipCount ? col::GOLD : c565(200, 180, 200));
        }
        break;
      }
      case C_PATTERNS: {
        drawCkIcon(g, CKI_PATTERN, x + 20, y + 16);
        textAt(g, x + 38, y + 9, 1, INK, "Your patterns");
        const Pattern *p;
        int n = cyclePatterns(today, p);
        if (!n) {
          wrapText(g, x + 12, y + 32, w - 24, 12, INK_SOFT,
                   ci.cycles >= 3 ? "Nothing repeats yet" : "Patterns show up after 3 cycles of check-ins", 2, false);
          break;
        }
        for (int i = 0; i < n && i < patternsShown(); i++) {
          int ly = y + 28 + i * 30;
          int icon = p[i].item >= PAT_FEELING ? CKI_FACE0 + p[i].item - PAT_FEELING : CK_ITEMS[p[i].item].icon;
          drawCkIcon(g, icon, x + 22, ly + 13);
          int sw = 0;
          if (patternStrength(p[i], buf, sizeof buf)) {   // how bad it usually gets
            sw = textW(buf, 1) + 6;
            textRight(g, x + w - 10, ly + 2, 1, c565(190, 40, 100), buf);
          }
          wrapText(g, x + 42, ly + 2, w - 48 - sw, 11, INK, patternName(p[i]), 1, false);
          patternWhen(p[i], buf, sizeof buf);
          textAt(g, x + 42, ly + 14, 1, INK_SOFT, buf);
          snprintf(buf, sizeof buf, "%d/%d", p[i].hits, p[i].of);
          textRight(g, x + w - 10, ly + 14, 1, c565(190, 40, 100), buf);
        }
        break;
      }
      default: {   // fertile window
        drawCkIcon(g, CKI_FERTILE, x + 22, y + h / 2);
        textAt(g, x + 44, y + 10, 1, INK, "Fertile window");
        if (!ci.known) break;
        if (ci.fertileTo < 0) snprintf(buf, sizeof buf, "past for this cycle");
        else if (ci.fertileFrom <= 0) snprintf(buf, sizeof buf, "now, %d more day%s", ci.fertileTo, ci.fertileTo == 1 ? "" : "s");
        else snprintf(buf, sizeof buf, "in %d days, for about 6", ci.fertileFrom);
        textAt(g, x + 44, y + 26, 1, INK_SOFT, buf);
      }
    }
  }
} cycleScreen;
Screen *scrCycle = &cycleScreen;

// ---------------------------------------------------------------- history (spec 12.2)
struct HistoryScreen : Screen {
  int32_t sel = 0;
  HistoryScreen() : Screen("History") {}
  bool zoomable() const override { return false; }
  int backdropDim() const override { return 90; }
  void enter() override { if (!sel || sel > checkinTodayDay()) sel = checkinTodayDay(); }
  bool event(Ev e) override {
    if (e == EV_CW && sel < checkinTodayDay()) { sel++; return true; }
    if (e == EV_CCW && sel > dayNumber(2024, 1, 1)) { sel--; return true; }
    if (e == EV_CLICK && sel >= 0) { checkinOpen(sel); return true; }
    return false;
  }
  void draw(Canvas &g) override {
    if (!app_backdrop()) drawBackdrop(g, 3, backdropDim());   // the Attic
    if (checkinTodayDay() < 0) { textCentreOutlined(g, 150, 1, col::WHITE, PLUM, "Set the clock first"); drawKeys(g, "A", "back"); return; }
    DateTime t = dayDate(sel);
    char buf[48];
    snprintf(buf, sizeof buf, "%s %d", monthName(t.mo), t.y);
    card(g, 8, HUD_H + 6, SCREEN_W - 16, 234, c565(255, 248, 230), PLUM, 3);
    textCentre(g, HUD_H + 14, 2, INK, buf);
    static const char *const WD = "SMTWTFS";
    const int CW = 30, CH = 28, GX = 15, GY = HUD_H + 50;
    for (int i = 0; i < 7; i++) { char s[2] = {WD[i], 0}; textMid(g, GX + i * CW + CW / 2, GY - 8, 1, INK_SOFT, s); }
    int first = dayOfWeek(t.y, t.mo, 1), dim = daysInMonth(t.y, t.mo);
    int32_t d0 = dayNumber(t.y, t.mo, 1), today = checkinTodayDay();
    for (int d = 1; d <= dim; d++) {
      int cell = first + d - 1, cx = GX + (cell % 7) * CW, cy = GY + (cell / 7) * CH;
      int32_t day = d0 + d - 1;
      CheckIn c;
      bool got = checkinGet(day, c);
      static const uint16_t FLOWC[] = {0xFFFF, 0xFE19, 0xFC10, 0xF2CB, 0xD105, 0x9800};
      uint16_t fill = got ? FLOWC[c.flow] : (day > today ? c565(225, 220, 225) : 0xFFFF);
      g.fillRoundRect(cx + 1, cy + 1, CW - 2, CH - 2, 5, day == sel ? col::GOLD : PLUM);
      g.fillRoundRect(cx + (day == sel ? 3 : 2), cy + (day == sel ? 3 : 2), CW - (day == sel ? 6 : 4),
                      CH - (day == sel ? 6 : 4), 4, fill);
      snprintf(buf, sizeof buf, "%d", d);
      textMid(g, cx + CW / 2, cy + CH / 2 - 2, 1, got && c.flow >= 3 ? col::WHITE : INK, buf);
      if (got) g.fillCircle(cx + CW / 2, cy + CH - 6, 2, c.flow >= 3 ? col::WHITE : c565(90, 200, 110));
    }
    // the chosen day, in words
    CheckIn c;
    bool got = checkinGet(sel, c);
    dayLabel(sel, buf, sizeof buf);
    card(g, 8, 246, SCREEN_W - 16, 46, TILE, PLUM, 2);
    textAt(g, 18, 254, 1, INK, buf);
    if (got) {
      int n = 0;
      for (int i = 0; i < CK_ITEM_COUNT; i++) n += ckHas(c, i);
      if (n) snprintf(buf, sizeof buf, "%s, %d ticked", c.flow ? CK_FLOW[c.flow].full : "No bleeding", n);
      else snprintf(buf, sizeof buf, "%s, nothing else", c.flow ? CK_FLOW[c.flow].full : "No bleeding");
      wrapText(g, 18, 270, SCREEN_W - 36, 11, INK_SOFT, buf, 1, false);
      PetMood f = checkinFeeling(c);
      if (f != MOOD_NONE) drawCkIcon(g, CKI_FACE0 + f, SCREEN_W - 32, 268);
    } else {
      textAt(g, 18, 270, 1, INK_SOFT, "No check-in");
    }
    drawKeys(g, "turn", "day", "click", got ? "change" : "fill in", "A", "back");
  }
} historyScreen;
Screen *scrCkHistory = &historyScreen;
