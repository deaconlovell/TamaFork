#include "items.h"
#include <string.h>
#include "hal.h"
#include "wallet.h"
#include "room.h"
#include "market_data.h"

// Prices are the spec's (18.3); ids too, where the spec has the item. In shelf order; the shop
// expansion (decision 129, ids 70 on) gave some old ones new pictures, keeping their ids.
static const Item ITEMS[] = {
  // Hats
  {70, "Witch Hat", IK_HEAD, 150, ART_WITCH_HAT, -1},
  {71, "Cowboy Hat", IK_HEAD, 125, ART_COWBOY_HAT, -1},
  {72, "Pom Beanie", IK_HEAD, 75, ART_BEANIE, -1},
  {73, "Bunny Ears", IK_HEAD, 100, ART_BUNNY_EARS, -1},
  {74, "Cat Ears", IK_HEAD, 100, ART_CAT_EARS, -1},
  {75, "Halo", IK_HEAD, 200, ART_HALO, -1},
  {76, "Devil Horns", IK_HEAD, 150, ART_DEVIL_HORNS, -1},
  {77, "Chef Hat", IK_HEAD, 100, ART_CHEF_HAT, -1},
  {78, "Pirate Hat", IK_HEAD, 175, ART_PIRATE_HAT, -1},
  {79, "Mushroom Cap", IK_HEAD, 125, ART_MUSHROOM_CAP, -1},
  {80, "Frog Bucket Hat", IK_HEAD, 150, ART_FROG_HAT, -1},
  {81, "Tiara", IK_HEAD, 250, ART_TIARA, -1},
  {82, "Propeller Cap", IK_HEAD, 100, ART_PROPELLER_CAP, -1},
  {83, "Sun Hat", IK_HEAD, 125, ART_SUN_HAT, -1},
  {1, "Party Hat", IK_HEAD, 75, ART_PARTY_HAT, -1},
  {3, "Top Hat", IK_HEAD, 200, ART_TOP_HAT, -1},
  {84, "Beret", IK_HEAD, 100, ART_BERET, -1},
  {85, "Hair Bow", IK_HEAD, 75, ART_HAIR_BOW, -1},
  {4, "Flower Crown", IK_HEAD, 150, ART_FLOWER_CROWN, -1},
  {86, "Headphones", IK_HEAD, 175, ART_HEADPHONES, -1},
  {5, "Crown", IK_HEAD, 300, ART_CROWN, -1},
  // Glasses
  {87, "Star Glasses", IK_EYES, 100, ART_STAR_GLASSES, -1},
  {88, "Round Specs", IK_EYES, 75, ART_ROUND_SPECS, -1},
  {89, "Monocle", IK_EYES, 125, ART_MONOCLE, -1},
  {90, "Pixel Shades", IK_EYES, 150, ART_PIXEL_SHADES, -1},
  {91, "Sleep Mask", IK_EYES, 75, ART_SLEEP_MASK, -1},
  {92, "Eyepatch", IK_EYES, 75, ART_EYEPATCH, -1},
  {93, "Snorkel Mask", IK_EYES, 100, ART_GOGGLES, -1},
  {94, "Cat-Eye Glasses", IK_EYES, 125, ART_CAT_EYE_GLASSES, -1},
  {95, "3D Glasses", IK_EYES, 75, ART_GLASSES_3D, -1},
  {96, "Aviators", IK_EYES, 150, ART_AVIATORS, -1},
  {2, "Sunglasses", IK_EYES, 75, ART_SUNGLASSES, -1},
  {47, "Heart Glasses", IK_EYES, 75, ART_HEART_GLASSES, -1},
  // Neckwear
  {97, "Pearl Necklace", IK_NECK, 200, ART_PEARLS, -1},
  {98, "Spiked Collar", IK_NECK, 125, ART_SPIKE_COLLAR, -1},
  {99, "Bandana", IK_NECK, 75, ART_BANDANA, -1},
  {100, "Bell Collar", IK_NECK, 100, ART_BELL_COLLAR, -1},
  {101, "Flower Lei", IK_NECK, 100, ART_LEI, -1},
  {102, "Necktie", IK_NECK, 100, ART_NECKTIE, -1},
  {103, "Heart Locket", IK_NECK, 175, ART_LOCKET, -1},
  {8, "Bow Tie", IK_NECK, 75, ART_BOW_TIE, -1},
  {6, "Cosy Scarf", IK_NECK, 100, ART_SCARF, -1},
  {104, "Candy Necklace", IK_NECK, 75, ART_CANDY_NECKLACE, -1},
  {7, "Gold Chain", IK_NECK, 150, ART_GOLD_CHAIN, -1},
  // Things to hold
  {105, "Heart Balloon", IK_HELD, 75, ART_BALLOON, -1},
  {106, "Star Wand", IK_HELD, 150, ART_WAND, -1},
  {107, "Toy Sword", IK_HELD, 100, ART_FOAM_SWORD, -1},
  {108, "Bouquet", IK_HELD, 125, ART_BOUQUET, -1},
  {109, "Boba Tea", IK_HELD, 75, ART_BOBA, -1},
  {110, "Lollipop", IK_HELD, 50, ART_LOLLIPOP, -1},
  {111, "Ice Cream", IK_HELD, 75, ART_ICE_CREAM, -1},
  {112, "Parasol", IK_HELD, 150, ART_PARASOL, -1},
  {113, "Paper Lantern", IK_HELD, 125, ART_LANTERN, -1},
  {114, "Guitar", IK_HELD, 200, ART_GUITAR, -1},
  {115, "Water Bottle", IK_HELD, 75, ART_WATER_BOTTLE, -1},
  {116, "Coffee Mug", IK_HELD, 75, ART_COFFEE_MUG, -1},
  {117, "Rubber Duck", IK_HELD, 75, ART_RUBBER_DUCK, -1},
  {118, "Cupcake", IK_HELD, 50, ART_CUPCAKE, -1},
  {119, "Sunflower", IK_HELD, 75, ART_SUNFLOWER, -1},
  {120, "Teddy Bear", IK_HELD, 125, ART_TEDDY_BEAR, -1},
  {121, "Bubble Wand", IK_HELD, 75, ART_BUBBLE_WAND, -1},
  {122, "Kite", IK_HELD, 100, ART_KITE, -1},
  // Wall decor
  {123, "Neon Heart", IK_WALLDECOR, 175, ART_NEON_HEART, -1},
  {124, "Round Mirror", IK_WALLDECOR, 150, ART_MIRROR, -1},
  {125, "Pressed Flowers", IK_WALLDECOR, 125, ART_PRESSED_FLOWERS, -1},
  {126, "Rainbow Hanging", IK_WALLDECOR, 150, ART_RAINBOW_HANGING, -1},
  {127, "Little Shelf", IK_WALLDECOR, 125, ART_WALL_SHELF, -1},
  {128, "Cat Poster", IK_WALLDECOR, 100, ART_CAT_POSTER, -1},
  {48, "Wall Clock", IK_WALLDECOR, 125, ART_CLOCK, -1},
  {129, "Wreath", IK_WALLDECOR, 125, ART_WREATH, -1},
  {130, "Sunset Painting", IK_WALLDECOR, 200, ART_SUNSET_PAINTING, -1},
  {131, "Dreamcatcher", IK_WALLDECOR, 150, ART_DREAMCATCHER, -1},
  {40, "Painting", IK_WALLDECOR, 175, ART_PAINTING, -1},
  {49, "Landscape", IK_WALLDECOR, 100, ART_LANDSCAPE, -1},   // older rooms came with it
  // Floor decor
  {132, "Potted Plant", IK_FLOORDECOR, 75, ART_POTTED_PLANT, -1},
  {133, "Bookshelf", IK_FLOORDECOR, 150, ART_BOOKSHELF, -1},
  {134, "Floor Lamp", IK_FLOORDECOR, 250, ART_FLOOR_LAMP, -1},
  {135, "Bean Bag", IK_FLOORDECOR, 125, ART_BEAN_BAG, -1},
  {136, "Fish Tank", IK_FLOORDECOR, 300, ART_FISH_TANK, -1},
  {137, "Lava Lamp", IK_FLOORDECOR, 150, ART_LAVA_LAMP, -1},
  {138, "Armchair", IK_FLOORDECOR, 200, ART_ARMCHAIR, -1},
  {139, "Globe", IK_FLOORDECOR, 150, ART_GLOBE, -1},
  {140, "Gumball Machine", IK_FLOORDECOR, 175, ART_GUMBALL_MACHINE, -1},
  {141, "Toy Chest", IK_FLOORDECOR, 175, ART_TOY_CHEST, -1},
  {36, "Cactus", IK_FLOORDECOR, 100, ART_CACTUS, -1},
  {142, "Piano", IK_FLOORDECOR, 350, ART_PIANO, -1},
  {41, "Beach Ball", IK_FLOORDECOR, 75, ART_BALL, -1},
  {42, "Toy Box", IK_FLOORDECOR, 100, ART_TOY_BOX, -1},
  {43, "Teddy", IK_FLOORDECOR, 125, ART_PLUSH, -1},
  {44, "Arcade Cabinet", IK_FLOORDECOR, 300, ART_ARCADE, -1},
  {66, "Sofa", IK_FURNITURE, 300, ART_FURN_SOFA, 2},       // style: the piece (lamp, TV, sofa, plant)
  {67, "TV", IK_FURNITURE, 250, ART_FURN_TV, 1},
  {68, "Standing Lamp", IK_FURNITURE, 150, ART_FURN_LAMP, 0},
  {69, "Big Plant", IK_FURNITURE, 100, ART_FURN_PLANT, 3},
  // Rugs
  {143, "Mushroom Rug", IK_RUG, 150, ART_RUG_MUSHROOM, -1},
  {144, "Moon Rug", IK_RUG, 150, ART_RUG_MOON, -1},
  {145, "Cherry Rug", IK_RUG, 150, ART_RUG_CHERRY, -1},
  {146, "Cloud Rug", IK_RUG, 150, ART_RUG_CLOUD, -1},
  {147, "Daisy Rug", IK_RUG, 150, ART_RUG_DAISY, -1},
  {51, "Rainbow Rug", IK_RUG, 175, ART_RUG_RAINBOW, -1},
  {148, "Strawberry Rug", IK_RUG, 150, ART_RUG_STRAWBERRY, -1},
  {149, "Star Rug", IK_RUG, 150, ART_RUG_STARRY, -1},
  {50, "Pink Rug", IK_RUG, 100, ART_RUG_PINK, -1},
  {52, "Fluffy Rug", IK_RUG, 125, ART_RUG_SHEEP, -1},
  {53, "Candy Stripe Rug", IK_RUG, 150, ART_RUG_STARS, -1},
  {54, "Flower Rug", IK_RUG, 125, ART_RUG_LEAFY, -1},
  {55, "Diamond Rug", IK_RUG, 100, ART_RUG_CHECKER, -1},
  {56, "Kitty Rug", IK_RUG, 150, ART_RUG_KITTY, -1},
  // Wallpaper
  {21, "Cream", IK_WALLPAPER, 0, -1, 0},
  {22, "Sky Blue", IK_WALLPAPER, 150, -1, 1},
  {23, "Forest Green", IK_WALLPAPER, 150, -1, 2},
  {24, "Dusty Rose", IK_WALLPAPER, 150, -1, 3},
  {25, "Charcoal", IK_WALLPAPER, 150, -1, 4},
  {150, "Candy Stripe", IK_WALLPAPER, 225, -1, 5},
  {151, "Polka Dot", IK_WALLPAPER, 225, -1, 6},
  {152, "Starry Night", IK_WALLPAPER, 300, -1, 7},
  {153, "Floral", IK_WALLPAPER, 275, -1, 8},
  {154, "Brick", IK_WALLPAPER, 225, -1, 9},
  {155, "Gingham", IK_WALLPAPER, 225, -1, 10},
  {156, "Little Hearts", IK_WALLPAPER, 250, -1, 11},
  {157, "Plaid", IK_WALLPAPER, 225, -1, 12},
  {158, "Scallop", IK_WALLPAPER, 225, -1, 13},
  {159, "Ocean Waves", IK_WALLPAPER, 225, -1, 14},
  {160, "Sky Clouds", IK_WALLPAPER, 250, -1, 15},
  {161, "Argyle", IK_WALLPAPER, 225, -1, 16},
  // Floors
  {29, "Hardwood", IK_FLOOR, 0, -1, 0},
  {45, "Honey", IK_FLOOR, 150, -1, 1},
  {46, "Walnut", IK_FLOOR, 150, -1, 2},
  {162, "Checker Tile", IK_FLOOR, 150, -1, 3},
  {163, "Carpet", IK_FLOOR, 175, -1, 4},
  {164, "Grass", IK_FLOOR, 175, -1, 5},
  {165, "Stone", IK_FLOOR, 200, -1, 6},
  {166, "Cloud", IK_FLOOR, 250, -1, 7},
  {167, "Parquet", IK_FLOOR, 175, -1, 8},
  {168, "Terrazzo", IK_FLOOR, 200, -1, 9},
  {169, "Wood Planks", IK_FLOOR, 150, -1, 10},
  {170, "Honey Tile", IK_FLOOR, 175, -1, 11},
  // House paint
  {57, "Mint Siding", IK_SIDING, 0, -1, 0},    // house paint: the cottage as it came
  {58, "Butter Siding", IK_SIDING, 200, -1, 1},
  {59, "Lilac Siding", IK_SIDING, 200, -1, 2},
  {60, "Pink Roof", IK_ROOF, 0, -1, 0},
  {61, "Blueberry Roof", IK_ROOF, 200, -1, 1},
  {62, "Cherry Roof", IK_ROOF, 200, -1, 2},
  {63, "Wooden Gate", IK_GATE, 0, -1, 0},
  {64, "Mint Gate", IK_GATE, 100, -1, 1},
  {65, "Sunny Gate", IK_GATE, 100, -1, 2},
  {171, "Peach Siding", IK_SIDING, 200, -1, 3},
  {172, "Sky Siding", IK_SIDING, 200, -1, 4},
  {173, "Navy Siding", IK_SIDING, 200, -1, 5},
  {174, "Mint Roof", IK_ROOF, 200, -1, 3},
  {175, "Plum Roof", IK_ROOF, 200, -1, 4},
  {176, "Lemon Roof", IK_ROOF, 200, -1, 5},
  {177, "Lilac Gate", IK_GATE, 100, -1, 3},
  {178, "Cherry Gate", IK_GATE, 100, -1, 4},
  {179, "Coral Gate", IK_GATE, 100, -1, 5},
  {180, "Rose Roof", IK_ROOF, 200, -1, 6},
  {181, "Teal Gate", IK_GATE, 100, -1, 6},
};
static const int N = sizeof ITEMS / sizeof ITEMS[0];
static const int DEFAULT_WALL = 21, DEFAULT_FLOOR = 29, DEFAULT_PICTURE = 49, OLD_RUG = 50;   // version 3 gave every room the pink rug
static const int DEFAULT_PAINT[3] = {57, 60, 63};

int itemCount() { return N; }
const Item &itemAt(int i) { return ITEMS[i < 0 ? 0 : i >= N ? N - 1 : i]; }
const Item *itemById(int id) {
  if (id <= 0) return nullptr;
  for (auto &it : ITEMS) if (it.id == id) return &it;
  return nullptr;
}
ShopCat itemCat(const Item &it) {
  switch (it.kind) {
    case IK_HEAD: case IK_EYES: return SC_WEAR;
    case IK_NECK: case IK_HELD: return SC_HELD;
    case IK_WALLPAPER: return SC_WALLPAPER;
    case IK_FLOOR: case IK_RUG: return SC_FLOOR;
    case IK_SIDING: case IK_ROOF: case IK_GATE: return SC_PAINT;
    default: return SC_DECOR;
  }
}
const char *shopCatName(ShopCat c) {
  static const char *const n[SC_COUNT] = {"Hats & glasses", "Neckwear & held", "Decor & toys", "Wallpaper",
                                          "Floors & rugs", "House paint", "Daily specials"};
  return c < SC_COUNT ? n[c] : "?";
}
const char *itemKindName(ItemKind k) {
  static const char *const n[IK_COUNT] = {"Head", "Eyes", "Neck", "Held", "Wallpaper", "Flooring", "Wall", "Floor",
                                          "Rug", "Siding", "Roof", "Gate", "Furniture"};
  return k < IK_COUNT ? n[k] : "?";
}
const char *spotName(DecorSpot s) {
  static const char *const n[SPOT_COUNT] = {"Wall, middle", "Floor, left", "Floor, right", "Wall, right", "Rug",
                                                     "Lamp corner", "TV stand", "Sofa", "Plant corner"};
  return s < SPOT_COUNT ? n[s] : "?";
}

// ---------------------------------------------------------------- inventory
static const char *KEY = "items";
static const uint8_t VERSION = 7;
static Inventory inv;

// how each room thing was adjusted: its own save, so the inventory's layout stays as it is
struct RoomFitRow { uint8_t id, spot; int8_t v[FIT_AXES]; };
struct RoomFits { uint8_t version; RoomFitRow row[64]; };   // id 0 = free
static const char *FIT_KEY = "roomfit";
static RoomFits fits;
static void saveFits() { hal_save(FIT_KEY, &fits, sizeof fits); }
static void clearFits() { memset(&fits, 0, sizeof fits); fits.version = 1; }
static RoomFitRow *fitRow(int id, bool add) {
  if (!id) return nullptr;
  RoomFitRow *open = nullptr;
  for (auto &r : fits.row) {
    if (r.id == id) return &r;
    if (!r.id && !open) open = &r;
  }
  if (!add || !open) return nullptr;
  memset(open, 0, sizeof *open);
  open->id = (uint8_t)id;
  return open;
}

static bool petItem(const Item &it) { return itemIsWorn(it.kind); }
static bool has(int id) { return id > 0 && id < 256 && ((inv.owned[id >> 5] >> (id & 31)) & 1); }
static void own(int id, bool on = true) {
  if (id <= 0 || id >= 256) return;
  if (on) inv.owned[id >> 5] |= 1u << (id & 31);
  else inv.owned[id >> 5] &= ~(1u << (id & 31));
}
static void save() { hal_save(KEY, &inv, sizeof inv); }

static void fresh() {
  memset(&inv, 0, sizeof inv);
  inv.version = VERSION;
  own(DEFAULT_WALL); own(DEFAULT_FLOOR);   // an empty room: no picture, no furniture
  inv.wallpaper = DEFAULT_WALL;
  inv.floor = DEFAULT_FLOOR;
  for (int k = 0; k < 3; k++) { inv.paint[k] = DEFAULT_PAINT[k]; own(DEFAULT_PAINT[k]); }
}

// Older saves keep what was bought and gain what the room came with: version 1 had three
// spots and no fit (the landscape hangs where it was), version 2 four spots and no tilt or rug.
struct InventoryV1 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[3]; };
struct InventoryV2 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[4]; int8_t fit[3][3]; };
// version 3 and 4: as version 5, without the house paint
struct InventoryV4 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[5]; int8_t fit[3][4]; };
// version 5: five spots; the lamp, TV, sofa and plant were built into the room
struct InventoryV5 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[5]; int8_t fit[3][4];
                     uint64_t room2; uint8_t paint[3]; };
// version 6: nine spots, the furniture bought; ids up to 127 and three wear slots
struct InventoryV6 { uint8_t version; uint64_t room, pet; uint8_t wear[3], wallpaper, floor, spot[SPOT_COUNT];
                     int8_t fit[3][4]; uint64_t room2; uint8_t paint[3]; };
static const int FURNITURE[4] = {68, 67, 66, 69};   // SPOT_LAMP.. in order
static void ownBits(uint64_t bits, int from) {
  for (int b = 0; b < 64; b++) if ((bits >> b) & 1) own(from + b);
}
// Everything an old save had, on top of fresh(): owned ids (room below 64, room2 from 64, pet below 64),
// what was worn and its fit, the wallpaper, floor and spots.
static void takeOld(uint64_t room, uint64_t room2, uint64_t pet, const uint8_t *wear, int wallpaper, int floor,
                    const uint8_t *spot, int spots, const int8_t (*fit)[4], int fitAxes) {
  ownBits(room & ~1ULL, 0); ownBits(room2, 64); ownBits(pet & ~1ULL, 0);
  memcpy(inv.wear, wear, 3);
  inv.wallpaper = (uint8_t)wallpaper; inv.floor = (uint8_t)floor;
  memcpy(inv.spot, spot, spots);
  if (fit) for (int k = 0; k < 3; k++) memcpy(inv.fit[k], fit[k], fitAxes);
}
static void keepFurniture() {   // a room from before version 6 keeps the pieces it was built with
  for (int k = 0; k < 4; k++) { own(FURNITURE[k]); inv.spot[SPOT_FURNITURE + k] = (uint8_t)FURNITURE[k]; }
}
static bool upgrade() {
  InventoryV6 o6;
  if (hal_load(KEY, &o6, sizeof o6) == sizeof o6 && o6.version == 6) {
    fresh();
    takeOld(o6.room, o6.room2, o6.pet, o6.wear, o6.wallpaper, o6.floor, o6.spot, SPOT_COUNT, o6.fit, 4);
    memcpy(inv.paint, o6.paint, sizeof inv.paint);
    save();
    return true;
  }
  InventoryV5 o5;
  if (hal_load(KEY, &o5, sizeof o5) == sizeof o5 && o5.version == 5) {
    fresh();
    takeOld(o5.room, o5.room2, o5.pet, o5.wear, o5.wallpaper, o5.floor, o5.spot, 5, o5.fit, 4);
    memcpy(inv.paint, o5.paint, sizeof inv.paint);
    keepFurniture();
    save();
    return true;
  }
  InventoryV4 o4;
  if (hal_load(KEY, &o4, sizeof o4) == sizeof o4 && (o4.version == 3 || o4.version == 4)) {
    if (o4.version == 3) {   // the room no longer comes with a rug: take back the free pink one
      o4.room &= ~(1ULL << OLD_RUG);
      if (o4.spot[SPOT_RUG] == OLD_RUG) o4.spot[SPOT_RUG] = 0;
    }
    fresh();
    takeOld(o4.room | 1ULL << DEFAULT_PICTURE, 0, o4.pet, o4.wear, o4.wallpaper, o4.floor, o4.spot, 5, o4.fit, 4);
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
    o.room = o1.room; o.pet = o1.pet;
    memcpy(o.wear, o1.wear, 3); o.wallpaper = o1.wallpaper; o.floor = o1.floor;
    memcpy(o.spot, o1.spot, 3); o.spot[SPOT_WALL_R] = DEFAULT_PICTURE;
  } else return false;
  fresh();
  int8_t fit[3][4] = {};
  for (int k = 0; k < 3; k++) memcpy(fit[k], o.fit[k], 3);
  takeOld(o.room | 1ULL << DEFAULT_PICTURE, 0, o.pet, o.wear, o.wallpaper, o.floor, o.spot, 4, fit, 4);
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
    const RoomFitRow *f = fitRow(inv.spot[s], false);
    if (f) roomFit(s, f->v[FIT_X] * ROOM_FIT_PX, f->v[FIT_Y] * ROOM_FIT_PX, f->v[FIT_SIZE], f->v[FIT_ROT]);
    else roomFit(s, 0, 0, 0, 0);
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
  if (hal_load(FIT_KEY, &fits, sizeof fits) != sizeof fits || fits.version != 1) clearFits();
  itemsApplyRoom();
  int n = 0;
  for (auto &it : ITEMS) n += itemOwned(it.id);
  hal_log("[items] %d owned\n", n);
}

void itemsReset() { fresh(); save(); clearFits(); saveFits(); itemsApplyRoom(); }
const Inventory &inventory() { return inv; }

bool itemOwned(int id) { return itemById(id) && has(id); }

bool itemBuy(int id) {
  const Item *it = itemById(id);
  if (!it || itemOwned(id)) return false;
  if (!walletSpend(itemPrice(id), it->name)) return false;
  own(id);
  save();
  hal_log("[items] bought %s\n", it->name);
  return true;
}

void itemLend(ItemKind slot) {
  int first = 0;
  for (auto &it : ITEMS) {
    if (it.kind != slot) continue;
    if (itemOwned(it.id)) return;
    if (!first) first = it.id;
  }
  own(first);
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
  RoomFitRow *f = fitRow(id, false);
  if (f && f->spot != s) { f->spot = s; f->v[FIT_X] = f->v[FIT_Y] = 0; saveFits(); }
  itemsApplyRoom();
  return true;
}

bool itemUse(int id) {
  const Item *it = itemById(id);
  if (!it || !itemOwned(id)) return false;
  switch (it->kind) {
    case IK_HEAD: case IK_EYES: case IK_NECK: case IK_HELD: inv.wear[it->kind] = (uint8_t)id; break;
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
  for (int k = 0; k < WEAR_SLOTS; k++) if (inv.wear[k] == id) return true;
  for (int k = 0; k < SPOT_COUNT; k++) if (inv.spot[k] == id) return true;
  for (int k = 0; k < 3; k++) if (inv.paint[k] == id) return true;
  return inv.wallpaper == id || inv.floor == id;
}

void itemTakeOff(ItemKind slot) {
  if (!itemIsWorn(slot)) return;
  inv.wear[slot] = 0;
  save();
}

int itemWorn(ItemKind slot) { return itemIsWorn(slot) ? inv.wear[slot] : 0; }

int itemFitLimit(FitAxis a) { return a == FIT_SIZE ? 6 : a == FIT_ROT ? 36 : 24; }
int itemFit(ItemKind slot, FitAxis a) { return itemIsWorn(slot) && a < FIT_AXES ? inv.fit[slot][a] : 0; }
void itemSetFit(ItemKind slot, FitAxis a, int v) {
  if (!itemIsWorn(slot) || a >= FIT_AXES) return;
  int m = itemFitLimit(a);
  if (a == FIT_ROT) v = ((v + 36) % 72 + 72) % 72 - 36;   // tilt goes all the way round (Ber): -180..175 degrees
  inv.fit[slot][a] = (int8_t)(v < -m ? -m : v > m ? m : v);
  save();
}
void itemFitReset(ItemKind slot) {
  if (!itemIsWorn(slot)) return;
  memset(inv.fit[slot], 0, sizeof inv.fit[slot]);
  save();
}

int itemRoomFit(DecorSpot s, FitAxis a) {
  if (s >= SPOT_COUNT || a >= FIT_AXES) return 0;
  const RoomFitRow *f = fitRow(inv.spot[s], false);
  return f ? f->v[a] : 0;
}
void itemSetRoomFit(DecorSpot s, FitAxis a, int v) {
  int mx, my;
  if (s >= SPOT_COUNT || a >= FIT_AXES || !roomSpotMiddle(s, mx, my)) return;
  RoomFitRow *f = fitRow(inv.spot[s], true);
  if (!f) return;
  int lo = -itemFitLimit(a), hi = -lo;
  if (a == FIT_X) { lo = -(mx - 8) / ROOM_FIT_PX; hi = (SCREEN_W - 8 - mx) / ROOM_FIT_PX; }
  if (a == FIT_Y) { lo = -(my - 40) / ROOM_FIT_PX; hi = (roomHeight() - 8 - my) / ROOM_FIT_PX; }
  if (a == FIT_ROT) v = ((v + 36) % 72 + 72) % 72 - 36;
  f->spot = s;
  f->v[a] = (int8_t)(v < lo ? lo : v > hi ? hi : v);
  saveFits();
  itemsApplyRoom();
}
void itemRoomFitReset(DecorSpot s) {
  RoomFitRow *f = s < SPOT_COUNT ? fitRow(inv.spot[s], false) : nullptr;
  if (!f) return;
  memset(f, 0, sizeof *f);
  saveFits();
  itemsApplyRoom();
}

void itemsNewPet() {
  for (auto &it : ITEMS) if (petItem(it)) own(it.id, false);
  memset(inv.wear, 0, sizeof inv.wear);
  memset(inv.fit, 0, sizeof inv.fit);
  save();
}

// ---------------------------------------------------------------- daily specials
static int priceDay = -1;
void itemSpecials(int day, int out[SPECIALS]) {
  // a shuffle of everything for sale, seeded by the day: the first SPECIALS that differ
  uint32_t h = (uint32_t)day * 2654435761u + 0x9E3779B9u;
  int n = 0, tries = 0;
  while (n < SPECIALS && tries < 400) {
    h ^= h << 13; h ^= h >> 17; h ^= h << 5;
    const Item &it = ITEMS[h % N];
    tries++;
    if (it.price <= 0) continue;
    bool dup = false;
    for (int k = 0; k < n; k++) dup |= out[k] == it.id;
    if (!dup) out[n++] = it.id;
  }
  while (n < SPECIALS) out[n++] = 0;
}
void itemSetDay(int day) { priceDay = day; }
bool itemOnSpecial(int id) {
  if (priceDay < 0 || id <= 0) return false;
  int sp[SPECIALS];
  itemSpecials(priceDay, sp);
  for (int k = 0; k < SPECIALS; k++) if (sp[k] == id) return true;
  return false;
}
int itemPrice(int id) {
  const Item *it = itemById(id);
  if (!it) return 0;
  if (!itemOnSpecial(id)) return it->price;
  return (it->price * (100 - SPECIAL_OFF) / 100 + 2) / 5 * 5;   // to the nearest 5
}

// ---------------------------------------------------------------- the basket
static const int CART_MAX = 24;
static uint8_t cart[CART_MAX];   // item ids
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
  for (int i = 0; i < cartN; i++) t += itemPrice(cart[i]);
  return t;
}
void cartClear() { cartN = 0; }
bool cartPay() {
  if (!cartN || walletCoins() < cartTotal()) return false;
  for (int i = 0; i < cartN; i++) itemBuy(cart[i]);
  hal_log("[items] paid %lu for %d things\n", (unsigned long)cartTotal(), cartN);
  return true;   // the basket keeps its list until cartClear, so "use them now" knows what was bought
}
