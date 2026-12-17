// Things Ber can change in Settings, kept across restarts.
#pragma once
#include <stdint.h>

enum BAction : uint8_t { B_SCREEN_OFF, B_SETTINGS, B_SET_CLOCK, B_ACTION_COUNT };

struct Settings {
  uint8_t version;
  uint8_t brightness;   // percent, 10..100
  uint8_t sleepIdx;     // index into SLEEP_SECS
  uint8_t bAction;      // what button B does when the screen doesn't use it
  uint8_t clock24;      // 1 = 24-hour clock
  uint8_t setupDone;    // first setup finished (spec 8.1)
  uint8_t sound;        // UI sounds: 0 off, 1..10 how loud
  uint8_t soundSet;     // 1 once sound was saved (older records had 0 here: they get the default)
  uint8_t music;        // background music: 0 off, 1..10 how loud (decision 113)
  uint8_t jukeAll;      // 1 = the jukebox's song plays on everywhere, over the rooms' music (decision 114)
  uint8_t spare[2];
};

extern Settings settings;
extern const uint16_t SLEEP_SECS[];      // 0 = never
extern const char *const SLEEP_NAMES[];
extern const int SLEEP_COUNT;
extern const char *const B_ACTION_NAMES[];

void settingsDefaults();
void settingsLoad();
void settingsSave();          // only writes if something changed
uint8_t settingsBacklight();  // brightness as 0..255
uint32_t settingsSleepMs();   // 0 = never
