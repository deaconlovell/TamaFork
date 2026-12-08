# Habit Tamagotchi — Document 5: Market, Cosmetics, and Item System

## Overview

This document defines the full market structure, item catalog, pricing, purchase flow, wardrobe system, room decoration rendering, and how all items persist across the creature lifecycle. It also notes a required update to the Bedroom screen defined in Document 2.

---

## 1. Item Ownership Model

Items fall into two distinct ownership tiers with different persistence rules:

### 1.1 Creature items (monthly)
Clothing, accessories, and handheld items are tied to the active creature. They are purchased for the current creature, render on the creature during the active month, and travel with the creature to the farm app at end of month. When a new creature is born, the wardrobe is empty — all creature items must be re-purchased.

**Creature item categories:** Clothing & Accessories, Handheld Items

### 1.2 Room items (permanent)
Wallpaper, flooring, plants, toys, and decorations belong to the room itself, not the creature. Once purchased they are applied to the room permanently and persist across all creatures indefinitely. A new creature moves into whatever state the room is currently in.

**Room item categories:** Wallpaper, Flooring, Plants & Decorations, Toys

### 1.3 Ownership storage
```
NVS (internal flash):
  - roomWallpaperId       — currently applied wallpaper
  - roomFlooringId        — currently applied flooring

SD card /market/inventory.json:
  - roomDecorations[]     — list of all purchased and placed room item IDs
  - creatureWardrobe[]    — list of all creature items owned by current creature
  - equippedItems{}       — map of slot → item ID for currently equipped creature items
```

---

## 2. Equipment Slot System

The creature has five equipment slots. Each slot can hold one item at a time or remain empty.

| Slot | Label | Body region | Renders on creature |
|---|---|---|---|
| Slot 1 | Hat / Glasses | Head area | Top of creature head |
| Slot 2 | Necklace / Scarf | Neck area | Around creature neck |
| Slot 3 | Shirt | Upper body | Creature torso |
| Slot 4 | Pants | Lower body | Creature legs |
| Slot 5 | Hand / Watch | Hand or wrist | Held in creature hand or on wrist |

**v1 scope note:** All five slots are implemented in v1. Additional slots (e.g. shoes, back accessory) are deferred to future updates.

---

## 3. Item Catalog

Starting catalog contains a small number of items per category. Additional items will be added in future updates. All prices in coins (🪙).

---

### 3.1 Clothing & Accessories
*Creature items — monthly, travel to farm at end of month*

**Hat / Glasses slot:**
| Item | Price | Notes |
|---|---|---|
| Party Hat | 50🪙 | Simple cone hat |
| Sunglasses | 75🪙 | Cool shades |
| Top Hat | 100🪙 | Classic formal hat |
| Flower Crown | 125🪙 | Floral headpiece |
| Crown | 300🪙 | Rare premium item |

**Necklace / Scarf slot:**
| Item | Price | Notes |
|---|---|---|
| Scarf | 75🪙 | Wrapped around neck |
| Gold Chain | 150🪙 | Shiny necklace |
| Bow Tie | 100🪙 | Formal small bow |

**Shirt slot:**
| Item | Price | Notes |
|---|---|---|
| Striped Shirt | 100🪙 | Casual top |
| Cape | 200🪙 | Flowing cape on back |
| Hoodie | 150🪙 | Casual hoodie |

**Pants slot:**
| Item | Price | Notes |
|---|---|---|
| Denim Shorts | 100🪙 | Casual shorts |
| Overalls | 125🪙 | Dungarees |
| Skirt | 100🪙 | Simple skirt |

**Hand / Watch slot:**
| Item | Price | Notes |
|---|---|---|
| Playing Cards | 75🪙 | Held as a fanned deck |
| Purse | 100🪙 | Small handheld bag |
| Pocket Watch | 125🪙 | Held on a chain |
| Cigarette | 150🪙 | Held casually |
| Pocket Knife | 150🪙 | Folded knife |
| Phone | 175🪙 | Creature scrolling on phone |

---

### 3.2 Handheld Items
*Included in Hand/Watch slot above — no separate category needed in v1. Handheld items occupy Slot 5.*

---

### 3.3 Wallpaper
*Room item — permanent, persists across all creatures*

| Item | Price | Notes |
|---|---|---|
| Cream (default) | Free | Default wall color |
| Sky Blue | 150🪙 | Solid color |
| Forest Green | 150🪙 | Solid color |
| Dusty Rose | 150🪙 | Solid color |
| Charcoal | 150🪙 | Solid dark color |
| Brick Pattern | 225🪙 | Illustrated brick texture |
| Floral Wallpaper | 275🪙 | Detailed floral pattern |
| Starry Night | 300🪙 | Deep blue with stars |

---

### 3.4 Flooring
*Room item — permanent, persists across all creatures*

| Item | Price | Notes |
|---|---|---|
| Hardwood (default) | Free | Default floor |
| Tile | 150🪙 | Checkerboard tile |
| Carpet | 175🪙 | Solid carpet texture |
| Grass | 175🪙 | Outdoor-style grass |
| Stone | 200🪙 | Stone slab texture |
| Cloud | 250🪙 | Fluffy cloud floor |

---

### 3.5 Plants & Decorations
*Room item — permanent, renders in room background or foreground*

| Item | Price | Render slot | Notes |
|---|---|---|---|
| Potted Plant | 75🪙 | Foreground left | Small green plant |
| Cactus | 75🪙 | Foreground right | Small cactus |
| Bookshelf | 150🪙 | Background left | Tall bookshelf on wall |
| Floor Lamp | 250🪙 | Background right | Standing lamp |
| Window | 200🪙 | Background center | Framed window with view |
| Painting | 175🪙 | Background left | Framed artwork on wall |

---

### 3.6 Toys
*Room item — permanent, renders in room foreground*

| Item | Price | Render slot | Notes |
|---|---|---|---|
| Ball | 75🪙 | Foreground center | Small bouncy ball on floor |
| Toy Box | 100🪙 | Foreground left | Colorful toy chest |
| Plush Doll | 125🪙 | Foreground center | Small stuffed creature |
| Mini Arcade Cabinet | 300🪙 | Foreground right | Tiny arcade machine |

---

## 4. Room Decoration Rendering

Room decorations render as sprites layered over the room background. The room has defined render slots that items can occupy. Only one item can occupy a given slot at a time; placing a new item in an occupied slot replaces the previous item visually (the old item remains owned and can be swapped back).

### 4.1 Room render slots

```
┌─────────────────────────────────────────┐
│   [BG LEFT]     [BG CENTER]  [BG RIGHT] │  ← Background wall slots
│                                         │
│                                         │
│  [FG LEFT]   [FG CENTER]   [FG RIGHT]   │  ← Foreground floor slots
└─────────────────────────────────────────┘
```

| Slot ID | Position | Eligible item types |
|---|---|---|
| BG_LEFT | Upper left, against wall | Bookshelf, Painting |
| BG_CENTER | Upper center, against wall | Window |
| BG_RIGHT | Upper right, against wall | Floor Lamp |
| FG_LEFT | Lower left, on floor | Potted Plant, Toy Box, Cactus |
| FG_CENTER | Lower center, on floor | Ball, Plush Doll |
| FG_RIGHT | Lower right, on floor | Cactus, Mini Arcade Cabinet |

### 4.2 Full room layer render order

```
Layer 0:  Wallpaper sprite
Layer 1:  Flooring sprite
Layer 2:  Background slot items (BG_LEFT, BG_CENTER, BG_RIGHT)
Layer 3:  Foreground slot items behind creature (FG_LEFT, FG_RIGHT)
Layer 4:  Creature base sprite
Layer 5:  Creature Slot 4 — Pants
Layer 6:  Creature Slot 3 — Shirt
Layer 7:  Creature Slot 2 — Necklace/Scarf
Layer 8:  Creature Slot 1 — Hat/Glasses
Layer 9:  Creature eye/eyebrow mood sprite
Layer 10: Creature Slot 5 — Hand/Watch item
Layer 11: Foreground slot items in front of creature (FG_CENTER)
Layer 12: Habit need bubble (if active)
Layer 13: Screen effect overlays (dirty screen, messy room filter)
Layer 14: HUD
```

**Note:** FG_CENTER items (Ball, Plush Doll) render in front of the creature to give the appearance of the creature being in the room with the object.

---

## 5. Purchase Flow

The full market navigation is defined in Document 2, Section 4.12. This section defines the purchase logic and what happens after a transaction.

### 5.1 Purchase confirmation

When the player selects an item and confirms purchase:

```
1. Check wallet balance ≥ item price
   → If insufficient: show "Not enough coins 🪙" message, return to item browse
   → If sufficient: show purchase confirmation screen

2. Purchase confirmation screen shows:
   - Large item preview sprite
   - Item name and price
   - Projected wallet balance after purchase
   - Options: Buy / Cancel

3. On confirm (Buy):
   - Deduct coins from wallet immediately
   - Add item to appropriate inventory:
     → Creature item: add to creatureWardrobe[]
     → Room item: add to roomInventory[]
   - Show "Equip now?" prompt (see 5.2)

4. On cancel:
   - Return to item browse, no changes
```

### 5.2 Equip prompt (post-purchase)

Immediately after a successful purchase, the player is shown:

```
┌─────────────────────────────────────────┐
│                                         │
│   [ Item preview sprite ]               │
│                                         │
│     Top Hat purchased! 🎩               │
│                                         │
│  ▶ Equip now                            │
│    Save for later                       │
│                                         │
└─────────────────────────────────────────┘
```

- **Equip now:** Item is immediately equipped/applied
  - Creature item: equipped to its slot, renders on creature on home screen
  - Room item (wallpaper/flooring): applied to room immediately
  - Room decoration: placed in its default render slot (can be changed via room management, deferred feature)
- **Save for later:** Item goes to inventory/wardrobe unequipped. Player can equip later via Wardrobe.

---

## 6. Wardrobe System

The Wardrobe is accessible from the Bedroom screen. This requires an update to the Bedroom screen defined in Document 2, Section 4.3.

### 6.1 Updated Bedroom screen

The Bedroom screen now presents two options instead of one:

```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│                                         │
│         [ Bedroom background ]          │
│                                         │
│   ▶  👗  Open Wardrobe                  │
│         🌙  Put creature to sleep        │
│                                         │
└─────────────────────────────────────────┘
```

Encoder rotate toggles between the two options. Encoder click selects. Sleep duration picker behavior unchanged from Document 2.

### 6.2 Wardrobe screen — slot overview

```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│  👗 Wardrobe                            │
│  ─────────────────────────────────────  │
│  ▶ 🎩 Hat / Glasses      [ Top Hat ]    │
│     💎 Necklace / Scarf  [ empty ]      │
│     👕 Shirt             [ Hoodie ]     │
│     👖 Pants             [ empty ]      │
│     ✋ Hand / Watch       [ Phone ]     │
│                                         │
│  [ Button A: Back to Bedroom ]          │
└─────────────────────────────────────────┘
```

- Encoder rotate: scroll through 5 slots
- Encoder click: open inventory for selected slot
- Each slot shows current equipped item or "empty"
- Button A: return to Bedroom screen

### 6.3 Wardrobe screen — slot inventory

When a slot is selected, all owned items for that slot are displayed:

```
┌─────────────────────────────────────────┐
│  HUD                                    │
├─────────────────────────────────────────┤
│  🎩 Hat / Glasses                       │
│  ─────────────────────────────────────  │
│  ▶ [sprite]  Top Hat      ✓ equipped    │
│    [sprite]  Party Hat                  │
│    [sprite]  Crown                      │
│    ─────────────────────────────────    │
│    [ Remove / unequip ]                 │
│                                         │
│  [ Button A: Back to slot overview ]    │
└─────────────────────────────────────────┘
```

- Encoder rotate: scroll through owned items for this slot
- Encoder click on item: equip it (replaces whatever was in slot, immediately renders on creature)
- Encoder click on "Remove / unequip": clears the slot, creature renders without that item
- Currently equipped item marked with ✓
- If no items owned for this slot: shows "Nothing owned yet. Visit the Market!"
- Button A: return to slot overview

### 6.4 Equipping behavior

- Equipping a new item to a slot that already has an item simply swaps them — the old item is not lost, it returns to inventory
- Changes take effect immediately and are visible next time the home screen renders
- No limit to how many times items can be swapped during the month

---

## 7. Item Transfer to Farm App

At end of month, all creature item data is packaged into the MonthlyRecord JSON (Document 1, Section 3.7) and transferred to the phone app via BLE sync.

The following data is included in the creature's permanent record:

```json
"equippedItems": {
  "slot1_hat":     { "itemId": 3,  "name": "Top Hat"       },
  "slot2_neck":    { "itemId": 0,  "name": null             },
  "slot3_shirt":   { "itemId": 8,  "name": "Hoodie"         },
  "slot4_pants":   { "itemId": 0,  "name": null             },
  "slot5_hand":    { "itemId": 14, "name": "Phone"          }
},
"ownedItems": [3, 8, 14, 21],
"wallpaperId": 4,
"flooringId": 2,
"roomDecorations": {
  "BG_LEFT":    7,
  "BG_CENTER":  0,
  "BG_RIGHT":   0,
  "FG_LEFT":    1,
  "FG_CENTER":  5,
  "FG_RIGHT":   0
}
```

The farm app uses this data to render the creature with the correct equipped items and to display the room in its decorated state at the time the creature moved out.

**Room items in the record:** Room decoration data is snapshot at end of month and stored with the creature record for the farm app. This is a read-only snapshot — it does not represent the current state of the device room, which persists separately.

---

## 8. Item ID Reference

All items are referenced by integer IDs throughout the codebase and storage. The master item catalog is stored at `/market/catalog.json` on the SD card. This file is read-only and defines all available items.

```json
{
  "items": [
    { "id": 1,  "name": "Party Hat",       "category": "hat",        "price": 50,  "slot": 1, "permanent": false },
    { "id": 2,  "name": "Sunglasses",      "category": "hat",        "price": 75,  "slot": 1, "permanent": false },
    { "id": 3,  "name": "Top Hat",         "category": "hat",        "price": 100, "slot": 1, "permanent": false },
    { "id": 4,  "name": "Flower Crown",    "category": "hat",        "price": 125, "slot": 1, "permanent": false },
    { "id": 5,  "name": "Crown",           "category": "hat",        "price": 300, "slot": 1, "permanent": false },
    { "id": 6,  "name": "Scarf",           "category": "neck",       "price": 75,  "slot": 2, "permanent": false },
    { "id": 7,  "name": "Gold Chain",      "category": "neck",       "price": 150, "slot": 2, "permanent": false },
    { "id": 8,  "name": "Bow Tie",         "category": "neck",       "price": 100, "slot": 2, "permanent": false },
    { "id": 9,  "name": "Striped Shirt",   "category": "shirt",      "price": 100, "slot": 3, "permanent": false },
    { "id": 10, "name": "Cape",            "category": "shirt",      "price": 200, "slot": 3, "permanent": false },
    { "id": 11, "name": "Hoodie",          "category": "shirt",      "price": 150, "slot": 3, "permanent": false },
    { "id": 12, "name": "Denim Shorts",    "category": "pants",      "price": 100, "slot": 4, "permanent": false },
    { "id": 13, "name": "Overalls",        "category": "pants",      "price": 125, "slot": 4, "permanent": false },
    { "id": 14, "name": "Skirt",           "category": "pants",      "price": 100, "slot": 4, "permanent": false },
    { "id": 15, "name": "Playing Cards",   "category": "hand",       "price": 75,  "slot": 5, "permanent": false },
    { "id": 16, "name": "Purse",           "category": "hand",       "price": 100, "slot": 5, "permanent": false },
    { "id": 17, "name": "Pocket Watch",    "category": "hand",       "price": 125, "slot": 5, "permanent": false },
    { "id": 18, "name": "Cigarette",       "category": "hand",       "price": 150, "slot": 5, "permanent": false },
    { "id": 19, "name": "Pocket Knife",    "category": "hand",       "price": 150, "slot": 5, "permanent": false },
    { "id": 20, "name": "Phone",           "category": "hand",       "price": 175, "slot": 5, "permanent": false },
    { "id": 21, "name": "Cream (default)", "category": "wallpaper",  "price": 0,   "slot": 0, "permanent": true  },
    { "id": 22, "name": "Sky Blue",        "category": "wallpaper",  "price": 150, "slot": 0, "permanent": true  },
    { "id": 23, "name": "Forest Green",    "category": "wallpaper",  "price": 150, "slot": 0, "permanent": true  },
    { "id": 24, "name": "Dusty Rose",      "category": "wallpaper",  "price": 150, "slot": 0, "permanent": true  },
    { "id": 25, "name": "Charcoal",        "category": "wallpaper",  "price": 150, "slot": 0, "permanent": true  },
    { "id": 26, "name": "Brick Pattern",   "category": "wallpaper",  "price": 225, "slot": 0, "permanent": true  },
    { "id": 27, "name": "Floral Wallpaper","category": "wallpaper",  "price": 275, "slot": 0, "permanent": true  },
    { "id": 28, "name": "Starry Night",    "category": "wallpaper",  "price": 300, "slot": 0, "permanent": true  },
    { "id": 29, "name": "Hardwood (default)","category": "flooring", "price": 0,   "slot": 0, "permanent": true  },
    { "id": 30, "name": "Tile",            "category": "flooring",   "price": 150, "slot": 0, "permanent": true  },
    { "id": 31, "name": "Carpet",          "category": "flooring",   "price": 175, "slot": 0, "permanent": true  },
    { "id": 32, "name": "Grass",           "category": "flooring",   "price": 175, "slot": 0, "permanent": true  },
    { "id": 33, "name": "Stone",           "category": "flooring",   "price": 200, "slot": 0, "permanent": true  },
    { "id": 34, "name": "Cloud",           "category": "flooring",   "price": 250, "slot": 0, "permanent": true  },
    { "id": 35, "name": "Potted Plant",    "category": "decor",      "price": 75,  "slot": 0, "permanent": true  },
    { "id": 36, "name": "Cactus",          "category": "decor",      "price": 75,  "slot": 0, "permanent": true  },
    { "id": 37, "name": "Bookshelf",       "category": "decor",      "price": 150, "slot": 0, "permanent": true  },
    { "id": 38, "name": "Floor Lamp",      "category": "decor",      "price": 250, "slot": 0, "permanent": true  },
    { "id": 39, "name": "Window",          "category": "decor",      "price": 200, "slot": 0, "permanent": true  },
    { "id": 40, "name": "Painting",        "category": "decor",      "price": 175, "slot": 0, "permanent": true  },
    { "id": 41, "name": "Ball",            "category": "toy",        "price": 75,  "slot": 0, "permanent": true  },
    { "id": 42, "name": "Toy Box",         "category": "toy",        "price": 100, "slot": 0, "permanent": true  },
    { "id": 43, "name": "Plush Doll",      "category": "toy",        "price": 125, "slot": 0, "permanent": true  },
    { "id": 44, "name": "Mini Arcade",     "category": "toy",        "price": 300, "slot": 0, "permanent": true  }
  ]
}
```

---

## 9. Required Asset List

All market item sprites are stored on the SD card under `/sprites/market/`.

```
/sprites/market/clothing/
  hat_partyhat.bmp
  hat_sunglasses.bmp
  hat_tophat.bmp
  hat_flowercrown.bmp
  hat_crown.bmp
  neck_scarf.bmp
  neck_goldchain.bmp
  neck_bowtie.bmp
  shirt_striped.bmp
  shirt_cape.bmp
  shirt_hoodie.bmp
  pants_denim.bmp
  pants_overalls.bmp
  pants_skirt.bmp
  hand_cards.bmp
  hand_purse.bmp
  hand_pocketwatch.bmp
  hand_cigarette.bmp
  hand_knife.bmp
  hand_phone.bmp

/sprites/market/wallpaper/
  wp_cream.bmp          — 240×(content height) full wall graphic
  wp_skyblue.bmp
  wp_forestgreen.bmp
  wp_dustyrose.bmp
  wp_charcoal.bmp
  wp_brick.bmp
  wp_floral.bmp
  wp_starrynight.bmp

/sprites/market/flooring/
  fl_hardwood.bmp       — 240×(floor strip height) full floor graphic
  fl_tile.bmp
  fl_carpet.bmp
  fl_grass.bmp
  fl_stone.bmp
  fl_cloud.bmp

/sprites/market/decor/
  dc_pottedplant.bmp
  dc_cactus.bmp
  dc_bookshelf.bmp
  dc_floorlamp.bmp
  dc_window.bmp
  dc_painting.bmp
  dc_ball.bmp
  dc_toybox.bmp
  dc_plushdoll.bmp
  dc_miniarcade.bmp

/sprites/market/thumbnails/
  — Small preview versions (48×48) of every item above for use in
    market browse and wardrobe screens
```

---

## 10. Document Map

| Document | Topic | Status |
|---|---|---|
| Doc 1 | Core Device Architecture | Complete |
| Doc 2 | UI, Navigation, and Input Mapping | Complete |
| Doc 3 | Habit System, Creature Needs, and Overlays | Complete |
| Doc 4 | Games, Currency, and Carnival | Complete |
| **Doc 5** | **Market, Cosmetics, and Item System** | **This document** |
| Doc 6 | Phone App (React Native) and Sync | Pending |
