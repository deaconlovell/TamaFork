// The carnival (spec 14.10, 14.11, 16, 17): the games, their high scores and the screens
// around them. Each game is a Game: the host screen runs it full screen (no HUD), pauses it
// on A, and afterwards pays its coins with the highscore bonuses.
//
// Games are drawn in code for now (decision 26); an art pass comes at the end of phase 6.
#pragma once
#include <stdint.h>
#include "app.h"

// Saved in the scores: add new games at the end.
enum GameID : uint8_t { G_MATHS, G_DINO, G_CLOCK, G_SWORD, G_FLIP, G_FROG, G_TRAIN, G_SHADOW, G_SHAPE, G_CUBES, G_COUNT };

struct Game {
  const char *name;
  const char *unit;   // the score's word on the leaderboard: "correct", "jumps", "coins"
  const char *hint;   // one line on the pre-game screen
  explicit Game(const char *n, const char *u, const char *h) : name(n), unit(u), hint(h) {}
  virtual ~Game() {}
  // t is the game's own clock in ms: it stands still while paused.
  virtual void start(uint32_t t) = 0;
  virtual void input(Ev e, uint32_t t) = 0;   // turns and clicks (A is the host's)
  virtual bool update(uint32_t t) = 0;        // true = redraw
  virtual void draw(Canvas &g, uint32_t t) = 0;  // the whole 240 x 320 screen
  // Reads the knob's button itself (hal_buttons) for hold and let go; turns while it is held
  // still come to input() as EV_CW / EV_CCW, and clicks don't come at all.
  virtual bool clickHeld() const { return false; }
  // Reads the A button itself (hal_buttons): then B pauses instead of A.
  virtual bool usesA() const { return false; }
  bool over = false;
  int score = 0;
  int coins = 0;      // base coins, before the highscore bonuses (few on purpose: decision 144)
  // Levels to pick on its first screen by turning (Quick Maths); remembered.
  virtual int levels() const { return 0; }
  virtual int level() const { return 0; }
  virtual void setLevel(int l) { (void)l; }
  virtual const char *levelName(int l) const { (void)l; return ""; }
  virtual const char *levelNote(int l) const { (void)l; return ""; }
  virtual int per() const { return 1; }   // points to a coin, said on the results
};
Game *gameGet(GameID id);

// The games' backgrounds (PixelLab, tools/art/make_game_bg.py), drawn over the whole screen.
// Row y shows picture row y + yoff: a row above the picture repeats its top WELL_BAND rows (the
// well in Flip the Frog climbs for ever), one below it repeats the last. tint, if not 0, is mixed
// in half and half (the red or green flash after an answer).
enum GameBg { GBG_SWORD, GBG_FLIP, GBG_FROG, GBG_TRAIN, GBG_SHADOW, GBG_SHAPE, GBG_CUBES, GBG_BRAIN };
static const int WELL_BAND = 172;   // 4 courses of the well's bricks
void gameBg(Canvas &g, GameBg bg, int yoff = 0, uint16_t tint = 0);
uint16_t mix565(uint16_t a, uint16_t b);   // half and half

// High scores (spec 16.2, 16.4): the top 20 of each game, kept forever in the board's flash,
// and the current pet's best of each, cleared when a new pet hatches.
#define SCORES_KEPT 20
struct ScoreEntry {
  uint16_t score, coins;
  int16_t species;
  int32_t day;          // tamaDay() it was played
  char pet[9];
};
void scoresLoad();
int scoresCount(GameID g);
const ScoreEntry &scoresAt(GameID g, int i);   // 0 = the best
int scoresPetBest(GameID g);                   // -1 = none yet this pet
void scoresNewPet();                           // petNewCycle calls this
void scoresClearAll();                         // tests

// The payout of one finished game (spec 16.2): bonuses on the base coins, rounded down.
struct GameResult {
  int score, base, petBonus, deviceBonus, total;
  bool petBest, deviceBest;
  int rank;                                    // its place on the leaderboard, -1 if not on it
};
GameResult scoresRecord(GameID g, int score, int baseCoins);

// Screens
extern Screen *scrOutdoor;      // through the front door: Carnival or Market
extern Screen *scrCarnival;     // the roulette
void outdoorZoomOut();          // call just before leaving the Carnival or Market for the square
void carnivalPlay(GameID g);    // straight to a game's pre-game screen (tests, serial console)
const char *gameName(GameID g);
