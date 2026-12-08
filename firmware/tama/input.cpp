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
    if (pressed & BTN_PUSH) { pushUsed = false; pushedAt = now; }
    if (pressed & BTN_A) push(EV_A);
    if (pressed & BTN_B) push(EV_B);
    if ((released & BTN_PUSH) && !pushUsed) push(now - pushedAt >= LONG_MS ? EV_LONG_CLICK : EV_CLICK);
  }
  // Knob: while the push is held, turning means zoom, one step per ZOOM_CLICKS
  // clicks in the same direction (so a nudge doesn't change screens).
  if (!(stable & BTN_PUSH)) zoomAcc = 0;
  if (stable & BTN_PUSH) {
    if (clicks) pushUsed = true;
    if ((clicks > 0 && zoomAcc < 0) || (clicks < 0 && zoomAcc > 0)) zoomAcc = 0;  // turned back: start over
    zoomAcc += clicks;
    for (; zoomAcc >= ZOOM_CLICKS; zoomAcc -= ZOOM_CLICKS) push(EV_ZOOM_IN);
    for (; zoomAcc <= -ZOOM_CLICKS; zoomAcc += ZOOM_CLICKS) push(EV_ZOOM_OUT);
    return;
  }
  for (; clicks > 0; clicks--) push(EV_CW);
  for (; clicks < 0; clicks++) push(EV_CCW);
}
