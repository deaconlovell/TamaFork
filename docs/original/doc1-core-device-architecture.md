# Habit Tamagotchi — Document 1: Core Device Architecture

## Overview

This document defines the foundational software architecture for the Habit Tamagotchi device. It covers hardware configuration, all core data structures, storage strategy, the time-based reminder engine, onboarding flow, sleep/wake management, mid-month detection, and Bluetooth sync. All subsequent documents (UI/navigation, habit systems, games, market, phone app) build directly on top of what is defined here.

---

## 1. Hardware Summary

| Component | Specification |
|---|---|
| Board | Waveshare ESP32-S3-Touch-LCD-2 (SKU 29667) |
| Processor | ESP32-S3R8, dual-core LX7, up to 240MHz |
| Display | 2-inch IPS LCD, 240×320 pixels, 262K colors, capacitive touch (touch unused in primary UX) |
| Memory | 512KB SRAM, 384KB ROM, 8MB PSRAM, 16MB Flash |
| Storage | External TF/SD card (sprites, game assets, monthly logs) |
| IMU | QMI8658 6-axis (3-axis accelerometer + 3-axis gyroscope) — available for pedometer feature, toggled in settings |
| Wireless | Bluetooth 5 BLE (primary sync method), Wi-Fi 2.4GHz (firmware updates and debug only) |
| Power | 3.7V MX1.25 LiPo battery via onboard charge/discharge management |
| USB | Type-C (charging, firmware flashing, debug serial) |

**Physical inputs (wired externally to GPIO pins):**
- Rotary encoder with integrated click button (rotate = navigate, click = confirm/select)
- Button A — global back/cancel
- Button B — configurable shortcut (default: return to home screen), assignable in settings

**Zoom gesture:** Hold encoder click button while rotating to transition between zoom levels. Clockwise = zoom in, counter-clockwise = zoom out.

---

## 2. Development Environment

- **Primary framework:** Arduino IDE with ESP32-S3 board support package
- **Display library:** LVGL (Light and Versatile Graphics Library) for UI rendering
- **File system:** LittleFS for internal flash storage; SD/FATFS library for TF card
- **BLE library:** ESP32 BLE Arduino library
- **NVS (Non-Volatile Storage):** Arduino Preferences library for persistent key-value storage on internal flash
- **RTC:** ESP32-S3 internal RTC, backed by LiPo battery to maintain time during power-off

---

## 3. Core Data Structures

All structures below are defined in C++ for the Arduino/ESP-IDF environment. Where JSON is referenced, it describes the serialized format used for SD card logs and BLE sync payloads.

---

### 3.1 Habit

Represents a single trackable habit. Fixed set — not user-customizable.

```cpp
enum HabitID {
  HABIT_WATER,
  HABIT_COFFEE,
  HABIT_TEETH,
  HABIT_SHOWER,
  HABIT_STEPS,       // optional, toggled in settings
  HABIT_TIDY,        // living room cleanliness tracker
  HABIT_FOCUS,       // library timer sessions
  HABIT_ENTERTAIN    // boredom/play tracker
};

struct Habit {
  HabitID   id;
  int       dailyGoal;              // target count per day (set in settings)
  int       todayCount;             // resets at midnight
  long      lastLoggedTimestamp;    // Unix timestamp of most recent log
  bool      reminderEnabled;        // per-habit toggle from settings
  int       monthlyLog[31];         // daily tallies, index 0 = day 1
};
```

**Notes:**
- `HABIT_TIDY` does not use `dailyGoal` or `reminderEnabled` in the standard way. It uses its own 3-day elapsed timer (see Section 5.2).
- `HABIT_FOCUS` logs session duration in minutes rather than a count.
- `HABIT_ENTERTAIN` triggers 1–2 boredom notifications per day, resolved by playing a game.

---

### 3.2 Mood Entry

A single mood log event. Multiple entries can exist per day.

```cpp
enum MoodID {
  MOOD_HAPPY,
  MOOD_SAD,
  MOOD_ANGRY,
  MOOD_ANXIOUS,
  MOOD_CALM,
  MOOD_EXCITED,
  MOOD_TIRED,
  MOOD_BORED,
  MOOD_GRATEFUL,
  MOOD_STRESSED,
  MOOD_LOVED,
  MOOD_MEH
  // 12 total — each has a single-word label and associated emoji/icon sprite
};

struct MoodEntry {
  MoodID  moodId;
  int     dayOfMonth;     // 1–31
  int     timeOfDayMins;  // minutes since midnight (e.g. 830 = 1:50pm)
};
```

**Monthly summary:** At end of month, tally total occurrences of each MoodID across all entries and determine the dominant mood. This drives the creature's eye/eyebrow overlay on the final form.

---

### 3.3 Cycle Entry

One entry per day cycle tracking is filled out. Retroactive entry is supported (user can fill in past days).

```cpp
enum FlowLevel {
  FLOW_NONE,
  FLOW_SPOTTING,
  FLOW_LIGHT,
  FLOW_MEDIUM,
  FLOW_HEAVY
};

struct CycleEntry {
  int         dayOfMonth;
  FlowLevel   flow;
  bool        symptoms[8];    // bitmask-style: cramps, bloating, headache, fatigue,
                               // mood swings, back pain, nausea, other
  int         painLevel;      // 0–5 scale
};
```

---

### 3.4 Creature

The active creature currently living on the device.

```cpp
enum EvolutionStage {
  STAGE_EGG,        // days 1–10
  STAGE_JUVENILE,   // days 11–20
  STAGE_ADULT       // days 21–31
};

struct Creature {
  char            name[9];                  // 8 chars max + null terminator
  EvolutionStage  stage;
  int             dayOfMonth;               // current day, 1–31
  long            monthStartTimestamp;      // Unix timestamp of month start
  MoodID          currentMood;             // most recently logged mood
  bool            isBored;                  // true when entertainment need is active
  bool            isSleeping;               // true during bedroom sleep mode
  int             equippedItems[16];        // item IDs from market (cosmetic only)
  int             wallpaperId;              // current room wallpaper
  int             roomDecorations[8];       // placed items (plants, toys, etc.)
};
```

---

### 3.5 Currency

Currency is perpetual — it persists across months and creature resets. Stored separately in NVS.

```cpp
struct Wallet {
  int   totalCoins;         // lifetime balance
  int   lifetimeEarned;     // for stats display only
  int   lifetimeSpent;      // for stats display only
};
```

---

### 3.6 Settings

All user-configurable preferences. Persisted to NVS.

```cpp
struct Settings {
  // Display
  int   screenBrightness;         // 0–100
  int   screenTimeoutSeconds;     // default 60; screen dims after inactivity
  
  // Sound
  int   volume;                   // 0–10; 0 = mute (if speaker/beeper present)

  // Habits
  int   habitGoals[8];            // daily target per HabitID
  bool  habitRemindersEnabled[8]; // per-habit reminder toggle

  // Features
  bool  cycleTrackingEnabled;     // shows/hides zoomed-in cycle form
  bool  pedometerEnabled;         // enables IMU step counting

  // Input
  int   buttonBAssignment;        // 0 = home (default), 1 = kitchen, 2 = library,
                                  // 3 = bathroom, 4 = bedroom, 5 = carnival, 6 = market

  // Time
  // Note: sleep/wake hours are managed via the bedroom screen, not settings menu
};
```

---

### 3.7 Monthly Record

The complete package transferred to the phone app at end of month (or on manual sync). Serialized as JSON for BLE transfer and SD card archiving.

```json
{
  "schemaVersion": 1,
  "creature": {
    "name": "Gloop",
    "monthYear": "2025-01",
    "finalStage": 2,
    "dominantMood": "MOOD_HAPPY",
    "appliedOverlays": ["OVERLAY_HYDRATED", "OVERLAY_NEGLECT_TEETH"],
    "equippedItems": [3, 7, 12],
    "wallpaperId": 2
  },
  "habits": {
    "HABIT_WATER":  [6, 9, 7, 8, 9, 5, 9, 8, 7, 6, 9, 9, 8, 7, 9, 8, 6, 9, 9, 7, 8, 9, 6, 9, 8, 7, 9, 9, 8, 9, 7],
    "HABIT_COFFEE": [2, 1, 3, 2, 2, 1, 2, 3, 2, 1, 2, 2, 1, 3, 2, 2, 1, 2, 3, 2, 1, 2, 2, 1, 3, 2, 2, 1, 2, 3, 2],
    "HABIT_TEETH":  [2, 2, 1, 2, 2, 2, 2, 1, 2, 2, 2, 2, 1, 2, 2, 2, 2, 1, 2, 2, 2, 2, 1, 2, 2, 2, 2, 1, 2, 2, 2],
    "HABIT_SHOWER": [1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1],
    "HABIT_FOCUS":  [0, 45, 0, 30, 60, 0, 25, 0, 45, 30, 0, 60, 0, 25, 45, 0, 30, 60, 0, 25, 0, 45, 30, 0, 60, 0, 25, 45, 0, 30, 60]
  },
  "moods": [
    { "moodId": "MOOD_HAPPY", "dayOfMonth": 1, "timeOfDayMins": 540 },
    { "moodId": "MOOD_TIRED", "dayOfMonth": 1, "timeOfDayMins": 1200 }
  ],
  "cycle": [
    { "dayOfMonth": 5, "flow": "FLOW_MEDIUM", "symptoms": [true, true, false, true, false, false, false, false], "painLevel": 3 }
  ],
  "highscores": {
    "GAME_DINO_RUN":    { "score": 840, "date": "2025-01-14" },
    "GAME_QUICK_MATHS": { "score": 22,  "date": "2025-01-22" }
  },
  "syncTimestamp": 1738368000
}
```

---

## 4. Storage Strategy

| Data | Location | Format | Notes |
|---|---|---|---|
| Settings | NVS (internal flash) | Key-value pairs | Survives deep sleep and power-off |
| Active creature state | NVS (internal flash) | Key-value pairs | Written on every meaningful state change |
| Today's habit counts | NVS (internal flash) | Key-value pairs | Reset at midnight |
| Monthly habit logs | SD card | JSON file per month | Written daily at midnight rollover |
| Mood log (current month) | SD card | Appended JSON array | Written on each mood submission |
| Cycle log (current month) | SD card | JSON file | Written on each cycle form submission |
| Completed monthly records | SD card | One JSON file per month | Archived, transferred to phone on sync |
| Sprites and game assets | SD card | BMP or RAW format | Read into PSRAM at screen load time |
| Highscores | SD card | JSON file | Updated after each game session |
| Currency/wallet | NVS (internal flash) | Key-value | Perpetual, never wiped |

**SD card directory structure:**
```
/sprites/
  /creature/
  /overlays/
  /rooms/
  /games/
/logs/
  /2025-01/
    habits.json
    moods.json
    cycle.json
    monthly_record.json
  /2025-02/
    ...
/scores/
  highscores.json
/market/
  inventory.json
```

**Write strategy:** Avoid writing to SD card more than necessary. Batch updates and write at natural pause points (midnight rollover, end of game session, mood form submission, sleep trigger). Never write to SD card during active animation.

---

## 5. Time and Reminder Engine

### 5.1 Habit Reminder Scheduler

The reminder system calculates whether a need bubble should be shown based on elapsed waking time versus logged count. No reminder schedule is stored — it is derived in real time.

**Algorithm (runs every 60 seconds while awake):**

```
For each enabled habit:
  wakingDurationMins  = (sleepTimeHour - wakeTimeHour) * 60
  slotIntervalMins    = wakingDurationMins / dailyGoal
  minutesAwake        = currentTime - wakeTime (in minutes)
  expectedCount       = floor(minutesAwake / slotIntervalMins)

  if todayCount < expectedCount:
    showNeedBubble(habit)
  else:
    hideNeedBubble(habit)
```

**Key behaviors:**
- If user logs ahead of pace, multiple upcoming slots are skipped automatically
- Reminders only fire during waking hours (wakeTime to sleepTime)
- Reminder suppressed if creature is sleeping
- Each habit has its own independent slot calculation

### 5.2 Living Room Tidy Timer

The living room visually degrades after 3 days without a tidy action. This is tracked separately from the habit reminder system.

```
lastTidyTimestamp = stored in NVS

elapsedDays = (currentTimestamp - lastTidyTimestamp) / 86400

if elapsedDays >= 3:
  showMessyRoomOverlay = true
else:
  showMessyRoomOverlay = false
```

### 5.3 Entertainment Need

Fires 1–2 times per day at semi-random intervals within waking hours. Resolved by completing any game at the carnival. Tracked as a simple boolean flag (`isBored`) on the Creature struct, reset after any game is completed.

### 5.4 Midnight Rollover

At midnight each day:
1. Copy all `todayCount` values to `monthlyLog[dayOfMonth - 1]` for each habit
2. Reset all `todayCount` values to 0
3. Increment `dayOfMonth` on the Creature struct
4. Check if `dayOfMonth` crossed an evolution threshold (10 or 20) and trigger stage change if so
5. Append today's summary to the SD card monthly log file
6. Check if month is complete (dayOfMonth > days in current month) and trigger end-of-month sequence

---

## 6. Onboarding Flow

Onboarding triggers on first boot (detected by absence of creature data in NVS).

```
Step 1: Welcome screen — display device logo/title

Step 2: Date detection
  - Read current date from RTC
  - Determine current day of month (1–31)

Step 3: Mid-month handling
  if dayOfMonth <= 10:
    → Start normally. Creature begins as Stage 1 (egg/blob).
    → monthStartTimestamp = first day of current month

  if dayOfMonth 11–20:
    → Display message: "Looks like the month has already started!
       Your creature will catch up tonight."
    → Creature begins as Stage 1
    → On first sleep trigger: auto-evolve to Stage 2 (juvenile)
    → monthStartTimestamp = first day of current month

  if dayOfMonth 21–31:
    → Display message: "You're joining late this month.
       A fresh start begins on the 1st!"
    → Creature begins as Stage 1
    → monthStartTimestamp = first day of NEXT month
    → Device enters a "waiting" state with an idle egg graphic
       until the new month begins

Step 4: Creature naming
  → Display: "Give your creature a name!"
  → Encoder scrolls through character set (A–Z, 0–9, space)
  → Encoder click confirms each character
  → Button A deletes last character
  → Maximum 8 characters
  → Confirm button finalizes name

Step 5: Habit goals setup
  → Scroll through each habit
  → Set daily goal using encoder (increment/decrement)
  → Pre-populated defaults shown:
      Water:   9 per day
      Coffee:  3 per day
      Teeth:   2 per day
      Shower:  1 per day
      Focus:   optional, defaults off
      Steps:   optional, defaults off

Step 6: Optional features
  → "Enable cycle tracking?" — Yes / No
  → "Enable step counter?" — Yes / No

Step 7: Complete
  → Egg appears on screen
  → Creature name displayed
  → Device enters normal home view
```

---

## 7. Evolution System

Evolution is time-based (calendar days), not performance-based. Performance affects final overlays only — not the timing of evolution.

| Days of Month | Stage | Visual |
|---|---|---|
| 1–10 | STAGE_EGG | Small blob/egg, minimal animation, static on floor |
| 11–20 | STAGE_JUVENILE | Generic humanoid creature, walking cycle active |
| 21–31 | STAGE_ADULT | Final base form, full animation set active, items visible |

**Evolution transition:** Triggered at midnight rollover when `dayOfMonth` crosses threshold. A brief animation plays on next wake (screen-on event after midnight). Does not interrupt sleep.

---

## 8. End of Month Sequence

Triggered at midnight on the last day of the calendar month.

```
1. Display: "{CREATURENAME} has finally grown up!"
2. Show Stage 3 base sprite (adult form)
3. Calculate performance overlays:
   - For each habit: score = (sum of monthlyLog) / (dailyGoal * daysInMonth)
   - Rank habits by score, highest to lowest
   - Apply positive overlay for top 1–2 performing habits
   - Apply negative overlay for any habit scoring below 50%
   - Apply mood overlay based on dominant mood across all MoodEntries
4. Fade in overlays one by one onto creature sprite
5. Display: "I think it's time for {CREATURENAME} to move out..."
6. Creature walks off screen (directional exit animation)
7. BLE sync triggered automatically — package full MonthlyRecord as JSON
   and flag as ready for transfer to phone app
8. Archive monthly record to SD card
9. New egg spawns on screen
10. Brief onboarding (name only) for new creature
11. Reset: all todayCount values, all monthlyLog arrays, dayOfMonth = 1,
    stage = STAGE_EGG. Currency and highscores are NOT reset.
```

---

## 9. Sleep and Wake Management

### 9.1 Auto-sleep (inactivity timeout)
- Screen dims after 60 seconds of no input (configurable in settings)
- Device enters ESP32 light sleep mode: display off, BLE off, reminder timer active
- Wake triggers: any encoder rotation, any button press, or scheduled reminder timer

### 9.2 Bedroom sleep (user-initiated)
- User enters bedroom room and selects "Put to sleep"
- User sets sleep duration via encoder (in 15-minute increments, up to 12 hours)
- Device enters deep sleep for specified duration
- Wake: RTC alarm fires at end of sleep duration
- On wake: update `wakingHoursStart` based on new wake time
- Sleep duration stored in NVS for waking hours calculation

### 9.3 Wake hours tracking
- `wakeTime` and `sleepTime` are derived from bedroom sleep behavior, not set manually in settings
- Device learns the user's schedule passively over time
- Defaults on first boot: wakeTime = 07:00, sleepTime = 23:00

---

## 10. Bluetooth Sync

BLE is the sole wireless sync method for day-to-day use. Wi-Fi is reserved for firmware updates only.

### 10.1 Architecture
- Device acts as **BLE peripheral** (server)
- Phone app acts as **BLE central** (client)
- Uses GATT profile with custom service UUID

### 10.2 Sync trigger
- Manual sync button available in settings menu on device
- Automatic sync triggered as part of end-of-month sequence
- Phone app can initiate sync by connecting and requesting data

### 10.3 Data transfer
- Monthly record JSON is chunked into 512-byte BLE packets
- Transfer uses a simple custom protocol:
  - Characteristic 1: sync request/acknowledge handshake
  - Characteristic 2: data payload chunks
  - Characteristic 3: transfer complete signal + checksum
- Phone app reassembles chunks and validates checksum before committing to storage

### 10.4 Mid-month sync
- Partial month data can be synced at any time for phone app daily recap view
- Partial sync packages today's habit counts and mood entries only (not full monthly record)
- Phone app displays partial data clearly labeled as "in progress"

---

## 11. TBD / Deferred Decisions

The following items are noted but deferred to later documents or later development phases:

- Pedometer implementation detail (IMU step counting algorithm)
- Speaker/beeper hardware selection and audio feedback design
- Full overlay artwork specifications (covered in Document 3)
- Game list implementation detail (covered in Document 4)
- Market item catalog and cosmetic layering (covered in Document 5)
- React Native phone app architecture (covered in Document 6)
- Wi-Fi OTA firmware update flow

---

## 12. Document Map

| Document | Topic | Status |
|---|---|---|
| **Doc 1** | **Core Device Architecture** | **This document** |
| Doc 2 | UI, Navigation, and Input Mapping | Pending |
| Doc 3 | Habit System, Creature Needs, and Overlays | Pending |
| Doc 4 | Games, Currency, and Carnival | Pending |
| Doc 5 | Market, Cosmetics, and Item System | Pending |
| Doc 6 | Phone App (React Native) and Sync | Pending |
