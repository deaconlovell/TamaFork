// The screen manager: a stack of screens, the HUD on top, the zoom levels at the
// bottom of the stack, button B's shortcut, and screen sleep.
//
//   zoom levels (hold click + turn):   Floor plan  <->  Home  <->  Mood & cycle
//   A                                   back one screen (at a zoom level: back to Home)
//   a click while asleep                wakes the screen on Home and does nothing else; A, B and turns do nothing
#pragma once
#include "hal.h"
#include "input.h"

const int TOUR_RESET = -1;
struct Screen {
  const char *title;
  explicit Screen(const char *t) : title(t) {}
  virtual ~Screen() {}
  virtual void enter() {}
  virtual void leave() {}
  virtual bool event(Ev e) { (void)e; return false; }  // true = used it
  virtual void draw(Canvas &g) = 0;                     // draws below the HUD
  virtual bool animate(uint32_t now) { (void)now; return false; }  // true = redraw now
  virtual bool showHud() const { return true; }
  virtual bool zoomable() const { return true; }        // false in games
  virtual bool ownsZoomSteps() const { return false; }  // gets hold + turn (EV_ZOOM_STEP_*) itself (the reader)
  virtual int houseRoom() const { return -1; }          // its room's opening on the dollhouse, if any
  virtual int backdropDim() const { return 165; }       // how dim its room is behind it (0..256)
  virtual bool coversScreen() const { return false; }
  virtual uint32_t sleepAfterMs() const { return 0; }   // its own screen timeout (0: the setting's); "never" stays never
  virtual bool richButtons() const { return false; }    // A and B on release, hold A + turn, hold B (input.h)
  // Its background music (decision 113): a loop's key, "" for none (the jukebox), or nullptr to keep
  // the music of the screen below it.
  virtual const char *music() const { return nullptr; }
  virtual bool wantsPress() const { return false; }     // gets EV_PRESS (the knob going down)   // draws every pixel: no need to clear first
  // For Dean's tours (tour.cpp, which names the numbers): what the screen is doing (-1: still moving),
  // what is chosen on it, and setting it up for a step. TOUR_RESET: practice is over, start clean.
  virtual int tourState() { return 0; }
  virtual int tourSel() { return 0; }
  virtual void tourDo(int what) { (void)what; }
  virtual bool tourSpot(int &x0, int &y0, int &x1, int &y1) { return false; }   // what to light up, if the step doesn't say
};

void app_setup();
void app_loop();

void app_inject(Ev e);   // as if the input happened (serial commands, tests)
void app_push(Screen *s);
void app_pop();
void app_home();
void app_zoom_to(int level);   // 0 floor plan, 1 Home, 2 forms: as the hold-and-turn zoom, flown
void app_jump(int level);      // straight to a zoom level, everything else closed (no flying)
void app_undraw_tour();       // the screen as it is without Dean on it (a transition is about to start from it)
void app_dirty();        // redraw on the next loop
void app_sleep_now();
bool app_make_room(size_t need);   // before work that needs a big buffer: frees what can be read again; true = there's room
void app_block_sleep(bool on);  // the focus timer keeps the screen on

// Development switch: 1 = never sleep on its own, and "Screen off" only turns the backlight off
// (the chip stays awake, so USB flashing and the serial monitor always work). Set 0 for real use.
#ifndef TAMA_NO_SLEEP
#define TAMA_NO_SLEEP 0
#endif

Screen *app_top();
bool app_backdrop();     // this frame, a room was drawn behind the top screen
int app_depth();
bool app_asleep();
uint32_t app_coins();     // the wallet (wallet.h)
bool app_time_ok();
const DateTime &app_now();
void app_time_changed();  // re-read the clock now (after setting it)

#define HUD_H 20
#define TAMA_VERSION "0.4"  // shown in the Attic
