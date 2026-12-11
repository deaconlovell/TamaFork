# TamaFork — notes for Claude Code

> **Read `docs/SPEC.md` before building anything.** It is the complete, authoritative software spec
> (rooms, habits, screens, games, items, data model, storage, build phases). Where SPEC.md and anything
> else disagree, SPEC.md wins, except that this file wins on hardware pins and tooling (it tracks the real board).
> `docs/original/` holds the six original design docs for background only;
> `docs/design-decisions-log.md` records why things changed. Items marked [TBD] in the spec: ask Ber.

Ber's habit-tracking virtual pet ("Ber's ESP32 Tama"), forked from Tamanimals (botero50/TamaAnimal, MIT).
Keep `LICENSE` and `CREDITS.md` intact and add new credits below the existing ones.

## What we are building
A pocket virtual pet whose needs come **only from Ber's real habits** (water, coffee, teeth, shower,
focus, tidy, entertainment, optional steps; every habit can be turned off). It has no hunger or
sickness of its own: its look reflects only the mood Ber logged and any habits not yet met.
A random creature (real or fantasy, preferring one not raised before) hatches and lives a
**rolling 30-day cycle**: baby on days 1–10, little guy on 11–20, adult on 21–30. Days roll over at **4:00 am**.
Then it is scored, gets overlays, and moves out into an on-device **Bestiary** (every past pet, with its full stats).
Also planned: rooms and a floor plan, mood and cycle logging, coins, a carnival with games, a market and wardrobe,
an MP3 player synced nightly from a home server, Wi-Fi time and weather, and an e-reader.

Upstream Tamanimals targets a round 466×466 touch AMOLED. **We do not convert its UI.** We write a new
main sketch for our board and bring in upstream modules one at a time (pet logic, save, steps, SD
sprite loader with mood faces, gbsynth, the emulator and test harness). Battles and rangers are dropped.

## Hardware: Waveshare ESP32-S3-LCD-2 (non-touch, no camera fitted)
- ESP32-S3R8, 8 MB PSRAM, 16 MB flash. Arduino core esp32 ≥ 3.0, Arduino_GFX.
- LCD: ST7789T3, 240×320, **portrait**. SPI: MOSI 38, SCLK 39, MISO 40, CS 45, DC 42, RST -1, backlight 1 (PWM).
- microSD: **SPI on the same bus as the LCD**, CS 41, `SD.h`, FAT32. The LCD and SD must take turns on the bus.
- I2C: SDA 48, SCL 47. QMI8658 IMU (SensorLib) + **DS3231 RTC add-on (0x68)**. The board has no RTC of its own.
- Battery: ADC on GPIO 5, voltage = raw × 3.3/4096 × 3. Onboard charger, no PMU.
- Audio: PCM5102 I2S DAC (headphones). Tie its SCK pin to GND; XSMT high.

### Our wiring (the spec's §2.3 table is older: the encoder moved off 16/17)
| Part | GPIO |
|---|---|
| EC11 encoder A / B / push | 4 / 2 / 18 (to GND, internal pull-ups) |
| Button A — back (left seed) | 14 |
| Button B — shortcut (right seed) | 21 |
| PCM5102 BCK / LCK / DIN | 13 / 11 / 12 |
| DS3231 SDA / SCL / VCC | 48 / 47 / 3V3 |
| Free | 6, 7, 8, 9, 10, 15, 16, 17 (17 seemed stuck to GND — avoid) |
Avoid strapping pins 0, 3, 45, 46, the USB pins 19/20, and 33–37 (PSRAM).

## Controls
Rotate = move/adjust. Click = select. Long click (hold ≥ 600 ms, no turning): the jukebox's record ⇄ cards. Naming: B confirms.
Hold click + rotate 4 clicks = zoom (floor plan ⇄ home ⇄ mood/cycle forms; disabled in games and text entry).
A = back. B = shortcut, decided per room/function. Both act on the press, except in the jukebox (decision 103),
where A is sent on release (hold A + rotate = jump a letter) and B on release (held = its menu).
Any input wakes the device and returns to Home, except with music on (it plays only in the jukebox, and stops on leaving).

## Way of working
- Build and test in the desktop emulator first: the keyboard stands in for the encoder and buttons.
- Our sketch is `firmware/tama/` (app code is plain C++ behind `hal.h`; only `hw_esp32.cpp` and `tama.ino` touch the board).
  Its emulator and headless tests are `tools/emu/tama/` (upstream's `tools/emu/` build is POSIX-only and targets their round
  screen). Add tests to `tools/emu/tama/tests/` for each new module.
  On Windows, run from MSYS2 UCRT64 (`C:\msys64`): `bash tools/emu/tama/build.sh` (window) or `build.sh test` (headless).
- Then compile and flash with arduino-cli on Windows and read the serial monitor. FQBN:
  `esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,CDCOnBoot=cdc,PartitionScheme=custom` (the partition table is
  `firmware/tama/partitions.csv`: two 6.25 MB program slots and 3.4 MB of flash files).
- Sprites: HD Fauna Pals packs (112 px, personal non-commercial licence) live on the SD card as `/animals/{c,j,p}NNN.bin`;
  `tools/sd/sd_upload.py --port COM3` copies them over USB (resumes), `--out DIR` fills the emulator's `sdcard/`.
- Ber often works remotely, away from the board. To see its real screen: `python3 tools/remote/screen.py --port COM3 [cw click ...]`
  (from MSYS2) saves a PNG, optionally after pretend button presses. Firmware has sleep off for development (`TAMA_NO_SLEEP` in app.h).
- Ber is new to this: explain wiring and flashing steps plainly, and keep changes small and testable.

## Build order (details in docs/SPEC.md §26)
1. Hardware bring-up ✓ → 2. Core ✓ → 3. Pet on screen ✓ (catch-up: hatch, naming, evolution, moods, HUD) →
4. Habits and rooms ✓ (art pass ✓) → 5. Daily check-in and cycle dashboard ✓ (first version, spec §12–13) → 6. coins, carnival, market, wardrobe →
7. end of cycle and Bestiary → 8. MP3, Wi-Fi and weather, then server sync → 9. e-reader.
