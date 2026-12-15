// Get In Shape (spec 17.3 #6): an outline made of two or three pieces, and a tray of pieces.
// Turn to pick a piece, click to try it: one that belongs slots in, one that doesn't shakes.
// When the outline is full the next comes. 60 seconds; 2 coins for each shape finished, and a
// wrong piece takes a shape off.
#include "games.h"
#include "sound.h"
#include <stdio.h>
#include "hal.h"
#include "ui.h"

struct ShapeGame : Game {
  static const uint32_t SESSION_MS = 60000, SHAKE_MS = 350, DONE_MS = 500;
  static const int G = 5;                       // the outline's grid
  // pieces as cell lists (x, y), up to 4 cells
  struct Piece { uint8_t n; int8_t x[4], y[4]; };
  static constexpr int BASES = 7;
  Piece bases[BASES] = {
      {2, {0, 1}, {0, 0}},                 // domino
      {3, {0, 1, 2}, {0, 0, 0}},           // I3
      {3, {0, 0, 1}, {0, 1, 1}},           // L3
      {4, {0, 1, 0, 1}, {0, 0, 1, 1}},     // O
      {4, {0, 1, 2, 1}, {0, 0, 0, 1}},     // T
      {4, {0, 0, 0, 1}, {0, 1, 2, 2}},     // L4
      {4, {1, 2, 0, 1}, {0, 0, 1, 1}},     // S
  };
  static const uint16_t COLS[6];
  int8_t owner[G][G];          // which needed piece fills each outline cell (-1 none)
  bool filled[3];
  int need = 0;                // pieces in this outline
  Piece tray[6];
  int8_t trayNeed[6];          // the needed piece it is, or -1 for a decoy
  bool used[6];
  int trayN = 0, sel = 0, lastSec = -1;
  uint32_t shakeAt = 0, doneAt = 0;
  bool shaking = false, done = false;
  ShapeGame() : Game("Get In Shape", "shapes", "Turn to pick, click to fit it") {}

  static Piece turned(const Piece &p, int quarter) {
    Piece q = p;
    for (int k = 0; k < quarter; k++)
      for (int i = 0; i < q.n; i++) { int8_t x = q.x[i]; q.x[i] = -q.y[i]; q.y[i] = x; }
    int8_t mx = 99, my = 99;
    for (int i = 0; i < q.n; i++) { if (q.x[i] < mx) mx = q.x[i]; if (q.y[i] < my) my = q.y[i]; }
    for (int i = 0; i < q.n; i++) { q.x[i] -= mx; q.y[i] -= my; }
    return q;
  }
  static bool same(const Piece &a, const Piece &b) {
    if (a.n != b.n) return false;
    for (int i = 0; i < a.n; i++) {
      bool f = false;
      for (int j = 0; j < b.n; j++) f |= a.x[i] == b.x[j] && a.y[i] == b.y[j];
      if (!f) return false;
    }
    return true;
  }
  Piece random() { return turned(bases[hal_random(BASES)], hal_random(4)); }

  bool place(const Piece &p, int idx, bool mustTouch) {
    for (int tries = 0; tries < 60; tries++) {
      int ox = hal_random(G), oy = hal_random(G);
      bool ok = true, touch = !mustTouch;
      for (int i = 0; i < p.n && ok; i++) {
        int x = ox + p.x[i], y = oy + p.y[i];
        if (x >= G || y >= G || owner[y][x] >= 0) { ok = false; break; }
        const int DX[4] = {1, -1, 0, 0}, DY[4] = {0, 0, 1, -1};
        for (int d = 0; d < 4; d++) {
          int nx = x + DX[d], ny = y + DY[d];
          if (nx >= 0 && ny >= 0 && nx < G && ny < G && owner[ny][nx] >= 0) touch = true;
        }
      }
      if (!ok || !touch) continue;
      for (int i = 0; i < p.n; i++) owner[oy + p.y[i]][ox + p.x[i]] = (int8_t)idx;
      return true;
    }
    return false;
  }

  void next() {
    Piece parts[3];
    do {
      for (auto &r : owner) for (auto &c : r) c = -1;
      need = 2 + hal_random(2);
      bool ok = true;
      for (int i = 0; i < need && ok; i++) {
        parts[i] = random();
        ok = place(parts[i], i, i > 0);
      }
      if (ok) break;
    } while (true);
    for (int i = 0; i < need; i++) filled[i] = false;
    // the tray: the needed pieces and decoys that aren't the same as any of them
    trayN = 0;
    for (int i = 0; i < need; i++) { tray[trayN] = parts[i]; trayNeed[trayN++] = (int8_t)i; }
    int want = need + 3;
    while (trayN < want) {
      Piece d = random();
      bool clash = false;
      for (int i = 0; i < trayN; i++) clash |= same(d, tray[i]);
      if (clash) continue;
      tray[trayN] = d;
      trayNeed[trayN++] = -1;
    }
    for (int i = trayN - 1; i > 0; i--) {
      int j = hal_random(i + 1);
      Piece p = tray[i]; tray[i] = tray[j]; tray[j] = p;
      int8_t k = trayNeed[i]; trayNeed[i] = trayNeed[j]; trayNeed[j] = k;
    }
    for (bool &u : used) u = false;
    sel = 0;
    done = false;
  }

  void start(uint32_t t) override {
    (void)t;
    lastSec = -1;
    shaking = false;
    next();
  }

  void input(Ev e, uint32_t t) override {
    if (done) return;
    if (e == EV_CW || e == EV_CCW) {
      int step = e == EV_CW ? 1 : trayN - 1;
      for (int k = 0; k < trayN; k++) {   // skip the ones already in
        sel = (sel + step) % trayN;
        if (!used[sel]) break;
      }
    } else if (e == EV_CLICK && !used[sel]) {
      int k = trayNeed[sel];
      if (k >= 0) {
        used[sel] = true;
        filled[k] = true;
        bool all = true;
        for (int i = 0; i < need; i++) all &= filled[i];
        if (all) { done = true; doneAt = t; score++; coins = 2 * score; soundPlay(SFX_G_RIGHT); }
        else { soundPlay(SFX_G_PLACE); input(EV_CW, t); }
      } else {            // a wrong piece costs a point (Ber: a teensy bit more punishing)
        shaking = true;
        shakeAt = t;
        soundPlay(SFX_G_WRONG);
        if (score > 0) score--;
        coins = 2 * score;
      }
    }
  }

  bool update(uint32_t t) override {
    if (t >= SESSION_MS && !done) { over = true; return true; }
    if (shaking && t - shakeAt >= SHAKE_MS) shaking = false;
    if (done && t - doneAt >= DONE_MS) {
      if (t >= SESSION_MS) { over = true; return true; }
      next();
    }
    int sec = (int)(t / 100);
    bool d = sec != lastSec;
    lastSec = sec;
    return d || shaking || done;
  }

  void drawPiece(Canvas &g, const Piece &p, int cx, int cy, int cell, uint16_t c) {
    int w = 0, h = 0;
    for (int i = 0; i < p.n; i++) { if (p.x[i] + 1 > w) w = p.x[i] + 1; if (p.y[i] + 1 > h) h = p.y[i] + 1; }
    int x0 = cx - w * cell / 2, y0 = cy - h * cell / 2;
    for (int i = 0; i < p.n; i++) {
      g.fillRect(x0 + p.x[i] * cell, y0 + p.y[i] * cell, cell, cell, 0x3007);
      g.fillRect(x0 + p.x[i] * cell + 1, y0 + p.y[i] * cell + 1, cell - 2, cell - 2, c);
    }
  }

  void draw(Canvas &g, uint32_t t) override {
    gameBg(g, GBG_SHAPE, 0, done ? 0x07E0 : 0);
    g.fillRoundRect(6, 4, SCREEN_W - 12, 33, 8, 0x3186);   // so the top line reads over the wall
    uint32_t left = t < SESSION_MS ? SESSION_MS - t : 0;
    g.fillRoundRect(12, 10, SCREEN_W - 24, 8, 4, 0x2945);
    g.fillRoundRect(12, 10, (int)((SCREEN_W - 24) * left / SESSION_MS), 8, 4, left < 10000 ? col::WARN : 0xFBB5);
    char buf[24];
    snprintf(buf, sizeof buf, "%d shapes", score);
    textRight(g, SCREEN_W - 12, 26, 1, col::GOLD, buf);
    // the outline, centred on what it uses
    const int CELL = 24;
    int minx = G, miny = G, maxx = 0, maxy = 0;
    for (int y = 0; y < G; y++)
      for (int x = 0; x < G; x++)
        if (owner[y][x] >= 0) {
          if (x < minx) minx = x;
          if (y < miny) miny = y;
          if (x > maxx) maxx = x;
          if (y > maxy) maxy = y;
        }
    int ox = SCREEN_W / 2 - (maxx - minx + 1) * CELL / 2 - minx * CELL;
    int oy = 96 - (maxy - miny + 1) * CELL / 2 - miny * CELL;
    for (int y = 0; y < G; y++)
      for (int x = 0; x < G; x++) {
        int k = owner[y][x];
        if (k < 0) continue;
        int px = ox + x * CELL, py = oy + y * CELL;
        if (filled[k]) {
          g.fillRect(px, py, CELL, CELL, 0x3007);
          g.fillRect(px + 1, py + 1, CELL - 2, CELL - 2, COLS[k]);
        } else {
          g.drawRect(px, py, CELL, CELL, 0xE73C);   // chalk on the blackboard
          g.drawRect(px + 1, py + 1, CELL - 2, CELL - 2, 0x8C92);
        }
      }
    // the tray: two rows of three
    for (int i = 0; i < trayN; i++) {
      int x = 12 + (i % 3) * 74, y = 168 + (i / 3) * 66;
      bool on = i == sel;
      int shake = on && shaking ? ((t - shakeAt) / 40 % 2 ? 5 : -5) : 0;
      g.fillRoundRect(x + shake, y, 68, 60, 8, on ? col::WHITE : 0x3186);
      g.fillRoundRect(x + 3 + shake, y + 3, 62, 54, 6, on ? col::GOLD : 0x7BCF);
      if (!used[i]) drawPiece(g, tray[i], x + 34 + shake, y + 30, 12, on ? 0xFB56 : 0xDEFB);
    }
    textCentreOutlined(g, 306, 1, col::WHITE, 0x3007, "A: pause");
  }
};
const uint16_t ShapeGame::COLS[6] = {0xFB56, 0x4C9F, 0x2E6A, 0xFEA0, 0xB61F, 0xFC60};

static ShapeGame shape;
Game *gameShape() { return &shape; }
