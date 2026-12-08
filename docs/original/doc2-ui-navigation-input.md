# Habit Tamagotchi — Document 2: UI, Navigation, and Input Mapping

## Overview

This document defines every screen on the device, how they connect to each other, and exactly what every input does at every point in the interface. It is the authoritative reference for all UI and navigation logic. All rendering targets a 240×320 pixel IPS display. Content area below the persistent HUD is 240×300 pixels.

---

## 1. Input System

The device has four physical inputs. Their global roles are defined here. Per-screen overrides are noted in each screen's section.

| Input | Action | Global Behavior |
|---|---|---|
| Encoder — Rotate CW | Navigate / increment | Moves selection forward (right, down, or clockwise depending on context) |
| Encoder — Rotate CCW | Navigate / decrement | Moves selection backward (left, up, or counter-clockwise) |
| Encoder — Click | Confirm / select | Confirms highlighted selection or triggers primary action |
| Encoder — Hold + Rotate CW | Zoom in | Transitions from current zoom level toward Zoomed In |
| Encoder — Hold + Rotate CCW | Zoom out | Transitions from current zoom level toward Zoomed Out |
| Button A | Back / cancel | Returns to previous screen or cancels current action |
| Button B | Configurable shortcut | Default: return to Home screen from anywhere. User-assignable in settings to any room, carnival, or market. |

**Zoom level order (hold + rotate):**
```
Zoomed Out (Floor Plan) ←——→ Normal (Home) ←——→ Zoomed In (Mood/Cycle)
```
Holding encoder and rotating clockwise from Normal goes to Zoomed In. Rotating counter-clockwise goes to Zoomed Out. Attempting to zoom past either end does nothing.

**Wake behavior:** Any input wakes the device from light sleep. On wake, the display always returns to the Home screen regardless of what was showing before sleep.

---

## 2. Persistent HUD

A fixed bar occupies the top 20 pixels of every screen except full-screen game sessions and the end-of-month transition sequence.

**Layout:**

```
┌─────────────────────────────────────────┐  ← y=0
│  🪙 1,240        [need icon]   10:42 6/3 │  ← y=0 to y=20
└─────────────────────────────────────────┘
│                                         │
│         CONTENT AREA (240×300)          │
│                                         │
└─────────────────────────────────────────┘  ← y=320
```

**HUD zones:**

| Zone | Position | Default content | When need is active |
|---|---|---|---|
| Left | x=0–80 | 🪙 coin count | 🪙 coin count (unchanged) |
| Center | x=80–160 | Empty | Top need icon + single-word label |
| Right | x=160–240 | HH:MM MM/DD | Hidden (replaced by center need display) |

**HUD behavior rules:**
- Coin count always visible, updates immediately after any transaction
- When one or more needs are active, the center zone shows the single highest-priority need icon and label. Time and date are hidden to make room.
- When no needs are active, center zone is empty and time/date display in the right zone
- HUD is always rendered on top of all other content
- HUD is hidden during: full-screen game sessions, end-of-month transition sequence, onboarding flow

---

## 3. Zoom Level System

There are three zoom levels. The device always boots to Normal.

| Level | Name | Entry gesture | Content |
|---|---|---|---|
| Zoomed Out | Floor Plan | Hold encoder + rotate CCW from Normal | House floor plan, room selection |
| Normal | Home | Default / hold encoder + rotate from either side | Creature, need bubbles, home interior |
| Zoomed In | Inner View | Hold encoder + rotate CW from Normal | Mood form, cycle tracking form |

**Transition animation:** All zoom transitions use a smooth scale animation — zooming out shrinks the current view and expands to reveal the floor plan; zooming in magnifies into the creature with a particle/atom visual motif appearing as the view settles. Duration: approximately 400ms.

---

## 4. Screen Inventory and Specifications

---

### 4.1 HOME SCREEN
**Zoom level:** Normal  
**Entry:** Default on wake / Button B (default assignment) / zoom gesture from either side

**Layout:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│                                         │
│         [ Need bubble: 💧 Water ]        │
│              ┌───────┐                  │
│              │ SPRITE│                  │
│              │       │                  │
│              └───────┘                  │
│                                         │
│  [ room background / wallpaper ]        │
│                                         │
└─────────────────────────────────────────┘
```

**Creature display rules:**
- Days 1–10 (STAGE_EGG): Blob/egg sprite, static on floor, no walk cycle
- Days 11–20 (STAGE_JUVENILE): Humanoid sprite, walk cycle active, no accessories
- Days 21–31 (STAGE_ADULT): Full sprite, walk cycle active, all equipped items and accessories rendered as layers above base sprite
- Room background reflects current wallpaper setting
- If living room tidy timer has elapsed 3+ days: a dirt/grime overlay filter renders over the entire content area (not the HUD). This persists until user tidies via living room screen.

**Need bubble behavior:**
- A single need bubble renders above the creature at any given time
- If multiple needs are active, only the highest-priority need bubble shows
- Priority order (highest to lowest): Teeth → Shower → Water → Coffee → Entertainment → Focus
- When the user satisfies the displayed need (by logging it via the appropriate room), the bubble disappears and a brief happy animation plays (approximately 1.5 seconds: creature jumps or does a small celebration sprite sequence)
- After the happy animation completes, if another need is still active, the next bubble appears
- Need bubbles use icon-in-speech-bubble style graphics (one icon per habit type)

**Input behavior on Home screen:**
| Input | Action |
|---|---|
| Encoder rotate | No action |
| Encoder click | No action |
| Hold + rotate CW | Transition to Zoomed In |
| Hold + rotate CCW | Transition to Zoomed Out / Floor Plan |
| Button A | No action (already at root) |
| Button B | No action (already at home) |

---

### 4.2 FLOOR PLAN SCREEN
**Zoom level:** Zoomed Out  
**Entry:** Hold encoder + rotate CCW from Home

**Layout:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├───────────────┬─────────────────────────┤
│   Bedroom     │       Bathroom          │
│               │                         │
├───────────────┼─────────────────────────┤
│   Kitchen     │        Attic            │
│               │                         │
├───────────────┼─────────────────────────┤
│  Living Room  │       Library           │
│               │                         │
├───────────────┴─────────────────────────┤
│              Front Door                 │
└─────────────────────────────────────────┘
```

**Room selection:**
- One room is always highlighted with a yellow stroke/border around its cell
- Default highlighted room on entry: whichever room was last visited, or Bedroom if no history
- Encoder CW: moves highlight to next room clockwise
- Encoder CCW: moves highlight to previous room (counter-clockwise)

**Clockwise order:**
Bedroom → Bathroom → Attic → Library → Front Door → Living Room → Kitchen → Bedroom

**Visual states per room:**
- Normal: room label + simple icon, black/neutral border
- Highlighted: yellow stroke border, room label bold
- Living Room (messy state): small dirt icon overlay in room cell if tidy timer expired
- Bathroom: small indicator icons if teeth or shower need is active

**Input behavior:**
| Input | Action |
|---|---|
| Encoder rotate CW/CCW | Move room selection clockwise / counter-clockwise |
| Encoder click | Enter highlighted room (zoom-in fade transition, ~300ms) |
| Hold + rotate CW | Transition back to Normal / Home |
| Hold + rotate CCW | No action (already at outermost zoom) |
| Button A | Return to Home screen |
| Button B | Configurable (default: Home) |

---

### 4.3 BEDROOM SCREEN
**Entry:** Select Bedroom from Floor Plan

**Layout:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│                                         │
│         [ Bedroom background ]          │
│                                         │
│      ┌─────────────────────────┐        │
│      │   Put creature to sleep │        │
│      └─────────────────────────┘        │
│                                         │
│      Sleep duration:  [ 8h 00m ]        │
│      ▲ rotate encoder to adjust         │
│                                         │
└─────────────────────────────────────────┘
```

**Behavior:**
- On entry, sleep duration defaults to last used duration (or 8 hours on first use)
- Encoder rotate: adjusts sleep duration in 15-minute increments. Range: 15 minutes to 12 hours.
- Encoder click: confirms duration and initiates sleep sequence
  - Brief animation: creature walks to bed and lies down (~1 second)
  - Screen fades to black
  - Device enters deep sleep mode
  - RTC alarm set for selected duration
  - On wake: device records new wakeTime, returns to Home screen

**Input behavior:**
| Input | Action |
|---|---|
| Encoder rotate | Adjust sleep duration ±15 min |
| Encoder click | Confirm and initiate sleep |
| Button A | Return to Floor Plan |
| Button B | Configurable (default: Home) |

---

### 4.4 BATHROOM SCREEN
**Entry:** Select Bathroom from Floor Plan

**Layout:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│                                         │
│         [ Bathroom background ]         │
│                                         │
│         ┌──────────────────┐            │
│   ▶     │      Bathe       │            │
│         └──────────────────┘            │
│         ┌──────────────────┐            │
│         │   Brush Teeth    │            │
│         └──────────────────┘            │
│                                         │
└─────────────────────────────────────────┘
```

**Behavior:**
- Encoder rotate: moves highlight arrow between the two options
- Encoder click on Bathe: logs shower action, resets shower need timer, plays brief "squeaky clean" animation, returns to Floor Plan
- Encoder click on Brush Teeth: logs teeth brush action, resets teeth need timer, plays brief animation, returns to Floor Plan
- Both actions dismiss corresponding need bubble on Home screen

**Input behavior:**
| Input | Action |
|---|---|
| Encoder rotate | Toggle between Bathe / Brush Teeth |
| Encoder click | Confirm selected action and log it |
| Button A | Return to Floor Plan |
| Button B | Configurable (default: Home) |

---

### 4.5 KITCHEN SCREEN
**Entry:** Select Kitchen from Floor Plan

**Layout:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│                                         │
│         [ Kitchen background ]          │
│                                         │
│    ▶  💧 Water          Today: 4 / 9    │
│       ☕ Coffee          Today: 1 / 3   │
│       🍽  Food           Today: 2 / 3   │
│                                         │
│    [ Encoder click to log +1 ]          │
│                                         │
└─────────────────────────────────────────┘
```

**Behavior:**
- Encoder rotate: moves highlight arrow between Water, Coffee, Food
- Each item shows today's logged count vs daily goal inline
- Encoder click: logs +1 of the highlighted item immediately
  - Count on screen updates instantly
  - If logging this item satisfies its daily goal: brief flash/celebration effect on that row
  - If this item had an active need bubble on the Home screen: bubble will dismiss on next Home screen render
- No confirmation step needed — logging is a single click action

**Input behavior:**
| Input | Action |
|---|---|
| Encoder rotate | Move selection between Water / Coffee / Food |
| Encoder click | Log +1 of selected item |
| Button A | Return to Floor Plan |
| Button B | Configurable (default: Home) |

---

### 4.6 LIVING ROOM SCREEN
**Entry:** Select Living Room from Floor Plan

**Layout:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│                                         │
│   [ Living room background ]            │
│   [ Messy overlay if timer expired ]    │
│                                         │
│      ┌─────────────────────────┐        │
│      │       Tidy Up! 🧹       │        │
│      └─────────────────────────┘        │
│                                         │
│   Last tidied: 2 days ago               │
│                                         │
└─────────────────────────────────────────┘
```

**Behavior:**
- Shows last tidied timestamp as a human-readable string ("Today", "Yesterday", "2 days ago", "3+ days ago")
- If 3+ days since last tidy: room background shows messy overlay, button text changes to "It's a mess in here! Tidy Up!"
- Encoder click: logs tidy action, resets tidy timer, plays cleaning animation (~1 second), messy overlay immediately clears, returns to Floor Plan

**Input behavior:**
| Input | Action |
|---|---|
| Encoder rotate | No action (single button screen) |
| Encoder click | Log tidy action |
| Button A | Return to Floor Plan |
| Button B | Configurable (default: Home) |

---

### 4.7 LIBRARY SCREEN
**Entry:** Select Library from Floor Plan

**Layout:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│                                         │
│       [ Library background ]            │
│                                         │
│  ┌─────────────────────────────────┐    │
│  │  MODE: STOPWATCH  [B: switch]   │    │
│  │                                 │    │
│  │          00 : 24 : 13           │    │
│  │                                 │    │
│  │     [ Click to Start/Pause ]    │    │
│  └─────────────────────────────────┘    │
│                                         │
│  Today's sessions: 45 min total         │
└─────────────────────────────────────────┘
```

**Behavior:**
- Two modes: Stopwatch (count up) and Timer (countdown)
- Button B toggles between Stopwatch and Timer modes (only when timer is not running)
- In Timer mode: encoder rotate adjusts target duration in 5-minute increments before starting
- Encoder click: Start / Pause / Resume toggle
- When timer is running: encoder rotate does nothing
- When session ends (timer reaches zero, or user stops stopwatch):
  - Session duration logged in minutes
  - "Session complete: XX minutes" confirmation shown for 2 seconds
  - Running total for today updates
  - Returns to Library screen in reset state
- Pressing Button A while timer is running: pauses timer, shows "Exit without saving?" prompt. Encoder click = exit without logging. Button A = resume timer.

**Input behavior:**
| Input | Action |
|---|---|
| Encoder rotate (stopped) | Adjust timer duration (Timer mode only) |
| Encoder rotate (running) | No action |
| Encoder click | Start / Pause / Resume |
| Button A | Back (with exit prompt if timer running) |
| Button B | Toggle Stopwatch / Timer mode (when stopped only) |

---

### 4.8 ATTIC / SETTINGS SCREEN
**Entry:** Select Attic from Floor Plan

**Layout — Settings Main Menu:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│  ⚙ Settings                             │
│  ─────────────────────────────────────  │
│  ▶ Creature Name          Gloop         │
│    Screen Brightness       75%          │
│    Screen Timeout          60s          │
│    Volume                   5           │
│    Habit Goals              →           │
│    Habit Reminders          →           │
│    Cycle Tracking          ON           │
│    Pedometer               OFF          │
│    Button B Shortcut       Home         │
│    Manual Sync              →           │
│    Reset to Defaults        →           │
└─────────────────────────────────────────┘
```

**Behavior:**
- Encoder rotate: scrolls through settings list, highlight arrow moves
- Encoder click: enters editor for selected setting
- Button A: return to Floor Plan from main menu; return to main menu from any sub-screen

**Settings editors:**

| Setting | Editor type | Encoder behavior |
|---|---|---|
| Creature Name | Character picker (A–Z, 0–9, space, max 8 chars) | Rotate = cycle characters; Click = confirm char; Button A = delete last char; long click = finalize |
| Screen Brightness | Slider 10–100% in steps of 10 | Rotate = adjust; Click = confirm |
| Screen Timeout | Options: 30s / 60s / 120s / Never | Rotate = cycle; Click = confirm |
| Volume | Slider 0–10 | Rotate = adjust; Click = confirm |
| Habit Goals | Sub-menu: list of all habits with current goal | Rotate = select habit; Click = enter number picker for that habit |
| Habit Reminders | Sub-menu: list of all habits with ON/OFF toggle | Rotate = select; Click = toggle |
| Cycle Tracking | Toggle ON/OFF | Click = toggle immediately |
| Pedometer | Toggle ON/OFF | Click = toggle immediately |
| Button B Shortcut | Options: Home / Kitchen / Bathroom / Library / Living Room / Bedroom / Attic / Carnival / Market | Rotate = cycle; Click = confirm |
| Manual Sync | Action screen: "Ready to sync. Open the farm app and tap sync." Progress indicator. | Click = initiate BLE sync |
| Reset to Defaults | Confirmation screen: "Are you sure? This won't reset creature data." Rotate = Yes/No; Click = confirm | — |

---

### 4.9 OUTDOOR AREA SCREEN
**Entry:** Select Front Door from Floor Plan

**Layout:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│                                         │
│   [ Outdoor background — path splits ]  │
│                                         │
│   ◀ 🎪               🛒 ▶              │
│   Carnival           Market             │
│                                         │
│   ▶ [highlighted option shows arrow]    │
│                                         │
└─────────────────────────────────────────┘
```

**Behavior:**
- Encoder rotate: toggles highlight between Carnival (left) and Market (right)
- Encoder click: enters highlighted destination
- Button A: return to Floor Plan

**Input behavior:**
| Input | Action |
|---|---|
| Encoder rotate | Toggle between Carnival / Market |
| Encoder click | Enter selected destination |
| Button A | Return to Floor Plan |
| Button B | Configurable (default: Home) |

---

### 4.10 CARNIVAL SCREEN — ROULETTE
**Entry:** Select Carnival from Outdoor Area

**Layout:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│                                         │
│       [ Carnival background ]           │
│                                         │
│         🎰  SPIN THE WHEEL              │
│                                         │
│    ╔═══════════════════════════╗        │
│    ║    🦕  DINO RUN           ║        │
│    ╚═══════════════════════════╝        │
│                                         │
│    [ Click to Play ]  [ B: Re-roll ]    │
│                                         │
└─────────────────────────────────────────┘
```

**Behavior:**
- On entry: roulette wheel spin animation plays automatically (~1.5 seconds), lands on a random game
- Game name and icon displayed in result panel
- Encoder click: start selected game
- Button B: re-roll (available one time only per visit; button disappears after use)
- After re-roll: new game selected via spin animation. Button B no longer shown.
- Button A: return to Outdoor Area (before starting game only)
- Once a game starts, Button A is context-specific per game (usually pause/exit)

---

### 4.11 GAME SCREENS

Each game runs full-screen (HUD hidden during active gameplay). The game renders within the full 240×320 canvas.

**Universal pre-game screen (shown before each game starts):**
```
┌─────────────────────────────────────────┐
│  [ Game name ]                          │
│  Personal Best: 840 pts (Gloop, Jan)    │
│                                         │
│  [ Brief 1-line control hint ]          │
│                                         │
│  [ Click to Start ]                     │
└─────────────────────────────────────────┘
```

**Universal post-game screen (shown after each game ends):**
```
┌─────────────────────────────────────────┐
│  [ Game name ]                          │
│                                         │
│  Your score:        1,240 pts           │
│  ⭐ NEW PERSONAL BEST! (if applicable)  │
│                                         │
│  ▶ Play Again                           │
│    Leaderboard                          │
│    Exit to Carnival                     │
└─────────────────────────────────────────┘
```
- Encoder rotate: move selection between three options
- Encoder click: confirm
- Coin reward displayed: "+ XX 🪙" with brief animation before options appear

**Leaderboard screen:**
```
┌─────────────────────────────────────────┐
│  🏆 DINO RUN — All Time Best            │
│  ─────────────────────────────────────  │
│  1.  1,420 pts — Gloop    (Jan 2025)    │
│  2.  1,240 pts — Sprout   (Mar 2025)    │
│  3.    980 pts — Gloop    (Feb 2025)    │
│  4.    840 pts — Blobby   (Dec 2024)    │
│  ...                                    │
│                                         │
│  [ Button A: Back ]                     │
└─────────────────────────────────────────┘
```
- Scores listed in descending order
- Each entry shows: rank, score, creature name, month/year
- Encoder rotate: scroll through list if more than screen allows
- Button A: return to post-game screen

**Input scheme per game:**

| Game | Primary input | Secondary input |
|---|---|---|
| Dino Run | Encoder click = jump | — |
| Oh Flip | Hold encoder click = charge flip; release = flip | — |
| Mini Jumps | Encoder click = jump | — |
| Flip the Frog | Encoder click = flap | — |
| Sword Shoot | Encoder rotate = aim; click = place sword | — |
| Simon Says | Encoder rotate = select color/symbol; click = confirm | Button A = cancel selection |
| Quick Maths | Encoder rotate = select answer; click = confirm | — |
| Clock Game | Encoder rotate = move clock hands; click = confirm | Button B = switch hour/minute hand |
| Train Turn | Encoder rotate = select piece; click = place | Button A = undo last placement |
| Shadow Shift | Encoder rotate = select shape; click = confirm | — |
| Get In Shape | Encoder rotate = select piece; click = place | Button A = rotate piece |
| Cube Count | Encoder rotate = adjust number answer; click = submit | — |

---

### 4.12 MARKET SCREEN
**Entry:** Select Market from Outdoor Area

**Category selection screen:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│  🛒 Market                 🪙 1,240     │
│  ─────────────────────────────────────  │
│  ▶ 👒  Clothing & Accessories           │
│    🖼  Wallpaper                        │
│    🌱  Plants & Decorations             │
│    🧸  Toys                             │
│    📱  Handheld Items                   │
└─────────────────────────────────────────┘
```

**Item browse screen (within a category):**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│  ← Clothing & Accessories               │
│  ─────────────────────────────────────  │
│  ▶ [ Item sprite ]  Top Hat      50 🪙  │
│    [ Item sprite ]  Scarf        35 🪙  │
│    [ Item sprite ]  Belt         25 🪙  │
│    [ Item sprite ]  Sunglasses   45 🪙  │
│    [ Item sprite ]  Crown       120 🪙  │
└─────────────────────────────────────────┘
```

**Purchase confirmation screen:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│                                         │
│     [ Large item preview sprite ]       │
│                                         │
│          Top Hat    50 🪙               │
│       Balance after: 1,190 🪙           │
│                                         │
│     ▶ Buy          Cancel               │
│                                         │
└─────────────────────────────────────────┘
```

**Behavior:**
- Encoder rotate: scroll through categories or items
- Encoder click: enter category / select item / confirm purchase
- Button A: go back one level (item → category → outdoor area)
- On purchase: coin balance decrements immediately, item added to inventory, brief "Got it!" animation
- If insufficient coins: item row shown greyed out with a lock icon, encoder click on it shows "Not enough coins" message

---

### 4.13 ZOOMED IN — MOOD FORM
**Zoom level:** Zoomed In  
**Entry:** Hold encoder + rotate CW from Home

**Layout:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│                                         │
│   How are you feeling right now?        │
│   ─────────────────────────────────     │
│                                         │
│   ▶  😊  Happy                          │
│      😢  Sad                            │
│      😠  Angry                          │
│      😰  Anxious                        │
│      😌  Calm                           │
│      🤩  Excited                        │
│      😴  Tired                          │
│      😑  Bored                          │
│      🙏  Grateful                       │
│      😤  Stressed                       │
│      🥰  Loved                          │
│      😶  Meh                            │
│                                         │
└─────────────────────────────────────────┘
```

**Behavior:**
- Encoder rotate: scrolls highlight through 12 mood options (wraps top-to-bottom)
- Encoder click: selects mood, logs MoodEntry with current timestamp and day, shows brief confirmation ("Mood logged! 😊"), returns to Home screen
- Button A: cancel, return to Home without logging
- If cycle tracking is enabled: after mood is logged, device checks if today's cycle entry exists. If not, shows a brief prompt "Log cycle data too? [Yes / Skip]". Encoder click on Yes goes to Cycle Form. Skip or Button A returns to Home.

---

### 4.14 ZOOMED IN — CYCLE TRACKING FORM
**Entry:** From Mood Form prompt (if cycle tracking enabled) OR navigated to directly in a future implementation

**Typeform-style: one question per screen, advances on answer**

**Screen 1 — Flow:**
```
┌─────────────────────────────────────────┐
│  HUD                          1 of 3    │
├─────────────────────────────────────────┤
│                                         │
│   Flow today?                           │
│                                         │
│   ▶  None                               │
│      Spotting                           │
│      Light                              │
│      Medium                             │
│      Heavy                              │
│                                         │
└─────────────────────────────────────────┘
```

**Screen 2 — Symptoms (multi-select):**
```
┌─────────────────────────────────────────┐
│  HUD                          2 of 3    │
├─────────────────────────────────────────┤
│                                         │
│   Any symptoms? (select all that apply) │
│                                         │
│   ▶ [ ] Cramps                          │
│     [ ] Bloating                        │
│     [x] Headache                        │
│     [ ] Fatigue                         │
│     [ ] Mood Swings                     │
│     [ ] Back Pain                       │
│     [ ] Nausea                          │
│     [ ] Other                           │
│     ──────────────────────────────────  │
│     [ Next → ]                          │
│                                         │
└─────────────────────────────────────────┘
```
- Encoder rotate: move highlight through symptom checkboxes and the Next button
- Encoder click on a symptom: toggle its checkbox on/off
- Encoder click on Next: advance to Screen 3
- Button A: go back to previous question

**Screen 3 — Pain level:**
```
┌─────────────────────────────────────────┐
│  HUD                          3 of 3    │
├─────────────────────────────────────────┤
│                                         │
│   Pain level today?                     │
│                                         │
│         0  1  2  3  4  5               │
│            ▲                            │
│          None          Severe           │
│                                         │
│   [ Click to confirm ]                  │
│                                         │
└─────────────────────────────────────────┘
```
- Encoder rotate: move selection along 0–5 scale
- Encoder click: confirm and log full CycleEntry
- "Entry saved" confirmation for 1.5 seconds
- Returns to Home screen

**Retroactive entry:**
- Accessible via Settings → a future "Log past cycle data" option (deferred to later document)

---

### 4.15 BLE SYNC STATUS SCREEN
**Entry:** Settings → Manual Sync

**Layout:**
```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│                                         │
│   📡 Syncing to Farm App                │
│                                         │
│   Status: Searching for device...       │
│   ▓▓▓▓░░░░░░░░░░░░░░  25%              │
│                                         │
│   Open the Farm App and                 │
│   tap "Sync Device"                     │
│                                         │
│   [ Button A: Cancel ]                  │
│                                         │
└─────────────────────────────────────────┘
```

**States shown:**
1. "Searching for device..."
2. "Connected to [phone name]"
3. "Syncing... XX%" (progress bar updates as chunks transfer)
4. "Sync complete! ✓" (2 second display, then auto-returns to Settings)
5. "Sync failed. Try again." (on error, with retry option)

---

## 5. Full Navigation Flow

```
                        [ DEEP SLEEP ]
                             │
                             ▼ (any button / encoder)
                        HOME SCREEN
                        (Normal Zoom)
                             │
              ┌──────────────┼──────────────┐
              │ Hold+CCW     │              │ Hold+CW
              ▼              │              ▼
       FLOOR PLAN            │         ZOOMED IN
      (Zoomed Out)           │         ─────────────
      ─────────────          │         Mood Form
      Bedroom ──────► BEDROOM SCREEN        │
      Bathroom ─────► BATHROOM SCREEN       ▼
      Kitchen ──────► KITCHEN SCREEN   Cycle Form
      Library ──────► LIBRARY SCREEN
      Living Rm ────► LIVING ROOM SCREEN
      Attic ─────────► SETTINGS SCREEN
                        ├── Creature Name
                        ├── Brightness
                        ├── Timeout
                        ├── Volume
                        ├── Habit Goals
                        ├── Habit Reminders
                        ├── Cycle Tracking
                        ├── Pedometer
                        ├── Button B
                        ├── Manual Sync ──► BLE SYNC SCREEN
                        └── Reset
      Front Door ───► OUTDOOR AREA
                        ├── Carnival ──► ROULETTE WHEEL
                        │                    ▼
                        │               PRE-GAME SCREEN
                        │                    ▼
                        │               GAME (full screen)
                        │                    ▼
                        │               POST-GAME SCREEN
                        │                ├── Play Again
                        │                ├── Leaderboard ──► LEADERBOARD
                        │                └── Exit to Carnival
                        │
                        └── Market ───► CATEGORY SELECT
                                            ▼
                                        ITEM BROWSE
                                            ▼
                                        PURCHASE CONFIRM
```

---

## 6. Transition Summary

| Transition | Animation style | Duration |
|---|---|---|
| Zoom out (Normal → Floor Plan) | Scale down + reveal | ~400ms |
| Zoom in (Normal → Zoomed In) | Scale up + atom particle effect | ~400ms |
| Enter room from Floor Plan | Zoom-in fade | ~300ms |
| Return to Floor Plan from room | Fade out, floor plan appears | ~200ms |
| Enter Outdoor Area | Slide left (walking out front door) | ~400ms |
| Return from Outdoor Area | Slide right | ~400ms |
| Game start | Fade to black, game appears | ~200ms |
| Game end | Fade to post-game screen | ~300ms |
| End of month sequence | Full-screen takeover, no HUD | Scripted sequence |
| Wake from sleep | Fade in from black to Home | ~300ms |

---

## 7. Document Map

| Document | Topic | Status |
|---|---|---|
| Doc 1 | Core Device Architecture | Complete |
| **Doc 2** | **UI, Navigation, and Input Mapping** | **This document** |
| Doc 3 | Habit System, Creature Needs, and Overlays | Pending |
| Doc 4 | Games, Currency, and Carnival | Pending |
| Doc 5 | Market, Cosmetics, and Item System | Pending |
| Doc 6 | Phone App (React Native) and Sync | Pending |
