// What the emulator window and the tests use to drive the desktop HAL.
#pragma once
#include <stdint.h>
#include <string>

struct EmuState {
  int clicks = 0;               // knob clicks waiting to be read (+ = clockwise)
  uint8_t buttons = 0;          // BTN_* bits held
  uint8_t backlight = 0;        // what the app last set
  bool frameReady = false;      // hal_present() was called
  int batteryPct = 87;
  bool charging = false;
  bool manualTime = false;      // tests: time only moves with emuAdvance()
  uint32_t manualMs = 0;
  long long rtcOffset = 0;      // seconds added to the PC's clock (set by "Date & time")
  bool rtcFixed = false;        // tests: the clock reads rtcFixedTime + manualMs/1000
  long long rtcFixedTime = 0;   // seconds since 2000-01-01, local
  std::string storePath;        // where saved records live; empty = memory only
  std::string sdPath;           // the folder standing in for the SD card; empty = no card
  uint32_t seed = 12345;        // hal_random
};
extern EmuState emu;

void emuAdvance(uint32_t ms);   // manual time only
bool emuSavePng(const char *path);  // the canvas as a PNG
void emuClearStore();
