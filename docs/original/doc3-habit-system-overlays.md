# Habit Tamagotchi — Document 3: Habit System, Creature Needs, and Overlays

## Overview

This document defines every trackable habit in detail, the need reminder system and bubble priority logic, the monthly scoring algorithm, the overlay selection and rendering system, the evolution stage transitions, and the mood system. This document is the authoritative reference for all creature state logic and end-of-month calculations.

---

## 1. Habit Definitions

There are eight trackable habits. Six are standard (always active), two are optional and toggled in settings. Each habit has its own need timer type: either **within-day scheduling** (evenly spaced across waking hours) or **elapsed-time** (fires after a fixed number of hours regardless of day boundary).

---

### 1.1 Water (HABIT_WATER)
| Property | Value |
|---|---|
| Default daily goal | 9 drinks |
| Timer type | Within-day scheduling |
| Need icon | 💧 drop |
| Positive overlay name | Hydration Glow |
| Negative overlay name | Dehydration Pallor |
| Overlay region | Full body / skin tone |

**Need logic:** Reminder slots spaced evenly across waking hours. Slot interval = waking duration in minutes ÷ daily goal. If logged count is ahead of expected count at current time, upcoming slots are skipped automatically. See Document 1, Section 5.1 for full algorithm.

---

### 1.2 Coffee (HABIT_COFFEE)
| Property | Value |
|---|---|
| Default daily goal | 3 drinks |
| Timer type | Within-day scheduling |
| Need icon | ☕ cup |
| Positive overlay name | Energized Aura |
| Negative overlay name | Drowsy Droop |
| Overlay region | Eyes / head area |

**Need logic:** Same within-day scheduling algorithm as water. Three slots spaced across waking hours. Coffee is a goal-based habit — the creature encourages the user to hit their target, not exceed it. No penalty mechanic for over-consumption in v1.

---

### 1.3 Teeth (HABIT_TEETH)
| Property | Value |
|---|---|
| Default daily goal | 2 brushes |
| Timer type | Within-day scheduling |
| Need icon | 🦷 tooth |
| Need visual | Stink lines rendered from creature's mouth area on home screen |
| Positive overlay name | Dental Shine |
| Negative overlay name | Stink Lines |
| Overlay region | Mouth / lower face |

**Need logic:** Two slots spaced across waking hours — effectively one in the morning and one in the evening. When the teeth need is active, the home screen renders a small stink line graphic emanating from the creature's mouth in addition to the standard need bubble.

---

### 1.4 Shower (HABIT_SHOWER)
| Property | Value |
|---|---|
| Default daily goal | 1 shower |
| Timer type | Elapsed-time (not within-day) |
| Elapsed threshold | 36 hours since last shower log |
| Need icon | 🚿 shower |
| Need visual | Dirty/grime filter overlay on entire home screen content area |
| Positive overlay name | Fresh Sparkle |
| Negative overlay name | Grime Layer |
| Overlay region | Full body surface |

**Need logic:** Unlike other habits, shower uses an elapsed-time check rather than the within-day scheduler. At any point during the day, if `(currentTimestamp - lastShowerTimestamp) > 129600` (36 hours in seconds), the shower need becomes active. When active: the standard need bubble appears AND a semi-transparent dirty screen overlay filter is applied to the entire home screen content area (beneath the HUD). Both clear immediately when the user logs a shower via the Bathroom screen.

**Monthly scoring:** Scored differently from within-day habits. Expected shower count = `daysInMonth × (wakingHoursPerDay / 36)`. Actual count = sum of all shower logs across the month. Score = actual ÷ expected × 100%.

---

### 1.5 Steps / Pedometer (HABIT_STEPS) — Optional
| Property | Value |
|---|---|
| Default daily goal | 8,000 steps |
| Timer type | Passive / no reminder bubble |
| Toggle | Enabled/disabled in Settings |
| Need icon | None (passive tracker only) |
| Positive overlay name | Athletic Build |
| Negative overlay name | Sluggish Slump |
| Overlay region | Arms / legs / body shape |

**Need logic:** Steps are counted passively by the QMI8658 IMU accelerometer using a step-detection algorithm running in the background. No need bubble is generated. A subtle indicator in the HUD or home screen (TBD in a later UI pass) may show daily step progress. Steps are logged automatically to `monthlyLog` at midnight rollover.

**Note:** If pedometer is disabled in settings, HABIT_STEPS is excluded from overlay scoring entirely.

---

### 1.6 Focus (HABIT_FOCUS)
| Property | Value |
|---|---|
| Default daily goal | 30 minutes |
| Timer type | Once-per-day reminder (if 0 minutes logged by midpoint of waking hours) |
| Need icon | 📚 books |
| Positive overlay name | Scholar Halo |
| Negative overlay name | Fog of Distraction |
| Overlay region | Above head / halo area |

**Need logic:** A single reminder fires at the midpoint of waking hours if today's focus time is still 0 minutes. Only one reminder per day. Once any focus session is logged (any duration), the need is satisfied for the day regardless of whether the goal was reached. Monthly scoring uses actual minutes logged.

**Monthly scoring:** Score = total minutes logged across month ÷ (dailyGoal × daysInMonth) × 100%.

---

### 1.7 Tidy (HABIT_TIDY)
| Property | Value |
|---|---|
| Timer type | Elapsed-time |
| Elapsed threshold | 72 hours (3 days) since last tidy action |
| Need icon | 🧹 broom |
| Need visual | Messy overlay on home screen AND floor plan living room cell |
| Positive overlay name | Neat Aura |
| Negative overlay name | Clutter Cloud |
| Overlay region | Around feet / floor level |

**Need logic:** Elapsed-time check identical in structure to shower. If `(currentTimestamp - lastTidyTimestamp) > 259200` (72 hours), tidy need becomes active. When active: messy overlay on home screen content area AND small mess indicator on living room cell in floor plan. Cleared by completing tidy action in living room screen.

**Monthly scoring:** Expected tidy count = `floor(daysInMonth / 3)`. Actual count = number of tidy actions logged. Score = actual ÷ expected × 100%, capped at 100%.

---

### 1.8 Entertainment (HABIT_ENTERTAIN)
| Property | Value |
|---|---|
| Timer type | Semi-random, 1–2 times per waking day |
| Need icon | 🎮 controller |
| Positive overlay | None — entertainment does not generate a final overlay |
| Negative overlay | None |

**Need logic:** Once or twice per waking day (randomized, not at fixed times), the `isBored` flag on the Creature struct is set to true. This triggers the boredom need bubble on the home screen. The need is cleared by completing any game at the carnival. Entertainment performance is not scored for the monthly overlay system — it is a day-to-day creature happiness mechanic only.

---

## 2. Need Bubble Priority System

When multiple needs are active simultaneously, only one bubble is shown on the home screen at a time. The center HUD zone shows the same top-priority need icon.

**Priority order (highest → lowest):**

| Priority | Habit | Rationale |
|---|---|---|
| 1 | Teeth | Hygiene-critical, infrequent goal (2/day) |
| 2 | Shower | Hygiene-critical, elapsed-time based |
| 3 | Water | Frequent and health-critical |
| 4 | Coffee | Goal-based, lower urgency |
| 5 | Focus | Once-per-day nudge |
| 6 | Tidy | Environmental, lower urgency |
| 7 | Entertainment | Fun, not critical |

**Steps has no bubble** — passive tracking only.

**Bubble dismissal sequence:**
1. User satisfies top-priority need via appropriate room
2. Need bubble disappears
3. Happy animation plays on creature (~1.5 seconds)
4. If another need is still active: next bubble appears after animation completes
5. If no further needs: creature returns to neutral idle animation

---

## 3. Monthly Scoring System

At the end of each month, a percentage score is calculated for each eligible habit. This score determines which habits earn positive or negative overlays on the final creature form.

### 3.1 Scoring formulas per habit

| Habit | Score formula |
|---|---|
| Water | `sum(monthlyLog) / (dailyGoal × daysInMonth) × 100` |
| Coffee | `sum(monthlyLog) / (dailyGoal × daysInMonth) × 100` |
| Teeth | `sum(monthlyLog) / (dailyGoal × daysInMonth) × 100` |
| Shower | `sum(monthlyLog) / expectedShowerCount × 100` |
| Steps | `sum(monthlyLog) / (dailyGoal × daysInMonth) × 100` |
| Focus | `totalMinutesLogged / (dailyGoal × daysInMonth) × 100` |
| Tidy | `tidyActionCount / floor(daysInMonth / 3) × 100` |

All scores are capped at 100% maximum. Steps is excluded entirely if pedometer is disabled in settings.

### 3.2 Overlay eligibility thresholds

| Zone | Threshold | Result |
|---|---|---|
| Positive | Score ≥ 80% | Habit is eligible for a positive overlay |
| Neutral | 40% < Score < 80% | No overlay applied for this habit |
| Negative | Score ≤ 40% | Habit is eligible for a negative overlay |

### 3.3 Overlay selection algorithm

```
// Run at end of month after all scores are calculated

eligiblePositive = all habits where score >= 80%, sorted descending by score
eligibleNegative = all habits where score <= 40%, sorted ascending by score

selectedPositive = first 2 items from eligiblePositive  (top 2 performers)
selectedNegative = first 2 items from eligibleNegative  (bottom 2 performers)

appliedOverlays = selectedPositive + selectedNegative
// Maximum 4 overlays total
```

**Edge cases:**
- If fewer than 2 habits qualify for positive overlays, only 1 or 0 positive overlays are applied. No filler.
- If fewer than 2 habits qualify for negative overlays, only 1 or 0 negative overlays are applied. No filler.
- It is possible to have 2 positive + 0 negative, 0 positive + 2 negative, or any combination up to 2+2.
- If a habit scores exactly 80% or exactly 40%, it qualifies for positive or negative respectively (thresholds are inclusive).

### 3.4 Mood overlay (separate system)

The creature's eye and eyebrow sprites for the final adult form are determined independently from the habit overlay system. At end of month:

```
moodCounts = tally of all MoodEntry records grouped by MoodID
dominantMood = MoodID with highest total count across the month
// In case of tie: use the mood that appeared most recently

Apply eye/eyebrow sprite set corresponding to dominantMood
```

The mood sprite set is always applied to the adult form regardless of habit scores. It is not subject to the 80%/40% threshold — it is always present.

---

## 4. Overlay Catalog

Each habit has one positive overlay sprite and one negative overlay sprite. All overlays are designed to affect different regions of the creature body so they can stack visually without conflicting. Overlay sprites are stored on the SD card and loaded at end-of-month sequence time.

| Habit | Positive overlay | Region | Negative overlay | Region |
|---|---|---|---|---|
| Water | Hydration Glow — dewy shimmer on skin | Full body | Dehydration Pallor — desaturated, cracked texture | Full body |
| Coffee | Energized Aura — small spark/energy lines | Shoulders/head | Drowsy Droop — heavy eyelid droop graphic | Eyes |
| Teeth | Dental Shine — sparkle from mouth area | Lower face/mouth | Stink Lines — wavy stink lines from mouth | Lower face/mouth |
| Shower | Fresh Sparkle — clean sparkle effects | Full body | Grime Layer — dirt/grime texture | Full body |
| Steps | Athletic Build — defined muscle lines on arms/legs | Arms and legs | Sluggish Slump — softened/rounded body shape | Full body silhouette |
| Focus | Scholar Halo — small glowing halo above head | Above head | Fog of Distraction — wispy thought cloud with nothing in it | Above head |
| Tidy | Neat Aura — small organized sparkle at feet | Floor/feet level | Clutter Cloud — dust motes floating around creature | Surrounding air |

**Sprite sheet structure (per habit):**
Each habit requires two overlay sprites sized to match the adult creature base sprite dimensions. Overlays use transparency (alpha channel) so only the relevant region is painted. Stored as: `/sprites/overlays/[habitname]_positive.bmp` and `/sprites/overlays/[habitname]_negative.bmp`.

### 4.1 Overlay rendering order (bottom to top)

```
Layer 0: Room background / wallpaper
Layer 1: Base creature sprite (adult form)
Layer 2: Clothing items from market (lower body)
Layer 3: Clothing items from market (upper body)
Layer 4: Body-region overlays (Grime, Pallor, Athletic Build, Energized Aura)
Layer 5: Head/face overlays (Dental Shine, Stink Lines, Drowsy Droop, Halo, Fog)
Layer 6: Eye/eyebrow mood sprite
Layer 7: Particle/aura effects (Fresh Sparkle, Hydration Glow, Neat Aura, Clutter Cloud)
Layer 8: Handheld accessory items from market
Layer 9: HUD
```

**Note:** During the month (days 21–31, STAGE_ADULT), market accessories and clothing are rendered in real time on the home screen using the same layer order above. Habit overlays are NOT rendered during the month — they only appear at end-of-month sequence and persist on the farm app creature record.

---

## 5. Evolution System

### 5.1 Stage definitions

| Stage | Days | Visual description | Walk cycle | Accessories visible |
|---|---|---|---|---|
| STAGE_EGG | 1–10 | Small blob or egg shape, simple round form, minimal detail | None — static on floor | No |
| STAGE_JUVENILE | 11–20 | Generic humanoid shape, recognizable limbs, simple face region for eye sprites | Yes | No |
| STAGE_ADULT | 21–31 | Full creature form (same base as juvenile but more defined), all market items visible, full animation set | Yes | Yes |

### 5.2 Stage transitions

**Egg → Juvenile (Day 10 midnight rollover):**
- Triggered at midnight when `dayOfMonth` increments from 10 to 11
- On next screen-on event after midnight: brief evolution animation plays
  - Egg/blob shakes for ~1 second
  - Flash of white light
  - Juvenile sprite appears
  - Text overlay: "[NAME] is growing up!"
  - Animation duration: ~3 seconds total
- Walk cycle activates from this point forward

**Juvenile → Adult (Day 20 midnight rollover):**
- Same trigger: midnight when `dayOfMonth` increments from 20 to 21
- Evolution animation plays on next screen-on event
  - Juvenile sprite glows and pulses ~1 second
  - Flash of white light
  - Adult base sprite appears
  - Text overlay: "[NAME] is almost fully grown!"
  - Animation duration: ~3 seconds
- Market accessories become visible from this point

**Mid-month start handling (from Document 1, summarized):**
- Day 1–10 start: normal, begins as STAGE_EGG
- Day 11–20 start: begins as STAGE_EGG, auto-evolves to STAGE_JUVENILE after first bedroom sleep
- Day 21–31 start: waits for next calendar month, new creature starts normally on day 1

### 5.3 Evolution and scoring independence

Stage transitions are purely calendar-based and are NOT influenced by habit scores. A fully neglected creature still evolves on day 11 and day 21. Habit performance only affects the visual overlays applied at the end of month — never the timing of evolution.

---

## 6. Mood System

### 6.1 Mood logging

Users log moods via the Zoomed In interface (see Document 2, Section 4.13). Multiple moods can be logged per day at any time. Each entry stores the MoodID, day of month, and time of day.

**The 12 moods:**

| MoodID | Label | Suggested icon |
|---|---|---|
| MOOD_HAPPY | Happy | 😊 |
| MOOD_SAD | Sad | 😢 |
| MOOD_ANGRY | Angry | 😠 |
| MOOD_ANXIOUS | Anxious | 😰 |
| MOOD_CALM | Calm | 😌 |
| MOOD_EXCITED | Excited | 🤩 |
| MOOD_TIRED | Tired | 😴 |
| MOOD_BORED | Bored | 😑 |
| MOOD_GRATEFUL | Grateful | 🙏 |
| MOOD_STRESSED | Stressed | 😤 |
| MOOD_LOVED | Loved | 🥰 |
| MOOD_MEH | Meh | 😶 |

### 6.2 Current mood display

The most recently logged mood determines the creature's current eye/eyebrow sprite during the active month. This updates in real time on the home screen whenever a new mood is logged. Each of the 12 moods corresponds to a unique eye/eyebrow sprite set stored on the SD card at `/sprites/creature/eyes_[moodname].bmp`.

### 6.3 Dominant mood calculation (end of month)

```
// Count all MoodEntry records for the month
moodTotals = { MOOD_HAPPY: 0, MOOD_SAD: 0, ... } for all 12 moods
for each entry in moodLog:
  moodTotals[entry.moodId]++

dominantMood = MoodID with highest count
// Tiebreaker: most recently logged mood among tied leaders

// Apply corresponding eye/eyebrow sprite to final adult form
// This sprite is stored permanently in the MonthlyRecord
```

### 6.4 Mood and the farm app

The dominant mood is stored in the MonthlyRecord JSON and used by the phone app to display the correct eye expression on the creature in the farm view. It is a permanent record — it does not change after the creature moves to the farm.

---

## 7. End-of-Month Calculation Sequence

This section defines the full calculation order at end of month. All calculations happen at midnight on the last day of the calendar month before the transition sequence begins.

```
Step 1: Finalize today's data
  - Copy all todayCount values to monthlyLog[dayOfMonth - 1]
  - Append final mood entries to moodLog

Step 2: Calculate habit scores
  - For each eligible habit: compute monthly score percentage
  - Store scores in MonthlyRecord

Step 3: Select overlays
  - Run overlay selection algorithm (Section 3.3)
  - Store selected overlay IDs in MonthlyRecord.creature.appliedOverlays

Step 4: Calculate dominant mood
  - Tally all MoodEntry records
  - Store dominantMood in MonthlyRecord

Step 5: Assemble MonthlyRecord JSON
  - Include all habit logs, mood logs, cycle logs, scores,
    overlays, highscores, equipped items, wallet snapshot

Step 6: Write MonthlyRecord to SD card
  - Path: /logs/[YYYY-MM]/monthly_record.json

Step 7: Flag record as ready for BLE sync
  - Set pendingSync = true in NVS

Step 8: Trigger end-of-month animation sequence (Document 2 reference)
  - Play transition, walk-off animation, archive creature

Step 9: Reset for new month
  - Clear all monthlyLog arrays
  - Reset all todayCount values
  - Reset dayOfMonth = 1
  - Reset stage = STAGE_EGG
  - Clear moodLog for current month
  - Clear cycleLog for current month
  - Retain: wallet/coins, highscores, all previous monthly records on SD card
  - Trigger new creature onboarding (name only)
```

---

## 8. Sprite Asset Reference

All sprite assets are stored on the SD card. This section serves as a reference for artists and developers building the sprite pipeline.

### Required sprite sets

**Creature base sprites:**
```
/sprites/creature/stage1_idle.bmp          — blob/egg, static
/sprites/creature/stage2_walk_[0-3].bmp   — juvenile walk cycle frames
/sprites/creature/stage3_walk_[0-3].bmp   — adult walk cycle frames
/sprites/creature/stage3_happy_[0-2].bmp  — adult happy animation frames
/sprites/creature/stage3_evolve_[0-4].bmp — evolution transition frames
```

**Eye/eyebrow sprites (one per mood, applied to stage 2 and stage 3):**
```
/sprites/creature/eyes_happy.bmp
/sprites/creature/eyes_sad.bmp
/sprites/creature/eyes_angry.bmp
/sprites/creature/eyes_anxious.bmp
/sprites/creature/eyes_calm.bmp
/sprites/creature/eyes_excited.bmp
/sprites/creature/eyes_tired.bmp
/sprites/creature/eyes_bored.bmp
/sprites/creature/eyes_grateful.bmp
/sprites/creature/eyes_stressed.bmp
/sprites/creature/eyes_loved.bmp
/sprites/creature/eyes_meh.bmp
```

**Habit overlays (positive and negative per habit):**
```
/sprites/overlays/water_positive.bmp
/sprites/overlays/water_negative.bmp
/sprites/overlays/coffee_positive.bmp
/sprites/overlays/coffee_negative.bmp
/sprites/overlays/teeth_positive.bmp
/sprites/overlays/teeth_negative.bmp
/sprites/overlays/shower_positive.bmp
/sprites/overlays/shower_negative.bmp
/sprites/overlays/steps_positive.bmp
/sprites/overlays/steps_negative.bmp
/sprites/overlays/focus_positive.bmp
/sprites/overlays/focus_negative.bmp
/sprites/overlays/tidy_positive.bmp
/sprites/overlays/tidy_negative.bmp
```

**Screen effect overlays:**
```
/sprites/effects/dirty_screen.bmp     — shower need active (home screen filter)
/sprites/effects/messy_room.bmp       — tidy need active (home screen filter)
/sprites/effects/stink_lines.bmp      — teeth need active (mouth area graphic)
```

**Need bubble sprites (one per habit):**
```
/sprites/bubbles/bubble_water.bmp
/sprites/bubbles/bubble_coffee.bmp
/sprites/bubbles/bubble_teeth.bmp
/sprites/bubbles/bubble_shower.bmp
/sprites/bubbles/bubble_focus.bmp
/sprites/bubbles/bubble_tidy.bmp
/sprites/bubbles/bubble_entertain.bmp
```

---

## 9. Document Map

| Document | Topic | Status |
|---|---|---|
| Doc 1 | Core Device Architecture | Complete |
| Doc 2 | UI, Navigation, and Input Mapping | Complete |
| **Doc 3** | **Habit System, Creature Needs, and Overlays** | **This document** |
| Doc 4 | Games, Currency, and Carnival | Pending |
| Doc 5 | Market, Cosmetics, and Item System | Pending |
| Doc 6 | Phone App (React Native) and Sync | Pending |
