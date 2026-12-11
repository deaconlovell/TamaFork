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
    case EV_LONG_CLICK: return "long-click";
    case EV_ZOOM_STEP_IN: return "zoom-step-in";
    case EV_ZOOM_STEP_OUT: return "zoom-step-out";
    case EV_ZOOM_END: return "zoom-end";
    case EV_PRESS: return "press";
    case EV_A_CW: return "a-cw";
    case EV_A_CCW: return "a-ccw";
    case EV_B_LONG: return "b-long";
    case EV_A_LONG: return "a-long";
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
    if (pressed & BTN_PUSH) { pushUsed = false; pushedAt = now; push(EV_PRESS); }
    if (pressed & BTN_A) { if (rich) { aArmed = true; aAt = now; } else push(EV_A); }
    if ((released & BTN_A) && aArmed) { aArmed = false; push(EV_A); }
    if (pressed & BTN_B) { if (rich) { bArmed = true; bAt = now; } else push(EV_B); }
    if ((released & BTN_B) && bArmed) { bArmed = false; push(EV_B); }
    if ((released & BTN_PUSH) && !pushUsed) push(now - pushedAt >= LONG_MS ? EV_LONG_CLICK : EV_CLICK);
    if ((released & BTN_PUSH) && pushUsed) push(EV_ZOOM_END);
  }
  if (bArmed && (stable & BTN_B) && now - bAt >= LONG_MS) { bArmed = false; push(EV_B_LONG); }   // held: at once
  if (aArmed && (stable & BTN_A) && now - aAt >= LONG_MS && !clicks) { aArmed = false; push(EV_A_LONG); }
  // Knob: while the push is held, every click is a zoom step (the app moves the picture with it)
  if (stable & BTN_PUSH) {
    if (clicks) pushUsed = true;
    for (; clicks > 0; clicks--) push(EV_ZOOM_STEP_IN);
    for (; clicks < 0; clicks++) push(EV_ZOOM_STEP_OUT);
    return;
  }
  if (rich && (stable & BTN_A)) {   // hold A + turn
    if (clicks) aArmed = false;
    for (; clicks > 0; clicks--) push(EV_A_CW);
    for (; clicks < 0; clicks++) push(EV_A_CCW);
    return;
  }
  for (; clicks > 0; clicks--) push(EV_CW);
  for (; clicks < 0; clicks++) push(EV_CCW);
}
