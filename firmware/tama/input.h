// Turns raw knob clicks and button levels into events. Pure C++, so it is tested
// on the desktop with made-up timings.
//
//   turn            EV_CW / EV_CCW, one per click
//   click           EV_CLICK, sent when the knob is LET GO (so hold + turn can mean zoom)
//   long click      EV_LONG_CLICK instead, if it was held LONG_MS or more without turning
//   hold + turn     EV_ZOOM_STEP_IN (clockwise) / EV_ZOOM_STEP_OUT, one per click, then
//                   EV_ZOOM_END when the knob is let go (no click is sent). The app moves the
//                   zoom a step per click and changes level every ZOOM_CLICKS clicks.
//   EV_ZOOM_IN/OUT  a whole zoom level at once (serial commands, tests)
//   A               EV_A, sent when it's LET GO (so hold A + turn can mean something else)
//   hold A + turn   EV_A_CW / EV_A_CCW, one per click (lists: jump a letter); then no EV_A on release
//   B               EV_B, sent on press
//   press           EV_PRESS the moment the knob goes down (as well as the click on release); only
//                   screens that ask for it get it (games, where a release is too late)
#pragma once
#include <stdint.h>

enum Ev : uint8_t { EV_NONE, EV_CW, EV_CCW, EV_CLICK, EV_A, EV_B, EV_ZOOM_IN, EV_ZOOM_OUT, EV_LONG_CLICK,
                    EV_ZOOM_STEP_IN, EV_ZOOM_STEP_OUT, EV_ZOOM_END, EV_PRESS, EV_A_CW, EV_A_CCW };
const char *evName(Ev e);

class InputDecoder {
public:
  static const uint32_t DEBOUNCE_MS = 20;
  static const int ZOOM_CLICKS = 4;   // hold + turn this many clicks for one zoom level
  static const uint32_t LONG_MS = 600;  // a press at least this long is a long click
  void update(uint32_t now, int clicks, uint8_t rawButtons);
  void inject(Ev e) { push(e); }
  Ev next();
  void clear() { head = tail = 0; }
  uint8_t held() const { return stable; }   // debounced BTN_* bits

private:
  uint8_t stable = 0, lastRaw = 0;
  uint32_t rawSince = 0, pushedAt = 0;
  bool pushUsed = false;  // the knob was turned while held: no click on release
  bool aUsed = false;     // the knob was turned while A was held: no A on release
  Ev q[16];
  uint8_t head = 0, tail = 0;
  void push(Ev e);
};
