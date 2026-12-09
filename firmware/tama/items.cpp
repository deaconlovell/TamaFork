#include "items.h"
#include <string.h>
#include "hal.h"
#include "wallet.h"
#include "room.h"
#include "market_data.h"

// Prices are the spec's (18.3); ids too, where the spec has the item.
static const Item ITEMS[] = {
  {1, "Party Hat", IK_HEAD, 50, ART_PARTY_HAT, -1},
  {3, "Top Hat", IK_HEAD, 100, ART_TOP_HAT, -1},
  {4, "Flower Crown", IK_HEAD, 125, ART_FLOWER_CROWN, -1},
  {5, "Crown", IK_HEAD, 300, ART_CROWN, -1},
  {2, "Sunglasses", IK_EYES, 75, ART_SUNGLASSES, -1},
  {47, "Heart Glasses", IK_EYES, 75, ART_HEART_GLASSES, -1},
  {6, "Scarf", IK_NECK, 75, ART_SCARF, -1},
  {8, "Bow Tie", IK_NECK, 100, ART_BOW_TIE, -1},
  {7, "Gold Chain", IK_NECK, 150, ART_GOLD_CHAIN, -1},
  {40, "Painting", IK_WALLDECOR, 175, ART_PAINTING, -1},
  {48, "Wall Clock", IK_WALLDECOR, 125, ART_CLOCK, -1},
  {41, "Beach Ball", IK_FLOORDECOR, 75, ART_BALL, -1},
  {36, "Cactus", IK_FLOORDECOR, 75, ART_CACTUS, -1},
  {42, "Toy Box", IK_FLOORDECOR, 100, ART_TOY_BOX, -1},
  {43, "Teddy", IK_FLOORDECOR, 125, ART_PLUSH, -1},
  {44, "Arcade Cabinet", IK_FLOORDECOR, 300, ART_ARCADE, -1},
  {21, "Cream", IK_WALLPAPER, 0, -1, 0},
  {22, "Sky Blue", IK_WALLPAPER, 150, -1, 1},
  {23, "Forest Green", IK_WALLPAPER, 150, -1, 2},
  {24, "Dusty Rose", IK_WALLPAPER, 150, -1, 3},
  {25, "Charcoal", IK_WALLPAPER, 150, -1, 4},
  {29, "Hardwood", IK_FLOOR, 0, -1, 0},
  {45, "Honey", IK_FLOOR, 150, -1, 1},
  {46, "Walnut", IK_FLOOR, 150, -1, 2},
};
static const int N = sizeof ITEMS / sizeof ITEMS[0];
static const int DEFAULT_WALL = 21, DEFAULT_FLOOR = 29;

int itemCount() { return N; }
const Item &itemAt(int i) { return ITEMS[i < 0 ? 0 : i >= N ? N - 1 : i]; }
const Item *itemById(int id) {
  for (auto &it : ITEMS) if (it.id == id) return &it;
  return nullptr;
}
ShopCat itemCat(const Item &it) {
  switch (it.kind) {
    case IK_HEAD: case IK_EYES: case IK_NECK: return SC_WEAR;
    case IK_WALLPAPER: return SC_WALLPAPER;
    case IK_FLOOR: return SC_FLOOR;
    default: return SC_DECOR;
  }
}
const char *shopCatName(ShopCat c) {
  static const char *const n[SC_COUNT] = {"Accessories", "Decor & toys", "Wallpaper", "Flooring"};
  return c < SC_COUNT ? n[c] : "?";
}
const char *itemKindName(ItemKind k) {
  static const char *const n[IK_COUNT] = {"Head", "Eyes", "Neck", "Wallpaper", "Flooring", "Wall", "Floor"};
  return k < IK_COUNT ? n[k] : "?";
}
const char *spotName(DecorSpot s) {
  static const char *const n[SPOT_COUNT] = {"Wall", "Floor, left", "Floor, right"};
  return s < SPOT_COUNT ? n[s] : "?";
}

// ---------------------------------------------------------------- inventory
static const char *KEY = "items";
static const uint8_t VERSION = 1;
static Inventory inv;

static uint64_t idBit(int id) { return id > 0 && id < 64 ? 1ULL << id : 0; }
static bool petItem(const Item &it) { return it.kind <= IK_NECK; }
static void save() { hal_save(KEY, &inv, sizeof inv); }

static void fresh() {
  memset(&inv, 0, sizeof inv);
  inv.version = VERSION;
  inv.room = idBit(DEFAULT_WALL) | idBit(DEFAULT_FLOOR);
  inv.wallpaper = DEFAULT_WALL;
  inv.floor = DEFAULT_FLOOR;
}

void itemsApplyRoom() {
  const Item *w = itemById(inv.wallpaper), *f = itemById(inv.floor);
  roomStyle(w ? w->style : 0, f ? f->style : 0);
  for (int s = 0; s < SPOT_COUNT; s++) {
    const Item *it = itemById(inv.spot[s]);
    roomDecor(s, it ? it->art : -1);
  }
}

void itemsBegin() {
  if (hal_load(KEY, &inv, sizeof inv) != sizeof inv || inv.version != VERSION) fresh();
  itemsApplyRoom();
  int n = 0;
  for (auto &it : ITEMS) n += itemOwned(it.id);
  hal_log("[items] %d owned\n", n);
}

void itemsReset() { fresh(); save(); itemsApplyRoom(); }
const Inventory &inventory() { return inv; }

bool itemOwned(int id) {
  const Item *it = itemById(id);
  if (!it) return false;
  return ((petItem(*it) ? inv.pet : inv.room) & idBit(id)) != 0;
}

bool itemBuy(int id) {
  const Item *it = itemById(id);
  if (!it || itemOwned(id)) return false;
  if (!walletSpend(it->price, it->name)) return false;
  (petItem(*it) ? inv.pet : inv.room) |= idBit(id);
  save();
  hal_log("[items] bought %s\n", it->name);
  return true;
}

bool itemFits(int id, DecorSpot s) {
  const Item *it = itemById(id);
  if (!it || s >= SPOT_COUNT) return false;
  return s == SPOT_WALL ? it->kind == IK_WALLDECOR : it->kind == IK_FLOORDECOR;
}

bool itemPlace(DecorSpot s, int id) {
  if (s >= SPOT_COUNT) return false;
  if (id && (!itemOwned(id) || !itemFits(id, s))) return false;
  for (int k = 0; k < SPOT_COUNT; k++)
    if (id && inv.spot[k] == id) inv.spot[k] = 0;  // it moves
  inv.spot[s] = (uint8_t)id;
  save();
  itemsApplyRoom();
  return true;
}

bool itemUse(int id) {
  const Item *it = itemById(id);
  if (!it || !itemOwned(id)) return false;
  switch (it->kind) {
    case IK_HEAD: case IK_EYES: case IK_NECK: inv.wear[it->kind] = (uint8_t)id; break;
    case IK_WALLPAPER: inv.wallpaper = (uint8_t)id; break;
    case IK_FLOOR: inv.floor = (uint8_t)id; break;
    default: {
      if (itemInUse(id)) return true;
      int pick = -1;
      for (int s = 0; s < SPOT_COUNT && pick < 0; s++)
        if (itemFits(id, (DecorSpot)s) && !inv.spot[s]) pick = s;
      for (int s = 0; s < SPOT_COUNT && pick < 0; s++)
        if (itemFits(id, (DecorSpot)s)) pick = s;
      return pick >= 0 && itemPlace((DecorSpot)pick, id);
    }
  }
  save();
  itemsApplyRoom();
  return true;
}

bool itemInUse(int id) {
  if (!id) return false;
  for (int k = 0; k < 3; k++) if (inv.wear[k] == id) return true;
  for (int k = 0; k < SPOT_COUNT; k++) if (inv.spot[k] == id) return true;
  return inv.wallpaper == id || inv.floor == id;
}

void itemTakeOff(ItemKind slot) {
  if (slot > IK_NECK) return;
  inv.wear[slot] = 0;
  save();
}

int itemWorn(ItemKind slot) { return slot <= IK_NECK ? inv.wear[slot] : 0; }

void itemsNewPet() {
  inv.pet = 0;
  memset(inv.wear, 0, sizeof inv.wear);
  save();
}
