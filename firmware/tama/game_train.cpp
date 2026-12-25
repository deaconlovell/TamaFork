// Train Turn (spec 17.3 #4): a track crosses the yard from left to right with pieces missing.
// Turn to pick a piece from the tray, click to put it in the flashing gap; when every gap is
// filled the train runs. A wrong piece stops it and ends the game (that round's points are
// lost), and so does running out of time. Rounds 1-3 miss one piece, 4-6 two, then three, and
// the tray grows. Points per round: 1 per piece plus a bonus for time left (spec's table); a coin a round.
#include "games.h"
#include "sound.h"
#include <stdio.h>
#include <math.h>
#include "hal.h"
#include "ui.h"
#include "wear.h"
#include "market_data.h"

struct TrainGame : Game {
  enum : uint8_t { N = 1, E = 2, S = 4, W = 8 };
  static const int COLS = 6, ROWS = 5, CELL = 36, X0 = 12, Y0 = 40;
  static const uint32_t ROUND_MS = 6000, STEP_MS = 160, END_MS = 1000;
  static const int TYPES = 6;
  static constexpr uint8_t TYPE[TYPES] = {E | W, N | S, N | E, E | S, S | W, W | N};
  uint8_t grid[ROWS][COLS];    // the right piece in each cell (0 = none)
  uint8_t put[ROWS][COLS];     // what's there now (0 = a gap)
  int8_t pathR[COLS * ROWS], pathC[COLS * ROWS];
  int pathN = 0, startRow = 0;
  int gaps[3], gapN = 0, gapAt = 0;
  uint8_t tray[6];
  int trayN = 0, sel = 0;
  int round = 0;
  enum { PICK, RUN, DONE, WRECK } phase = PICK;
  uint32_t roundAt = 0, runAt = 0, endAt = 0, lastPlaceLeft = 0;
  int train = 0;               // which cell of the path the train is in (-1: never set off)
  float trainP = 0;            // how far along the path, in cells: it glides between them
  TrainGame() : Game("Train Turn", "points", "Turn to pick a piece, click to lay it") {}

  void newRound(uint32_t t) {
    for (auto &r : grid) for (auto &c : r) c = 0;
    // a path from the left edge to the right edge, wandering up and down
    int r = 1 + hal_random(ROWS - 2), c = 0;
    startRow = r;
    uint8_t from = W;
    pathN = 0;
    while (c < COLS) {
      uint8_t to;
      int choice = hal_random(3);
      bool canUp = r > 0 && from != N, canDown = r < ROWS - 1 && from != S;
      if (from == N || from == S || choice == 0 || (!canUp && !canDown)) to = E;   // after a climb, go on
      else if (choice == 1 && canUp) to = N;
      else if (canDown) to = S;
      else to = N;
      if (from != W && (to == N || to == S) && (from == N || from == S)) to = E;
      grid[r][c] = from | to;
      pathR[pathN] = (int8_t)r;
      pathC[pathN++] = (int8_t)c;
      if (to == E) { c++; from = W; }
      else if (to == N) { r--; from = S; }
      else { r++; from = N; }
    }
    for (int i = 0; i < ROWS; i++)
      for (int j = 0; j < COLS; j++) put[i][j] = grid[i][j];
    gapN = round < 3 ? 1 : round < 6 ? 2 : 3;
    for (int g = 0; g < gapN; g++) {
      int k;
      bool dup;
      do {
        k = hal_random(pathN);
        dup = false;
        for (int h = 0; h < g; h++) dup |= gaps[h] == k;
      } while (dup);
      gaps[g] = k;
    }
    for (int a = 0; a < gapN; a++)   // left to right
      for (int b = a + 1; b < gapN; b++)
        if (gaps[b] < gaps[a]) { int x = gaps[a]; gaps[a] = gaps[b]; gaps[b] = x; }
    for (int g = 0; g < gapN; g++) put[pathR[gaps[g]]][pathC[gaps[g]]] = 0;
    gapAt = 0;
    // the tray: every type the gaps need, then others, 3 to 6 in all, shuffled
    trayN = 0;
    int want = 3 + round / 2;
    if (want > 6) want = 6;
    for (int g = 0; g < gapN; g++) addTray(grid[pathR[gaps[g]]][pathC[gaps[g]]]);
    while (trayN < want) addTray(TYPE[hal_random(TYPES)]);
    for (int i = trayN - 1; i > 0; i--) {
      int j = hal_random(i + 1);
      uint8_t x = tray[i]; tray[i] = tray[j]; tray[j] = x;
    }
    sel = 0;
    phase = PICK;
    roundAt = t;
    train = 0;
    trainP = 0;
  }
  void addTray(uint8_t p) {
    for (int i = 0; i < trayN; i++) if (tray[i] == p) return;
    tray[trayN++] = p;
  }

  void start(uint32_t t) override {
    round = 0;
    newRound(t);
  }

  void input(Ev e, uint32_t t) override {
    if (phase != PICK) return;
    if (e == EV_CW) sel = (sel + 1) % trayN;
    else if (e == EV_CCW) sel = (sel + trayN - 1) % trayN;
    else if (e == EV_CLICK) {
      put[pathR[gaps[gapAt]]][pathC[gaps[gapAt]]] = tray[sel];
      soundPlay(SFX_G_PLACE);
      if (++gapAt >= gapN) {
        lastPlaceLeft = ROUND_MS - (t - roundAt);
        phase = RUN;
        runAt = t;
        soundPlay(SFX_G_CHOO);   // all in: off it goes
      }
    }
  }

  bool update(uint32_t t) override {
    if (phase == PICK && t - roundAt >= ROUND_MS) { phase = WRECK; endAt = t; train = -1; soundPlay(SFX_G_CRASH); }
    if (phase == RUN) {
      float p = (t - runAt) / (float)STEP_MS;
      int k = (int)p;
      if (k >= pathN) {   // through: the round's points
        int bonus = lastPlaceLeft >= 2000 ? 10 : lastPlaceLeft >= 1250 ? 5 : lastPlaceLeft >= 500 ? 1 : 0;
        score += gapN + bonus;
        coins++;   // one a round, however fast: this game paid far more than the rest (decision 144)
        round++;
        phase = DONE;
        endAt = t;
        trainP = pathN - 0.001f;
        soundPlay(SFX_G_RIGHT);
      } else {
        train = k;
        trainP = p;
        if (put[pathR[k]][pathC[k]] != grid[pathR[k]][pathC[k]]) { phase = WRECK; endAt = t; trainP = (float)k; soundPlay(SFX_G_CRASH); }  // stops at its edge
      }
    }
    if (phase == DONE && t - endAt >= 700) newRound(t);
    if (phase == WRECK && t - endAt >= END_MS) over = true;
    return true;
  }

  // Where the train is at p cells along the path, and which way it heads (radians, 0 = right,
  // clockwise as y runs down). Straight pieces run edge to edge; a bend is a quarter circle round
  // the corner where its two sides meet.
  void along(float p, float &x, float &y, float &head) const {
    int k = (int)p;
    if (k < 0) k = 0;
    if (k >= pathN) k = pathN - 1;
    float f = p - k;
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    int ic = k ? pathC[k] - pathC[k - 1] : 1, ir = k ? pathR[k] - pathR[k - 1] : 0;              // the way in
    int oc = k + 1 < pathN ? pathC[k + 1] - pathC[k] : 1, orr = k + 1 < pathN ? pathR[k + 1] - pathR[k] : 0;  // and out
    float m = CELL / 2.0f, cx = X0 + pathC[k] * CELL + m, cy = Y0 + pathR[k] * CELL + m;
    if (ic == oc && ir == orr) {
      x = cx + ic * m * (2 * f - 1);
      y = cy + ir * m * (2 * f - 1);
      head = atan2f((float)ir, (float)ic);
      return;
    }
    float kx = cx - ic * m + oc * m, ky = cy - ir * m + orr * m;   // the corner the bend goes round
    float a0 = atan2f(-orr * m, -oc * m), a1 = atan2f(ir * m, ic * m);
    float d = a1 - a0;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    float a = a0 + d * f;
    x = kx + m * cosf(a);
    y = ky + m * sinf(a);
    float h0 = atan2f((float)ir, (float)ic), dh = atan2f((float)orr, (float)oc) - h0;
    while (dh > 3.14159265f) dh -= 6.2831853f;
    while (dh < -3.14159265f) dh += 6.2831853f;
    head = h0 + dh * f;
  }

  static void piece(Canvas &g, int x, int y, int size, uint8_t p, uint16_t rail, uint16_t sleeper) {
    int m = size / 2, w = size / 6;
    // a stub from the middle to each side it joins
    if (p & N) { for (int k = 2; k < m; k += 6) g.fillRect(x + m - w - 2, y + k, 2 * w + 5, 2, sleeper); g.fillRect(x + m - w, y, 2, m + 1, rail); g.fillRect(x + m + w, y, 2, m + 1, rail); }
    if (p & S) { for (int k = m; k < size - 2; k += 6) g.fillRect(x + m - w - 2, y + k, 2 * w + 5, 2, sleeper); g.fillRect(x + m - w, y + m, 2, m, rail); g.fillRect(x + m + w, y + m, 2, m, rail); }
    if (p & W) { for (int k = 2; k < m; k += 6) g.fillRect(x + k, y + m - w - 2, 2, 2 * w + 5, sleeper); g.fillRect(x, y + m - w, m + 1, 2, rail); g.fillRect(x, y + m + w, m + 1, 2, rail); }
    if (p & E) { for (int k = m; k < size - 2; k += 6) g.fillRect(x + k, y + m - w - 2, 2, 2 * w + 5, sleeper); g.fillRect(x + m, y + m - w, m, 2, rail); g.fillRect(x + m, y + m + w, m, 2, rail); }
  }

  void draw(Canvas &g, uint32_t t) override {
    gameBg(g, GBG_TRAIN, 0, phase == WRECK ? 0xF800 : 0);
    g.fillRoundRect(6, 6, SCREEN_W - 12, 31, 8, 0x3186);   // so the top line reads over the sand
    char buf[24];
    snprintf(buf, sizeof buf, "Round %d", round + 1);
    textAt(g, 12, 16, 1, col::WHITE, buf);
    snprintf(buf, sizeof buf, "%d points", score);
    textRight(g, SCREEN_W - 12, 16, 1, col::GOLD, buf);
    // time left in the round
    uint32_t left = phase == PICK ? ROUND_MS - (t - roundAt) : phase == WRECK && train < 0 ? 0 : lastPlaceLeft;
    if (left > ROUND_MS) left = 0;
    g.fillRoundRect(12, 26, SCREEN_W - 24, 6, 3, 0x2A04);
    g.fillRoundRect(12, 26, (int)((SCREEN_W - 24) * left / ROUND_MS), 6, 3, left < 2000 ? col::WARN : col::GOLD);
    // the yard
    g.fillRoundRect(X0 - 4, Y0 - 4, COLS * CELL + 8, ROWS * CELL + 8, 6, 0x8A22);
    g.fillRect(X0, Y0, COLS * CELL, ROWS * CELL, 0xD52C);   // packed dirt
    for (int r = 0; r < ROWS; r++)
      for (int c = 0; c < COLS; c++) {
        int x = X0 + c * CELL, y = Y0 + r * CELL;
        if ((r + c) & 1) g.fillRect(x, y, CELL, CELL, 0xC4CA);
        if (put[r][c]) piece(g, x, y, CELL, put[r][c], 0xBDF7, 0x8A22);
      }
    // the flashing gap
    if (phase == PICK) {
      int k = gaps[gapAt], x = X0 + pathC[k] * CELL, y = Y0 + pathR[k] * CELL;
      if ((t / 250) % 2) g.drawRect(x + 1, y + 1, CELL - 2, CELL - 2, col::GOLD);
      g.drawRect(x, y, CELL, CELL, col::WHITE);
    }
    // the station at each end, and the train
    g.fillRect(0, Y0 + startRow * CELL + 8, X0, CELL - 16, 0xE8C4);
    int tr = train < 0 ? 0 : train;
    if (phase == RUN || phase == DONE || (phase == WRECK && train >= 0)) {
      (void)tr;
      float x, y, head;
      along(trainP, x, y, head);
      // the engine faces along the track: the picture faces right, so going left it is mirrored
      float deg = head * 57.29578f;
      bool left = cosf(head) < -0.01f;
      marketArtDrawTurned(g, ART_GAME_TRAIN, (int)x, (int)y, 1.0f, left, left ? deg - 180 : deg);
      if (phase == WRECK) textMid(g, (int)x, (int)y - 20, 2, col::WHITE, "!");
    }
    // the tray
    int tw = trayN * 40;
    int x0 = (SCREEN_W - tw) / 2;
    g.fillRoundRect(x0 - 6, 238, tw + 12, 52, 8, 0x8A22);
    for (int i = 0; i < trayN; i++) {
      int x = x0 + i * 40, y = 244;
      bool on = i == sel && phase == PICK;
      g.fillRoundRect(x + 1, y, 38, 40, 5, on ? col::GOLD : 0xB3A6);
      piece(g, x + 3, y + 3, 34, tray[i], 0x3186, 0x6A20);
    }
    textCentreOutlined(g, 306, 1, col::WHITE, 0x3007, phase == WRECK ? (train < 0 ? "Too slow!" : "Off the rails!") : "turn: piece  click: lay it");
  }
};
constexpr uint8_t TrainGame::TYPE[TrainGame::TYPES];

static TrainGame train;
Game *gameTrain() { return &train; }
