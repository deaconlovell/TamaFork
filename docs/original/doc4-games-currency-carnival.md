# Habit Tamagotchi — Document 4: Games, Currency, and Carnival

## Overview

This document defines the carnival area, the roulette game selection system, the complete currency and reward structure, the highscore system, and full mechanical specifications for each of the ten active games. Two games (Simon Says, Mini Jumps) are deferred to a future development pass and noted at the end of this document.

---

## 1. Carnival Flow

The carnival is accessed via the Outdoor Area screen (Front Door → left path). See Document 2 for navigation details.

### 1.1 Entry sequence

1. Player arrives at Carnival screen
2. Roulette wheel spin animation triggers automatically on entry (~1.5 seconds)
3. Selected game is displayed in the result panel with its name and icon
4. Two options are shown:
   - **Encoder click** — proceed to selected game
   - **Button B** — re-roll (available one time only per visit)
5. If re-roll is used: spin animation plays again, new game selected, Button B disappears permanently for this visit
6. After re-roll, player must either play the result or press Button A to exit to Outdoor Area
7. Button A before playing (no re-roll used): exit to Outdoor Area

### 1.2 Roulette pool

The roulette wheel draws from all ten active games with equal probability. Simon Says and Mini Jumps are excluded from the pool until implemented.

**Active game pool:**
1. Sword Shoot
2. Oh Flip
3. Flip the Frog
4. Train Turn
5. Shadow Shift
6. Get In Shape
7. Quick Maths
8. Dino Run
9. Cube Count
10. Clock Game

### 1.3 Post-game flow

After every game session:
1. Post-game screen displays score, coins earned (base amount), and highscore notifications
2. Highscore bonuses are calculated and displayed as a separate line item
3. Total coins awarded animates into the HUD coin counter
4. Three options presented:
   - Play Again (re-plays same game, no roulette spin)
   - Leaderboard (view all-time scores for this game)
   - Exit to Carnival (returns to roulette screen)

---

## 2. Currency System

### 2.1 Coin properties

- Coins are perpetual — they never reset between months or creature resets
- All earned coins are added to the shared Wallet struct (see Document 1, Section 3.5)
- Coins can only be spent at the Market
- There is no coin decay or expiration

### 2.2 Highscore bonus multipliers

Two independent highscore tiers exist per game. Bonuses apply to the total base coins earned in a session after all in-game multipliers are resolved.

| Highscore tier | Condition | Bonus |
|---|---|---|
| Character highscore | New best score for the current active creature (this month only) | +50% of base coins |
| Device highscore | New best score across all creatures and all time on this device | +100% of base coins |

**Stacking:** Both bonuses can apply simultaneously if the player beats both records in the same session. They stack additively.

| Scenario | Total bonus |
|---|---|
| No highscore beaten | +0% |
| Character highscore only | +50% |
| Device highscore only | +100% |
| Both highscores beaten | +150% |

**Calculation example:**
> Player earns 30 base coins in Quick Maths. They beat their character highscore but not the device highscore.
> Final coins = 30 + (30 × 0.50) = **45 coins awarded**

> Player earns 30 base coins and beats both records.
> Final coins = 30 + (30 × 1.50) = **75 coins awarded**

### 2.3 Coin display on post-game screen

```
┌─────────────────────────────────────────┐
│  Quick Maths                            │
│                                         │
│  Correct answers:      14               │
│  Base coins:           🪙 28            │
│  ⭐ Character Best!  + 🪙 14  (+50%)    │
│  ──────────────────────────────────     │
│  Total earned:         🪙 42            │
│                                         │
│  ▶ Play Again                           │
│    Leaderboard                          │
│    Exit to Carnival                     │
└─────────────────────────────────────────┘
```

---

## 3. Highscore System

### 3.1 Score definitions

| Term | Definition |
|---|---|
| Session score | The raw performance metric for a game (answers correct, coins collected, etc.) — varies per game |
| Character highscore | Best session score for the current creature (resets when new creature is born) |
| Device highscore | Best session score ever recorded on this device, across all creatures |

**Note:** Session score and coins earned are related but distinct. Coins are the reward; session score is the ranking metric. In most games these correlate directly (e.g. coins collected = score), but some games (Train Turn, Clock Game) have coin formulas that differ from the raw session score.

### 3.2 Leaderboard structure

Each game has one leaderboard stored at `/scores/highscores.json`. Entries are sorted in descending order by session score.

```json
{
  "GAME_QUICK_MATHS": [
    { "score": 18, "creatureName": "Gloop",  "monthYear": "2025-03", "coinsEarned": 45 },
    { "score": 14, "creatureName": "Sprout", "monthYear": "2025-01", "coinsEarned": 28 },
    { "score": 11, "creatureName": "Gloop",  "monthYear": "2025-02", "coinsEarned": 22 }
  ]
}
```

### 3.3 Leaderboard screen layout

```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│  🏆 QUICK MATHS — All Time              │
│  ─────────────────────────────────────  │
│  1.  18 correct — Gloop    Mar 2025     │
│  2.  14 correct — Sprout   Jan 2025     │
│  3.  11 correct — Gloop    Feb 2025     │
│  4.   9 correct — Blobby   Dec 2024     │
│  ...                                    │
│                                         │
│  [ Button A: Back ]                     │
└─────────────────────────────────────────┘
```

- Encoder rotate: scroll through entries if list exceeds screen
- Button A: return to post-game screen

---

## 4. Game Specifications

Each game below includes: description, control scheme, win/fail condition, scoring metric, coin formula, estimated coin potential, and required assets.

---

### 4.1 SWORD SHOOT

**Description:** A circle spins in the center of the screen with coins evenly placed around its perimeter. The player fires swords from outside the circle onto it, trying to place as many swords as possible without any two swords touching. Each successfully placed sword collects the nearest coin.

**Controls:**
| Input | Action |
|---|---|
| Encoder click | Fire sword toward the spinning circle |
| Encoder rotate | No action during gameplay |
| Button A | Pause / exit with current score |

**Mechanics:**
- The circle spins at a constant speed (consistent difficulty, single speed)
- Swords fire from a fixed origin point at the bottom of the screen, always aimed at the circle center
- A sword lands at whatever position on the circle perimeter corresponds to the moment the encoder was clicked
- Coins are pre-placed evenly around the circle perimeter at the start of each game
- A sword successfully placed collects the closest coin if no other sword is touching it
- Game ends immediately when a placed sword collides with an existing sword on the circle

**Session score:** Number of swords successfully placed (= coins collected)

**Coin formula:**
- 1 coin per sword successfully placed / coin collected
- Coin potential: **High** — a skilled player with precise timing can collect most or all coins on a full circle

**Leaderboard metric:** Number of swords placed

**Required assets:**
```
/sprites/games/swordshoot/background.bmp
/sprites/games/swordshoot/circle.bmp
/sprites/games/swordshoot/sword.bmp
/sprites/games/swordshoot/coin.bmp
```

---

### 4.2 OH FLIP

**Description:** A minimalist single-button endless arcade game. The player controls a character that bounces on a surface. The goal is to time mid-air rotations to land upright and maintain momentum, collecting coins on each successful landing.

**Controls:**
| Input | Action |
|---|---|
| Encoder click (hold) | Hold to initiate flip / control rotation |
| Encoder click (release) | Release to stop rotating, attempt landing |
| Button A | Pause / exit with current score |

**Mechanics:**
- The character bounces automatically on contact with the ground/platform
- While airborne, holding the encoder click causes the character to rotate
- The player must release the button so the character is upright when it lands
- A successful upright landing earns 1 coin and the character bounces again
- A failed landing (character not upright on contact) ends the game
- Speed and bounce height remain consistent (single difficulty level)

**Session score:** Number of successful consecutive landings

**Coin formula:**
- 1 coin per successful landing
- Coin potential: **Medium** — reward is proportional to skill and consistency

**Leaderboard metric:** Number of successful landings

**Required assets:**
```
/sprites/games/ohflip/background.bmp
/sprites/games/ohflip/character_frames.bmp   — rotation animation strip
/sprites/games/ohflip/platform.bmp
/sprites/games/ohflip/coin.bmp
/sprites/games/ohflip/splat.bmp              — failed landing effect
```

---

### 4.3 FLIP THE FROG

**Description:** A physics-based trajectory game. The player controls a frog by charging and aiming a slingshot-style launch, then releasing to send the frog ricocheting through a hazard-filled vertical environment to collect coins.

**Controls:**
| Input | Action |
|---|---|
| Encoder click (hold) | Begin charging power meter |
| Encoder rotate (while holding) | Adjust launch angle |
| Encoder click (release) | Launch frog at set power and angle |
| Button A | Pause / exit with current score |

**Mechanics:**
- While the encoder button is held, a power meter oscillates. The level of the meter at the moment of release determines launch power.
- Encoder rotation while holding adjusts the launch direction angle
- The frog ricochets off walls and surfaces according to basic physics
- Hazards (spikes, explosive crates, enemies TBD) kill the frog on contact
- Coins are scattered throughout the vertical environment; the frog collects them on contact
- Game ends on frog death
- The player can slow time to 1/10 speed while airborne (between launches) to line up the next shot — triggered by holding Button B
- Coins are positioned closer to hazardous areas to reward risk-taking

**Session score:** Total coins collected

**Coin formula:**
- 1 coin per coin collected in the environment (score = coins = reward)
- Coin potential: **High** — skilled players navigating hazards can collect large numbers of coins

**Leaderboard metric:** Total coins collected / score

**Required assets:**
```
/sprites/games/fliptfrog/background.bmp
/sprites/games/fliptfrog/frog_idle.bmp
/sprites/games/fliptfrog/frog_airborne.bmp
/sprites/games/fliptfrog/frog_dead.bmp
/sprites/games/fliptfrog/spike.bmp
/sprites/games/fliptfrog/explosive_crate.bmp
/sprites/games/fliptfrog/coin.bmp
/sprites/games/fliptfrog/power_meter.bmp
/sprites/games/fliptfrog/slingshot.bmp
```

---

### 4.4 TRAIN TURN

**Description:** A puzzle game where the player must complete a train track by selecting the correct missing tile(s) from a set of options before the timer runs out. As rounds progress, the number of missing tiles increases and tiles become rotated.

**Controls:**
| Input | Action |
|---|---|
| Encoder rotate | Move selection highlight between tile options |
| Encoder click | Confirm selected tile for currently highlighted gap |
| Button A | Pause / exit with current score |

**Mechanics:**
- Each round: a train track is shown with 1–3 missing tile gaps, and 3–6 tile options are displayed
- The player must identify which tile(s) fill which gap(s) correctly
- One gap is highlighted at a time; selecting a tile assigns it to the highlighted gap then moves to the next gap
- If all selections are correct: train animation plays and zooms through the completed track successfully
- If any selection is wrong: train zooms through the track and stops abruptly at the broken section
- Wrong answer ends the game session
- Each round has a fixed time limit; the timer does not increase as difficulty rises
- Difficulty progression across rounds:
  - Rounds 1–3: 1 missing tile, no rotation
  - Rounds 4–6: 2 missing tiles, no rotation
  - Rounds 7–9: 3 missing tiles, tiles may be rotated
  - Round 10+: 3 missing tiles, rotated tiles, entire track graphic may be rotated

**Session score:** Total coins earned across all rounds

**Coin formula per round:**
- 1 coin per correctly placed tile
- Time bonus (awarded per round, based on time remaining when last tile is confirmed):
  - < 0.5 seconds remaining: no bonus
  - ≥ 0.5 seconds remaining: +1 coin
  - ≥ 1.25 seconds remaining: +5 coins
  - ≥ 2.0 seconds remaining: +10 coins
- Game ends on first wrong tile — coins earned in that round are forfeited for that round

**Coin potential: Medium** — consistent correct answers with speed bonuses reward careful players

**Leaderboard metric:** Total coins earned

**Required assets:**
```
/sprites/games/trainturn/background.bmp
/sprites/games/trainturn/train.bmp
/sprites/games/trainturn/track_tiles/    — directory of all tile variants (straight, curve, junction, etc.)
/sprites/games/trainturn/train_zoom.bmp  — success animation
/sprites/games/trainturn/train_stop.bmp  — failure animation
```

---

### 4.5 SHADOW SHIFT

**Description:** The player is shown a black silhouette shape and must identify which image from a set of options matches it, as many times as possible within 60 seconds.

**Controls:**
| Input | Action |
|---|---|
| Encoder rotate | Move selection highlight between answer options |
| Encoder click | Confirm selected answer |
| Button A | Pause / exit with current score |

**Mechanics:**
- Each question: a silhouette is shown at the top of the screen; 3–4 image options shown below
- Player selects which image matches the silhouette
- Correct: brief flash confirmation, next question appears immediately
- Wrong: brief flash, question is skipped, next question appears
- 60-second global countdown timer covers the full session
- Questions continue until timer expires
- Wrong answers do not end the session — only time does

**Session score:** Number of correct answers

**Coin formula:**
- 2 coins per correct answer
- Coin potential: **Medium** — approximately 10–15 questions answerable in 60 seconds at moderate speed

**Leaderboard metric:** Number of correct answers

**Required assets:**
```
/sprites/games/shadowshift/background.bmp
/sprites/games/shadowshift/silhouettes/    — directory of silhouette images
/sprites/games/shadowshift/answers/        — directory of corresponding answer images
```

---

### 4.6 GET IN SHAPE

**Description:** The player is shown a target shape at the top of the screen and must select the correct smaller pieces from a set of options that together complete the target shape. The faster the player completes all puzzles before time runs out, the larger the coin multiplier.

**Controls:**
| Input | Action |
|---|---|
| Encoder rotate | Move selection highlight between piece options |
| Encoder click | Confirm selected piece |
| Button A | Pause / exit with current score |

**Mechanics:**
- Each puzzle: a completed target shape shown at top; 2–3 correct pieces plus 3–4 distractors shown as options below
- Player selects pieces one at a time; each correct selection is confirmed visually
- Correct piece: highlighted, slotted into place on target shape preview
- Wrong piece: brief shake animation, no penalty beyond lost time
- Once all correct pieces are selected for a puzzle, it is marked complete and the next puzzle loads
- 60-second global countdown timer covers the full session
- Session ends when timer expires

**Session score:** Total coins earned (correct shapes × 2 × seconds remaining)

**Coin formula:**
- 2 coins awarded per fully completed shape
- At session end: seconds remaining on timer added as a flat bonus (not a multiplier)
- Final award = (correct shapes × 2) + seconds_remaining
- Example: 10 shapes completed correctly with 25 seconds remaining = (10 × 2) + 25 = **45 coins**
- Theoretical maximum: 10 shapes in ~5 seconds = 20 + 55 = **75 coins** (well under 90 cap)
- Coin potential: **High** — rewards both accuracy and speed; faster players bank more time bonus

**Leaderboard metric:** Final coin total

**Required assets:**
```
/sprites/games/getinshape/background.bmp
/sprites/games/getinshape/shapes/      — directory of target shapes
/sprites/games/getinshape/pieces/      — directory of piece options
```

---

### 4.7 QUICK MATHS

**Description:** Simple arithmetic questions presented one at a time. The player must answer as many correctly as possible within 60 seconds.

**Controls:**
| Input | Action |
|---|---|
| Encoder rotate | Scroll through answer options |
| Encoder click | Confirm selected answer |
| Button A | Pause / exit with current score |

**Mechanics:**
- Each question: one arithmetic equation displayed with 3–4 multiple choice answers
- Question types: 2-digit addition, 2-digit subtraction, 1-digit multiplication
- Correct answer: brief flash, next question loads immediately
- Wrong answer: brief shake, next question loads immediately (no penalty beyond lost time)
- 60-second global countdown timer
- Session ends when timer expires

**Session score:** Number of correct answers

**Coin formula:**
- 2 coins per correct answer
- Coin potential: **Medium** — approximately 10–15 questions answerable in 60 seconds

**Leaderboard metric:** Number of correct answers

**Required assets:**
```
/sprites/games/quickmaths/background.bmp
— All content rendered programmatically (numbers and text only, no image assets required)
```

---

### 4.8 DINO RUN

**Description:** A side-scrolling endless runner. The player controls a character that runs automatically and must jump over obstacles. Coins float above each obstacle — jumping over an obstacle collects the coin above it.

**Controls:**
| Input | Action |
|---|---|
| Encoder click | Jump |
| Button A | Pause / exit with current score |

**Mechanics:**
- Character runs automatically at a constant speed (consistent single difficulty)
- Obstacles appear from the right side of the screen at regular intervals
- Pressing encoder click causes the character to jump
- Coins float directly above each obstacle at jump height
- A successful jump (clearing the obstacle) automatically collects the coin above it
- Colliding with an obstacle ends the game
- Game is endless — it continues until the player dies

**Session score:** Number of coins collected (= obstacles cleared)

**Coin formula:**
- 1 coin per obstacle cleared / coin collected
- Coin potential: **Medium** — grows with survival time; skilled players earn more

**Leaderboard metric:** Number of coins collected / obstacles cleared

**Required assets:**
```
/sprites/games/dinorun/background.bmp
/sprites/games/dinorun/character_run.bmp     — run cycle frames
/sprites/games/dinorun/character_jump.bmp
/sprites/games/dinorun/character_dead.bmp
/sprites/games/dinorun/obstacle_small.bmp
/sprites/games/dinorun/obstacle_large.bmp
/sprites/games/dinorun/coin.bmp
```

---

### 4.9 CUBE COUNT

**Description:** The player is shown a 3D-style pile of stacked cubes and must count the total number of cubes (including hidden ones supporting the stack) and submit the correct answer. Same session structure as Quick Maths.

**Controls:**
| Input | Action |
|---|---|
| Encoder rotate | Adjust numerical answer up or down |
| Encoder click | Submit answer |
| Button A | Pause / exit with current score |

**Mechanics:**
- Each question: a rendered pile of stacked cubes is shown; player must determine total cube count including obscured cubes
- Encoder rotation adjusts a number displayed on screen (the player's answer)
- Encoder click submits the answer
- Correct: brief flash, next pile loads immediately
- Wrong: brief shake, next pile loads immediately
- 60-second global countdown timer
- Session ends when timer expires

**Session score:** Number of correct answers

**Coin formula:**
- 2 coins per correct answer
- Coin potential: **Medium**

**Leaderboard metric:** Number of correct answers

**Required assets:**
```
/sprites/games/cubecount/background.bmp
/sprites/games/cubecount/cube_piles/    — directory of pre-rendered cube pile images
— Answer input rendered programmatically
```

---

### 4.10 CLOCK GAME

**Description:** The player is given a target time displayed in numerals and must set the minute hand of an analog clock face to match using the encoder. Three rounds per session, 10 seconds per round. The fastest and most accurate players earn the highest rewards.

**Controls:**
| Input | Action |
|---|---|
| Encoder rotate | Move minute hand in 5-minute increments |
| Encoder click | Confirm current hand position as answer |
| Button A | Pause / exit with current score |

**Mechanics:**
- Each round: a digital time is shown (e.g. "3:45") and the player must set the analog minute hand to the matching position
- Minute hand moves in 5-minute increments (12 possible positions)
- Hour hand is shown fixed at the approximate correct position (player does not control it)
- 10-second countdown per round; if time expires without confirmation, round is marked incorrect
- 3 rounds total per session
- Round ends when player clicks encoder to confirm, or when 10 seconds elapse

**Session score:** Total coins earned across all 3 rounds

**Coin formula per correct answer:**
- Base: 5 coins
- Time bonus: seconds remaining at moment of confirmation × 2 (flat addition, not multiplier)
- Per correct round = 5 + (seconds_remaining × 2)
- Example: correct with 7 seconds remaining = 5 + 14 = **19 coins**
- Example: correct with 2 seconds remaining = 5 + 4 = **9 coins**
- Wrong answer: 0 coins for that round
- Perfect session (3/3 correct, 10 seconds each): (5 + 20) × 3 = **75 coins maximum**
- Coin potential: **High** — intentionally strong reward for precision and speed, capped under 90

**Leaderboard metric:** Total coins earned across 3 rounds

**Note on balance:** Formula was designed to keep the theoretical maximum under 90 coins while still rewarding fast, accurate play meaningfully above other medium-tier games.

**Required assets:**
```
/sprites/games/clockgame/background.bmp
/sprites/games/clockgame/clock_face.bmp
/sprites/games/clockgame/minute_hand.bmp     — rotated programmatically
/sprites/games/clockgame/hour_hand.bmp       — rotated programmatically
```

---

## 5. Game Coin Potential Summary

| Game | Coin potential | Max possible | Formula type |
|---|---|---|---|
| Clock Game | High | ~75 coins | Base + time bonus per correct answer |
| Get In Shape | High | ~75 coins | Per shape + time bonus (flat addition) |
| Sword Shoot | High | Skill-limited | Per successful placement |
| Flip the Frog | High | Skill-limited | Per coin collected in environment |
| Oh Flip | Medium | Skill-limited | Per successful landing |
| Train Turn | Medium | Skill-limited | Per tile + speed bonus |
| Quick Maths | Medium | ~30 coins | Per correct answer (60s) |
| Shadow Shift | Medium | ~30 coins | Per correct answer (60s) |
| Cube Count | Medium | ~30 coins | Per correct answer (60s) |
| Dino Run | Medium | Skill-limited | Per obstacle cleared |

---

## 6. Deferred Games

The following two games are excluded from v1 and will be implemented in a future development pass. They should be excluded from the roulette pool until implemented.

### 6.1 Simon Says
Deferred — mechanics to be defined in a later document. Will require a multi-step memory sequence input system.

### 6.2 Mini Jumps
Deferred — a stationary-player endless dodger where the environment moves around the player. Requires significant design work on obstacle generation and collision system. Controls and coin formula TBD.

---

## 7. Asset Summary

All game assets are stored on the SD card under `/sprites/games/[gamename]/`. Each game directory contains all required sprite images. Quick Maths renders entirely programmatically and requires no image assets beyond a background.

All game backgrounds target 240×320 pixels full screen (HUD hidden during gameplay). Character and object sprites should be designed at approximately 32×32 to 48×48 pixels for readability on the 2-inch display.

---

## 8. Document Map

| Document | Topic | Status |
|---|---|---|
| Doc 1 | Core Device Architecture | Complete |
| Doc 2 | UI, Navigation, and Input Mapping | Complete |
| Doc 3 | Habit System, Creature Needs, and Overlays | Complete |
| **Doc 4** | **Games, Currency, and Carnival** | **This document** |
| Doc 5 | Market, Cosmetics, and Item System | Pending |
| Doc 6 | Phone App (React Native) and Sync | Pending |
