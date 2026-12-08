// What the app draws on: a 240x320 RGB565 canvas held in memory, pushed to the
// screen in one go by hal_present(). On the board that is Arduino_GFX's own
// Arduino_Canvas; the emulator supplies a class with the same methods.
//
// App code may use only: width height fillScreen fillRect drawRect fillRoundRect
// drawRoundRect drawFastHLine drawFastVLine drawLine fillCircle drawCircle
// fillTriangle setTextColor(fg) setTextSize setCursor print(const char*) printf.
// Text is the classic 5x7 font: each character is 6*size wide, 8*size tall.
#pragma once
#ifdef TAMA_EMU
#include "emu_canvas.h"
#else
#include <Arduino_GFX_Library.h>
typedef Arduino_Canvas Canvas;
#endif
