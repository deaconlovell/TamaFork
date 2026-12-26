# Ber's ESP32 Tama — Complete Software Specification

**Version:** 1.1 (Dec 8 2026; see "Changes in v1.1") · **Repo:** github.com/deaconlovell/TamaFork · **Owner:** Ber

This one document is the source of truth for the device firmware. It merges the six original design docs
(Doc 1–6), every decision made since, the hardware build, and the plan for reusing Tamanimals.
Where this spec and an original doc disagree, **this spec wins**. Items marked **[CHANGED]** differ
from the original docs. Items marked **[TBD]** are not decided yet: ask Ber rather than guessing.
Items marked **[LATER]** are planned but out of scope for the first builds.

---

## Changes in v1.1 (Dec 8 2026, Ber's review against the build). These override the sections below.
| # | Topic | Decision | Sections affected |
|---|---|---|---|
| 1 | Pins | Encoder is on **4 / 2 / 18** (see §2.3). | §2.3 |
| 2 | Day boundary | The habit day **and** the day of the cycle roll over at **04:00**, not midnight (Ber is often up until 2–3 am). "Midnight rollover" below means the 04:00 rollover. | §6.5, §7.1, §9 |
| 3 | Moods | Use the **12 moods of §12**. The pet has no needs of its own: its face/actions reflect only the last logged mood and any unmet (active) habit needs. Tamanimals' hungry/sick/dirty states are not moods. | §7.4, §12 |
| 4 | Pet sleep | The pet sleeps **only when put to bed** (Bedroom). No automatic night sleep. Waking hours are learned from bedroom sleep, smoothed over the last 7 nights. | §6.2, §6.4 |
| 5 | HUD | As §5.2: coins left, top need centre, `HH:MM MM/DD` right. **Battery shows only when < 20% or charging.** | §5.2 |
| 6 | Screen timeout | Keep the built options: **15 s / 30 s (default) / 60 s / 2 min / 5 min / Never**. | §6.3, §14.8 |
| 7 | B button | Decided **per room/function** as each is built; the global B setting stays as built for now. | §4.3, §14.8 |
| 8 | Settings | Settings live in the **Attic**. **Click on Home opens a status card** (today's habit progress, pet, day). | §14.1, §14.8 |
| 9 | Species | **Fantasy creatures are in the pool** too (Tamanimals legends), not only real animals. | §7.2, §27.4 |
| 10 | Egg | Egg + **hatch animation** at the start of each pet, then naming, then the baby. Evolution animations as §7.3. | §5.3, §7.3 |
| 11 | Undo / edit logs | After each habit log show a short **Undo** prompt; each logging screen also has a way to **edit today's count**. | §9.7 |
| 12 | Need alerts | A new need **does not wake the screen**. A board LED blink is a possible later indicator (**[TBD]**: check whether the board has a programmable LED). | §6.3 |
| 13 | Floor plan icons | **Every room cell shows need icons** when its habits are due. Placeholder graphics now; full art later from a separate art tool. | §14.2, §25 |
| 14 | Focus timer | Purpose: logging Focus minutes. **Keep both modes:** an untimed count-up stopwatch and a timed countdown. | §14.7 |
| 15 | Transitions | Built as the **last part of phase 4**, once every room screen exists. | §5.5, §26 |
| 16 | Sprites | HD Fauna Pals packs (112 px native, personal non-commercial licence) at `/animals/{c,j,p}NNN.bin` on the SD card; same on-screen size as 56 px × 2. | §3.2, §5.3, §23.2 |
| 17 | Long click / naming | Hold ≥ 600 ms without turning = LONG_CLICK (available, unused for now). **Naming: turn + click picks letters, A deletes, B confirms the name.** | §4.2, §8.3 |
| 18 | Shared UI parts | Toasts and pickers (§14.19) are built when the first feature needs them, not as a separate step. | §26 |
| 19 | Food is back | **HABIT_FOOD** (reverses decision 1): logged in the Kitchen (Water / Coffee / Food), default goal **3 meals/day**, within-day slots like Water, enabled by default. Priority: Teeth > Shower > Water > Food > Coffee > Focus > Tidy > Entertainment. Scored like Water. Overlays **[TBD]** (art pass). | §9, §10, §11, §14.5 |
| 20 | Need faces | While a need is active the pet shows: Shower → **dirty**, Water or Food → **hungry**, Coffee → **tired**. Other needs show only the bubble/icon (more faces in a later art pass). | §7.4, §10 |
| 21 | Face priority | An active need's face **wins over** the logged mood; the mood shows when nothing is due. | §7.4 |
| 22 | Sleep timer end | When the bedroom sleep time runs out the pet wakes (and `wakeTime` is recorded) but **the screen stays off**; the next click shows Home. A click also wakes it early. | §6.4 |
| 23 | Stage names | The three stages are called **Baby** (days 1–10), **Little guy** (11–20) and **Adult** (21–30) everywhere (was cub / juvenile / adult). | §7, §14 |
| 24 | Daily check-in | The mood and cycle forms become **one daily check-in** of symbol tiles (bleeding, discharge, body and mind categories, then their items), and the zoomed-in view becomes a **cycle dashboard** that learns the phases, predicts the next period, finds Ber's own symptom patterns and explains "why you might feel this way". Fertility info is off by default. | §12, §13, §14.13, §14.14 |
| 25 | Coin sources | Besides games: a **habit allowance** (1 coin per log up to the day's goal for Water, Food, Coffee and Teeth; 1 per 10 min of Focus up to its goal; 3 for a Shower or Tidy logged that day; 5 for reaching the Steps goal when Steps is on) and a **full-day bonus of 10** when every habit that's on is met (count goals reached, Focus goal reached, nothing overdue). Undoing or editing a log takes its coins back. Rates provisional. | §16.1 |
| 26 | Phase 6 order and look | Games are drawn **in code (simple shapes) first**, with an art pass at the end of phase 6. The Front Door flies into an **outdoor street scene** (PixelLab, options page first): Carnival tent left, Market right. First games: **Quick Maths, Dino Run, Clock Game**. Re-roll resets on every visit to the carnival, including Exit to Carnival; leaderboards keep the top 20. | §14.9, §14.10, §14.11, §17 |
| 27 | Market, first version | **Accessories only** on the pet: three slots, **Head** (hats, crowns), **Eyes** (glasses) and **Neck** (scarves, bow ties, chains), placed from the creature's own pixels so they fit any shape; shirts, pants and held items are dropped for now. About **20 items** to start (accessories, wallpaper and flooring colourways, decor and toys), PixelLab art picked on a review page, **the spec's prices**. Bought decor is arranged from **Living Room → Decorate**, in three spots (the wall above the TV, the floor's left and right) instead of §18.4's six. Wallpaper, flooring and decor are Home's (the Living Room) only. No duplicates. Accessories show from adult days (§18.1). New ids: 45 Honey and 46 Walnut flooring (the room's existing colourways), 47 Heart Glasses (75), 48 Wall Clock (125). | §18 |

## Table of contents
0. How to use this spec
1. Product overview and principles
2. Hardware, pins and buses
3. Software stack, repo and Tamanimals reuse
4. Input system
5. Display, HUD and rendering
6. Time, sleep and power
7. Creature lifecycle (hatch → 30 days → Bestiary)
8. Onboarding
9. Habits (all definitions and need logic)
10. Need bubbles, priority and screen effects
11. Scoring, overlays and the end-of-cycle sequence
12. Daily check-in
13. Cycle dashboard and learning
14. Screens: full inventory and behaviour
15. Navigation map and transitions
16. Currency, highscores and leaderboards
17. Carnival and games
18. Market, items, wardrobe and room decoration
19. Bestiary
20. Wi-Fi, weather, music player and music sync
21. E-reader [LATER]
22. Data model (structs)
23. Storage layout (NVS + SD)
24. CycleRecord JSON (schema v2)
25. Asset list
26. Build phases
27. Open questions and known issues

---

## 0. How to use this spec

- Build in the order in §26. Each phase should leave the device working.
- Prove UI in the desktop emulator first, then flash.
- Never invent a rule that isn't here. If behaviour is missing or ambiguous, ask Ber.
- The original docs live in `docs/original/` for background only. **Do not implement the phone
  app (Doc 6).** Its statistics screens become the on-device **Bestiary** (§19).

### Glossary
| Term | Meaning |
|---|---|
| Pet / creature | The animal currently living on the device |
| Cycle | One pet's life: 30 days from hatch. Replaces the original "month" **[CHANGED]** |
| Day of cycle | 1–30, counted in calendar days since hatch (midnight boundaries, local time) |
| Need | A habit that is currently due, shown as a bubble above the pet |
| Waking hours | The period between learned wake time and sleep time (default 07:00–23:00) |
| Overlay | A cosmetic layer earned at the end of a cycle for good or bad habit performance |
| Bestiary | The on-device archive of every past pet and its stats |
| A / B | The two face buttons. A = back, B = shortcut |

---

## 1. Product overview and principles

A pocket virtual pet that lives in an apple-shaped case. Its needs **mirror Ber's real habits**. When
Ber drinks water, brushes teeth, showers, tidies, focuses or has coffee, Ber logs it on the device and
the pet's need goes away. The pet has **no needs of its own**: no hunger, sickness, poop or boredom drain.
**[CHANGED]** Tamanimals' virtual-care needs are not used (decision 24).

Each pet is a random real animal (from the Tamanimals sprite set, preferring species not raised before).
It hatches, grows from baby to little guy to adult over **30 days**, is scored on how well Ber kept the habits,
gets positive and negative "overlays" reflecting that performance plus eyes showing the dominant mood,
then "moves out" into the **Bestiary**. A new egg hatches.

Around the pet there is:
- A **house** with rooms to log habits.
- **Mood and cycle logging.**
- A **carnival** with minigames that earn coins.
- A **market** for clothes and room decor.
- A **music player** synced nightly from Ber's home server.
- **Wi-Fi time and weather.**
- Later, an **e-reader**.

Principles:
1. **Autonomous.** The device works fully on its own, with no phone app. **[CHANGED]**
2. **Honest mirror.** The pet only reflects Ber's real logged behaviour.
3. **Every habit is optional.** Each one can be turned off in onboarding and in settings. A disabled habit
   produces no needs and is left out of scoring. **[CHANGED]**
4. **Kind, not punishing.** Evolution timing never depends on performance. Performance only changes
   how the final adult looks.
5. **Battery-aware.** Heavy work (Wi-Fi, SD writes) is batched and happens while charging or above a
   battery threshold.

---

## 2. Hardware, pins and buses

### 2.1 Parts
| Part | Model | Notes |
|---|---|---|
| Main board | Waveshare **ESP32-S3-LCD-2** (non-touch) | ESP32-S3R8: dual-core LX7 at 240 MHz, **8 MB PSRAM (OPI)**, **16 MB flash**, Wi-Fi 2.4 GHz, BLE 5. Onboard QMI8658 IMU, microSD slot, USB-C, LiPo charger with MX1.25 header. The camera connector is unused (no camera fitted). |
| Display | Built in: 2.0" IPS, **240×320**, ST7789T3, SPI | Used in **portrait**. Touch: none |
| Audio | **PCM5102** I2S DAC (purple board) with a 3.5 mm jack | Headphones/line out only. No speaker |
| Clock | **DS3231 "for Pi" mini module** with soldered coin cell | Added because the board has no RTC chip |
| Knob | **EC11 rotary encoder** with push switch | Its shaft is the apple's stem |
| Buttons | 2× 12×12 mm tactile switches | Left and right of the screen ("seeds") |
| Battery | 803040 LiPo, 1000 mAh | MX1.25. Check polarity before connecting |
| Storage | microSD, **128 GB recommended** (64 GB minimum), FAT32 | Name-brand A1/U1. Speed class doesn't matter (SPI mode) |

### 2.2 Onboard pin usage (fixed by the board)
| Function | GPIO |
|---|---|
| LCD + SD shared SPI: MOSI / SCLK / MISO | 38 / 39 / 40 |
| LCD CS / DC / RST / backlight (PWM) | 45 / 42 / – (none) / 1 |
| microSD CS (**same SPI bus as the LCD**) | 41 |
| I2C SDA / SCL (QMI8658 IMU; DS3231 shares the bus) | 48 / 47 |
| Battery ADC | 5. Voltage = raw × 3.3 / 4096 × 3 (1:3 divider; median of ~9 samples) |
| BOOT button | 0 |
| USB D− / D+ | 19 / 20 |
| PSRAM (internal) | 33–37 |

### 2.3 Ber's wiring (final, confirmed against the header photo)
Header, viewed from the back. Left column, top to bottom: 2, 4, 6, 16, 17, 18, 21, 8, 7, 10, 20, 19, G, 5V.
Right column: 3V3, G, TX, RX, 47, 48, 15, 13, 11, 12, 14, 9, G, VBAT.

| Function | GPIO | Notes |
|---|---|---|
| Encoder A / B / push | **4 / 2 / 18** | Encoder common and push pins go to GND; internal pull-ups. **[CHANGED v1.1]** moved off 16/17 because GPIO 17 read stuck to GND |
| Button A, back (left seed) | **14** | To GND, internal pull-up |
| Button B, shortcut (right seed) | **21** | To GND, internal pull-up |
| PCM5102 BCK / LCK / DIN | **13 / 11 / 12** | VCC→3V3, GND→G, SCK(labelled "SCL")→GND, FLT/DMP/FMT→GND, XMT→3V3 (unless set by back-side solder jumpers) |
| DS3231 + / D / C / − | 3V3 / **48** / **47** / G | I2C address 0x68; the IMU is at 0x6B/0x6A, so no clash |
| Free | 6, 7, 8, 9, 10, 15, 16 | (17 is free but seemed stuck to GND: avoid) |

Avoid strapping pins 0, 3, 45 and 46. Button sides can be swapped in software (a settings constant).

### 2.4 Bus and hardware constraints the firmware must respect
- **The LCD and the SD card share one SPI bus.** All access goes through a single bus owner or mutex. Music
  streaming must read the SD in chunks (for example, 8–32 KB into a PSRAM ring buffer) between display flushes.
  Never hold the bus for long transfers during animation.
- **SD is SPI mode, roughly 1–2 MB/s read** and less for writes. MP3 at 128 kbps needs about 16 KB/s, so it's fine.
- **The I2C bus is shared** by the IMU and the DS3231.
- **No PMU.** Battery level comes from the ADC. Charging state is inferred from the voltage rising or from
  USB power being present (the detection method is **[TBD]** and needs a hardware check). There is no
  software power-off: the device is always on or sleeping.
- **Audio is headphones only.** The "Volume" setting controls the DAC's output gain in software.
  Plugging in headphones can't be detected.

---

## 3. Software stack, repo and Tamanimals reuse

### 3.1 Toolchain
- **Arduino core for ESP32 3.x**, built with **arduino-cli** on Windows (Claude Code in the desktop app's Code tab).
- Board: `esp32:esp32:esp32s3`, Flash 16 MB, **PSRAM: OPI**, **USB CDC On Boot: Enabled**, and a partition
  scheme with a large app partition (for example, 16M Flash, 3 MB app with OTA, or a custom one).
- Libraries: **GFX Library for Arduino** (Arduino_GFX: `Arduino_ESP32SPI` + `Arduino_ST7789`, IPS, 240×320),
  **SensorLib** (QMI8658), SD (`SD.h` over SPI), Preferences (NVS), WiFi/HTTPClient, an MP3 decoder for I2S
  (for example, ESP32-audioI2S, or Tamanimals' own I2S path plus a decoder, **[TBD]**), and ArduinoJson.
- The original Doc 1 named LVGL. **[CHANGED]** We follow Tamanimals and draw directly with Arduino_GFX
  into a PSRAM framebuffer canvas. LVGL isn't required.

### 3.2 Repo strategy
- TamaFork is a fork of **Tamanimals** (botero50/TamaAnimal, MIT). Keep `LICENSE` and `CREDITS.md`.
- Upstream targets a round 466×466 touch AMOLED. **We do not convert its UI** (a 16.5k-line `.ino`
  that's touch-only). We write a **new main sketch** for our board and bring in modules one at a time, each
  with an emulator or headless test.

| Upstream piece | Plan |
|---|---|
| `tools/emu/` SDL2 emulator + headless tests | **Keep and retarget** to 240×320 portrait. Keyboard: ←/→ = rotate, Enter = click, Shift+←/→ = hold-click + rotate (zoom), Z = A, X = B |
| `sdmon.*` SD sprite packs, PSRAM cache, RGB565, mood faces | **Keep and adapt** (SPI SD instead of SD_MMC, shared-bus lock) |
| `tools/gen/` procedural sprite generator, `animals.json`, `legends.json` | **Keep.** Sprites are 56 px, drawn at integer scale (**2× = 112 px** on our screen) |
| `save.*` (NVS Preferences) | Keep the pattern; new schema |
| `steps.*`, `imu.*` | **Keep** (same QMI8658) |
| `gbsynth.*`, `music.h` chiptune synth | Keep for UI sounds and jingles through I2S → PCM5102 |
| `audio.*` | Rewrite: drop the ES8311 codec init; plain I2S to the PCM5102 |
| `rtcbat.*` | Rewrite for the DS3231 + ADC battery |
| `pet.*` needs and growth | **Replace** with the habit model (§9) and the 30-day lifecycle (§7) |
| Weather (Open-Meteo), Wi-Fi time | **Keep and adapt** |
| Field guide | Becomes the **Bestiary** (§19) |
| Minigames | Reuse where they match §17; otherwise write new |
| Battles, rangers, badges, trainers, sickness, poop, hunger, food | **Drop** |
| Web installer (ESP Web Tools) | Optional later |

---

## 4. Input system

### 4.1 Physical inputs
- **Encoder rotate** (detented): CW = next/increment, CCW = previous/decrement.
- **Encoder click** (push).
- **Button A** (left seed): back/cancel.
- **Button B** (right seed): configurable shortcut (default: Home).

### 4.2 Input events (firmware level)
Debounce in software (around 5 ms for buttons; the encoder uses a quadrature state machine, one event per detent).
| Event | Definition |
|---|---|
| ROTATE_CW / ROTATE_CCW | One detent |
| CLICK | Press and release < 600 ms with no rotation in between |
| LONG_CLICK | Press held ≥ 600 ms without rotating (used where noted, for example finishing a name) |
| HOLD_ROTATE_CW / CCW | Rotation while the encoder button is held = **zoom gesture**. Swallows the CLICK on release |
| HOLD / RELEASE | Raw press and release (some games: Oh Flip, Flip the Frog) |
| A_PRESS, B_PRESS | Buttons (short). A long press of A/B isn't used |

### 4.3 Global behaviour
| Input | Global meaning |
|---|---|
| Rotate | Move the highlight / adjust a value. Lists wrap unless noted |
| Click | Confirm/select |
| Hold + rotate CW | Zoom **in**: Floor Plan → Home → Zoomed In |
| Hold + rotate CCW | Zoom **out**: Zoomed In → Home → Floor Plan |
| A | Back one level / cancel |
| B | Jump to the configured shortcut (default Home). Options: Home, Kitchen, Bathroom, Library, Living Room, Bedroom, Attic, Carnival, Market |

- Zooming past either end does nothing.
- **Zoom is disabled in games and during text entry.** **[CHANGED]**
- **B is overridden** by: Library (Stopwatch/Timer mode switch), Carnival roulette (re-roll), and any screen that says so. (Flip the Frog no longer uses B: slow time is automatic while aiming, §17.)
- **Wake:** only a **click of the knob** wakes the device from screen-off or light sleep (decision 143: A, B and turns are
  too easily knocked), and the device **always returns to Home**. That click is consumed and does nothing else.
- Any input resets the screen-timeout timer.

---

## 5. Display, HUD and rendering

### 5.1 Canvas
- 240×320 portrait. Draw into a **PSRAM framebuffer** (Arduino_Canvas) and flush to the panel.
- Aim for about 20–30 fps for animation and idle redraws. The backlight is PWM on GPIO 1, with brightness from settings.

### 5.2 HUD (persistent top bar)
- **Top 20 px** of every screen, except full-screen games, the end-of-cycle sequence, onboarding and the
  e-reader page view. The content area below it is **240×300**.

| Zone | x range | Normal | When a need is active |
|---|---|---|---|
| Left | 0–80 | 🪙 coin count (updates instantly) | Unchanged |
| Centre | 80–160 | Empty | Top-priority need icon + one-word label |
| Right | 160–240 | `HH:MM MM/DD` | Hidden (clock/date make room for the need) |

- The HUD is always drawn on top.
- **[TBD]** Small indicators that could also fit: battery %, Wi-Fi/sync status, "now playing" note,
  steps. Doc 3 left a steps indicator TBD. A suggested default is to show a battery icon only when it's < 20%
  or charging.

### 5.3 Sprites
- Pets use Tamanimals sprites (56 px base, **2× scale = 112 px**), with stage variants baby, little guy and adult,
  plus mood face/eye variants and actions.
- The "egg" for days 1–10: Doc 1/3 describe an egg or blob that stays still. Tamanimals has baby art.
  **[TBD]** Show an egg until hatch (day 1 hatch animation), then the baby for days 1–10, or an egg for all of
  days 1–10. **Suggested:** an egg only during onboarding/hatching, then the baby on days 1–10 (static
  or sitting, no walk), the little guy on 11–20 (walks), and the adult on 21–30 (walks, full animation set,
  clothing visible).
- Layer order during the cycle (from Doc 5, kept for now; **[TBD]** final order to be reworked once the
  art is settled, decision 6):
  0 wallpaper · 1 flooring · 2 background decor (BG_LEFT/CENTER/RIGHT) · 3 foreground decor behind the pet
  (FG_LEFT, FG_RIGHT) · 4 pet base · 5 pants · 6 shirt · 7 neck · 8 hat/glasses · 9 eyes/mood face ·
  10 hand item · 11 FG_CENTER decor (in front of the pet) · 12 need bubble · 13 screen effects (messy-room
  filter, stink lines) · 14 HUD.
  Known issue: the hat/glasses slot sits under the eyes, so sunglasses would be hidden. Fix it during the art pass.

### 5.4 Screen effects
| Effect | Trigger | Look |
|---|---|---|
| **Messy room** | Tidy need active (≥72 h since the last tidy) | Semi-transparent dirty/grimy filter over the whole **content area** (not the HUD) on Home; dirt icon on the Living Room cell in the Floor Plan; messy overlay in the Living Room **[CHANGED]** |
| **Stink lines** | Shower need active (≥36 h since the last shower) | **Wavy green vertical lines** rising from the pet **[CHANGED]** |
| **Mouth stink** | Teeth need active | Small stink lines from the pet's mouth (Doc 3) |
| Happy celebration | A need is satisfied | About 1.5 s jump or celebrate animation |

### 5.5 Transitions
| Transition | Style | Duration |
|---|---|---|
| Zoom out (Home → Floor Plan) | Scale down and reveal | ~400 ms |
| Zoom in (Home → Zoomed In) | **[CHANGED]** Dive into the pet's head, then a cute brain background fades in (the zoomed-in screens sit over it); zooming out reverses it | ~900 ms |
| Enter a room from the Floor Plan | Zoom-in fade | ~300 ms |
| Back to the Floor Plan from a room | Fade out, plan appears | ~200 ms |
| Enter the Outdoor Area | **[CHANGED: Ber]** The camera tilts down from the house to a cobbled pavement, then up to the street (true perspective, a motion blur mid-tilt) | ~800 ms |
| Back from the Outdoor Area | The same tilt, down from the street and up to the house | ~800 ms |
| Outdoor Area → Carnival or Market, and back | **[CHANGED: new]** Zoom toward the tent or stall while fading; back zooms out | ~400 ms |
| Game start | Fade to black | ~300 ms |
| Game end → post-game | Fade | ~300 ms |
| Wake → Home | Fade in from black | ~300 ms |
| End-of-cycle | Full-screen scripted sequence, no HUD | — |

---

## 6. Time, sleep and power

### 6.1 Clock
- **The DS3231 is the master clock.** At boot, read the DS3231 and set the ESP32 system time from it.
- **Setting the time:** (a) automatically via **NTP when Wi-Fi connects** (then write the result to the
  DS3231), and (b) manually in Settings → Date & Time (encoder picker). The timezone is set in settings;
  default **America/Chicago** with DST rules.
- If the DS3231 is missing or its time is invalid (year < 2026), show "Set the time" on boot and fall back to
  NTP or manual entry.

### 6.2 Waking hours
- `wakeTime` and `sleepTime` are **learned from bedroom sleep**, not set directly in settings.
  Defaults: 07:00 and 23:00.
- When Ber starts bedroom sleep, `sleepTime` = the current time. On waking from bedroom sleep (timer or early button),
  `wakeTime` = the current time.
- Smoothing (suggested): keep a rolling average of the last 7 values for each, so one late night doesn't
  wreck the schedule. **[TBD]**
- Reminders only fire during waking hours, and never while the pet is asleep.

### 6.3 Screen timeout and light sleep
- Screen timeout options: **30 s / 60 s (default) / 120 s / Never.**
- On timeout: the backlight dims, then the display turns off and the device enters **ESP32 light sleep**. Wake sources:
  the encoder's click only (GPIO wake; decision 143), plus an RTC timer for background ticks.
- Background ticks while asleep (every ~60 s, or the next due event): need checks, the step counter, midnight
  rollover, and the scheduled music sync. These run headless without turning the screen on. **[TBD]** decide
  whether a newly active need should wake the screen or blink a notification. There is no LED or buzzer;
  silence is the default suggestion.
- **The library focus timer prevents auto screen-sleep while it is running** **[CHANGED]** (decision 14).
  Music playback also prevents light sleep that would interrupt audio (the screen may still turn off).
  **[TBD]** whether audio keeps playing with the screen off. Suggested: yes.

- **Built (decision 137):** light sleep with the display panel asleep too, a 60 s timer and the knob's click as wake sources; only the
  screen goes off while plugged into a computer (Ber: so it can be debugged). The battery's hourly diary: serial `batlog`.

### 6.4 Bedroom sleep (user-initiated)
- Bedroom → Put to sleep → duration picker (15-minute steps, 15 min to 12 h, default = last used, or 8 h
  the first time) → click to confirm → about 1 s animation of the pet going to bed → fade to black → sleep.
- During bedroom sleep, `isSleeping = true`, all reminders are suppressed, and the pet shows as asleep.
- Wake: an **RTC alarm at the end of the duration, or a click of the knob (early wake)** **[CHANGED]**
  (decision 13). Either way, record `wakeTime` and return to Home.
- Implementation: use **light sleep** with timer + GPIO wake (it keeps RAM and allows button wake), or deep
  sleep with EXT1 GPIO wake on the encoder/button pins (they're all RTC-capable GPIOs). Background ticks still run
  during bedroom sleep (midnight rollover and music sync).

### 6.5 Midnight rollover (daily boundary, local time)
Run at 00:00, or **as a catch-up on the first tick after midnight** if the device was asleep:
1. For each habit, copy `todayCount` into `cycleLog[dayOfCycle-1]`, then set `todayCount` = 0. If several days were
   missed while the device was off, fill those days with 0.
2. Recompute `dayOfCycle` from `hatchDate` and the current date (don't just increment, so drift can't creep in).
3. If the stage threshold is crossed (day 11 → little guy, day 21 → adult), set the stage and queue the evolution
   animation for the next screen-on.
4. Append the day summary to the SD log (batched write).
5. If `dayOfCycle` > 30, the cycle is over: run the end-of-cycle calculation (§11.4) and queue the sequence
   for the next screen-on.
6. Reset per-day randomness, for example re-roll today's entertainment need times.

### 6.6 Battery and charging
- Read the battery via the ADC (§2.2) and map voltage → % with a LiPo curve (adapt Tamanimals' `batcurve.h`).
- **Heavy tasks** (Wi-Fi sync, bulk SD writes) only run if **charging, or battery ≥ threshold** (setting; default
  50%) **[CHANGED]**.
- Low battery (< 10%): show a warning and skip optional work.

### 6.7 SD write discipline
- Batch writes at natural pause points: midnight rollover, end of a game session, mood/cycle form submit,
  purchase, sleep start. **Never write to SD during an active animation.** Write important state to NVS
  immediately (small key/values).

---

## 7. Creature lifecycle

### 7.1 Overview **[CHANGED: rolling 30-day cycle, not the calendar month]**
| Day of cycle | Stage | Look and behaviour |
|---|---|---|
| Hatch | — | Egg on screen → hatch animation (part of onboarding) |
| 1–10 | `STAGE_BABY` (Docs' "STAGE_EGG") | Baby sprite, minimal animation, **no walk cycle**, no clothes shown |
| 11–20 | `STAGE_LITTLE` | Walk cycle active, eyes/mood face visible, **no clothes shown** |
| 21–30 | `STAGE_ADULT` | Full animation set, walk cycle, **equipped clothing and hand items rendered** |
| After day 30 | End of cycle | Scoring → overlays → goodbye → Bestiary → new egg |

- Stage changes are **calendar-based only**. Habit performance never speeds up or delays evolution.
- **The mid-month join logic from Doc 1 is removed.** **[CHANGED]** Every pet simply starts at day 1 on the day it hatches.
- Hatch day = day 1. The pet lives 30 full days; the end sequence plays on the first screen-on after the
  midnight that ends day 30.

### 7.2 Species selection
- Pick at random from the Tamanimals species pool, **preferring species not raised before**: choose uniformly
  from unraised species; if every species has been raised, choose from all of them.
- **[TBD]** Whether legendary and meme species from Tamanimals are in the pool (suggested: real animals
  only by default, with a settings toggle).

### 7.3 Evolution animations
Each plays on the first screen-on after the midnight when the stage changes, and doesn't interrupt sleep:
- **Baby → Little guy (day 11):** the baby shakes for about 1 s, a white flash, the little guy appears, and the text
  "{NAME} is growing up!" shows. About 3 s total. The walk cycle starts.
- **Little guy → Adult (day 21):** the little guy glows and pulses for about 1 s, a white flash, the adult appears, and the text
  "{NAME} is almost fully grown!" shows. About 3 s. Equipped items become visible.

### 7.4 Current mood face
- During the cycle, the **most recently logged mood** sets the pet's eye/face expression in real time
  (stages little guy and adult; and baby if the art supports it).
- Map our 12 moods onto Tamanimals' mood faces. Any of the 12 without a matching face need new or adapted art
  (**[TBD]** during the art pass).

### 7.5 Naming
- Every new pet is named during the hatch/onboarding flow: up to 8 characters from A–Z, 0–9 and space.
- Settings → Creature Name can rename the current pet.

---

## 8. Onboarding

### 8.1 First boot (no pet in NVS)
The HUD is hidden during onboarding.
1. **Welcome**: the title, "ApPal" (Ber).
2. **Time check**: if the DS3231 time is invalid, offer to set it manually or connect Wi-Fi (§20.1).
   Otherwise show the date/time for confirmation.
3. **Choose habits** **[CHANGED]**: a list of all 8 habits with ON/OFF toggles. Defaults: Water, Coffee, Teeth,
   Shower, Tidy, Entertainment ON; Focus ON; Steps OFF. Rotate to move, click to toggle, then "Next".
4. **Set goals** for the enabled count-based habits (encoder +/−): Water 9, Coffee 3, Teeth 2, Focus 30 min,
   Steps 8,000. (Shower and Tidy use fixed 36 h and 72 h intervals; Entertainment has no goal.)
5. **Optional features**: "Enable cycle tracking?" Yes/No. (The pedometer is the Steps habit toggle.)
6. **Wake/sleep defaults**: show 07:00 / 23:00 with a note that they'll be learned from bedroom sleep.
7. **The egg appears** → hatch animation → species revealed.
8. **Name your pet**: character picker (§8.3).
9. **Done**: the Home screen.

**Dean's welcome tour [NEW: decision 136]** goes along with this on a new device or after a Fresh start, and on to Home, the status
list, the check-in page and the floor plan. At its end (or if it's skipped, once Home) 50 starting coins are paid, once.

### 8.2 New pet after the end of a cycle
Name only: new egg → hatch → species reveal → name → Home. Habits, goals, settings, coins, room items,
highscores and the Bestiary all carry over.

### 8.3 Character picker (used for names, Wi-Fi password and other text)
- Rotate to cycle the character set. Click confirms the current character and moves on. **A deletes the last character.**
  A **long click finishes.** Maximum 8 characters for names (longer for Wi-Fi fields).
- Name set: A–Z, 0–9, space. The Wi-Fi set adds lowercase and symbols.

---

## 9. Habits

### 9.1 Habit list
| ID | Habit | Enabled by default | Default goal | Unit | Need timer type | Logged where | Priority |
|---|---|---|---|---|---|---|---|
| HABIT_TEETH | Teeth | yes | 2 | brushes/day | Within-day slots | Bathroom → Brush Teeth | 1 |
| HABIT_SHOWER | Shower | yes | — | — | **Elapsed: 36 h** | Bathroom → Bathe | 2 |
| HABIT_WATER | Water | yes | 9 | drinks/day | Within-day slots | Kitchen → Water | 3 |
| HABIT_COFFEE | Coffee | yes | 3 | drinks/day | Within-day slots | Kitchen → Coffee | 4 |
| HABIT_FOCUS | Focus | yes | 30 | minutes/day | Once/day at the midpoint | Library timer | 5 |
| HABIT_TIDY | Tidy | yes | — | — | **Elapsed: 72 h** | Living Room → Tidy Up | 6 |
| HABIT_ENTERTAIN | Entertainment | yes | — | — | 1–2 random/day | Finish any carnival game | 7 |
| HABIT_STEPS | Steps | **no** | 8,000 | steps/day | Passive, no bubble | IMU pedometer | — |

- **Food is removed** from the Kitchen and from the design. **[CHANGED]** (decision 1)
- **Every habit can be toggled.** **[CHANGED]** A disabled habit has no need, no bubble, no room action
  highlight, and no scoring.
- Goals are editable in Settings → Habit Goals. Reminders can be toggled per habit in Settings → Habit Reminders
  (when reminders are off, the habit is still logged and scored but never raises a bubble).

### 9.2 Within-day slot scheduler (Water, Coffee, Teeth)
Runs every 60 s while awake (and on each background tick):
```
wakingMins     = minutesBetween(wakeTime, sleepTime)
slotInterval   = wakingMins / dailyGoal
minutesAwake   = minutesBetween(wakeTime, now)            // 0 if before wakeTime
expectedCount  = floor(minutesAwake / slotInterval)        // capped at dailyGoal
needActive     = enabled && remindersOn && !isSleeping && inWakingHours
                 && todayCount < expectedCount
```
- If Ber logs ahead of pace, upcoming slots are skipped automatically.
- Teeth with goal 2 works out to roughly mid-day and end of day. **[TBD]** whether teeth should instead be
  "morning + evening" anchored to the wake and sleep times. The suggestion is to keep the generic formula.

### 9.3 Elapsed-time needs (Shower, Tidy)
```
showerNeed = enabled && (now - lastShowerTs) > 36h      // 129,600 s
tidyNeed   = enabled && (now - lastTidyTs)   > 72h      // 259,200 s
```
- These ignore day boundaries. Logging the action resets the timestamp and clears the need and its screen effect immediately.
- These needs still show during sleep visually (stink lines and mess persist), but no bubble or reminder appears while sleeping.
- First boot: set `lastShowerTs` and `lastTidyTs` = the hatch time, so nothing is due immediately.

### 9.4 Focus
- One reminder at the **midpoint of waking hours** if `focusMinutesToday == 0`. Any session of any length
  satisfies the need for the day. Scoring uses the total minutes.

### 9.5 Entertainment
- Each waking day, choose 1–2 random times inside waking hours (at midnight rollover, or at wake if
  waking hours changed). At each time, set `isBored = true` and raise the bubble. **Finishing any carnival
  game** clears it. Not scored and no overlay. It's a day-to-day happiness mechanic only.

### 9.6 Steps
- Passive step detection via the QMI8658 (reuse Tamanimals' `steps.cpp`). The count goes to `todayCount`,
  then to `cycleLog` at midnight. No bubble. **[TBD]** where the progress shows (a HUD slot, the Home screen, or the Bestiary only).
- If disabled, it's excluded from scoring entirely.

### 9.7 Logging rules
- Each log adds to `todayCount` (or minutes for Focus), sets `lastLoggedTs`, writes NVS immediately, and
  triggers a re-evaluation of needs.
- Counts can go above the goal (no penalty). Coffee is goal-based with no over-consumption penalty in v1.
- **[TBD]** An undo for an accidental click (Kitchen logs with a single click). Suggested: an "Undo" toast for 3 s
  (press A to undo).
- **[TBD]** Logging habits for past days (forgot yesterday's water). Not in the original docs.

---

## 10. Need bubbles, priority and effects

- **Only one bubble shows at a time**, above the pet on Home, for the **highest-priority active need**
  (Teeth > Shower > Water > Coffee > Focus > Tidy > Entertainment). The HUD centre shows the same need.
- Bubble art: an icon in a speech bubble, one per habit (💧 water, ☕ coffee, 🦷 teeth, 🚿 shower, 📚 focus,
  🧹 tidy, 🎮 entertainment).
- **Dismissal sequence:** Ber logs the top need in its room → the bubble disappears → the pet plays a happy
  animation (~1.5 s) on the next Home render → the next active need's bubble appears, or the pet returns to idle.
- Visual extras stay on while the need is active: stink lines (Shower), mouth stink (Teeth), and the messy filter
  (Tidy, which also marks the Living Room cell). The Floor Plan Bathroom cell shows small indicator icons when the
  Teeth or Shower need is active.

---

## 11. Scoring, overlays and the end-of-cycle sequence

### 11.1 Scores (computed after day 30)
All scores are capped at 100%. `daysLived` = 30 (or fewer if the cycle ever ends early). Only enabled habits are scored.
Habits that were enabled for only part of the cycle are scored over the days they were enabled.
| Habit | Score |
|---|---|
| Water, Coffee, Teeth | sum(cycleLog) / (dailyGoal × daysLived) |
| Focus | totalMinutes / (dailyGoal × daysLived) |
| Steps | sum(cycleLog) / (dailyGoal × daysLived) |
| Shower | showerCount / expectedShowers, where **expectedShowers = daysLived × 24 / 36** (= 20 for 30 days) **[CHANGED: fixes Doc 3's waking-hours formula]** |
| Tidy | tidyCount / floor(daysLived / 3) (= 10 for 30 days) |
| Entertainment | not scored |

Use the goal values in effect each day. Simplest option: store each day's goal alongside the count.
**[BUILT: decision 90]** `cycle_score.cpp`. Each day's goal is in the habit log (0 = the habit was off that day, and the
day doesn't count). Shower and Tidy use their own "every N hours" goal: expected = 24 / N for each day they were on
(36 h gives the 20 above, 72 h the 10). Food is scored like Water (decision 19). Equal scores keep the need order
(Teeth > Shower > Water > Food > Coffee > ...).

### 11.2 Overlay selection
```
positive = habits with score >= 80%, sorted by score descending → take up to 2
negative = habits with score <= 40%, sorted by score ascending  → take up to 2
appliedOverlays = positive + negative   (0–4 overlays; no filler)
```
Thresholds are inclusive. 40% < score < 80% is neutral.

### 11.3 Overlay catalog
| Habit | Positive overlay | Region | Negative overlay | Region |
|---|---|---|---|---|
| Water | Hydration Glow (dewy shimmer) | full body | Dehydration Pallor (desaturated, cracked) | full body |
| Coffee | Energized Aura (spark lines) | shoulders/head | Drowsy Droop (heavy eyelids) | eyes |
| Teeth | Dental Shine (sparkle at the mouth) | mouth | Stink Lines (wavy, from the mouth) | mouth |
| Shower | Fresh Sparkle | full body | Grime Layer (dirt texture) | full body |
| Steps | Athletic Build (muscle lines) | arms/legs | Sluggish Slump (softened shape) | silhouette |
| Focus | Scholar Halo (glowing halo) | above head | Fog of Distraction (empty thought cloud) | above head |
| Tidy | Neat Aura (sparkles at the feet) | feet/floor | Clutter Cloud (dust motes) | around the pet |
| Food | Well-Fed Glow (provisional) | full body | Hungry Rumble (provisional) | belly |
- Overlays are **only shown at the end of the cycle and in the Bestiary**, never during the cycle.
- The overlay art must be redrawn to fit Tamanimals sprites (56 px base). **[TBD]** art pass: overlays may need
  to be per-species, generic, or procedural (suggested: procedural effects drawn around the sprite
  bounds, since there are hundreds of species).
- **BUILT (decision 91):** procedural, in `overlay.cpp`: each effect is worked out from the frame's own pixels (its outline,
  the head, eyes and neck that the wardrobe finds), drawn behind the pet (glows) or over it, and fades in. Steps' "muscle
  lines" became a sweatband and speed lines; its "softened shape" a weighed-down shade and a sweat drop.

### 11.4 Dominant mood
- **[CHANGED: decision 90]** The moods are the check-ins' feelings (§12.3): each checked-in day counts once for its feeling.
- Tally every MoodEntry in the cycle by MoodID. The one with the most entries is dominant. **Tie: the mood logged most recently
  among the tied leaders.** If there are no moods logged at all, use MOOD_MEH, or the species' default face.
- The dominant mood's face/eyes are always applied to the final adult (no threshold) and stored in the record.

### 11.5 End-of-cycle calculation (at the midnight ending day 30)
1. Finalize today's counts into `cycleLog`.
2. Compute all scores (§11.1).
3. Select overlays (§11.2).
4. Compute the dominant mood (§11.4).
5. Assemble the **CycleRecord** (§24), including the scores, overlays, all logs, moods, cycle entries, games and
   highscores this cycle, coins earned this cycle, equipped items, and a room snapshot.
6. Write it to SD: `/bestiary/<nnn>_<name>/record.json` and update `/bestiary/index.json`.
   **[CHANGED: decision 90]** It goes in the board's flash with the check-ins (it must outlive the SD card):
   `/bestiary/NNN.json` (the record) and `/bestiary/index.bin` (a fixed 36-byte entry per pet: id, name, species, hatch
   day, days lived, dominant mood, overlays, scores), so the list needs no JSON parser. Built: `bestiary.cpp`, called
   from `petNewCycle` before anything is wiped.
7. Set `pendingSequence = true` in NVS (the sequence plays at the next screen-on).
   (Doc 3's `pendingSync` for the phone app is kept as a field but unused for now.)

### 11.6 End-of-cycle sequence (full screen, no HUD; plays at the next screen-on)
1. Text: "{NAME} has finally grown up!"
2. Show the adult sprite.
3. **Fade in each overlay one at a time**, then the dominant-mood eyes.
4. Optional: a quick summary card (habit score bars), skippable with a click.
5. Text: "I think it's time for {NAME} to move out..."
6. The pet walks off screen.
7. "{NAME} has moved into the Bestiary!"
8. A new egg appears → name-only onboarding (§8.2).
9. Reset: all `todayCount`, `cycleLog`, mood log, cycle-tracking log for this cycle, wardrobe (creature items),
   equipped slots, and the per-pet highscores. **Keep:** the wallet, device highscores, room items (wallpaper, flooring,
   decor), settings, habit config and the Bestiary.
- **BUILT (decision 91):** the pet is filed at the 04:00 rollover and a "goodbye pending" mark is saved; the sequence plays
  the next time Home is on screen, before the egg hatches. Clicks skip ahead a step. The last day's habit counts are
  filed into the log before the record is written. The summary card always shows (it is skippable) The screen stays on until it ends.

---

## 12. Daily check-in **[CHANGED: replaces the mood form and cycle form, decision 24]**

One check-in per day (the 04:00 day), editable until the day rolls over. It walks screens of **tiles** (layout H: 3 across,
symbol icons, the focused tile's full text in a strip above the keys). Every screen is **multi-select** except where noted.
**[CHANGED: Ber, 2026-12-10, "more granular"]** Ticking a symptom tile pops up a **follow-up card** with that item's questions
as chips: rotate moves, click picks, Done or A closes it. Pain items ask **how much (a 1–10 dial), what kind** (cramping,
sharp, dull ache, throbbing, burning, shooting, pressure, stabbing), **which side** and/or **what helped**; headaches and
migraines ask where, what kind and what came with it; other body items ask **how bad** (mild / moderate / severe) and mind
items **how strong** (a little / moderate / strong), some with one more (when, how often, cravings for what, which sleep
trouble, where the swelling or acne is). Clicking a ticked tile reopens its card, with **Remove**. The tile shows the pain
number or strength dots. The questions live in `tools/art/checkin_items.py` (QUESTIONS, ITEM_QS); answers are saved beside
the day's record in `/checkin/YYYYm.bin`. A strong feeling counts more than a slight one in §12.3. The table of items lives in `tools/art/checkin_items.py`, which generates
`firmware/tama/checkin_items.h` and the PixelLab icon prompts.

### 12.1 The walk
1. **Bleeding** (single choice): None / Spotting / Light / Medium / Heavy / Flooding. Picking anything but None pops up
   more tiles on the same screen: clots, big clots (larger than a quarter), brown or dark blood, after sex, mid-cycle spotting.
2. **Discharge** (single choice): None / Dry / Sticky / Creamy / Watery / Egg-white.
3. **Body**: pick the categories that apply today: Pain, Head, Digestion, Appetite, Breasts & chest, Swelling, Skin & hair,
   Energy & sleep, Temperature, Muscles & joints, Mouth & nose, Intimate, Flare-ups, Other.
4. **Mind**: Mood, Anxiety, Thinking, Self-image, Social, Motivation, Senses, Serious, Conditions (PME).
5. **One screen per category picked** in steps 3–4, with that category's item tiles.
6. Save → "Checked in!" with the strongest feeling's face (§12.3) → the dashboard.
- The last tile of each screen is **Next** (**Save** on the last screen). A = previous screen (on the first screen: leave
  without saving). B = save now and skip the rest.
- † and ⚠️ items from Ber's list are treated like any other item. No warnings and no crisis card (personal use).
- "Period came early, late or was missed" is not a tile: the dashboard works it out.
- Basal temperature is not logged.

### 12.2 Past days
- The dashboard's **Past days** row lists the last 7 days (ticked when checked in); click one to fill in or change it.
- Anything older: Attic → Cycle → **History**, a month calendar (days coloured by bleeding, a dot when checked in).
  Click a day to view and edit its check-in.

### 12.3 Feelings and the pet
- Mind items (and fatigue) map to the **12 core feelings** (§7.4 moods). The feeling with the most items ticked today wins
  (ties go to the order Sad, Anxious, Angry, Stressed, Tired, Meh, Bored, Loved, Excited, Grateful, Calm, Happy). It sets the
  pet's logged mood (§7.4) and **every so often the pet's thought cloud shows that feeling's face** when no need is showing.
- **Nudge:** from the reminder time (default **18:30**, Attic → Cycle) until the day rolls over, if today has no check-in,
  the pet's thought cloud shows a **checkbox** (after any habit need).

## 13. Cycle dashboard and learning **[CHANGED: decision 24]**

### 13.1 Dashboard (zoomed in, hold + turn CW from Home)
Turning moves down a column of candy cards; the view scrolls to keep the chosen one on screen.
- **Check in** (or "Checked in ✓, click to change") and **Past days**.
- **Today:** a phase ring (four coloured arcs sized to the predicted phases, a marker at today), the phase name, "day N of ~M"
  and the cycle day.
- **Next:** the next phase and when it starts; the next period as a range ("in 5–7 days"), or "late by N days".
- **Coming up:** symptoms Ber's own patterns say are likely in the next 3 days.
- **Why you might feel this way:** a tip card that flips by itself every few seconds through every tip that applies today
  (the phase, today's items, what's coming up). Click flips it at once.
- **Your patterns:** everything learned (§13.3).
- **Fertile window** card only when Attic → Cycle → Fertility info is On (default **Off**). Never presented as birth control.

### 13.2 Learning the cycle
- A **bleeding day** is Light or heavier. A **period** is a run of bleeding days (one-day gaps of Spotting/None allowed).
  A period **starts** a new cycle when it begins ≥ 10 days after the last one ended.
- **Cycle length:** the weighted average of the last 6 cycle lengths between 15 and 60 days (newest weighs most), dropping
  any more than 7 days from the median once there are 3+. **Period length** likewise (2–10 days). With no history: 28 and 5.
- **Ovulation:** next period − the luteal length (14 days until learned). Within the expected window, the last day with
  egg-white discharge, ovulation pain or mid-cycle spotting is taken as ovulation instead. The luteal length is learned
  from past cycles where ovulation was detected this way.
- **Phases:** menstrual = the period; ovulatory = ovulation day ± 1; follicular = between them; luteal = after
  ovulation until the next period.
- **Ranges:** ± the spread of past cycle lengths (at least 1 day; 3 days with fewer than 2 cycles).

**Symptom model** **[CHANGED: Ber, decision 87]**: every check-in signal (each item, each kind of discharge, spotting)
is learned against the days before the period that followed it, over the last 12 complete cycles: how likely it is on each
day-before-the-period, compared with how often it shows up at all. Once there are 2 cycles and 20 check-ins, the last 10
days' check-ins are scored against each guess "the period starts in h days" (1–50), and the scores are added to the
calendar's guess (a loose bell around its estimate). Signals seen on fewer than 3 days are left out, a signal that is just
as likely any day carries no weight, and one day can only move it so far. When the symptoms move the middle of the
estimate, it replaces the calendar's (the period range is where 10–90% of the belief lies), the phases follow (ovulation
a luteal phase before the new end, unless it was seen), and the Next card says "Symptoms; dates said N".
During a period the model is not used. Each item is also a second signal when it was **strong** (7+ on the pain dial,
or the top of how bad / how strong), so a severe day can point somewhere a mild one doesn't. When the belief has two
humps, the estimate is its most likely day, and the range shows the doubt.

### 13.3 Patterns
For every item and feeling, over the last 6 complete cycles: count the cycles where it happened inside a 3-day window,
counted both from the period start and back from the next period. A window hit in ≥ 3 cycles and ≥ 60% of them is a
**pattern** ("Headache 2–4 days before your period: 3 of 4 cycles"). The best window per item is kept.

**Strength** **[CHANGED: Ber, decision 88]**: for items with a strength question, a pattern also learns how strong the item
usually is in its days and the day it is worst ("Cramps: 1–3 days before your period, usually ~8/10, worst 1 day before").
The strength shows at the right of the pattern's row in Coming up and Your patterns.

### 13.4 HUD
A small copy of the phase ring sits in the HUD between the coins and the time, so people in the know can read the phase.

### 13.5 Storage
Check-ins are kept **forever, on the device only**, in the board's own flash (the FAT partition), not the SD card:
`/checkin/YYYY.bin`, one fixed-size record per day of the year. No export or backup for now. Check-ins from another app can be
brought in over USB (`tools/remote/checkin_import.py`, decision 133): it only adds, never replaces. The Bestiary shows a
summary of the check-ins during each pet's life.

---

## 14. Screens: full inventory and behaviour

Every screen except games and full-screen sequences has the HUD (20 px) above a 240×300 content area.
"A: back" and "B: shortcut" apply unless a screen overrides them.

**Choices in a room (decision 98):** turning the knob moves between the room's choices. The picked one is a full
bubble (gold rim, bobbing, its icon). Each of the others is a small **gold twinkle** on its thing, glinting now and then
(orange if it's due, green if done), so the room's art shows. A row of dots under the room's name has one dot per
choice: gold for the picked one, orange if due, green if done.

### 14.1 Home (zoom level: Normal)
**Entry:** the default after boot and after any wake; B (default); zooming from either side.
- Room background (current wallpaper and flooring, plus placed decor).
- The pet, drawn by stage (§7.1): it wanders and walks on little guy and adult days, and stays put as a baby.
- The need bubble above the pet (§10) and screen effects (§5.4).
- When it's asleep (bedroom sleep), the screen is mostly dark: the pet sleeping with "Zzz".
- Inputs: rotate = nothing; click = nothing (**[TBD]** suggested: show a quick status card with today's habit
  progress); hold + CW = Zoomed In (Mood); hold + CCW = Floor Plan; A = nothing; B = nothing.

- **[CHANGED: decision 131]** Turning on Home picks a Decorate bubble (8 s, then the clear view again); click on it
  opens Decorate, click with nothing picked opens the status card. The floor plan's Living Room is Home. Tidy is in the Bedroom.

### 14.2 Floor Plan (zoom level: Zoomed Out)
**Entry:** hold + rotate CCW from Home.
```
┌───────────────┬─────────────────┐
│   Bedroom     │    Bathroom     │
├───────────────┼─────────────────┤
│   Kitchen     │     Attic       │
├───────────────┼─────────────────┤
│  Living Room  │    Library      │
├───────────────┴─────────────────┤
│           Front Door            │
└─────────────────────────────────┘
```
- One room is always highlighted with a **yellow border** (label bold). On entry the last-visited room is highlighted, or Bedroom by default.
- **Clockwise order:** Bedroom → Bathroom → Attic → Library → Front Door → Living Room → Kitchen → (Bedroom).
  Rotate CW/CCW moves along this ring.
- Cell states: normal (label + icon); highlighted; Living Room shows a **dirt icon** when the Tidy need is active;
  Bathroom shows **teeth/shower icons** when those needs are active. **[TBD]** whether Kitchen and Library should
  also show need icons (suggested: yes, for consistency).
- Click = enter the room (~300 ms). Hold + CW = Home. Hold + CCW = nothing. A = Home. B = shortcut.
- **[TBD]** The music player's location (§20.3). If it gets its own room, the floor plan needs another cell
  (for example, convert Attic into "Attic: Settings + Music" or add a Music Room).

### 14.3 Bedroom
Two options: **▶ Open Wardrobe** / **Put to sleep**. Rotate toggles, click selects. **[CHANGED]** (Doc 5)
- **Sleep sub-screen:** "Sleep duration: [ 8h 00m ]". Rotate = ±15 min (15 min–12 h). Click = start the sleep
  sequence (§6.4). A = back to Bedroom.
- **Wardrobe:** see §18.6.
- A = back to Floor Plan.

### 14.4 Bathroom
- Options **Bathe** / **Brush Teeth** (only enabled habits are shown; if both are disabled, show "Nothing to do here").
- Click Bathe: log a shower, set `lastShowerTs`, play a "squeaky clean" animation, clear the stink lines and need, then return to Floor Plan.
- Click Brush Teeth: log teeth +1, play an animation, then return to Floor Plan.
- A = Floor Plan.

### 14.5 Kitchen **[CHANGED: Food removed]**
```
▶ 💧 Water      Today: 4 / 9
  ☕ Coffee     Today: 1 / 3
  [ Click to log +1 ]
```
- Rotate moves between the enabled items. **A single click logs +1 immediately** (no confirmation step). The count updates
  at once. When the goal is reached, the row flashes or celebrates.
- If the item had an active bubble, it clears (the happy animation plays on the next Home render).
- A = Floor Plan.

### 14.6 Living Room
- Background, with the messy overlay if the Tidy need is active.
- Button text: "Tidy Up! 🧹", or "It's a mess in here! Tidy Up!" when the need is active.
- "Last tidied: Today / Yesterday / 2 days ago / 3+ days ago".
- Click: log a tidy, reset the timer, play a ~1 s cleaning animation, clear the mess immediately, then return to Floor Plan.
- Rotate = nothing. A = Floor Plan.

### 14.7 Library
**Main menu** **[CHANGED: the Library now hosts more than focus]**: ▶ Focus Timer / Books (e-reader, §21, [LATER])
/ Music (§20.3, **[TBD]** whether it lives here).

**Look (decision 97):** the Library is one painted room, the **retro music den** Ber picked from six (PixelLab,
`tools/art/library/`): bookshelves, a jukebox, a pink armchair, a cassette poster and a neon music note (no lettering) and a
checkered floor. It is not built from the shared walls and floor, so wallpaper and flooring don't change it. It takes the
time of day's light, but the neon, the jukebox and the ceiling lamp stay lit and glow at night. It has no window,
so no weather shows. Bubbles: focus timer on the armchair, focus today and books on the shelves, the Bestiary on
the records up top, music on the jukebox. The pet stands on the open floor in the middle.

**Focus Timer screen:**
```
MODE: STOPWATCH   [B: switch]
      00 : 24 : 13
 [ Click to Start/Pause ]
Today's sessions: 45 min total
```
- Two modes: **Stopwatch** (counts up) and **Timer** (counts down). **B toggles the mode only while stopped.**
- In Timer mode, while stopped, rotate sets the target in **5-minute steps** (5–180 min **[TBD]** range; default 25).
- Click = Start / Pause / Resume. While running, rotate does nothing.
- **While running, auto screen-sleep is blocked** (decision 14).
- Ending a session:
  - Timer reaching 0 ends it (with a chime through the DAC if headphones are connected).
  - In Stopwatch mode, a **long click** on a paused stopwatch = "Finish & save" **[TBD]**. Doc 2 said "user stops
    stopwatch" without defining how; this is the suggestion.
  - Then: log the minutes (rounded down, ≥1 min to count), show "Session complete: XX minutes" for 2 s, update today's
    total, and reset.
- **A while running:** pause and show "Exit without saving?". Click = exit without logging. A = resume.
- **[TBD]** whether a paused timer that gets left alone should auto-save after N minutes.

### 14.8 Attic: Settings
Main list (rotate to scroll, click to edit, A = back to Floor Plan / back to the list from sub-screens):
| Setting | Editor | Values / behaviour |
|---|---|---|
| Creature Name | Character picker | Up to 8 chars; renames the current pet |
| Screen Brightness | Slider | 10–100% in steps of 10 |
| Screen Timeout | Options | 30 s / 60 s / 120 s / Never |
| Volume | Slider | 0–10 (0 = mute). Applies to UI sounds and music |
| UI Sounds | Toggle | ON/OFF **[CHANGED: new]** |
| Habits | Sub-menu | For each habit: **Enabled ON/OFF**, **Goal** (number picker), **Reminders ON/OFF** **[CHANGED: merges Doc 2's Habit Goals + Habit Reminders, adds Enabled]** |
| Cycle Tracking | Sub-menu | Enabled toggle · Log past day · History |
| Button B Shortcut | Options | Home / Kitchen / Bathroom / Library / Living Room / Bedroom / Attic / Carnival / Market |
| Date & Time | Sub-menu | Set date, set time, timezone, 12/24 h, "Sync now" (NTP) **[CHANGED: new]** |
| Wi-Fi | Sub-menu | Network (SSID), Password, Connect/test, status **[CHANGED: new]** |
| Weather | Sub-menu | On/off, location (lat/long or city **[TBD]**), units °F/°C **[CHANGED: new]** |
| Music Sync | Sub-menu | Server address, sync time (default 00:30), battery threshold (default 50%), "Sync now", last sync result **[CHANGED: replaces BLE Manual Sync]** |
| Storage | Info | SD used/free, songs, books |
| Reset to Defaults | Confirm | "Are you sure? This won't reset creature data." Rotate Yes/No, click to confirm. Resets settings only |
| About | Info | Firmware version, credits (Tamanimals and its chain), battery voltage |
- The original BLE "Manual Sync" screen (Doc 2 §4.15) is **on hold** along with the phone app.

- **Tutorials [NEW: decision 136]**: a switch for tours in new rooms, and a list to play any of them again.
- **Fresh start [CHANGED: decision 130]**: the last row. Wipes the pet, Bestiary, coins, items, habits, scores,
  settings and reading history; keeps every check-in (all the cycle data; decision 134), Wi-Fi, the sync settings, the songs and
  the books; restarts into first-time setup.

### 14.9 Outdoor Area (Front Door)
- A path splits: ◀ 🎪 **Carnival** (left) / 🛒 **Market** ▶ (right). Rotate toggles, click enters. A = Floor Plan.
- **[TBD]** whether the weather shows here (suggested: show today's weather as part of the sky: sun, clouds, rain).

### 14.10 Carnival: Roulette
- On entry, a **spin animation plays automatically** (~2.6 s) and lands on a random game from the active pool (§17.2).
  **[CHANGED: Ber]** It is a real wheel: a wedge per game in its colour, turning under a pointer at the top and slowing
  to a stop; the hub shows the icon of the wedge under the pointer, and the game's name is under the wheel.
- The result shows the game's name and icon. **Click = play** (goes to the pre-game screen).
- **B = re-roll, once per visit.** The B hint disappears after use. After a re-roll, the player must play or press A.
- A (before starting) = back to Outdoor Area.

### 14.11 Game screens
- **Pre-game:** game name; "Personal Best: {score} ({petName}, {Mon})"; a one-line control hint; "Click to Start".
- **The game runs full-screen** (240×320, no HUD). In every game, **A = pause/exit with the current score** (except Flip the Frog, which uses A itself: there **B** pauses).
The knob acts **the moment it is pressed down** in a game (elsewhere a click is sent on release, so hold + turn can zoom).
After a game, turning the knob on the results menu goes round and round. Zoom is disabled.
- **Post-game:**
```
Quick Maths
Correct answers:      14
Base coins:           🪙 14
⭐ Pet Best!        + 🪙 3  (+25%)
⭐ Device Best!     + 🪙 7  (+50%)   (if applicable)
──────────────────────────
Total earned:         🪙 24
▶ Play Again
  Leaderboard
  Exit to Carnival
```
  The coin total animates into the HUD counter. Play Again = the same game, no roulette. Exit to Carnival = back to the roulette
  (a new spin; re-roll availability resets, decision 26).
  **Finishing any game clears the Entertainment need.**
- **Leaderboard:** "🏆 {GAME} — All Time": rank, score (with the unit word, such as "correct"), pet name, Mon YYYY.
  Sorted descending; rotate scrolls; A = back to post-game. Keep the top 20 per game.

### 14.12 Market
- **Category list:** 👒 Clothing & Accessories / 🖼 Wallpaper / 🟫 Flooring / 🌱 Plants & Decorations / 🧸 Toys
  **[CHANGED: Doc 5 categories; handheld items live in Clothing slot 5]**. The coin balance shows at the top right.
- **Item browse:** a thumbnail (48×48), name and price. Items you can't afford are greyed with a lock 🔒; clicking one shows
  "Not enough coins 🪙". Already-owned items show "Owned" (permanent room items can't be bought twice; for creature
  items, **[TBD]** whether you can own duplicates (suggested: no)).
- **Purchase confirm:** large preview, name and price, "Balance after: X", ▶ Buy / Cancel.
- **After buying:** the coins deduct immediately, the item goes into inventory, then the **"Equip now? / Save for later"** prompt.
  - Equip now: a creature item is equipped to its slot; wallpaper/flooring is applied; decor goes into its default render slot.
  - Save for later: it stays in the wardrobe/inventory.
- A = back one level (confirm → browse → categories → Outdoor Area).
- Note: creature items only *render* on adult days (21–30), but they can be bought and equipped at any stage.

### 14.13 Zoomed In: Cycle Dashboard
See §13.1. Entry: hold + rotate CW from Home. A or hold + CCW = Home.

### 14.14 Check-in
See §12.1. Entered from the dashboard (today or a past day) or from Attic → Cycle → History. The HUD is shown; the title
shows the screen ("Bleeding", "2 of 6") and, for a past day, its date ("For Tue Dec 2").

### 14.15 Bestiary
See §19. **Entry:** **[TBD]** location. Suggested: in the **Library** menu ("Bestiary"), with an optional B shortcut.

### 14.16 Music Player
See §20.3. **[TBD]** location.

### 14.17 Onboarding screens
See §8. The HUD is hidden.

**Tours [NEW: decision 136].** Each room and app has a short tour by Dean the first time it's opened. A step waits for the real
control and ignores others; the screen is dimmed but for what he's showing. Nothing done in a room's tour is saved. Hold A = skip,
after a question. Games keep their own instructions.

### 14.18 Sync status (music)
- Shown when Ber chooses "Sync now", or on the next screen-on after a nightly sync.
- States: "Connecting to Wi-Fi…" → "Checking server…" → "Downloading 3/12 songs… 45%" → "Sync complete ✓ (+12
  songs, 2 playlists updated)" (shown for 2 s) **or** "Sync failed: {reason}. Will retry tonight." A = cancel (or run in the background).

### 14.19 Toasts and dialogs (shared components)
- **Toast:** a 1.5–2 s message near the bottom ("Mood logged!", "Entry saved", "+5 🪙").
- **Confirm dialog:** a question with ▶ Yes / No (rotate, then click). A = No.
- **Number picker:** a big number, rotate to ±step, click to confirm.
- **Option picker:** a list with a highlight, click to confirm.
- **Toggle:** click flips it immediately.

---

## 15. Navigation map and transitions

```
                        [ SLEEP / SCREEN OFF ]
                               │ click
                               ▼
                          HOME (Normal)
              ┌────────────────┼────────────────┐
              │ Hold+CCW                        │ Hold+CW
              ▼                                 ▼
       FLOOR PLAN (Zoomed Out)            ZOOMED IN
        ├─ Bedroom ── Wardrobe / Sleep     Mood Form ──► (prompt) Cycle Form
        ├─ Bathroom ─ Bathe / Teeth
        ├─ Attic ──── Settings ─┬─ Habits, Cycle Tracking (log past day, history)
        │                       ├─ Date & Time, Wi-Fi, Weather, Music Sync ──► Sync status
        │                       └─ …
        ├─ Library ── Focus Timer / Books [LATER] / Music [TBD] / Bestiary [TBD]
        ├─ Front Door ─ Outdoor Area
        │                ├─ Carnival ─ Roulette → Pre-game → Game → Post-game ─┬─ Play Again
        │                │                                                     ├─ Leaderboard
        │                │                                                     └─ Exit to Carnival
        │                └─ Market ── Categories → Item list → Confirm → Equip prompt
        ├─ Living Room ─ Tidy
        └─ Kitchen ───── Water / Coffee
```
- The A button goes back one level everywhere. B jumps to the configured shortcut (except where overridden).
- Waking always lands on Home.

---

## 16. Currency, highscores and leaderboards

### 16.1 Coins
- Coins are **permanent**: they never reset between cycles or pets. They can only be spent in the Market. They don't decay.
- Wallet: `totalCoins`, `lifetimeEarned`, `lifetimeSpent`, plus **`coinsEarnedThisCycle`** **[CHANGED: new, for the Bestiary]**.
- Coins come from games, a habit allowance and a full-day bonus **[CHANGED: decision 25]**.

### 16.2 Highscore bonuses
Two tiers per game, applied to the session's **base coins** after any in-game multipliers:
| Tier | Condition | Bonus |
|---|---|---|
| Pet best ("Character highscore") | New best for the **current pet** (resets with each new pet) | +25% of base **[CHANGED: decision 144]** |
| Device best | New best ever on this device, across all pets | +50% of base **[CHANGED: decision 144]** |
- The two stack additively (both = +75%). Round down.
- The first game a new pet plays always beats its (empty) pet best, so it gets +25%. **This is intentional** (decision 8).
- Example: 20 base coins, pet best only → 25. Both bests → 35.

### 16.3 Score vs coins
The session score is the ranking metric. Coins are the reward. **[CHANGED: decision 144]** The quick games (Quick Maths, Clock Game,
Shadow Shift, Get In Shape, Cube Count) pay 1 coin a point; Sword Shoot 1 for each coin its swords take (decision 147); Oh Flip, Flip the Frog and Running Man 1 for every other
point (the 1st, 3rd, 5th ...); Train Turn 1 a round, and its leaderboard ranks its points.

### 16.4 Storage
`/scores/highscores.json`: for each game, a list of `{score, petName, species, cycleStart (YYYY-MM-DD), coinsEarned}`
sorted descending (top 20 kept). The current pet's best for each game is held in NVS (cleared at end of cycle).

---

## 17. Carnival and games

### 17.1 Common rules
- Full screen 240×320, no HUD. **A = pause/exit with the current score.** Zoom is disabled.
- Sprites are about 32–48 px. Backgrounds are 240×320.
- After the game: post-game screen (§14.11), coins, highscore bonus, and the Entertainment need is cleared.
- Balance and coin rates are **provisional**. Tune them once the structure is built (decision 7).

### 17.2 Active roulette pool (equal probability)
Sword Shoot, Oh Flip, Flip the Frog, Train Turn, Shadow Shift, Get In Shape, Quick Maths, Running Man, Cube Count,
Clock Game. **Deferred (not in the pool):** Simon Says, Mini Jumps. Tamanimals has 20 minigames
(including Simon and a flappy-style game), so reuse its logic wherever it fits.

### 17.3 Game specs

**1. Sword Shoot**: a circle spins at a constant speed in the centre with coins evenly spaced around its rim. Swords fire from a
fixed point at the bottom, aimed at the centre. **Click = fire.** The sword sticks into the rim wherever it is at the moment of
the click. A placed sword collects the nearest coin within about 35 degrees either side **[CHANGED: decision 147]**. **The game ends when a sword hits an existing sword.**
Score = swords placed. Coins = the coins taken (four on the wheel, refilled when all are gone). Potential: high. Assets: background, circle, sword, coin.

**2. Oh Flip**: an endless bouncer with one button. The character bounces automatically. **Hold click = rotate in the air;
release = stop rotating.** It must land upright. A successful landing = +1 coin and another bounce. A failed landing ends the game.
Speed is constant. Score = landings. Coins = 1 for every other landing. Assets: background, character rotation strip,
platform, coin, splat.

**3. Flip the Frog**: a vertical physics ricochet game. **[CHANGED: Ber, after play-testing]** **Rotate = aim, at any
time. Hold A = get ready: time slows to 1/8 and a power meter swings; release A = leap** with the power at that moment.
**B = pause.** The frog is very floaty (low gravity, a slow capped fall, leaps of up to ~380 px) and ricochets off walls.
The well has **rest stops** to land on (it jumps up through them from below; some slide side to side) and **solid blocks**
in the way (it bounces off their sides and underneath and can stand on top); some solid blocks carry spikes on half their
top or all along underneath. Spikes on the
walls and sliding spiky balls kill it too. Coins sit by the hazards and over platforms. It can leap again in mid-air once the
meter has refilled (0.9 s). Falling off the bottom ends it. Score = coins collected. Paid: 1 for every other one. Potential: high.

**4. Train Turn**: a track with 1–3 missing tiles and 3–6 tile options. The highlighted gap is filled by choosing a tile
(**rotate = choose a tile, click = place**), then it moves to the next gap. When the track is complete, the train runs: if
it's correct, a success zoom; if it's wrong, the train stops at the break and **the game ends** (that round's coins are lost).
Each round has a fixed time limit (**[TBD]** value; suggested 6 s). Difficulty: rounds 1–3: 1 tile; 4–6: 2 tiles; 7–9: 3 tiles,
which may be rotated; 10+: 3 rotated tiles and the whole track may be rotated.
Points per round = 1 per correct tile + a time bonus from the time remaining at the last placement:
≥2.0 s → +10; ≥1.25 s → +5; ≥0.5 s → +1; <0.5 s → 0. Score = total points. Coins = 1 per round finished.

**5. Shadow Shift**: a silhouette at the top and 3–4 image options. **Rotate + click** to answer. Correct = flash and the next
question; wrong = flash, then skipped. A **25 s** session **[CHANGED: Ber, 60 s dragged]**. Score = correct answers. Coins = 1 per correct answer (~10–15 typical).
Silhouettes can be generated from Tamanimals sprites (the animal silhouette vs 3–4 animals).

**6. Get In Shape**: a target shape plus 2–3 correct pieces among 3–4 distractors. **Rotate + click** to pick pieces. A correct
piece slots in; a wrong one shakes and **takes a point off** (not below 0) **[CHANGED: Ber, a bit more punishing]**. A shape is complete when all its pieces are found, then the next one loads.
**A 60 s session: complete as many as possible.** Coins = 1 per completed shape **[CHANGED: Doc 4's
seconds-remaining bonus is dropped because the session always runs the full 60 s]**. Score = shapes completed, less wrong pieces.

**7. Quick Maths**: one equation with 3–4 choices. Plus, minus and times, at a level picked on
its first screen **[CHANGED: decision 147]**: single digits (1 point and coin each) or double digits (2 of each).
**Rotate + click.** Correct = flash; wrong = shake; either way the next question loads. 60 s. Score and coins as above.
Drawn in code as a candy classroom: the sum on a blackboard, the answers as four gumdrop buttons; a right answer bursts
into stars.

**8. Running Man** **[CHANGED: Ber renamed Dino Run]**: an endless side-scroller at a constant speed. Obstacles come from the right, each with a coin above it at jump
height. **Click = jump**, and clearing an obstacle collects its coin. A collision ends the game ("Cringe!"). Score = obstacles cleared.
Coins = 1 for every other one, floating over it. Assets: background, run frames, jump, dead, small and large obstacles, coin. The runner is the pet at **half
size**; the jump is floaty and forgiving, and a press up to 0.3 s before landing jumps again on landing **[CHANGED: decision 147]**.
**Art (Ber picked option B, 2026-12-10):** a PixelLab candy desert panorama (far scenery drifts slowly, the sand moves with
the runner; it loops by alternating with its mirror image) and five PixelLab obstacles in two sizes: hurdle, cone, rock,
cactus, gumdrop (`tools/art/make_run.py`).

**9. Cube Count**: a 3D-ish pile of stacked cubes (count the hidden supporting ones too). **Rotate = adjust the number, click =
submit.** Correct = flash, wrong = shake, then the next pile. 25 s **[CHANGED: Ber]**. Score = correct answers. Coins = 1 per correct answer. Piles can be
pre-rendered or drawn as isometric cubes in code.

**10. Clock Game**: a digital target time (for example, 3:45). **[CHANGED: Ber, after play-testing]** The clock **always starts
at 12:00**. **Rotate moves the minute hand in 5-minute steps and the hour hand follows it like a real clock** (turning fast
moves 15 minutes a click). **Click = confirm**; right or wrong, the next time comes straight away. **One 40 s timer: as many
right as possible.** Score = correct answers. Coins = 1 each. Drawn as a candy alarm clock. (Doc 2's "B switches hour/minute hand" is **dropped**.)

**Deferred:** Simon Says (a memory sequence; Tamanimals has one to port later) and Mini Jumps (a stationary-player dodger).

### 17.4 Coin potential (provisional)
| Game | Potential | Max |
|---|---|---|
| Clock Game | Medium | ~1 × correct |
| Sword Shoot, Flip the Frog | High | Skill-limited |
| Get In Shape | Medium | ~1 × shapes |
| Oh Flip, Train Turn, Running Man | Medium | Skill-limited |
| Quick Maths, Shadow Shift, Cube Count | Medium | ~15 |

---

## 18. Market, items, wardrobe and room decoration

### 18.1 Ownership model
- **Creature items** (clothing, accessories, handheld): belong to the **current pet**. They're bought for it, render on it
  from the day it hatches (decision 87), are recorded in its CycleRecord, and **are wiped when a new pet hatches** (they must be bought again).
- **Room items** (wallpaper, flooring, plants/decor, toys): **permanent**. They belong to the room and persist across all
  pets. A new pet moves into the current room.
- **House paint** **[CHANGED: decision 89]**: the Market's paint pot (its own shelf, "House paint") sells colours for the
  cottage on the floor plan, permanent like room items: **siding** (Mint, the house's own; Butter 200; Lilac 200), **roof and
  ledges** (Pink, its own; Blueberry 200; Cherry 200) and the **front gate** (Wooden, its own; Mint 100; Sunny 100). The house's
  own colours are on the shelf too, already owned, to go back to. Clicking an owned tin paints it. The painted pixels are
  marked when the art is built (`tools/art/make_house.py`) and recoloured channel by channel, so the shading stays.

- **The shop expansion [CHANGED: decision 129]**: about 160 items now (ids to 181; the table in §18.3 is the original
  list, `firmware/tama/items.cpp` is the full one). Four wear slots (head, eyes, neck, **held**: a thing floating beside
  the pet), patterned wallpaper and floors, seven colours per house part, and a **Daily specials** shelf: four things a
  day at 30% off, chosen by the 4 am day.

### 18.2 Equipment slots (5)
| Slot | Label | Region |
|---|---|---|
| 1 | Hat / Glasses | head |
| 2 | Necklace / Scarf | neck |
| 3 | Shirt | torso |
| 4 | Pants | legs |
| 5 | Hand / Watch | held in the hand or on the wrist |
Shoes and back accessories are [LATER]. Clothing sprites must fit Tamanimals body shapes. **[TBD]** art approach:
per-archetype anchor points (Tamanimals already draws hats on its species, so reuse its anchor system).

### 18.3 Catalog (`/market/catalog.json`, read-only). IDs are provisional (decision 15).
| ID | Name | Category | Price | Slot | Permanent |
|---|---|---|---|---|---|
| 1 | Party Hat | hat | 50 | 1 | no |
| 2 | Sunglasses | hat | 75 | 1 | no |
| 3 | Top Hat | hat | 100 | 1 | no |
| 4 | Flower Crown | hat | 125 | 1 | no |
| 5 | Crown | hat | 300 | 1 | no |
| 6 | Scarf | neck | 75 | 2 | no |
| 7 | Gold Chain | neck | 150 | 2 | no |
| 8 | Bow Tie | neck | 100 | 2 | no |
| 9 | Striped Shirt | shirt | 100 | 3 | no |
| 10 | Cape | shirt | 200 | 3 | no |
| 11 | Hoodie | shirt | 150 | 3 | no |
| 12 | Denim Shorts | pants | 100 | 4 | no |
| 13 | Overalls | pants | 125 | 4 | no |
| 14 | Skirt | pants | 100 | 4 | no |
| 15 | Playing Cards | hand | 75 | 5 | no |
| 16 | Purse | hand | 100 | 5 | no |
| 17 | Pocket Watch | hand | 125 | 5 | no |
| 18 | Cigarette | hand | 150 | 5 | no |
| 19 | Pocket Knife | hand | 150 | 5 | no |
| 20 | Phone | hand | 175 | 5 | no |
| 21 | Cream (default) | wallpaper | 0 | – | yes (owned from the start) |
| 22 | Sky Blue | wallpaper | 150 | – | yes |
| 23 | Forest Green | wallpaper | 150 | – | yes |
| 24 | Dusty Rose | wallpaper | 150 | – | yes |
| 25 | Charcoal | wallpaper | 150 | – | yes |
| 26 | Brick Pattern | wallpaper | 225 | – | yes |
| 27 | Floral Wallpaper | wallpaper | 275 | – | yes |
| 28 | Starry Night | wallpaper | 300 | – | yes |
| 29 | Hardwood (default) | flooring | 0 | – | yes (owned from the start) |
| 30 | Tile (checkerboard) | flooring | 150 | – | yes |
| 31 | Carpet | flooring | 175 | – | yes |
| 32 | Grass | flooring | 175 | – | yes |
| 33 | Stone | flooring | 200 | – | yes |
| 34 | Cloud | flooring | 250 | – | yes |
| 35 | Potted Plant | decor | 75 | FG_LEFT | yes |
| 36 | Cactus | decor | 75 | FG_RIGHT (or FG_LEFT) | yes |
| 37 | Bookshelf | decor | 150 | BG_LEFT | yes |
| 38 | Floor Lamp | decor | 250 | BG_RIGHT | yes |
| 39 | Window | decor | 200 | BG_CENTER | yes |
| 40 | Painting | decor | 175 | BG_LEFT | yes |
| 41 | Ball | toy | 75 | FG_CENTER | yes |
| 42 | Toy Box | toy | 100 | FG_LEFT | yes |
| 43 | Plush Doll | toy | 125 | FG_CENTER | yes |
| 44 | Mini Arcade Cabinet | toy | 300 | FG_RIGHT | yes |
- Add a `renderSlot` field to the catalog (the original catalog used `slot: 0` for every room item; the render slot comes from this table).
- Tamanimals' shop (hats, toys, decor, furniture, garden) can add more items later.

### 18.4 Room render slots
```
[BG_LEFT]   [BG_CENTER]   [BG_RIGHT]      ← wall
[FG_LEFT]   [FG_CENTER]   [FG_RIGHT]      ← floor
```
| Slot | Allowed |
|---|---|
| BG_LEFT | Bookshelf, Painting |
| BG_CENTER | Window |
| BG_RIGHT | Floor Lamp |
| FG_LEFT | Potted Plant, Toy Box, Cactus |
| FG_CENTER | Ball, Plush Doll (drawn **in front of** the pet) |
| FG_RIGHT | Cactus, Mini Arcade Cabinet |
- One item per slot. Placing a new item swaps the old one out (it stays owned).
- **[TBD]** A room-management screen to choose which owned decor goes in each slot (deferred in Doc 5). Suggested: Attic →
  "Decorate" or Market → "My Room".
- **[ADDED: decision 145]** In Decorate, B on a filled spot adjusts what is there: across, up/down, size and tilt, as in the
  wardrobe's Adjust fit, saved for each thing. The Standing Lamp, Floor Lamp and Lava Lamp glow at dusk and night.
- Wallpaper and flooring are each a single choice. Wallpaper is 240 × (content height minus the floor strip); flooring is 240 × the floor-strip height.
- The room shown on Home is the "home room". **[TBD]** whether other rooms (Kitchen, Bathroom, …) get their own fixed backgrounds
  (suggested: yes, fixed art per room; decor and wallpaper apply to Home only).

### 18.5 Purchase flow
1. Check the balance ≥ price; if not, "Not enough coins 🪙" → back to the list.
2. Confirm screen (preview, name, price, balance after) → Buy / Cancel.
3. Buy: deduct the coins (wallet in NVS immediately; `lifetimeSpent` updated), add to `creatureWardrobe` or
   `roomInventory`, then the "Equip now? / Save for later" prompt.
4. Cancel: no change.

### 18.6 Wardrobe (Bedroom → Open Wardrobe)
- **Slot overview:** the 5 slots, each showing the equipped item name or "[ empty ]". Rotate, then click opens that slot.
- **Slot inventory:** the owned items for that slot (thumbnail + name; the equipped one marked ✓), plus "Remove / unequip".
  Click an item = equip it (swaps out the current one). Click "Remove" = clear the slot. If nothing is owned: "Nothing owned yet. Visit
  the Market!"
- No limit on swaps. Changes show at the next Home render (visible only on adult days).

---

## 19. Bestiary **[CHANGED: replaces Doc 6's Collection, Monthly Overview and Comparison screens]**

An on-device archive of every pet that has completed a cycle, plus a species compendium.

### 19.1 Entry and structure
- Location: **Library → Bestiary** (Ber, 2026-12-10).
- Two tabs (B toggles, or a top-of-list option):
  1. **My Pets**: a list or grid of past pets, newest first, each showing a thumbnail with overlays, the name, the species, and
     the cycle dates. The current pet shows as "In progress" (and can open a live, partial overview).
  2. **Species**: the Tamanimals species list. Raised species show their sprite, name and the pet names raised; unraised ones show
     as **silhouettes** ("???"). Shows counts like "Raised 7 / 300".
- Optional filter: by date range (from Doc 6's calendar search). **[TBD]**
- **BUILT (decision 91):** a paw-print spot in the Library opens it. Instead of a thumbnail on every row, the picked pet stands
  on a stage above the list (overlays and mood face included); rows show name, species, dates and overlay badges. On the
  Species tab, click opens the newest pet of a raised species.

- **[CHANGED: decision 146]** My Pets is a parade over Shadow Shift's stage: turning brings each pet into the spotlight with a card,
  click opens its overview, and left alone they walk on.

### 19.2 Pet overview (scrolls with the encoder)
1. **Header:** name, species, cycle dates (e.g. "Dec 3 – Jan 1"), the final adult sprite **with overlays and
   dominant-mood eyes and equipped items**, walking in place.
2. **Summary:** dominant mood (icon + label); the overlays earned (names, + or −).
3. **Habit performance:** one row per scored habit: icon, a bar, %, and ✅ (≥80%, positive), ❌ (≤40%, negative)
   or — (neutral).
4. **Mood over time:** a chart by week (weeks 1–5 of the cycle). Each point is the most frequent mood that week,
   colour-coded by mood. A toggle (click) switches to "check-ins per week". Mood colours: happy = yellow,
   anxious = orange, calm = blue, … (**[TBD]** full palette).
5. **Habit detail:** a daily mini-bar strip per habit (30 days) **[CHANGED: new, uses cycleLog]**.
6. **Top moments:** best single game score (and which game), coins earned this cycle, total focus time (h m),
   best water day (count + date), total steps (if enabled), showers/tidies count.
7. **Cycle tracking** (if any entries): a 30-day strip coloured by flow, the most common symptoms, average pain.
8. **Room snapshot:** the wallpaper, flooring and decor at the time the pet moved out.
9. **"Compare with another pet →"**
- **BUILT (decision 91, 93):** B flips the mood chart to the month's check-ins, 3 rows of 10 days, each square in that day's mood colour (Ber: a weekly bar chart never looked complete). Click is for Compare. Mood colours: happy yellow, sad blue, angry red,
  anxious orange, calm light blue, excited pink, tired lavender, bored grey, grateful green, stressed plum, loved rose,
  meh beige. "Symptoms" leave out the feelings (they are moods). The room snapshot names the walls and floor.

### 19.3 Compare
- Pet A = the one you came from; Pet B defaults to the next most recent (click to change via a picker).
- Rows: each habit % (A vs B), dominant mood, best game score, coins earned, focus time. The higher numeric value is
  shown in bold or highlighted.
- **BUILT:** turn (or click) changes Pet B; the better number sits on a gold highlight. The pet being raised can be either.

### 19.4 Data source
- `/bestiary/index.json` (a list of `{id, name, species, start, end, dominantMood, overlays, thumbnail info}`) plus
  `/bestiary/<id>/record.json` (the full CycleRecord, §24). Load a record lazily when it's opened.
  **[CHANGED: decision 90]** As built: `/bestiary/index.bin` and `/bestiary/NNN.json` in the board's flash (§11.5).

---

## 20. Wi-Fi, weather, music player and music sync

### 20.1 Wi-Fi
- 2.4 GHz station mode only. Credentials go in NVS (Settings → Wi-Fi). Entering them uses the character picker (§8.3)
  with a list of scanned SSIDs to pick from. **[TBD]** an easier provisioning path (for example, a temporary
  access point with a setup web page, or the Tamanimals installer page). Suggested: scan list + picker for v1.
- **Wi-Fi is off by default.** It only turns on for an NTP sync, a weather refresh or a music sync, and turns off afterwards
  (battery).
- Wi-Fi is also used for firmware updates (OTA) **[LATER]**.
- **Built (decision 94):** Settings → Wi-Fi (a plank between Date & time and Cycle) shows the network, Sync now and
  Forget network, with the last sync, the city and the weather on the foot plank. Network scans and lists what's around
  (strongest first, with bars; open ones say so and join at once). Others ask for the password on a knob picker: turn
  picks a character, click adds it, B changes set (abc, ABC, 123, symbols), A deletes, holding the knob joins. A wrong
  password says so and stays. Joining saves the network (NVS key "wifi") and syncs at once. Wi-Fi is on only while
  scanning, joining or syncing.

### 20.2 Weather
- Adapt the Tamanimals Open-Meteo code (~100 lines). Fetch on the nightly sync, plus about every 3 h while Wi-Fi is
  up or the device is charging (**[TBD]** refresh cadence).
- Show: the current condition and temperature. **[TBD]** where: suggested as an Outdoor Area sky effect and a small HUD/Home
  icon. Units °F (default) or °C. Location: lat/long in settings (default: Ber's city **[TBD]**).
- **[TBD]** whether weather affects the pet (for example, an umbrella or sweater). Not in the docs.
- **Built (decision 94; Ber picked):** location is guessed from the internet (ip-api.com: city, lat/long and the time
  zone, no settings needed); units °F; shown outside the house (the floor plan's sky) and in the
  Living Room window. No HUD icon, and the pet doesn't react. A sync joins, asks ip-api, sets the clock from NTP (UTC plus
  the zone's offset, only if it's more than 2 s out), asks Open-Meteo for now and today's sunrise and sunset, then turns
  Wi-Fi off. It runs by itself while the screen is off, every 3 h (every 30 min while the clock isn't set). Weather older
  than 12 h isn't shown. Cloud, fog, rain, snow and storms turn the sky grey; rain, drizzle, snow and fog move over the
  window's glass and the cottage; a storm flashes now and then. (The street outside had it too, but Ber found the
  market square looked washed out and grey, so the street keeps its own picture.) Serial: `wifi`, `sync`, `weather KIND|real`.

### 20.3 Music player **[CHANGED: new feature]**
- Plays **MP3s (128 kbps)** from the SD card through I2S → PCM5102 → headphones.
- **[TBD]** location: Library → Music, or a dedicated room. Ask Ber.
- **[TBD]** UI. A suggested minimum:
  - **Playlists** list (from `/music/playlists/*.m3u`) → track list → Now Playing.
  - **Now Playing:** title, artist, playlist, a progress bar and elapsed/total time. Click = play/pause; rotate = volume
    (or next/prev, **[TBD]**); a long click = next track; A = back (keeps playing); shuffle/repeat toggles.
  - A small "now playing" indicator in the HUD while music plays elsewhere in the UI.
  - Playback continues while navigating, and with the screen off (§6.3).
- Track metadata comes from the manifest (§20.4). There's no ID3 parsing on the device unless that's easier.
- Shared-SPI note: stream from the SD in chunks into a PSRAM buffer (§2.4).
- **Built (decision 96):** Library → **Music** (a bubble of quavers, now on the jukebox: decision 97). Picked by me
  where the spec left it open; Ber to review.
  - **Music** lists the playlists: Tree Sap first, then **All songs** (everything in `tracks.tsv`, by artist then
    title), then the rest by name. Empty playlists are left out. While something is queued, the first row is
    Playing/Paused and opens Now Playing. B pauses or plays from here.
  - **A playlist** lists Play, Shuffle, then each song (title, artist and length; a note marks the one playing).
    Click a song to play from it; B shuffles. A fast turn moves further through long lists.
  - **Now Playing:** the album art (a record when there's none), title, artist, the playlist and its place
    ("2 of 14", "shuffle"), a bar with the time. Click = pause/play, turn = volume (20 steps, shown for a moment),
    B = next, a long click = back to the start of the song (or the song before in its first 3 s). A = back, and the music
    goes on. The queue goes round again after the last song.
  - **Replaced by the jukebox (decisions 99-100)**: the screens above are now one tall jukebox; see below.
  - **HUD:** a little note beside the coins while something is queued (gold playing, grey paused).
  - The music keeps playing with the screen off: the device doesn't sleep while it plays (the screen still goes dark).
  - Songs not on the card yet (in a playlist but not downloaded) are skipped. Titles are folded to ASCII for the
    fonts (accents dropped, curly quotes straightened, emoji left out).
- **The jukebox (decisions 99-100, Ber's design):** the music is one tall jukebox drawn like the den's, and the
  screen is a camera on it. Holding the knob slides the camera between its two windows.
  - **Up top, the record:** the neon arch with the song and singer in its amber sunburst; behind the glass a
    turntable. The record turns with the album art on its label (a pink label with no art). The needle moves from the
    outer groove toward the middle as the song goes on. A new song slides the old record out to the left and the
    next one in from the right. Under it, the time (or the volume as a row of lamps while it's turned).
    Click = play/pause, turn = volume, A or B = the menu (below), hold B = next song, hold A = back a song (or to
    the start after 3 s), hold the knob = down to the cards (Ber's controls, decisions 102 and 105).
  - **Lower down, the cards:** two columns of jukebox title cards (cream, pink stripes, a red edge) behind a second
    window, the level's name on a plate above them and the picked card in full in an amber readout below. Levels:
    the main menu (Playlists, Artists, Albums, All songs, Search, Queue, Exit); the playlists, artists (by name, "The"
    ignored) or albums (by name, with their artist); then songs: Play all, Shuffle, then the songs (an artist's by
    album, with the album on the card). Turn = move, click = open or play, A = back a level; at the main menu A goes
    up to the record (or out to the Library if nothing's playing). **Hold A + turn** jumps to the next (or last)
    letter, shown big for a moment. Picking something to play slides up to the record by itself. Exit (a card)
    leaves for the Library. The card of the song, artist, album or playlist playing has orange stripes.
  - **Search:** a wheel of letters (A-Z, space, 0-9, ' & - . !) as the first row: turn = letter, click = type it,
    A = rub one out (with none: the main menu), B = over to the results (then A = back to spelling). Results fill
    in with every letter, case ignored, anywhere in the name: up to 20 artists, 20 albums, 10 playlists, then 100
    songs by title. A song plays the songs found from it ("Search" is the queue's name). Each visit starts afresh.
  - **The music only plays in the jukebox (decision 102):** leaving it, by Exit or any other way, stops it, so
    it's never left on by mistake to run the battery down. The screen going dark doesn't stop it, and waking the
    device with music on stays in the jukebox (not Home). The device doesn't sleep while it plays.
  - **The index (decision 101):** `tracks.tsv` is read into PSRAM once (again only when it changes) with every
    song's title, artist and album, sorted by artist and by album, so the big library (about 4,700 songs, 2,300
    artists, 3,400 albums) browses and searches without going back to the card.
  - Bubbles rise in the side tubes while music plays.
  - **Picking a song while music is on (Ber, decision 104):** a pop-up over the jukebox asks how: Play now (the
    list from that song), Play next, Add to the queue, Cancel. With nothing on, a click just plays, as before.
  - **B on a card = its choices** in the same pop-up: a song as above; a playlist, artist, album, or Play all:
    Play, Shuffle, Play next, Add to the queue (all its songs). The readout says what was done for a moment.
  - **A or B on the record = a menu:** Shuffle on/off, Repeat (all, one song, off; kept), The queue, Go to the
    artist, Go to the album (their songs, down in the cards; A from there goes to that list, at them). Shuffle and
    a repeat other than "all" show at the top left of the record's glass.
  - **The queue:** Up next (songs picked to play next or added, played first and in order, never shuffled), then
    Later (the rest of the list). Its level shows what's playing, Up next, then Later. A click on a song: Play now,
    Move up, Move down, Take it out (Up next and Later each move within themselves). Back a song from an Up next one
    goes back to the list's song before it. Shuffle switched part way mixes (or puts back in order) only the list's
    songs still to come. Repeat off stops after the last song.
  - In the jukebox only, A and B act on release (decision 103): hold A + turn = a letter jump; held 600 ms without
    turning, a hold of its own (on the record: back and next).
  - How it works: minimp3 (CC0) decodes. The app's thread reads the song ahead into a 256 KB PSRAM buffer, so the
    SD card and the screen still take turns on the bus; the audio task (core 0) only decodes from the buffer and writes
    to the I2S DAC. Volume and shuffle are saved (NVS key "music").
  - Serial: `music`, `listen N`, `pause`, `next`, `prev`, `stop`, `vol N`. `tools/sd/music_upload.py` copies a few
    songs over USB for testing; the real load goes on with a card reader.

### 20.4 Nightly music sync (device side)
**The server is built and running** (Dec 10, 2026; decision 95). It's the `tama-music` app on Ber's TrueNAS, with its code
in `server/`. It mirrors Ber's **own** Spotify playlists (not followed ones, not Liked Songs) as 128 kbps MP3s, levelled
to -16 LUFS, with album art. A song is deleted only when it's on no playlist. The first full download (about 7,100 songs
from 160 playlists) is still running. **The first load goes onto the microSD with a card reader**; Wi-Fi only brings the
nightly changes. The dashboard is at `http://192.168.4.64:8484/`.

The server's `public/` folder has **the same layout as the card's `/music`**, so the device copies paths as they are:
```
manifest.json      {schema, version, generated, tracks{count,bytes,sha1,file}, playlists{count,sha1,file},
                    art{size:120, format:"rgb565le", dir}}
tracks.tsv         "#id path size crc32 duration gain_db album_id title artist album", tab-separated, sorted by id
playlists.json     [{name, slug, count, total, snapshot}]
playlists/<slug>.m3u   #EXTM3U, #EXTINF, ../tracks/xx/<id>.mp3 in Spotify order
tracks/<xx>/<id>.mp3   CBR 128k, 44.1 kHz stereo, levelled (gain is baked in), minimal ID3, no embedded art
art/<album_id>.565     120x120 raw RGB565 little-endian (drawn as it is)
art/<album_id>.jpg     the same picture as a JPEG (the device doesn't need it)
```
The device ignores `index.html`, `status.json` and `problems.json` (the dashboard's files).
- **Server URL:** `http://192.168.4.64:8484/` by default (Settings → Music Sync can change it). No token on the home network.
- **When:** about 00:30 each night (the server syncs at 23:00 Central), **only if charging, or battery ≥ threshold**
  (default 50%). Also on "Sync now". The screen is off during a sync, so sharing the SPI bus with the LCD is fine.
- **Steps:**
  1. Wi-Fi on, then GET `manifest.json`. If its `version` equals the local one, stop.
  2. Stream `tracks.tsv` and merge-diff it against the card's sorted copy, a line at a time (low RAM).
  3. Download each missing MP3, and the art for its album, to `.part`. Check the size and CRC32 (worked out while
     streaming), then rename. A partial file resumes with an HTTP Range request. A 404 is skipped.
  4. Delete removed tracks and art no track uses. Replace `playlists.json` and `playlists/`. Write the local `tracks.tsv`,
     then `manifest.json` last (so an interrupted night looks unfinished and continues the next night).
  5. Wi-Fi off. On the next screen-on, a toast: "+N new songs".
- The player reads titles, artists and album ids from `tracks.tsv`, and the order from the `.m3u` files. It doesn't parse ID3.
- **Built (decision 106), switched off:** `musicsync.cpp` does the steps above. Ber asked for it to be set up but
  not to sync the library yet, so **Each night is off** until Ber turns it on (Settings → Wi-Fi → Music sync).
  - Settings → Wi-Fi → **Music sync**: Each night (on/off), Battery at least (30/50/70/90%, default 50), **Check now**
    (asks the server and compares the song lists: "N new (MB), M gone"; it downloads only `tracks.tsv` and changes
    nothing on the card), **Sync now** (the whole thing, with progress on the screen; hold A to stop).
  - Nightly: when it's due and nobody has touched the device for 10 minutes, the screen goes off for it (even with
    the screen-off timer off).
  - Nightly: 00:30 to 5 am with the screen off, a network saved, the clock set, no music on; charging or the battery
    at the threshold. A click stops it (the device wakes at once) and it carries on the next time the screen is off
    that night; after a failure it tries again 20 minutes later. It stops by itself if the battery falls 10% under
    the threshold while not charging.
  - Details: at most 2,048 songs a night (the rest the next). Each song is checked by size and CRC32 (zlib's) before
    it's renamed from `.part`; a cut download carries on with a Range request (Caddy, the server's web container,
    supports it). Playlists are fetched only when their `snapshot` changed, or when the card's file
    doesn't list as many songs as the server's `count` (decision 142). The card's `tracks.tsv` lists only songs
    the card has, and `manifest.json` is written only when nothing was missed, so a song that failed (or a 404) is
    tried again the next night. Art no song uses is deleted.
  - The same library version isn't taken on trust: each sync also looks for every listed song's file at the right
    size and fetches what's missing (the first card had been copied with its lists but only a few of its songs).
  - Serial: `msync verify` checks every song the card lists is there at the right size; `msync verify crc` also
    reads each one and checks its CRC32 (slow: the whole library). `ls PATH [N]` lists a folder on the card.
  - "+N new songs" shows in the jukebox's readout on the next visit (the device has no toast on screen-on).
  - Serial: `msync` (settings and the last result), `msync check`, `msync now` (typing anything stops it),
    `msync on|off`, `msync url U`, `msync battery N`.

---

## 21. E-reader
**See `docs/ereader.md`** (Ber's build doc, Dec 17 2026): it replaces this section and adds to §14.7, §14.8, §16.1, §22
and §23. In short: Library → Books is a library card holding a few borrowed books from the Tama Helper server, laid
out on the device in Literata or Atkinson Hyperlegible; A/B turn pages, the dial moves a reading ruler, click opens the
reader menu (dictionary, highlighter, bookmarks, fonts, colours); reading counts toward Focus and finishing a book earns coins.

---

## 22. Data model (C++ structs, updated)

```cpp
enum HabitID : uint8_t { HABIT_WATER, HABIT_COFFEE, HABIT_TEETH, HABIT_SHOWER,
                         HABIT_STEPS, HABIT_TIDY, HABIT_FOCUS, HABIT_ENTERTAIN, HABIT_COUNT };

struct HabitConfig {           // NVS, persists across pets
  bool     enabled;            // [CHANGED] every habit is optional
  bool     remindersOn;
  uint16_t dailyGoal;          // count, minutes (focus) or steps
};

struct HabitState {            // NVS (today) + SD (cycle log)
  uint32_t todayCount;         // count, focus minutes, or steps
  uint32_t lastLoggedTs;       // unix
  uint32_t cycleLog[30];       // [CHANGED] index 0 = day 1 of the cycle
  uint16_t goalLog[30];        // goal in effect that day (0 = habit disabled that day)
};
// Elapsed-timer habits also keep: lastShowerTs, lastTidyTs (NVS); showerCount/tidyCount via cycleLog.

enum MoodID : uint8_t { MOOD_HAPPY, MOOD_SAD, MOOD_ANGRY, MOOD_ANXIOUS, MOOD_CALM, MOOD_EXCITED,
                        MOOD_TIRED, MOOD_BORED, MOOD_GRATEFUL, MOOD_STRESSED, MOOD_LOVED, MOOD_MEH, MOOD_COUNT };

struct MoodEntry {             // appended to SD
  MoodID   mood;
  uint8_t  dayOfCycle;         // 1–30
  uint32_t date;               // YYYYMMDD
  uint16_t minuteOfDay;        // 0–1439
};

enum FlowLevel : uint8_t { FLOW_NONE, FLOW_SPOTTING, FLOW_LIGHT, FLOW_MEDIUM, FLOW_HEAVY };

struct CycleEntry {            // one per calendar date; SD
  uint32_t  date;              // YYYYMMDD (allows retroactive entries)
  FlowLevel flow;
  uint8_t   symptoms;          // bitmask: 0 cramps,1 bloating,2 headache,3 fatigue,4 mood swings,5 back pain,6 nausea,7 other
  uint8_t   pain;              // 0–5
};

enum Stage : uint8_t { STAGE_BABY, STAGE_LITTLE, STAGE_ADULT };

struct Creature {              // NVS
  char     name[9];
  uint16_t speciesId;          // [CHANGED] Tamanimals species index
  uint32_t hatchTs;            // [CHANGED] replaces monthStartTimestamp
  uint32_t hatchDate;          // YYYYMMDD
  uint8_t  dayOfCycle;         // derived from hatchDate + today; cached
  Stage    stage;
  MoodID   currentMood;
  bool     isBored;
  bool     isSleeping;
  uint8_t  equipped[5];        // item id per slot (0 = empty)  [CHANGED: 5 slots]
  bool     pendingEvolutionAnim;
  bool     pendingEndSequence;
  uint16_t petBest[GAME_COUNT];// per-pet highscores (reset each pet)
};

struct Wallet {                // NVS, never reset
  uint32_t totalCoins;
  uint32_t lifetimeEarned;
  uint32_t lifetimeSpent;
  uint32_t coinsEarnedThisCycle;   // [CHANGED] reset each pet
};

struct RoomState {             // NVS + SD, permanent
  uint8_t wallpaperId;         // default 21
  uint8_t flooringId;          // default 29
  uint8_t decor[6];            // BG_LEFT, BG_CENTER, BG_RIGHT, FG_LEFT, FG_CENTER, FG_RIGHT (0 = empty)
  // owned room items: /market/inventory.json → roomInventory[]
};

struct Settings {              // NVS
  uint8_t  brightness;         // 10–100
  uint16_t screenTimeoutS;     // 30/60/120, 0 = never
  uint8_t  volume;             // 0–10
  bool     uiSounds;
  HabitConfig habits[HABIT_COUNT];
  bool     cycleTrackingEnabled;
  uint8_t  buttonBTarget;      // 0 Home,1 Kitchen,2 Bathroom,3 Library,4 Living,5 Bedroom,6 Attic,7 Carnival,8 Market
  bool     swapButtons;        // left/right seed swap
  char     tz[48];             // POSIX TZ, default "CST6CDT,M3.2.0,M11.1.0"
  bool     clock24h;
  char     wifiSsid[33], wifiPass[65];
  bool     weatherOn; float lat, lon; bool fahrenheit;
  char     musicServer[96], musicToken[48];
  uint16_t syncMinuteOfDay;    // default 30 (00:30)
  uint8_t  syncBatteryMin;     // default 50
  bool     legendsInPool;      // species pool option
};

struct Schedule {              // NVS
  uint16_t wakeMinute;         // default 420 (07:00)
  uint16_t sleepMinute;        // default 1380 (23:00)
  uint16_t lastSleepDurationMin; // default 480
  uint16_t boredTimes[2];      // today's entertainment trigger minutes
  uint32_t lastShowerTs, lastTidyTs;
};
```

---

## 23. Storage layout

### 23.1 NVS (internal flash, Preferences)
| Data | Notes |
|---|---|
| Settings, HabitConfig | Survive everything except "Reset to Defaults" (settings only) |
| Creature (current pet) | Written on every meaningful change |
| HabitState.todayCount + timestamps, Schedule | Written on every log |
| Wallet | Written on every transaction. Never wiped |
| RoomState (wallpaper, flooring, decor slots) | Permanent |
| Flags: pendingEndSequence, pendingEvolutionAnim, pendingSync (unused) | |

### 23.2 SD card (FAT32)
```
/sprites/            Tamanimals sprite packs (species, faces, actions) + our UI art
  /species/ …        (as produced by tools/gen)
  /overlays/         habit overlays (positive/negative) — art TBD
  /effects/          messy_room, stink_green, mouth_stink
  /bubbles/          bubble_water, _coffee, _teeth, _shower, _focus, _tidy, _entertain
  /rooms/            home, bedroom, bathroom, kitchen, living, library, attic, outdoor, carnival, market, floorplan
  /games/<game>/     per-game assets
  /market/           clothing/, wallpaper/, flooring/, decor/, thumbnails/ (48×48)
  /ui/               icons (moods, habits, HUD), fonts if needed
/current/            the live cycle
  habits.json        cycleLog + goalLog for all habits (rewritten at midnight)
  moods.jsonl        one MoodEntry per line (appended)
  cycle.json         CycleEntry list keyed by date (also holds retroactive entries)
  games.jsonl        one line per game session (game, score, coins, date)
/cycletrack/
  all.json           every CycleEntry ever (for history and retroactive entries across pets)
/bestiary/
  index.json         summary list
  /0001_Gloop/record.json
/scores/
  highscores.json    device leaderboards (top 20 per game)
/market/
  catalog.json       read-only item catalog (§18.3)
  inventory.json     { creatureWardrobe:[ids], roomInventory:[ids] }
/music/
  index.json         local manifest copy
  /tracks/<xx>/<id>.mp3
  /playlists/<slug>.m3u (+ <slug>.json with titles)
/books/              [LATER]
/logs/               optional debug logs
```
- Writes are batched (§6.7). Write to a temp file then rename, so a power loss can't corrupt JSON.

---

## 24. CycleRecord JSON (schema v2)

Written at the end of a cycle to `/bestiary/<id>/record.json` (as built: `/bestiary/NNN.json` in flash, §11.5).
**As built (decision 90):** `moods` is one entry per checked-in day (its feeling; no minute). `cycle` entries also carry
`discharge` and `details` (each follow-up's strength, its scale 10 or 3, and a bit per answer picked); `pain` is the day's
worst pain dial. `games.best` holds this pet's place on each leaderboard; `games.sessions`, `coins.spentThisCycle` and
the old five `equipped` slots aren't kept (three slots: head, eyes, neck). `room` adds the decor spots by name and the
house `paint`. It merges the Doc 1 MonthlyRecord, the Doc 5 item fields,
Doc 3 scores, and the new fields. **[CHANGED: replaces MonthlyRecord]**
```json
{
  "schemaVersion": 2,
  "id": 7,
  "pet": {
    "name": "Gloop",
    "speciesId": 123,
    "speciesName": "Red Panda",
    "hatchDate": "2026-12-08",
    "endDate": "2027-01-06",
    "daysLived": 30,
    "finalStage": "ADULT",
    "dominantMood": "MOOD_HAPPY",
    "appliedOverlays": ["WATER_POSITIVE", "FOCUS_POSITIVE", "SHOWER_NEGATIVE"]
  },
  "habitConfig": {
    "HABIT_WATER": {"enabled": true, "goal": 9},
    "HABIT_STEPS": {"enabled": false, "goal": 8000}
  },
  "habits": {
    "HABIT_WATER":     {"daily": [6, 9, 7], "goals": [9, 9, 9]},
    "HABIT_COFFEE":    {"daily": [], "goals": []},
    "HABIT_TEETH":     {"daily": [], "goals": []},
    "HABIT_SHOWER":    {"daily": [1, 0, 1]},
    "HABIT_TIDY":      {"daily": [0, 0, 1]},
    "HABIT_FOCUS":     {"daily": [0, 45, 30], "goals": [30, 30, 30]},
    "HABIT_STEPS":     {"daily": []},
    "HABIT_ENTERTAIN": {"daily": [1, 2, 1]}
  },
  "scores": {"HABIT_WATER": 88, "HABIT_COFFEE": 64, "HABIT_TEETH": 45,
             "HABIT_SHOWER": 38, "HABIT_FOCUS": 82, "HABIT_TIDY": 55},
  "moods": [{"mood": "MOOD_HAPPY", "day": 1, "date": "2026-12-08", "min": 540}],
  "cycle": [{"date": "2026-12-12", "flow": "FLOW_MEDIUM",
             "symptoms": ["cramps", "bloating", "fatigue"], "pain": 3}],
  "games": {
    "sessions": 41,
    "best": {"GAME_DINO_RUN": {"score": 84, "date": "2026-12-20"}},
    "petBests": {"GAME_QUICK_MATHS": 22}
  },
  "coins": {"earnedThisCycle": 1240, "spentThisCycle": 800, "balanceAtEnd": 2310},
  "topMoments": {"bestGame": {"game": "GAME_DINO_RUN", "score": 84},
                 "focusMinutes": 495, "bestWaterDay": {"count": 12, "date": "2026-12-15"},
                 "steps": 0, "showers": 18, "tidies": 9},
  "equipped": {"slot1": 3, "slot2": 0, "slot3": 11, "slot4": 0, "slot5": 20},
  "wardrobeOwned": [3, 11, 20],
  "room": {"wallpaper": 24, "flooring": 30,
           "decor": {"BG_LEFT": 37, "BG_CENTER": 0, "BG_RIGHT": 0, "FG_LEFT": 35, "FG_CENTER": 41, "FG_RIGHT": 0}},
  "firmware": "0.1.0"
}
```

---

## 25. Asset list (to produce or adapt)

| Group | Items |
|---|---|
| Pets | Tamanimals species sprites for baby, little guy and adult (56 px); mood faces mapped to the 12 moods; walk and happy/celebrate frames; sleep pose; evolution effect (shake, flash, glow) |
| Egg | Egg sprite and hatch animation |
| Overlays | 7 habits × positive/negative (**[TBD]** procedural vs per-species) |
| Effects | Messy-room filter (240×300), green wavy stink lines, mouth stink, Zzz, sparkle |
| Bubbles | 7 need bubbles (water, coffee, teeth, shower, focus, tidy, entertain) |
| Icons | 12 moods, 8 habits, HUD (coin, battery, Wi-Fi, music note, weather), the 8 symptoms |
| Rooms | Floor plan cells; backgrounds for Home, Bedroom, Bathroom, Kitchen, Living Room (+ messy variant), Library, Attic, Outdoor (+ weather variants), Carnival, Market |
| Market | 20 clothing/hand sprites (anchored per archetype), 8 wallpapers, 6 floors, 10 decor/toys, 48×48 thumbnails |
| Games | Per §17.3 (backgrounds 240×320; objects 32–48 px) |
| Fonts | Small pixel font (HUD), medium (menus), large (timers and numbers) . **No text is ever cut off** (decision 132): text stays on one line, and a name too long for its place slides sideways to show the rest (a pause, 30 px a second, a pause at the end, back). Only the picked row slides; the others end in "..". |
| Sounds | gbsynth jingles: click, log, need-satisfied, evolution, coin, game over, end-of-cycle theme. **Built** (decisions 107-110): `sound.cpp`, 23 sounds with the dial tick, click and back, zoom whooshes that follow the dial a click at a time, and every game's; ten are recordings Ber picked (`tools/sound/sfx/`, `make_sfx.py`) |

---

## 26. Build phases

0. **Repo and tools:** clone TamaFork, add CLAUDE.md and this spec, install arduino-cli + the esp32 core + libraries; retarget the
   emulator to 240×320 portrait with keyboard input.
1. **Hardware bring-up sketch:** a test menu for the display, encoder, both buttons, SD (shared SPI), IMU, DS3231 (read and set),
   a 1 kHz tone through the PCM5102, the battery ADC, and light sleep with button wake.
2. **Core framework:** screen manager, input events (§4.2), HUD, NVS settings, the clock (DS3231 + TZ), screen timeout and
   light sleep, toasts and pickers.
3. **Pet on screen:** SD sprite loader (shared-bus safe), Home, the 30-day cycle and stages, species selection, hatch and
   naming, evolution animations, midnight rollover with catch-up.
4. **Habits and rooms:** Floor Plan, Bathroom, Kitchen, Living Room, Bedroom (sleep), Library focus timer, need
   logic, bubbles, effects, settings for habits (in the Attic), undo/edit logs, an art pass replacing the placeholders, then **transition animations** (§5.5).
5. **Daily check-in and cycle dashboard** (§12, §13): the item table and icons, storage, the check-in walk, cycle learning and patterns, the dashboard and tips, the HUD ring, the nudge and feeling clouds, Attic → Cycle (fertility, reminder time, history).
6. **Economy:** coins, carnival roulette, the post-game screen and leaderboards, games one at a time (start with Quick Maths, Dino
   Run, Clock Game), then the Market and Wardrobe, then room decor.
7. **End of cycle:** scoring, overlays, dominant mood, CycleRecord, the end sequence, and the Bestiary (pets, species, compare).
8. **Audio and network:** I2S + gbsynth UI sounds, the MP3 player, Wi-Fi setup, NTP, weather, the nightly music sync (server side
   built at this point).
9. **E-reader.**

---

## 27. Open questions and known issues
Ask Ber about these when the build reaches them. Suggested defaults are given in the sections above.
1. Where the **music player** lives, and its control scheme (§20.3).
2. Where the **Bestiary** lives (§19.1).
3. Egg vs baby art for days 1–10 (§5.3).
4. Whether legendary and meme species are in the pool (§7.2).
5. The final layer order and **overlay art approach** for many species (§5.3, §11.3). Fix the sunglasses-under-eyes issue.
6. Clothing anchoring on different animal body shapes (§18.2).
7. Charging detection method (§2.4).
8. Whether a newly active need should wake the screen (§6.3).
9. Smoothing of the learned wake/sleep times (§6.2).
10. Undo for accidental logs, and logging habits for past days (§9.7).
11. How to finish a stopwatch session (long click?) and the timer range (§14.7).
12. Where the steps display goes (§9.6). HUD extras: battery, Wi-Fi, music (§5.2).
13. Wi-Fi provisioning method (§20.1); weather location, display and cadence (§20.2).
14. Train Turn round timer, Flip the Frog redirect rules, and Flip the Frog hazards (§17.3).
15. ~~Leaderboard length; re-roll reset~~ (decision 26).
16. A room-management (decor placement) screen (§18.4); fixed art per room vs decor on Home only.
17. ~~Extra coin sources beyond games~~ (decision 25).
18. The range of dates for retroactive cycle entries; cycle predictions/stats (§13).
19. E-reader details (§21).
20. Game balance (decision 7): tune after the structure exists.

*End of spec.*
