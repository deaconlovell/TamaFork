// The Market's items and what you own (spec 18, decision 27). Pure C++: tested on the desktop.
//
// Accessories belong to the current pet: bought for it, worn by it, wiped when a new pet hatches.
// Wallpaper, flooring and decor belong to the Living Room and stay forever.
#pragma once
#include <stdint.h>

enum ItemKind : uint8_t {
  IK_HEAD, IK_EYES, IK_NECK,         // worn (one of each)
  IK_WALLPAPER, IK_FLOOR,            // the Living Room's colourways (one of each)
  IK_WALLDECOR, IK_FLOORDECOR,       // placed in the Living Room's spots
  IK_RUG,                            // the Living Room's rug (its own spot, under everything)
  IK_SIDING, IK_ROOF, IK_GATE,       // house paint: the cottage's colours (one of each)
  IK_FURNITURE,                      // the Living Room's big pieces, each in its own place (style = which)
  IK_COUNT
};
enum ShopCat : uint8_t { SC_WEAR, SC_DECOR, SC_WALLPAPER, SC_FLOOR, SC_PAINT, SC_COUNT };
// The Living Room's decor spots: two on the wall, two on the floor, the rug (saved: add new ones at the end).
// The furniture places (lamp, TV, sofa, plant) hold only their own piece: a fresh room has none (decision 128).
enum DecorSpot : uint8_t { SPOT_WALL, SPOT_FLOOR_L, SPOT_FLOOR_R, SPOT_WALL_R, SPOT_RUG,
                           SPOT_LAMP, SPOT_TV, SPOT_SOFA, SPOT_PLANT, SPOT_COUNT };
static const int SPOT_FURNITURE = SPOT_LAMP;   // the first furniture place

struct Item {
  uint8_t id;          // the spec's catalog id (provisional): saved, never reuse one
  const char *name;
  ItemKind kind;
  uint16_t price;
  int8_t art;          // its picture in market_data.h, or -1
  int8_t style;        // wallpaper / flooring: the room's colourway; paint: its colour (room.h)
};

int itemCount();
const Item &itemAt(int i);               // in catalog order
const Item *itemById(int id);            // null if unknown
ShopCat itemCat(const Item &it);
const char *shopCatName(ShopCat c);
const char *itemKindName(ItemKind k);    // "Head", "Eyes", ...

struct Inventory {
  uint8_t version;
  uint64_t room;                 // owned room items (bit = id)
  uint64_t pet;                  // owned accessories, this pet's
  uint8_t wear[3];               // worn on head / eyes / neck (item id, 0 = none)
  uint8_t wallpaper, floor;      // item ids
  uint8_t spot[SPOT_COUNT];      // decor in each spot (item id, 0 = none)
  int8_t fit[3][4];              // head / eyes / neck: Ber's nudge (forward, down, size, tilt steps)
  uint64_t room2;                // owned room items with ids 64..127 (bit = id - 64)
  uint8_t paint[3];              // siding, roof, gate (item ids)
};
enum FitAxis : uint8_t { FIT_X, FIT_Y, FIT_SIZE, FIT_ROT, FIT_AXES };
// The manual fit (Wardrobe, Adjust fit): pixels forward / down, size in 10% steps, tilt in
// 5 degree steps (forward = toward the face). Per pet.
int itemFit(ItemKind slot, FitAxis a);
void itemSetFit(ItemKind slot, FitAxis a, int v);   // clamped to the axis's range
void itemFitReset(ItemKind slot);
int itemFitLimit(FitAxis a);

void itemsBegin();
void itemsReset();                     // tests
const Inventory &inventory();
bool itemOwned(int id);
// Buys it: false (nothing changes) if it is owned already or there aren't enough coins.
bool itemBuy(int id);
// Puts it on / in the room: wear it, use the colourway, or place decor (in its first
// free fitting spot, else the first fitting spot). False if not owned.
bool itemUse(int id);
bool itemInUse(int id);
void itemTakeOff(ItemKind slot);       // IK_HEAD / IK_EYES / IK_NECK
// Decor: which items may go in a spot, and putting one there (0 = empty it). An item
// already in another spot moves.
bool itemFits(int id, DecorSpot s);
bool itemPlace(DecorSpot s, int id);
const char *spotName(DecorSpot s);
int itemWorn(ItemKind slot);           // item id or 0
void itemsNewPet();                    // a new pet: its accessories are gone

// The Market's basket: things picked off the shelves, paid for together at the till.
// Kept only while the device is on (not saved). Owned items can't go in.
bool cartAdd(int id);                  // false if owned, unknown, already in or full
void cartRemove(int id);
bool cartHas(int id);
int cartCount();
int cartAt(int i);                     // item id
uint32_t cartTotal();
void cartClear();
// Pays for everything in the basket at once: false (nothing changes) without enough coins.
bool cartPay();
// Sends the Living Room its look (call after any change; itemsBegin does it).
void itemsApplyRoom();
