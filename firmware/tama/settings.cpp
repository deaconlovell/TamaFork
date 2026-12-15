#include "settings.h"
#include "hal.h"
#include <string.h>

static const uint8_t SETTINGS_VERSION = 1;
static const char *KEY = "settings";

Settings settings;
static Settings saved;  // what is in storage, so we only write when it changed

const uint16_t SLEEP_SECS[] = {15, 30, 60, 120, 300, 0};
const char *const SLEEP_NAMES[] = {"15 s", "30 s", "1 min", "2 min", "5 min", "Never"};
const int SLEEP_COUNT = sizeof(SLEEP_SECS) / sizeof(SLEEP_SECS[0]);
const char *const B_ACTION_NAMES[] = {"Screen off", "Settings", "Set clock"};

void settingsDefaults() {
  memset(&settings, 0, sizeof settings);
  settings.version = SETTINGS_VERSION;
  settings.brightness = 80;
  settings.sleepIdx = 1;  // 30 s
  settings.bAction = B_SCREEN_OFF;
  settings.clock24 = 1;
  settings.sound = 5;
  settings.soundSet = 1;
}

void settingsLoad() {
  settingsDefaults();
  Settings s;
  if (hal_load(KEY, &s, sizeof s) == sizeof s && s.version == SETTINGS_VERSION) {
    // keep each value only if it is in range, so a bad record can't brick the UI
    if (s.brightness >= 10 && s.brightness <= 100) settings.brightness = s.brightness;
    if (s.sleepIdx < SLEEP_COUNT) settings.sleepIdx = s.sleepIdx;
    if (s.bAction < B_ACTION_COUNT) settings.bAction = s.bAction;
    settings.clock24 = s.clock24 ? 1 : 0;
    settings.setupDone = s.setupDone ? 1 : 0;
    if (s.soundSet && s.sound <= 10) settings.sound = s.sound;
  }
  saved = settings;
}

void settingsSave() {
  if (memcmp(&saved, &settings, sizeof settings) == 0) return;
  hal_save(KEY, &settings, sizeof settings);
  saved = settings;
  hal_log("[settings] saved: brightness %d%%, screen off %s, B = %s, %s clock, sounds %d\n", settings.brightness,
          SLEEP_NAMES[settings.sleepIdx], B_ACTION_NAMES[settings.bAction], settings.clock24 ? "24 h" : "12 h", settings.sound);
}

uint8_t settingsBacklight() { return (uint8_t)(settings.brightness * 255 / 100); }
uint32_t settingsSleepMs() { return SLEEP_SECS[settings.sleepIdx] * 1000UL; }
