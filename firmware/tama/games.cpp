// The carnival: high scores, the outdoor area, the roulette and the screen every game runs in
// (pre-game, playing, paused, results, leaderboard). Spec 14.9-14.11, 16, 17.
#include "games.h"
#include "sound.h"
#include "market.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "hal.h"
#include "ui.h"
#include "pet.h"
#include "habits.h"
#include "wallet.h"
#include "clock.h"
#include "screens.h"
#include "room.h"
#include "outdoor_data.h"
#include "game_bg_data.h"
#include "transition.h"

// ---------------------------------------------------------------- high scores
// One file for every game, room for 12 so adding games doesn't change it.
#define GAMES_MAX 12
struct ScoresFile {
  uint8_t version;
  uint8_t n[GAMES_MAX];
  ScoreEntry e[GAMES_MAX][SCORES_KEPT];
};
struct PetBests {
  uint8_t version;
  int16_t best[GAMES_MAX];   // -1 = not played yet by this pet
};
static const char *SCORES_PATH = "/scores.bin", *PETBEST_KEY = "petbest";
static const uint8_t SCORES_VERSION = 1;
static ScoresFile sf;
static PetBests pb;

static void scoresSave() { hal_data_write(SCORES_PATH, &sf, sizeof sf); }
static void petBestSave() { hal_save(PETBEST_KEY, &pb, sizeof pb); }

static void petBestClear() {
  pb.version = SCORES_VERSION;
  for (int i = 0; i < GAMES_MAX; i++) pb.best[i] = -1;
}

void scoresLoad() {
  if (hal_data_read(SCORES_PATH, &sf, sizeof sf) != sizeof sf || sf.version != SCORES_VERSION) {
    memset(&sf, 0, sizeof sf);
    sf.version = SCORES_VERSION;
  }
  if (hal_load(PETBEST_KEY, &pb, sizeof pb) != sizeof pb || pb.version != SCORES_VERSION) petBestClear();
}

void scoresClearAll() {
  memset(&sf, 0, sizeof sf);
  sf.version = SCORES_VERSION;
  scoresSave();
  petBestClear();
  petBestSave();
}

void scoresNewPet() {
  petBestClear();
  petBestSave();
}

int scoresCount(GameID g) { return g < GAMES_MAX ? sf.n[g] : 0; }
const ScoreEntry &scoresAt(GameID g, int i) { return sf.e[g][i]; }
int scoresPetBest(GameID g) { return pb.best[g]; }

GameResult scoresRecord(GameID g, int score, int base) {
  GameResult r = {};
  r.score = score;
  r.base = base;
  // a best only counts if there's something to beat it with (a first game of 0 is no record)
  r.petBest = score > 0 && score > pb.best[g];
  r.deviceBest = score > 0 && (sf.n[g] == 0 || score > sf.e[g][0].score);
  r.petBonus = r.petBest ? base / 4 : 0;
  r.deviceBonus = r.deviceBest ? base / 2 : 0;
  // both: +75% of base, rounded down once (spec 16.2)
  if (r.petBest && r.deviceBest) r.petBonus = base * 3 / 4 - r.deviceBonus;
  r.total = base + r.petBonus + r.deviceBonus;
  if (r.petBest) { pb.best[g] = score; petBestSave(); }
  // the leaderboard: after any equal scores already there
  r.rank = -1;
  int n = sf.n[g], at = n;
  for (int i = 0; i < n; i++)
    if (score > sf.e[g][i].score) { at = i; break; }
  if (score > 0 && at < SCORES_KEPT) {
    if (n == SCORES_KEPT) n--;
    memmove(&sf.e[g][at + 1], &sf.e[g][at], (n - at) * sizeof(ScoreEntry));
    ScoreEntry &e = sf.e[g][at];
    memset(&e, 0, sizeof e);
    e.score = score > 0xFFFF ? 0xFFFF : score;
    e.coins = r.total > 0xFFFF ? 0xFFFF : r.total;
    e.species = petSpecies();
    e.day = app_time_ok() ? tamaDay(app_now()) : 0;
    strncpy(e.pet, petName(), sizeof e.pet - 1);
    sf.n[g] = n + 1;
    r.rank = at;
    scoresSave();
  }
  hal_log("[game] %s: score %d, base %d, total %d%s%s\n", gameName(g), score, base, r.total,
          r.petBest ? ", pet best" : "", r.deviceBest ? ", device best" : "");
  return r;
}

// ---------------------------------------------------------------- shared drawing
static const char *const MONTHS[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static void dayMonth(int32_t day, int &y, int &m) {
  y = 2000;
  while (dayNumber(y + 1, 1, 1) <= day) y++;
  m = 1;
  while (m < 12 && dayNumber(y, m + 1, 1) <= day) m++;
}

static void panel(Canvas &g, int x, int y, int w, int h, uint16_t fill, uint16_t border) {
  g.fillRoundRect(x, y, w, h, 8, border);
  g.fillRoundRect(x + 2, y + 2, w - 4, h - 4, 7, fill);
}

static const uint16_t TENT_RED = 0xE8C4, TENT_CREAM = 0xFFBA, NIGHT = 0x18E8, PLUM = 0x3007;
static const uint16_t GAME_COL[G_COUNT] = {0x4C9F, 0x2E6A, 0xFC60, 0xB3A6, 0xFB56, 0x4E8A, 0xE8C4, 0x8A7F, 0xFBB5, 0x5E7F};   // each game's colour

// A little picture of each game, drawn in code (art pass later).
static void gameIcon(Canvas &g, GameID id, int cx, int cy) {
  g.fillCircle(cx, cy, 22, GAME_COL[id]);
  g.drawCircle(cx, cy, 22, col::WHITE);
  switch (id) {
    case G_MATHS:
      textMid(g, cx, cy, 2, col::WHITE, "+-");
      break;
    case G_DINO:
      g.fillRect(cx - 14, cy + 8, 28, 3, col::WHITE);
      g.fillRoundRect(cx - 10, cy - 8, 10, 14, 3, col::WHITE);
      g.fillRect(cx + 5, cy - 2, 5, 10, col::WHITE);
      g.fillRect(cx + 2, cy + 1, 11, 3, col::WHITE);
      break;
    case G_CLOCK:
      g.fillCircle(cx, cy, 14, col::WHITE);
      g.drawLine(cx, cy, cx, cy - 11, col::BLACK);
      g.drawLine(cx, cy, cx + 7, cy + 2, col::BLACK);
      g.fillCircle(cx, cy, 2, col::BLACK);
      break;
    case G_SWORD:
      g.fillCircle(cx, cy - 4, 9, col::WHITE);
      g.fillRect(cx - 1, cy + 4, 3, 14, col::WHITE);
      g.fillRect(cx - 5, cy + 12, 11, 2, col::GOLD);
      break;
    case G_FLIP:
      g.fillTriangle(cx - 8, cy - 2, cx + 2, cy - 12, cx + 12, cy - 2, col::WHITE);
      g.fillTriangle(cx - 8, cy - 2, cx + 2, cy + 8, cx + 12, cy - 2, col::WHITE);
      g.fillRect(cx - 14, cy + 12, 28, 3, col::WHITE);
      break;
    case G_FROG:
      g.fillCircle(cx, cy + 2, 10, col::WHITE);
      g.fillCircle(cx - 5, cy - 7, 4, col::WHITE);
      g.fillCircle(cx + 5, cy - 7, 4, col::WHITE);
      g.fillCircle(cx - 5, cy - 7, 1, col::BLACK);
      g.fillCircle(cx + 5, cy - 7, 1, col::BLACK);
      break;
    case G_TRAIN:
      g.fillRoundRect(cx - 12, cy - 6, 24, 14, 3, col::WHITE);
      g.fillRect(cx + 3, cy - 12, 5, 6, col::WHITE);
      g.fillCircle(cx - 6, cy + 10, 3, col::WHITE);
      g.fillCircle(cx + 6, cy + 10, 3, col::WHITE);
      break;
    case G_SHADOW:
      g.fillCircle(cx - 4, cy - 2, 9, col::BLACK);
      g.fillCircle(cx + 5, cy + 4, 8, col::BLACK);
      textMid(g, cx, cy, 2, col::WHITE, "?");
      break;
    case G_SHAPE:
      g.fillRect(cx - 12, cy - 12, 12, 12, col::WHITE);
      g.fillRect(cx, cy - 12, 12, 12, col::WHITE);
      g.fillRect(cx - 12, cy, 12, 12, col::WHITE);
      g.drawRect(cx, cy, 12, 12, col::WHITE);
      break;
    case G_CUBES:
      g.fillTriangle(cx, cy - 14, cx + 13, cy - 7, cx - 13, cy - 7, col::WHITE);
      g.fillTriangle(cx, cy, cx + 13, cy - 7, cx - 13, cy - 7, col::WHITE);
      g.fillTriangle(cx - 13, cy - 7, cx, cy, cx, cy + 15, 0xC618);
      g.fillTriangle(cx - 13, cy - 7, cx - 13, cy + 8, cx, cy + 15, 0xC618);
      g.fillTriangle(cx + 13, cy - 7, cx, cy, cx, cy + 15, 0x8410);
      g.fillTriangle(cx + 13, cy - 7, cx + 13, cy + 8, cx, cy + 15, 0x8410);
      break;
    default: break;
  }
}

static void stripes(Canvas &g, int y, int h) {   // the carnival's awning
  for (int x = 0; x < SCREEN_W; x += 20) {
    g.fillRect(x, y, 10, h, TENT_RED);
    g.fillRect(x + 10, y, 10, h, TENT_CREAM);
  }
  for (int x = 0; x < SCREEN_W; x += 20) {
    g.fillCircle(x + 5, y + h, 5, TENT_RED);
    g.fillCircle(x + 15, y + h, 5, TENT_CREAM);
  }
}

const char *gameName(GameID g) { return gameGet(g)->name; }

// ---------------------------------------------------------------- the game screen
// One screen for a game's whole visit: before, playing, paused, results, leaderboard.
struct GameScreen : Screen {
  const char *music() const override {   // each game its own (decision 113)
    static const char *const KEY[G_COUNT] = {"game-maths", "game-dino", "game-clock", "game-sword", "game-flip",
                                             "game-frog", "game-train", "game-shadow", "game-shape", "game-cubes"};
    return id < G_COUNT ? KEY[id] : nullptr;
  }
  enum Phase { PRE, PLAY, PAUSE, POST, BOARD } phase = PRE;
  static const int ROWS = 7;   // leaderboard rows on screen
  GameID id = G_MATHS;
  Game *game = nullptr;
  uint32_t gameT = 0, lastMs = 0, postAt = 0, frames = 0;
  GameResult res = {};
  int sel = 0, top = 0;
  bool toCarnival = false;   // "Exit to Carnival": the roulette spins again
  GameScreen() : Screen("Game") {}

  void open(GameID g) {
    id = g;
    game = gameGet(g);
    phase = PRE;
  }
  void enter() override { phase = PRE; toCarnival = false; }
  void leave() override { app_block_sleep(false); }
  bool showHud() const override { return phase == POST || phase == BOARD || phase == PRE; }
  bool wantsPress() const override { return phase == PLAY; }
  bool zoomable() const override { return false; }
  bool coversScreen() const override { return true; }

  void begin() {
    transStart(TR_FADE_BLACK);  // spec 5.5: games start out of black
    game->over = false;
    game->score = game->coins = 0;
    gameT = 0;
    frames = 0;
    lastMs = hal_millis();
    game->start(gameT);
    phase = PLAY;
    app_block_sleep(true);   // no screen-off in the middle of a game
    hal_log("[game] %s starts\n", game->name);
  }

  void finish() {
    transStart(TR_FADE);        // the last moment of the game fades into the results
    app_block_sleep(false);
    if (gameT > 1000) hal_log("[game] %lu frames a second\n", (unsigned long)(frames * 1000 / gameT));
    res = scoresRecord(id, game->score, game->coins);
    walletEarn(res.total, game->name);
    if (app_time_ok()) habitLog(HABIT_ENTERTAIN, app_now());   // any game clears the need
    phase = POST;
    postAt = hal_millis();
    sel = 0;
    soundPlay(SFX_GAME_OVER);   // over the coin and log sounds just now
  }

  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    switch (phase) {
      case PRE:
        if (e == EV_CLICK) { begin(); return true; }
        if (e == EV_A) { app_pop(); return true; }
        if ((e == EV_CW || e == EV_CCW) && game->levels())
          game->setLevel((game->level() + (e == EV_CW ? 1 : game->levels() - 1)) % game->levels());
        return true;
      case PLAY:
        // the knob acts the moment it goes down: waiting for the release felt slow (Ber)
        if (e == EV_PRESS) e = EV_CLICK;
        else if (e == EV_CLICK) return true;
        if (game->usesA() ? e == EV_B : e == EV_A) { phase = PAUSE; return true; }
        if (e == EV_A || e == EV_B) return true;
        if (game->clickHeld()) {   // it reads the button; a turn while held is still a turn
          if (e == EV_ZOOM_STEP_IN) e = EV_CW;
          else if (e == EV_ZOOM_STEP_OUT) e = EV_CCW;
          if (e == EV_CW || e == EV_CCW) game->input(e, gameT);
        } else if (e == EV_CW || e == EV_CCW || e == EV_CLICK) game->input(e, gameT);
        return true;
      case PAUSE:
        if (e == EV_CLICK || (e == EV_B && game->usesA())) { phase = PLAY; lastMs = hal_millis(); return true; }
        if (e == EV_A) { finish(); return true; }
        return true;
      case POST:
        if (e == EV_CLICK && hal_millis() - postAt < 700) return true;   // a click meant for the game doesn't play again
        if (e == EV_CW) sel = (sel + 1) % 3;           // round and round (Ber)
        else if (e == EV_CCW) sel = (sel + 2) % 3;
        else if (e == EV_CLICK) {
          if (sel == 0) begin();
          else if (sel == 1) { phase = BOARD; top = 0; }
          else { toCarnival = true; app_pop(); }
        } else if (e == EV_A) { toCarnival = true; app_pop(); }
        return true;
      case BOARD: {
        int n = scoresCount(id);
        if (e == EV_CW && top + ROWS < n) top++;
        else if (e == EV_CCW && top > 0) top--;
        else if (e == EV_A || e == EV_CLICK) phase = POST;
        return true;
      }
    }
    return true;
  }

  bool animate(uint32_t now) override {
    if (phase == PLAY) {
      if (transBusy()) { lastMs = now; return false; }  // the game waits for the fade
      gameT += now - lastMs;
      lastMs = now;
      bool d = game->update(gameT);
      frames += d;
      if (game->over) { finish(); return true; }
      return d;
    }
    if (phase == POST) return now - postAt < 1600;   // the rows appear one by one
    return false;
  }

  void drawPre(Canvas &g) {
    g.fillScreen(NIGHT);
    stripes(g, HUD_H, 14);
    textCentreOutlined(g, HUD_H + 34, 2, col::WHITE, PLUM, game->name);
    gameIcon(g, id, SCREEN_W / 2, 118);
    char buf[48];
    panel(g, 14, 154, SCREEN_W - 28, 74, TENT_CREAM, TENT_RED);
    if (scoresCount(id)) {
      const ScoreEntry &b = scoresAt(id, 0);
      int y, m;
      dayMonth(b.day, y, m);
      snprintf(buf, sizeof buf, "Best: %u %s", b.score, game->unit);
      textCentre(g, 164, 1, PLUM, buf);
      snprintf(buf, sizeof buf, "(%s, %s %d)", b.pet, MONTHS[m - 1], y);
      textCentre(g, 178, 1, col::GREY, buf);
    } else textCentre(g, 170, 1, PLUM, "No best yet: be the first!");
    int pbs = scoresPetBest(id);
    if (pbs >= 0) snprintf(buf, sizeof buf, "%s's best: %d", petName(), pbs);
    else snprintf(buf, sizeof buf, "%s hasn't played yet", petName());
    textCentre(g, 200, 1, 0x8A2A, buf);
    if (game->levels()) {   // turn to pick how hard
      int l = game->level(), cx = SCREEN_W / 2, w = 150;
      panel(g, cx - w / 2, 233, w, 20, col::GOLD, col::WHITE);
      textMid(g, cx, 243, 1, PLUM, game->levelName(l));
      g.fillTriangle(cx - w / 2 - 12, 243, cx - w / 2 - 5, 237, cx - w / 2 - 5, 249, col::GOLD);
      g.fillTriangle(cx + w / 2 + 11, 243, cx + w / 2 + 4, 237, cx + w / 2 + 4, 249, col::GOLD);
      textCentre(g, 259, 1, col::WHITE, game->levelNote(l));
      textCentreOutlined(g, 274, 2, col::GOLD, PLUM, "Click to start");
      drawKeys(g, "turn", "level", "click", "start", "A", "back");
      return;
    }
    textCentre(g, 244, 1, col::WHITE, game->hint);
    textCentreOutlined(g, 268, 2, col::GOLD, PLUM, "Click to start");
    drawKeys(g, "click", "start", "A", "back");
  }

  void drawPause(Canvas &g) {
    game->draw(g, gameT);
    panel(g, 30, 110, SCREEN_W - 60, 96, TENT_CREAM, TENT_RED);
    textCentre(g, 124, 2, PLUM, "Paused");
    char buf[32];
    snprintf(buf, sizeof buf, "Score so far: %d", game->score);
    textCentre(g, 152, 1, PLUM, buf);
    textCentre(g, 172, 1, col::GREY, "click: carry on");
    textCentre(g, 186, 1, col::GREY, "A: finish here");
  }

  void row(Canvas &g, int y, const char *l, const char *r, uint16_t c) {
    textAt(g, 26, y, 1, c, l);
    textRight(g, SCREEN_W - 26, y, 1, c, r);
  }

  void drawPost(Canvas &g) {
    g.fillScreen(NIGHT);
    stripes(g, HUD_H, 10);
    textCentreOutlined(g, HUD_H + 26, 2, col::WHITE, PLUM, game->name);
    panel(g, 14, 74, SCREEN_W - 28, 124, TENT_CREAM, TENT_RED);
    uint32_t age = hal_millis() - postAt;
    char l[40], r[24];
    int y = 86;
    snprintf(l, sizeof l, "Score (%s)", game->unit);
    snprintf(r, sizeof r, "%d", res.score);
    row(g, y, l, r, PLUM);
    y += 18;
    snprintf(r, sizeof r, "%d", res.base);
    if (age > 300) row(g, y, game->per() == 2 ? "Base coins (1 for 2)" : "Base coins", r, PLUM);
    y += 18;
    if (res.petBest && age > 600) {
      snprintf(l, sizeof l, "Pet best! (+25%%)");
      snprintf(r, sizeof r, "+%d", res.petBonus);
      row(g, y, l, r, 0x8A2A);
      y += 18;
    }
    if (res.deviceBest && age > 900) {
      snprintf(r, sizeof r, "+%d", res.deviceBonus);
      row(g, y, "Device best! (+50%)", r, 0x8A2A);
      y += 18;
    }
    if (age > 1200) {
      g.fillRect(26, 172, SCREEN_W - 52, 1, PLUM);
      snprintf(r, sizeof r, "%d", res.total);
      textAt(g, 26, 178, 1, PLUM, "Total earned");
      textRight(g, SCREEN_W - 40, 178, 1, PLUM, r);
      drawCoin(g, SCREEN_W - 31, 182, 5);
    }
    static const char *const OPTS[3] = {"Play again", "Leaderboard", "Exit to Carnival"};
    for (int i = 0; i < 3; i++) {
      int yy = 210 + i * 27;
      if (i == sel) panel(g, 30, yy, SCREEN_W - 60, 24, col::GOLD, col::WHITE);
      textCentre(g, yy + 8, 1, i == sel ? PLUM : col::WHITE, OPTS[i]);
    }
    drawKeys(g, "turn", "pick", "click", "go", "A", "carnival");
  }

  void drawBoard(Canvas &g) {
    g.fillScreen(NIGHT);
    char t[40];
    snprintf(t, sizeof t, "%s", game->name);
    textCentreOutlined(g, HUD_H + 6, 2, col::GOLD, PLUM, t);
    textCentre(g, HUD_H + 30, 1, col::GREY, "All time");
    int n = scoresCount(id);
    if (!n) textCentre(g, 150, 1, col::WHITE, "No scores yet");
    for (int i = top; i < n && i < top + ROWS; i++) {
      const ScoreEntry &e = scoresAt(id, i);
      int y = HUD_H + 46 + (i - top) * 32;
      bool mine = i == res.rank && (phase == BOARD);
      panel(g, 8, y, SCREEN_W - 16, 30, mine ? col::GOLD : TENT_CREAM, mine ? col::WHITE : TENT_RED);
      char b[40];
      snprintf(b, sizeof b, "%d", i + 1);
      textAt(g, 16, y + 11, 1, PLUM, b);
      snprintf(b, sizeof b, "%u %s", e.score, game->unit);
      textAt(g, 40, y + 4, 1, PLUM, b);
      int yy, m;
      dayMonth(e.day, yy, m);
      snprintf(b, sizeof b, "%s, %s %d", e.pet, MONTHS[m - 1], yy);
      textAt(g, 40, y + 17, 1, col::GREY, b);
    }
    drawKeys(g, "turn", "scroll", "A", "back");
  }

  void draw(Canvas &g) override {
    switch (phase) {
      case PRE: drawPre(g); break;
      case PLAY: game->draw(g, gameT); break;
      case PAUSE: drawPause(g); break;
      case POST: drawPost(g); break;
      case BOARD: drawBoard(g); break;
    }
  }
} gameScreen;

// ---------------------------------------------------------------- the roulette (spec 14.10)
struct CarnivalScreen : Screen {
  const char *music() const override { return "carnival"; }
  // A real wheel: a wedge for each game in its colour, turning under the pointer at the top and
  // slowing to a stop. The hub shows the icon of the wedge under the pointer.
  static const uint32_t SPIN_MS = 2600;
  static const int WX = SCREEN_W / 2, WY = 172, WR = 84;
  GameID result = G_MATHS;
  uint32_t spinAt = 0;
  bool spinning = false, rerolled = false;
  int tourState() override { return spinning ? -1 : 0; }
  void tourDo(int) override { rerolled = false; }   // the tour's spin was on the house
  int startIdx = 0, steps = 0;
  CarnivalScreen() : Screen("Carnival") {}

  void spin() {
    spinning = true;
    spinAt = hal_millis();
    startIdx = result;
    result = (GameID)hal_random(G_COUNT);
    steps = 3 * G_COUNT + ((int)result - startIdx + G_COUNT) % G_COUNT;   // three times round, then it
  }
  void enter() override { rerolled = false; spin(); }   // every visit, a fresh spin and re-roll
  bool coversScreen() const override { return true; }

  // how far round the wheel is, in wedges: eases out to the result
  float pos(uint32_t now) const {
    if (!spinning) return (float)result;
    float k = (float)(now - spinAt) / SPIN_MS;
    if (k > 1) k = 1;
    float e = 1 - (1 - k) * (1 - k) * (1 - k) * (1 - k);
    return startIdx + e * steps;
  }
  int shown(uint32_t now) const { return ((int)floorf(pos(now) + 0.5f)) % G_COUNT; }

  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    if (spinning) return e != EV_A ? true : (outdoorZoomOut(), app_pop(), true);
    if (e == EV_CLICK) { gameScreen.open(result); app_push(&gameScreen); return true; }
    if (e == EV_B && !rerolled) { rerolled = true; spin(); return true; }
    if (e == EV_A) { outdoorZoomOut(); app_pop(); return true; }
    return true;
  }
  bool animate(uint32_t now) override {
    if (gameScreen.toCarnival && app_top() == this) {   // back from "Exit to Carnival": a new visit
      gameScreen.toCarnival = false;
      rerolled = false;
      spin();
      return true;
    }
    if (!spinning) return false;
    if (now - spinAt >= SPIN_MS) spinning = false;
    return true;
  }

  static void wedge(Canvas &g, float a0, float a1, int r, uint16_t c) {   // a fan of thin slices
    const int K = 4;
    for (int i = 0; i < K; i++) {
      float b0 = a0 + (a1 - a0) * i / K, b1 = a0 + (a1 - a0) * (i + 1) / K;
      g.fillTriangle(WX, WY, WX + (int)lroundf(cosf(b0) * r), WY + (int)lroundf(sinf(b0) * r),
                     WX + (int)lroundf(cosf(b1) * r), WY + (int)lroundf(sinf(b1) * r), c);
    }
  }

  void draw(Canvas &g) override {
    g.fillScreen(NIGHT);
    for (int i = 0; i < 18; i++) g.fillCircle((i * 53) % SCREEN_W, 60 + (i * 37) % 200, 1, 0x7BEF);  // stars
    stripes(g, HUD_H, 18);
    textCentreOutlined(g, HUD_H + 34, 2, col::GOLD, PLUM, "Carnival");
    uint32_t now = hal_millis();
    float p = pos(now);
    int s = shown(now);
    const float HT = 3.14159265f, SLICE = 2 * HT / G_COUNT;
    // the stand under it
    g.fillRect(WX - 6, WY + WR, 12, 40, 0x8A22);
    g.fillRoundRect(WX - 34, WY + WR + 34, 68, 10, 4, 0x6A20);
    // the rim, with bulbs that chase while it spins
    g.fillCircle(WX, WY, WR + 9, TENT_RED);
    g.fillCircle(WX, WY, WR + 3, PLUM);
    for (int k = 0; k < 2 * G_COUNT; k++) {
      float a = k * HT / G_COUNT;
      bool on = spinning ? ((now / 90) + k) % 3 != 0 : (k + now / 400) % 2;
      g.fillCircle(WX + (int)(cosf(a) * (WR + 6)), WY + (int)(sinf(a) * (WR + 6)), 2, on ? col::GOLD : 0x8400);
    }
    // the wedges: wedge i's middle is at the top (the pointer) when the wheel is at i
    for (int i = 0; i < G_COUNT; i++) {
      float mid = -HT / 2 + (i - p) * SLICE;
      uint16_t c = GAME_COL[i];
      wedge(g, mid - SLICE / 2, mid + SLICE / 2, WR, c);
      wedge(g, mid - SLICE / 2, mid + SLICE / 2, WR / 3, mix565(c, col::WHITE));
      // a dividing line, and a little white pip near the rim
      float e = mid - SLICE / 2;
      g.drawLine(WX, WY, WX + (int)(cosf(e) * WR), WY + (int)(sinf(e) * WR), TENT_CREAM);
      g.fillCircle(WX + (int)(cosf(mid) * (WR - 14)), WY + (int)(sinf(mid) * (WR - 14)), 4, col::WHITE);
      g.fillCircle(WX + (int)(cosf(mid) * (WR - 14)), WY + (int)(sinf(mid) * (WR - 14)), 2, c);
    }
    // the hub: the game under the pointer
    g.fillCircle(WX, WY, 27, TENT_CREAM);
    gameIcon(g, (GameID)s, WX, WY);
    // the pointer, a gold flag at the top that flicks as each wedge goes by
    float frac = p - floorf(p + 0.5f);
    int kick = spinning ? (int)(frac * 10) : 0;
    g.fillTriangle(WX - 10 + kick, WY - WR - 14, WX + 10 + kick, WY - WR - 14, WX, WY - WR + 6, PLUM);
    g.fillTriangle(WX - 7 + kick, WY - WR - 12, WX + 7 + kick, WY - WR - 12, WX, WY - WR + 2, col::GOLD);
    textCentreOutlined(g, 282, 2, spinning ? col::WHITE : col::GOLD, PLUM, gameName((GameID)s));
    if (!spinning) {
      if (!rerolled) drawKeys(g, "click", "play", "B", "re-roll", "A", "back");
      else drawKeys(g, "click", "play", "A", "back");
    } else drawKeys(g, "A", "back");
  }
} carnivalScreen;

Screen *scrCarnival = &carnivalScreen;

uint16_t mix565(uint16_t a, uint16_t b) {
  return (uint16_t)((((a & 0xF7DE) >> 1) + ((b & 0xF7DE) >> 1)));
}

void gameBg(Canvas &g, GameBg bg, int yoff, uint16_t tint) {
  const uint8_t *px = GAME_BG_PX[bg];
  uint16_t pal[256];
  for (int i = 0; i < 256; i++) pal[i] = tint ? mix565(GAME_BG_PALS[bg][i], tint) : GAME_BG_PALS[bg][i];
  uint16_t *fb = g.getFramebuffer();
  for (int y = 0; y < SCREEN_H; y++) {
    int r = y + yoff;
    if (r < 0) r = ((r % WELL_BAND) + WELL_BAND) % WELL_BAND;
    if (r >= GAME_BG_H) r = GAME_BG_H - 1;
    const uint8_t *src = px + r * GAME_BG_W;
    uint16_t *row = fb + y * SCREEN_W;
    for (int x = 0; x < GAME_BG_W; x++) row[x] = pal[src[x]];
  }
}

void carnivalPlay(GameID g) {
  gameScreen.open(g);
  app_push(&gameScreen);
}

// ---------------------------------------------------------------- outdoors (spec 14.9)
// The market square (PixelLab): the Carnival's tent on the left, the Market's stall on the
// right, in daylight, at dawn and dusk, or at night, on the same hours as the Living Room's
// window. Turn picks, click goes in, A back to the house.
static void drawOutdoorScene(Canvas &g, Light l) {
  const uint8_t *px = l == LIGHT_DAY ? OUTDOOR_DAY : l == LIGHT_NIGHT ? OUTDOOR_NIGHT : OUTDOOR_GOLDEN;
  const uint16_t *pal = l == LIGHT_DAY ? OUTDOOR_PAL_DAY : l == LIGHT_NIGHT ? OUTDOOR_PAL_NIGHT : OUTDOOR_PAL_GOLDEN;
  uint16_t *fb = g.getFramebuffer();
  for (int y = 0; y < OUTDOOR_H; y++) {
    uint16_t *row = fb + (HUD_H + y) * SCREEN_W;
    const uint8_t *src = px + y * OUTDOOR_W;
    for (int x = 0; x < OUTDOOR_W; x++) row[x] = pal[src[x]];
  }
}

struct OutdoorScreen : Screen {
  const char *music() const override { return "outdoor"; }
  int sel = 0;   // 0 carnival, 1 market
  static constexpr int AX[2] = {56, 196}, AY[2] = {98, 122};   // the arrow over each
  OutdoorScreen() : Screen("Outdoors") {}
  bool coversScreen() const override { return true; }
  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    if (e == EV_CW || e == EV_CCW) { sel = e == EV_CW ? 1 : 0; return true; }
    if (e == EV_CLICK) {
      transStart(TR_ZOOM_IN, AX[sel], AY[sel] + 50);  // into the tent, or the stall
      if (sel == 0) app_push(scrCarnival);
      else app_push(scrMarket);
      return true;
    }
    if (e == EV_A) { transStart(TR_DIP); app_pop(); return true; }  // turn round, back in through the front door
    return true;
  }
  bool animate(uint32_t now) override {
    static uint32_t last;
    if (now / 120 != last) { last = now / 120; return true; }   // the arrow bobs
    return false;
  }
  void draw(Canvas &g) override {
    drawOutdoorScene(g, app_time_ok() ? lightAt(app_now()) : LIGHT_DAY);
    // a gold arrow bobbing over the choice
    int bob = (int)((hal_millis() / 120) % 6);
    bob = bob < 3 ? bob : 6 - bob;
    int x = AX[sel], y = AY[sel] + bob * 2;
    g.fillTriangle(x - 13, y - 2, x + 13, y - 2, x, y + 15, col::BLACK);
    g.fillTriangle(x - 9, y, x + 9, y, x, y + 11, col::GOLD);
    g.fillRect(x - 5, y - 14, 11, 14, col::BLACK);
    g.fillRect(x - 3, y - 12, 7, 13, col::GOLD);
    // the name card
    panel(g, 30, 242, SCREEN_W - 60, 46, TENT_CREAM, sel == 0 ? TENT_RED : 0x4C9F);
    textCentre(g, 250, 2, PLUM, sel == 0 ? "Carnival" : "Market");
    textCentre(g, 272, 1, col::GREY, sel == 0 ? "Games for coins" : "Spend your coins");
    drawKeys(g, "turn", "pick", "click", "go in", "A", "house");
  }
} outdoorScreen;

Screen *scrOutdoor = &outdoorScreen;

// Leaving the Carnival or the Market: the square comes back out of the tent or the stall.
void outdoorZoomOut() {
  int s = outdoorScreen.sel;
  transStart(TR_ZOOM_OUT, OutdoorScreen::AX[s], OutdoorScreen::AY[s] + 50);
}

// ---------------------------------------------------------------- the games
Game *gameMaths();
Game *gameDino();
Game *gameClock();
Game *gameSword();
Game *gameFlip();
Game *gameFrog();
Game *gameTrain();
Game *gameShadow();
Game *gameShape();
Game *gameCubes();
Game *gameGet(GameID id) {
  switch (id) {
    case G_DINO: return gameDino();
    case G_CLOCK: return gameClock();
    case G_SWORD: return gameSword();
    case G_FLIP: return gameFlip();
    case G_FROG: return gameFrog();
    case G_TRAIN: return gameTrain();
    case G_SHADOW: return gameShadow();
    case G_SHAPE: return gameShape();
    case G_CUBES: return gameCubes();
    default: return gameMaths();
  }
}
