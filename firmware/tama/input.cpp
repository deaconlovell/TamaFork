#include "input.h"
#include "hal.h"

const char *evName(Ev e) {
  switch (e) {
    case EV_CW: return "cw";
    case EV_CCW: return "ccw";
    case EV_CLICK: return "click";
    case EV_A: return "a";
    case EV_B: return "b";
    case EV_ZOOM_IN: return "zoom-in";
    case EV_ZOOM_OUT: return "zoom-out";
    default: return "none";
  }
}

void InputDecoder::push(Ev e) {
  uint8_t n = (head + 1) & 15;
  if (n != tail) { q[head] = e; head = n; }
}

Ev InputDecoder::next() {
  if (tail == head) return EV_NONE;
  Ev e = q[tail];
  tail = (tail + 1) & 15;
  return e;
}

void InputDecoder::update(uint32_t now, int clicks, uint8_t raw) {
  // Buttons: a level must hold for DEBOUNCE_MS before it counts.
  if (raw != lastRaw) { lastRaw = raw; rawSince = now; }
  if (raw != stable && now - rawSince >= DEBOUNCE_MS) {
    uint8_t pressed = raw & ~stable, released = stable & ~raw;
    stable = raw;
    if (pressed & BTN_PUSH) pushUsed = false;
    if (pressed & BTN_A) push(EV_A);
    if (pressed & BTN_B) push(EV_B);
    if ((released & BTN_PUSH) && !pushUsed) push(EV_CLICK);
  }
  // Knob: while the push is held, turning means zoom.
  bool zoom = stable & BTN_PUSH;
  for (; clicks > 0; clicks--) { push(zoom ? EV_ZOOM_IN : EV_CW); if (zoom) pushUsed = true; }
  for (; clicks < 0; clicks++) { push(zoom ? EV_ZOOM_OUT : EV_CCW); if (zoom) pushUsed = true; }
}
