# Habit Tamagotchi — Document 6: Phone App (React Native) and Sync

## Overview

This document defines the architecture, screen inventory, navigation structure, data model, BLE sync system, and rendering approach for the companion phone app — referred to throughout as the Farm App. The Farm App is built in React Native and targets both iOS and Android from a single codebase. It serves as the permanent home for all completed creatures, a performance recap system, and the receiving end of all BLE data transfers from the device.

---

## 1. Tech Stack

| Layer | Library / Tool | Purpose |
|---|---|---|
| Framework | React Native (latest stable) | Cross-platform iOS and Android |
| Navigation | React Navigation v6 (Bottom Tabs + Native Stack) | Tab bar and screen transitions |
| BLE | react-native-ble-plx | Bluetooth Low Energy central (client) role |
| Storage | expo-sqlite or react-native-sqlite-storage | Structured local database for all creature records |
| Charts | Victory Native | Habit performance bar charts, mood timeline graphs |
| Animation | React Native Animated API | Sprite walk cycles, creature movement in farm |
| State management | Zustand | Lightweight global state (active creature, sync status, selected month) |
| Permissions | react-native-permissions | Bluetooth and notification permissions handling |

---

## 2. App Architecture Overview

```
Farm App
├── Onboarding flow (first launch only)
│   ├── Welcome screen
│   ├── Bluetooth permission screen
│   └── Device scan and pairing screen
│
└── Main app (bottom tab navigation)
    ├── Tab 1: Farm
    │   ├── Farm / Yard view
    │   ├── Creature popup (overlay)
    │   └── Monthly Overview screen (stack)
    │       └── Comparison screen (stack)
    │
    ├── Tab 2: Collection
    │   ├── Grid view (default)
    │   ├── Calendar view (toggle)
    │   └── Monthly Overview screen (shared stack)
    │       └── Comparison screen (stack)
    │
    └── Tab 3: Settings
        ├── App settings
        ├── Device management
        └── About
```

---

## 3. Onboarding Flow

Shown on first launch only. Skipped on all subsequent launches if a paired device is already stored.

### Screen 1 — Welcome
- App name and logo
- Brief one-line description: "Your habits. Your creature. Your farm."
- Single CTA button: "Get Started"

### Screen 2 — Bluetooth Permission
- Brief explanation of why Bluetooth is needed
- "Enable Bluetooth" button triggers system permission prompt
- If denied: shows instructions to enable manually in system settings
- If granted: auto-advances to Screen 3

### Screen 3 — Device Scan and Pairing
```
┌─────────────────────────────────────────┐
│                                         │
│   Looking for your device...  🔵        │
│                                         │
│   Make sure your Tamagotchi is          │
│   powered on and nearby.                │
│                                         │
│   Found devices:                        │
│   ┌─────────────────────────────────┐   │
│   │  HabiTama-A3F2          Strong  │   │
│   └─────────────────────────────────┘   │
│                                         │
│   [ Tap device to pair ]                │
│                                         │
└─────────────────────────────────────────┘
```
- App scans for BLE peripherals advertising the device's custom service UUID
- Found devices listed as they appear
- Tapping a device initiates pairing handshake
- On successful pair: device name and MAC address stored in app local storage
- Advances to Farm tab automatically

**Re-pairing:** Accessible later via Settings → Device Management → Forget Device → re-run pairing flow.

---

## 4. BLE Sync System

### 4.1 Roles
- **Device:** BLE peripheral (server) — advertises and serves data
- **Farm App:** BLE central (client) — scans, connects, and requests data

### 4.2 Connection behavior
- App scans for the paired device UUID whenever the app is in the **foreground**
- Background scanning is not used (respects iOS BLE background restrictions and conserves phone battery)
- When the paired device is detected: connection established automatically and silently
- Sync initiates immediately on connection — no user action required
- Sync status shown as a subtle indicator in the Farm tab header (small pulsing dot while syncing, checkmark when complete)
- No push notifications for sync events

### 4.3 Sync types

| Type | Trigger | Data transferred | Frequency |
|---|---|---|---|
| Partial sync | App connects to device mid-month | Today's habit counts, mood entries for today | Every connection |
| Full sync | End-of-month sequence on device, or manual sync via device settings | Complete MonthlyRecord JSON | Once per month + on demand |

### 4.4 Transfer protocol

Data is transferred in 512-byte BLE packets using a custom GATT profile:

```
Custom Service UUID: [defined at implementation time]

Characteristic 1 — Sync Control (read/write)
  - App writes "REQUEST_SYNC" to initiate
  - Device writes "SYNC_START", "SYNC_COMPLETE", or "SYNC_ERROR"

Characteristic 2 — Data Payload (notify)
  - Device sends data chunks sequentially
  - Each chunk tagged with sequence number and total count
  - App reassembles in order

Characteristic 3 — Checksum (read)
  - App reads this after all chunks received
  - SHA-256 of complete JSON payload
  - App validates before committing to database
```

### 4.5 Data ingestion

On successful transfer and checksum validation:

```
Full sync:
  1. Parse MonthlyRecord JSON
  2. Check if record for this month/creature already exists in SQLite
  3. If new: insert full record, trigger farm to render new creature
  4. If exists (e.g. duplicate sync): update with latest data, no duplicate creature

Partial sync:
  1. Parse partial payload (today's habits + moods)
  2. Upsert into a "current_month" staging table in SQLite
  3. Not shown in Collection (incomplete months excluded from grid)
  4. Farm shows current active creature using staged data if available
```

### 4.6 Sync error handling
- On checksum mismatch: discard payload, log error, retry on next connection
- On connection drop mid-transfer: discard incomplete payload, retry on next connection
- All errors silent to user unless sync has not succeeded in 7+ days, in which case a subtle banner prompts the user to open the app near the device

---

## 5. Local Database Schema

Stored using SQLite on device. All MonthlyRecord JSON blobs are stored in full alongside indexed metadata for efficient querying.

```sql
-- One row per completed month / creature
CREATE TABLE monthly_records (
  id                INTEGER PRIMARY KEY AUTOINCREMENT,
  creature_name     TEXT NOT NULL,
  month_year        TEXT NOT NULL,          -- e.g. "2025-01"
  date_start        TEXT NOT NULL,          -- ISO date "2025-01-01"
  date_end          TEXT NOT NULL,          -- ISO date "2025-01-31"
  dominant_mood     TEXT,
  applied_overlays  TEXT,                   -- JSON array of overlay IDs
  record_json       TEXT NOT NULL,          -- Full MonthlyRecord JSON blob
  synced_at         TEXT NOT NULL,          -- ISO datetime of last sync
  is_complete       INTEGER DEFAULT 1       -- 0 = partial/in-progress
);

-- Staging table for current in-progress month
CREATE TABLE current_month (
  id                INTEGER PRIMARY KEY,    -- Always single row (id=1)
  creature_name     TEXT,
  month_year        TEXT,
  habit_counts_json TEXT,                   -- Today's counts
  mood_entries_json TEXT,                   -- Today's mood logs
  last_updated      TEXT
);

-- Paired device info
CREATE TABLE device (
  id                INTEGER PRIMARY KEY,
  device_name       TEXT,
  mac_address       TEXT,
  paired_at         TEXT
);
```

---

## 6. Farm Screen (Tab 1)

The farm is the emotional heart of the app — a shared outdoor yard where all past creatures live and walk around permanently.

### 6.1 Layout

```
┌─────────────────────────────────────────┐
│  🌾 My Farm          [sync indicator]   │  ← Header
├─────────────────────────────────────────┤
│                                         │
│  [ Scrollable horizontal yard ]         │
│                                         │
│  🌳          🌳     🌳          🌿      │
│                                         │
│  [creature]    [creature]   [creature]  │
│   walking       walking      walking    │
│                                         │
│  ──────────────── GROUND ─────────────  │
│                                         │
└─────────────────────────────────────────┘
```

- Yard background scrolls horizontally as creature count grows
- Background layers: sky, trees/bushes, grass ground strip
- Each creature is animated independently — walks left and right, bounces off the yard edges
- Creatures render with their equipped items (Slots 1–5), habit overlays, and mood eye sprite at the state they were in when they moved out
- Yard automatically spaces creatures to avoid permanent overlap

### 6.2 Creature rendering in farm

Each creature in the farm is rendered as a layered sprite stack matching the same layer order as the device (Document 3, Section 4.1) but adapted for React Native:

```javascript
// Pseudo-structure for each farm creature
<View style={creatureContainer}>
  <Image source={baseSprite} />          // Stage 3 walk frame (animated)
  <Image source={pantsSprite} />         // Slot 4 if equipped
  <Image source={shirtSprite} />         // Slot 3 if equipped
  <Image source={neckSprite} />          // Slot 2 if equipped
  <Image source={hatSprite} />           // Slot 1 if equipped
  <Image source={eyeSprite} />           // Mood eye/eyebrow
  <Image source={handSprite} />          // Slot 5 if equipped
  {appliedOverlays.map(overlay =>
    <Image source={overlaySprite} />     // Habit overlays, stacked
  )}
</View>
```

Walk cycle is achieved by cycling through sprite frame images using `setInterval` at approximately 200ms per frame.

Horizontal movement uses `Animated.Value` with `Animated.timing`, reversing direction at yard boundaries.

### 6.3 Creature tap interaction

Tapping a creature anywhere on its sprite:

```
┌─────────────────────────────────────────┐
│                                         │
│         ┌──────────────────────┐        │
│         │  Gloop               │        │
│         │  January 2025        │        │
│         │  [ See More → ]      │        │
│         └──────────────────────┘        │
│              ▼ (points to creature)     │
│          [creature walking]             │
│                                         │
└─────────────────────────────────────────┘
```

- Small popup tooltip appears above the tapped creature
- Shows: creature name, month and year
- "See More →" button navigates to Monthly Overview screen for that creature
- Tapping anywhere outside the popup dismisses it
- Creature continues walking while popup is visible

---

## 7. Collection Screen (Tab 2)

The collection screen is a browseable archive of every completed month. It has two view modes toggled by a button in the header.

### 7.1 Grid view (default)

```
┌─────────────────────────────────────────┐
│  📅 Collection      [ Grid | Calendar ] │
├─────────────────────────────────────────┤
│                                         │
│  ┌──────────┐  ┌──────────┐            │
│  │ [sprite] │  │ [sprite] │            │
│  │  Gloop   │  │  Sprout  │            │
│  │  Jan 25  │  │  Feb 25  │            │
│  └──────────┘  └──────────┘            │
│                                         │
│  ┌──────────┐  ┌──────────┐            │
│  │ [sprite] │  │    +     │            │
│  │  Blobby  │  │ (active  │            │
│  │  Mar 25  │  │ creature)│            │
│  └──────────┘  └──────────┘            │
│                                         │
└─────────────────────────────────────────┘
```

- 2-column grid, most recent creature first
- Each card shows: creature thumbnail with overlays applied, name, month/year
- Active in-progress creature shown as a grayed/dashed card in the most recent position (not tappable, shows "In Progress")
- Tapping a completed creature card → Monthly Overview screen
- Scrolls vertically as history grows

### 7.2 Calendar view

```
┌─────────────────────────────────────────┐
│  📅 Collection      [ Grid | Calendar ] │
├─────────────────────────────────────────┤
│                                         │
│  < January 2025  —  June 2025 >        │
│                                         │
│  Jan  [🐣 Gloop]    Feb  [🐣 Sprout]   │
│  Mar  [🐣 Blobby]   Apr  [ empty ]     │
│  May  [ empty ]     Jun  [🐣 Mochi]    │
│                                         │
│  [ Search by date range ]               │
│  From: [____]   To: [____]   [Search]  │
│                                         │
└─────────────────────────────────────────┘
```

- Months displayed as a paginated grid (6 months per page, navigated with < > arrows)
- Months with a completed creature show a small creature thumbnail and name
- Empty months shown as grey placeholder
- Tapping a populated month → Monthly Overview for that creature
- Date range search: two date picker inputs filter the view to show only months within range

---

## 8. Monthly Overview Screen

Accessible from both Farm (via "See More") and Collection (via card tap or calendar month tap). Shared across both navigation stacks.

### 8.1 Layout (scrollable)

```
┌─────────────────────────────────────────┐
│  ← Back           Gloop — January 2025  │
├─────────────────────────────────────────┤
│                                         │
│         [ Creature sprite with          │
│           overlays and items ]          │
│                                         │
│   Dominant mood: 😊 Happy               │
│   Overlays: 💧 Hydration  💪 Athletic   │
│             🦷 Stink Lines              │
│                                         │
├─────────────────────────────────────────┤
│  HABIT PERFORMANCE                      │
│  ─────────────────────────────────────  │
│  💧 Water      ████████░░  88%  ✅      │
│  ☕ Coffee     ██████░░░░  64%  —       │
│  🦷 Teeth      ████░░░░░░  45%  —       │
│  🚿 Shower     ███░░░░░░░  38%  ❌      │
│  📚 Focus      ████████░░  82%  ✅      │
│  🧹 Tidy       █████░░░░░  55%  —       │
│                                         │
├─────────────────────────────────────────┤
│  MOOD OVER TIME                         │
│  ─────────────────────────────────────  │
│  [ Line graph: mood frequency by week   │
│    across the month. X = week 1–4,      │
│    Y = most frequent mood that week.    │
│    Color-coded by mood type. ]          │
│                                         │
├─────────────────────────────────────────┤
│  TOP MOMENTS                            │
│  ─────────────────────────────────────  │
│  🎮 Best game score:  840 (Dino Run)    │
│  🪙 Coins earned:     1,240             │
│  📚 Total focus time: 8h 15m            │
│  💧 Best water day:   12 drinks (Jan 8) │
│                                         │
├─────────────────────────────────────────┤
│  [ Compare with another month → ]       │
│                                         │
└─────────────────────────────────────────┘
```

### 8.2 Habit performance section

- One row per tracked habit
- Horizontal progress bar showing monthly score percentage
- Percentage displayed numerically
- ✅ icon for habits that earned a positive overlay (≥80%)
- ❌ icon for habits that earned a negative overlay (≤40%)
- — for neutral habits (40–80%)

### 8.3 Mood graph

- Victory Native `LineChart` component
- X axis: Week 1, Week 2, Week 3, Week 4
- Y axis: mood categories (mapped to numeric values for graphing)
- Each data point represents the most frequent mood logged in that week
- Color coding matches mood type (e.g. happy = yellow, anxious = orange, calm = blue)
- Optional toggle: switch between "most frequent mood per week" and "mood log count per week" (total check-ins)

### 8.4 Top moments section

Pulled from MonthlyRecord fields:
- Best single game score across all games that month
- Total coins earned that month
- Total focus minutes logged
- Highest single-day water count and which day

### 8.5 Compare button

Tapping "Compare with another month" → Comparison screen (see Section 9)

---

## 9. Comparison Screen

Allows side-by-side comparison of two months.

### 9.1 Month selection

```
┌─────────────────────────────────────────┐
│  ← Back                    Compare      │
├─────────────────────────────────────────┤
│                                         │
│   Month A            Month B            │
│  ┌──────────┐      ┌──────────┐        │
│  │ [Gloop]  │      │ [Sprout] │        │
│  │  Jan 25  │      │  Feb 25  │        │
│  └──────────┘      └──────────┘        │
│  [ Change ]        [ Change ]           │
│                                         │
└─────────────────────────────────────────┘
```

Month A is pre-filled with the creature the user came from. Month B defaults to the next most recent. Both are changeable via a picker showing all completed months.

### 9.2 Comparison layout (scrollable below selection)

```
┌─────────────────────────────────────────┐
│  HABIT SCORES                Gloop  Sprout│
│  ──────────────────────────────────────  │
│  💧 Water                     88%    72% │
│  ☕ Coffee                    64%    80% │
│  🦷 Teeth                     45%    91% │
│  🚿 Shower                    38%    55% │
│  📚 Focus                     82%    40% │
│  🧹 Tidy                      55%    67% │
│                                         │
│  MOOD                                   │
│  ──────────────────────────────────────  │
│  Dominant           😊 Happy  😴 Tired  │
│                                         │
│  TOP MOMENTS                            │
│  ──────────────────────────────────────  │
│  Best game score    840       1,120      │
│  Coins earned       1,240     980        │
│  Focus time         8h 15m   3h 40m     │
│                                         │
└─────────────────────────────────────────┘
```

- Each row shows the metric label and both months' values side by side
- Higher value is bolded (for numeric comparisons)
- Scrollable vertically

---

## 10. Settings Screen (Tab 3)

```
┌─────────────────────────────────────────┐
│  ⚙️ Settings                            │
│  ─────────────────────────────────────  │
│  DEVICE                                 │
│  Connected: HabiTama-A3F2    🟢         │
│  [ Manage Device ]                      │
│                                         │
│  APP                                    │
│  [ Clear All Data ]                     │
│  [ Export Data (JSON) ]                 │
│                                         │
│  ABOUT                                  │
│  Version 1.0.0                          │
│  [ View Documentation ]                 │
│                                         │
└─────────────────────────────────────────┘
```

### 10.1 Device management sub-screen
- Shows paired device name and connection status
- "Forget Device" button — removes pairing, returns user to onboarding pairing screen
- "Force Sync" button — triggers manual sync attempt if device is in range

### 10.2 Data management
- "Clear All Data" — destructive action with double confirmation. Wipes all SQLite records. Creatures are permanently lost.
- "Export Data (JSON)" — exports all monthly records as a single JSON file to the phone's files system for backup

---

## 11. Navigation Structure (Code Reference)

```javascript
// Root navigator
<NavigationContainer>
  
  // Onboarding stack (shown only if no paired device in DB)
  <Stack.Navigator>
    <Stack.Screen name="Welcome" />
    <Stack.Screen name="BluetoothPermission" />
    <Stack.Screen name="DevicePairing" />
  </Stack.Navigator>

  // Main app (shown after onboarding complete)
  <Tab.Navigator>

    // Farm tab
    <Tab.Screen name="Farm">
      <Stack.Navigator>
        <Stack.Screen name="FarmView" />
        <Stack.Screen name="MonthlyOverview" />
        <Stack.Screen name="Comparison" />
      </Stack.Navigator>
    </Tab.Screen>

    // Collection tab
    <Tab.Screen name="Collection">
      <Stack.Navigator>
        <Stack.Screen name="CollectionGrid" />
        <Stack.Screen name="MonthlyOverview" />  // Shared component
        <Stack.Screen name="Comparison" />        // Shared component
      </Stack.Navigator>
    </Tab.Screen>

    // Settings tab
    <Tab.Screen name="Settings">
      <Stack.Navigator>
        <Stack.Screen name="SettingsMain" />
        <Stack.Screen name="DeviceManagement" />
      </Stack.Navigator>
    </Tab.Screen>

  </Tab.Navigator>

</NavigationContainer>
```

---

## 12. Global State (Zustand Store)

```javascript
const useAppStore = create((set) => ({
  // Device and sync
  pairedDevice: null,           // { name, macAddress }
  syncStatus: 'idle',           // 'idle' | 'connecting' | 'syncing' | 'complete' | 'error'
  lastSyncedAt: null,

  // Data
  monthlyRecords: [],           // Array of all completed MonthlyRecord objects
  currentMonth: null,           // Partial sync data for active month

  // UI
  selectedRecord: null,         // Currently viewed MonthlyRecord (for Overview screen)
  compareRecordA: null,         // First record for comparison
  compareRecordB: null,         // Second record for comparison

  // Actions
  setSelectedRecord: (record) => set({ selectedRecord: record }),
  setSyncStatus: (status) => set({ syncStatus: status }),
  addMonthlyRecord: (record) => set((state) => ({
    monthlyRecords: [record, ...state.monthlyRecords]
  })),
  updateCurrentMonth: (data) => set({ currentMonth: data }),
}));
```

---

## 13. Sprite Asset Pipeline

The Farm App shares the same sprite assets used on the device. All sprites stored on the device's SD card must also be bundled with the app or downloaded from a hosted source.

### 13.1 Asset delivery options

**Option A — Bundled assets (recommended for v1):**
All sprite images are bundled directly inside the React Native app binary. Simple and works offline. Drawback: increases app download size.

**Option B — Remote assets:**
Sprites hosted on a CDN or simple file server, downloaded and cached on first use. Enables adding new market items or overlays without a full app update. More complex to implement.

**Recommendation:** Bundle assets in v1 for simplicity. Migrate to remote assets when the item catalog grows large enough to justify it.

### 13.2 Asset format for React Native
- Convert all BMP sprite files from the device to PNG for React Native compatibility
- Maintain the same naming convention as the device SD card structure
- Transparency (alpha channel) required for all creature, overlay, and item sprites

---

## 14. Platform Notes

### iOS
- Bluetooth permission prompt must explain usage clearly in Info.plist (`NSBluetoothAlwaysUsageDescription`)
- Background BLE scanning not used — sync requires app to be in foreground
- App Store submission will require privacy disclosure for Bluetooth usage

### Android
- Bluetooth permissions: `BLUETOOTH_SCAN` and `BLUETOOTH_CONNECT` (Android 12+)
- Location permission may be required for BLE scanning on older Android versions
- Background BLE available on Android but intentionally not used in v1 for parity with iOS

---

## 15. Document Map

| Document | Topic | Status |
|---|---|---|
| Doc 1 | Core Device Architecture | Complete |
| Doc 2 | UI, Navigation, and Input Mapping | Complete |
| Doc 3 | Habit System, Creature Needs, and Overlays | Complete |
| Doc 4 | Games, Currency, and Carnival | Complete |
| Doc 5 | Market, Cosmetics, and Item System | Complete |
| **Doc 6** | **Phone App (React Native) and Sync** | **This document** |

---

## Appendix: Future Considerations (Out of Scope for v1)

The following features were discussed but are intentionally deferred beyond v1:

- Simon Says game implementation
- Mini Jumps game implementation
- Remote sprite asset delivery via CDN
- Push notifications for sync events
- Social features (sharing creature cards, leaderboard comparisons between users)
- iCloud / Google Drive backup for creature records
- Apple Watch or Android Wear companion
- Additional equipment slots (shoes, back accessory)
- Difficulty levels for games with higher coin rewards
- Retroactive cycle data entry from the phone app
