// Turns raw knob clicks and button levels into events. Pure C++, so it is tested
// on the desktop with made-up timings.
//
//   turn            EV_CW / EV_CCW, one per click
//   click           EV_CLICK, sent when the knob is LET GO (so hold + turn can mean zoom)
//   hold + turn     EV_ZOOM_IN (clockwise) / EV_ZOOM_OUT; no click is sent afterwards
//   A, B            EV_A / EV_B, sent on press
#pragma once
#include <stdint.h>

enum Ev : uint8_t { EV_NONE, EV_CW, EV_CCW, EV_CLICK, EV_A, EV_B, EV_ZOOM_IN, EV_ZOOM_OUT };
const char *evName(Ev e);

class InputDecoder {
public:
  static const uint32_t DEBOUNCE_MS = 20;
  void update(uint32_t now, int clicks, uint8_t rawButtons);
  void inject(Ev e) { push(e); }
  Ev next();
  void clear() { head = tail = 0; }
  uint8_t held() const { return stable; }   // debounced BTN_* bits

private:
  uint8_t stable = 0, lastRaw = 0;
  uint32_t rawSince = 0;
  bool pushUsed = false;  // the knob was turned while held: no click on release
  Ev q[16];
  uint8_t head = 0, tail = 0;
  void push(Ev e);
};
