// The screen manager: a stack of screens, the HUD on top, the zoom levels at the
// bottom of the stack, button B's shortcut, and screen sleep.
//
//   zoom levels (hold click + turn):   Floor plan  <->  Home  <->  Mood & cycle
//   A                                   back one screen (at a zoom level: back to Home)
//   any input while asleep              wakes the screen on Home; that input does nothing else
#pragma once
#include "hal.h"
#include "input.h"

struct Screen {
  const char *title;
  explicit Screen(const char *t) : title(t) {}
  virtual ~Screen() {}
  virtual void enter() {}
  virtual void leave() {}
  virtual bool event(Ev e) { (void)e; return false; }  // true = used it
  virtual void draw(Canvas &g) = 0;                     // draws below the HUD
  virtual bool showHud() const { return true; }
  virtual bool zoomable() const { return true; }        // false in games
};

void app_setup();
void app_loop();

void app_inject(Ev e);   // as if the input happened (serial commands, tests)
void app_push(Screen *s);
void app_pop();
void app_home();
void app_dirty();        // redraw on the next loop
void app_sleep_now();
void app_block_sleep(bool on);  // the focus timer keeps the screen on

Screen *app_top();
int app_depth();
bool app_asleep();
bool app_time_ok();
const DateTime &app_now();
void app_time_changed();  // re-read the clock now (after setting it)

#define HUD_H 20
