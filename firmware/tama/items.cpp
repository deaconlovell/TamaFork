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
  {49, "Landscape", IK_WALLDECOR, 100, ART_LANDSCAPE, -1},   // older rooms came with it
  {66, "Sofa", IK_FURNITURE, 300, ART_FURN_SOFA, 2},       // style: the piece (lamp, TV, sofa, plant)
  {67, "TV", IK_FURNITURE, 250, ART_FURN_TV, 1},
  {68, "Standing Lamp", IK_FURNITURE, 150, ART_FURN_LAMP, 0},
  {69, "Big Plant", IK_FURNITURE, 100, ART_FURN_PLANT, 3},
  {50, "Pink Rug", IK_RUG, 100, ART_RUG_PINK, -1},
  {51, "Rainbow Rug", IK_RUG, 125, ART_RUG_RAINBOW, -1},
  {52, "Fluffy Rug", IK_RUG, 125, ART_RUG_SHEEP, -1},
  {53, "Candy Stripe Rug", IK_RUG, 150, ART_RUG_STARS, -1},
  {54, "Flower Rug", IK_RUG, 125, ART_RUG_LEAFY, -1},
  {55, "Diamond Rug", IK_RUG, 100, ART_RUG_CHECKER, -1},
  {56, "Kitty Rug", IK_RUG, 150, ART_RUG_KITTY, -1},
  {21, "Cream", IK_WALLPAPER, 0, -1, 0},
  {22, "Sky Blue", IK_WALLPAPER, 150, -1, 1},
  {23, "Forest Green", IK_WALLPAPER, 150, -1, 2},
  {24, "Dusty Rose", IK_WALLPAPER, 150, -1, 3},
  {25, "Charcoal", IK_WALLPAPER, 150, -1, 4},
  {57, "Mint Siding", IK_SIDING, 0, -1, 0},    // house paint: the cottage as it came
  {58, "Butter Siding", IK_SIDING, 200, -1, 1},
  {59, "Lilac Siding", IK_SIDING, 200, -1, 2},
  {60, "Pink Roof", IK_ROOF, 0, -1, 0},
  {61, "Blueberry Roof", IK_ROOF, 200, -1, 1},
  {62, "Cherry Roof", IK_ROOF, 200, -1, 2},
  {63, "Wooden Gate", IK_GATE, 0, -1, 0},
  {64, "Mint Gate", IK_GATE, 100, -1, 1},
  {65, "Sunny Gate", IK_GATE, 100, -1, 2},
  {29, "Hardwood", IK_FLOOR, 0, -1, 0},
  {45, "Honey", IK_FLOOR, 150, -1, 1},
  {46, "Walnut", IK_FLOOR, 150, -1, 2},
};
static const int N = sizeof ITEMS / sizeof ITEMS[0];
static const int DEFAULT_WALL = 21, DEFAULT_FLOOR = 29, DEFAULT_PICTURE = 49, OLD_RUG = 50;   // version 3 gave every room the pink rug
static const int DEFAULT_PAINT[3] = {57, 60, 63};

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
    case IK_FLOOR: case IK_RUG: return SC_FLOOR;
    case IK_SIDING: case IK_ROOF: case IK_GATE: return SC_PAINT;
    default: return SC_DECOR;
  }
}
const char *shopCatName(ShopCat c) {
  static const char *const n[SC_COUNT] = {"Accessories", "Decor & toys", "Wallpaper", "Floors & rugs", "House paint"};
  return c < SC_COUNT ? n[c] : "?";
}
const char *itemKindName(ItemKind k) {
  static const char *const n[IK_COUNT] = {"Head", "Eyes", "Neck", "Wallpaper", "Flooring", "Wall", "Floor", "Rug", "Siding", "Roof", "Gate", "Furniture"};
  return k < IK_COUNT ? n[k] : "?";
}
const char *spotName(DecorSpot s) {
  static const char *const n[SPOT_COUNT] = {"Wall, middle", "Floor, left", "Floor, right", "Wall, right", "Rug",
                                                     "Lamp corner", "TV stand", "Sofa", "Plant corner"};
  return s < SPOT_COUNT ? n[s] : "?";
}

// ---------------------------------------------------------------- inventory
static const char *KEY = "items";
static const uint8_t VERSION = 6;
static Inventory inv;

static uint64_t idBit(int id) { return id > 0 && id < 64 ? 1ULL << id : 0; }
static uint64_t idBit2(int id) { return id >= 64 && id < 128 ? 1ULL << (id - 64) : 0; }
static bool petItem(const Item &it) { return it.kind <= IK_NECK; }
static void save() { hal_save(KEY, &inv, sizeof inv); }

static void fresh() {
  memset(&inv, 0, sizeof inv);
  inv.version = VERSION;
  inv.room = idBit(DEFAULT_WALL) | idBit(DEFAULT_FLOOR);   // an empty room: no picture, no furniture
  inv.wallpaper = DEFAULT_WALL;
  inv.floor = DEFAULT_FLOOR;
  for (int k = 0; k < 3; k++) { inv.paint[k] = DEFAULT_PAINT[k]; inv.room |= idBit(DEFAULT_PAINT[k]); }
}

// Older saves keep what was bought and gain what the room came with: version 1 had three
// spots and no fit (the landscape hangs where it was), version 2 four spots and no tilt or rug.
struct InventoryV1 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[3]; };
struct InventoryV2 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[4]; int8_t fit[3][3]; };
// version 3 and 4: as now, without the house paint
struct InventoryV4 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[5]; int8_t fit[3][4]; };
// version 5: five spots; the lamp, TV, sofa and plant were built into the room
struct InventoryV5 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[5]; int8_t fit[3][4];
                     uint64_t room2; uint8_t paint[3]; };
static const int FURNITURE[4] = {68, 67, 66, 69};   // SPOT_LAMP.. in order
static void keepFurniture() {   // a room from before version 6 keeps the pieces it was built with
  for (int k = 0; k < 4; k++) { inv.room2 |= idBit2(FURNITURE[k]); inv.spot[SPOT_FURNITURE + k] = (uint8_t)FURNITURE[k]; }
}
static bool upgrade() {
  InventoryV5 o5;
  if (hal_load(KEY, &o5, sizeof o5) == sizeof o5 && o5.version == 5) {
    fresh();
    inv.room = o5.room; inv.room2 = o5.room2; inv.pet = o5.pet;
    memcpy(inv.wear, o5.wear, sizeof inv.wear);
    inv.wallpaper = o5.wallpaper; inv.floor = o5.floor;
    memcpy(inv.spot, o5.spot, sizeof o5.spot);
    memcpy(inv.fit, o5.fit, sizeof inv.fit);
    memcpy(inv.paint, o5.paint, sizeof inv.paint);
    keepFurniture();
    save();
    return true;
  }
  InventoryV4 o4;
  if (hal_load(KEY, &o4, sizeof o4) == sizeof o4 && (o4.version == 3 || o4.version == 4)) {
    if (o4.version == 3) {   // the room no longer comes with a rug: take back the free pink one
      o4.room &= ~idBit(OLD_RUG);
      if (o4.spot[SPOT_RUG] == OLD_RUG) o4.spot[SPOT_RUG] = 0;
    }
    fresh();
    inv.room |= o4.room | idBit(DEFAULT_PICTURE);
    inv.pet = o4.pet;
    memcpy(inv.wear, o4.wear, sizeof inv.wear);
    inv.wallpaper = o4.wallpaper;
    inv.floor = o4.floor;
    memcpy(inv.spot, o4.spot, sizeof inv.spot);
    memcpy(inv.fit, o4.fit, sizeof inv.fit);
    keepFurniture();
    save();
    return true;
  }
  InventoryV2 o;
  InventoryV1 o1;
  memset(&o, 0, sizeof o);
  if (hal_load(KEY, &o, sizeof o) == sizeof o && o.version == 2) {
    // as it is
  } else if (hal_load(KEY, &o1, sizeof o1) == sizeof o1 && o1.version == 1) {
    memset(&o, 0, sizeof o);
    o.room = o1.room | idBit(DEFAULT_PICTURE); o.pet = o1.pet;
    memcpy(o.wear, o1.wear, 3); o.wallpaper = o1.wallpaper; o.floor = o1.floor;
    memcpy(o.spot, o1.spot, 3); o.spot[SPOT_WALL_R] = DEFAULT_PICTURE;
  } else return false;
  fresh();
  inv.room |= o.room | idBit(DEFAULT_PICTURE);
  inv.pet = o.pet;
  memcpy(inv.wear, o.wear, sizeof inv.wear);
  inv.wallpaper = o.wallpaper;
  inv.floor = o.floor;
  memcpy(inv.spot, o.spot, sizeof o.spot);
  for (int k = 0; k < 3; k++) memcpy(inv.fit[k], o.fit[k], 3);
  keepFurniture();
  save();
  return true;
}

void itemsApplyRoom() {
  const Item *w = itemById(inv.wallpaper), *f = itemById(inv.floor);
  roomStyle(w ? w->style : 0, f ? f->style : 0);
  for (int s = 0; s < SPOT_COUNT; s++) {
    const Item *it = itemById(inv.spot[s]);
    roomDecor(s, it ? it->art : -1);
  }
  uint8_t furniture = 0;   // which of the room's big pieces are set out
  for (int k = 0; k < SPOT_COUNT - SPOT_FURNITURE; k++) {
    const Item *it = itemById(inv.spot[SPOT_FURNITURE + k]);
    if (it && it->kind == IK_FURNITURE) furniture |= 1 << it->style;
  }
  roomFurniture(furniture);
  const Item *p0 = itemById(inv.paint[0]), *p1 = itemById(inv.paint[1]), *p2 = itemById(inv.paint[2]);
  roomHousePaint(p0 ? p0->style : 0, p1 ? p1->style : 0, p2 ? p2->style : 0);
}

void itemsBegin() {
  bool ok = hal_load(KEY, &inv, sizeof inv) == sizeof inv;
  if ((!ok || inv.version != VERSION) && !upgrade()) fresh();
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
  if (petItem(*it)) return (inv.pet & idBit(id)) != 0;
  return ((inv.room & idBit(id)) | (inv.room2 & idBit2(id))) != 0;
}

bool itemBuy(int id) {
  const Item *it = itemById(id);
  if (!it || itemOwned(id)) return false;
  if (!walletSpend(it->price, it->name)) return false;
  if (petItem(*it)) inv.pet |= idBit(id);
  else { inv.room |= idBit(id); inv.room2 |= idBit2(id); }
  save();
  hal_log("[items] bought %s\n", it->name);
  return true;
}

bool itemFits(int id, DecorSpot s) {
  const Item *it = itemById(id);
  if (!it || s >= SPOT_COUNT) return false;
  if (s == SPOT_RUG) return it->kind == IK_RUG;
  if (s >= SPOT_FURNITURE) return it->kind == IK_FURNITURE && it->style == s - SPOT_FURNITURE;
  if (it->kind == IK_FURNITURE) return false;
  return (s == SPOT_WALL || s == SPOT_WALL_R) ? it->kind == IK_WALLDECOR : it->kind == IK_FLOORDECOR;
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
    case IK_SIDING: case IK_ROOF: case IK_GATE: inv.paint[it->kind - IK_SIDING] = (uint8_t)id; break;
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
  for (int k = 0; k < 3; k++) if (inv.paint[k] == id) return true;
  return inv.wallpaper == id || inv.floor == id;
}

void itemTakeOff(ItemKind slot) {
  if (slot > IK_NECK) return;
  inv.wear[slot] = 0;
  save();
}

int itemWorn(ItemKind slot) { return slot <= IK_NECK ? inv.wear[slot] : 0; }

int itemFitLimit(FitAxis a) { return a == FIT_SIZE ? 6 : a == FIT_ROT ? 36 : 24; }
int itemFit(ItemKind slot, FitAxis a) { return slot <= IK_NECK && a < FIT_AXES ? inv.fit[slot][a] : 0; }
void itemSetFit(ItemKind slot, FitAxis a, int v) {
  if (slot > IK_NECK || a >= FIT_AXES) return;
  int m = itemFitLimit(a);
  if (a == FIT_ROT) v = ((v + 36) % 72 + 72) % 72 - 36;   // tilt goes all the way round (Ber): -180..175 degrees
  inv.fit[slot][a] = (int8_t)(v < -m ? -m : v > m ? m : v);
  save();
}
void itemFitReset(ItemKind slot) {
  if (slot > IK_NECK) return;
  memset(inv.fit[slot], 0, sizeof inv.fit[slot]);
  save();
}

void itemsNewPet() {
  inv.pet = 0;
  memset(inv.wear, 0, sizeof inv.wear);
  memset(inv.fit, 0, sizeof inv.fit);
  save();
}

// ---------------------------------------------------------------- the basket
static const int CART_MAX = 24;
static uint8_t cart[CART_MAX];
static int cartN = 0;

bool cartHas(int id) {
  for (int i = 0; i < cartN; i++) if (cart[i] == id) return true;
  return false;
}
bool cartAdd(int id) {
  if (!itemById(id) || itemOwned(id) || cartHas(id) || cartN >= CART_MAX) return false;
  cart[cartN++] = (uint8_t)id;
  return true;
}
void cartRemove(int id) {
  for (int i = 0; i < cartN; i++)
    if (cart[i] == id) { memmove(cart + i, cart + i + 1, cartN - i - 1); cartN--; return; }
}
int cartCount() { return cartN; }
int cartAt(int i) { return i >= 0 && i < cartN ? cart[i] : 0; }
uint32_t cartTotal() {
  uint32_t t = 0;
  for (int i = 0; i < cartN; i++) t += itemById(cart[i])->price;
  return t;
}
void cartClear() { cartN = 0; }
bool cartPay() {
  if (!cartN || walletCoins() < cartTotal()) return false;
  for (int i = 0; i < cartN; i++) itemBuy(cart[i]);
  hal_log("[items] paid %lu for %d things\n", (unsigned long)cartTotal(), cartN);
  return true;   // the basket keeps its list until cartClear, so "use them now" knows what was bought
}
