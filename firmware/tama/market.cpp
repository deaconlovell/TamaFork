// The Market (spec 18, decision 27): buy accessories for the pet and things for the Living Room.
// Also the Bedroom's wardrobe and the Living Room's Decorate, which put on or place what you own.
#include "market.h"
#include "app.h"
#include "ui.h"
#include "items.h"
#include "wear.h"
#include "wallet.h"
#include "pet.h"
#include "room.h"
#include "sprite.h"
#include "market_data.h"
#include "hal.h"
#include <stdio.h>
#include <string.h>

static const uint16_t STALL_BLUE = 0x4C9F, STALL_DARK = 0x2A3F, CREAM = 0xFFBA, PLUM = 0x3007,
                      SKY = 0x7E7F, GOLD_ROW = 0xFEA9, INK = 0x0000, MINT = 0x5F0D;

static void panel(Canvas &g, int x, int y, int w, int h, uint16_t fill, uint16_t border) {
  g.fillRoundRect(x, y, w, h, 8, border);
  g.fillRoundRect(x + 2, y + 2, w - 4, h - 4, 7, fill);
}
static void awning(Canvas &g, int y, int h) {   // the Market stall's blue and white stripes
  for (int x = 0; x < SCREEN_W; x += 20) {
    g.fillRect(x, y, 10, h, STALL_BLUE);
    g.fillRect(x + 10, y, 10, h, col::WHITE);
  }
  for (int x = 0; x < SCREEN_W; x += 20) {
    g.fillCircle(x + 5, y + h, 5, STALL_BLUE);
    g.fillCircle(x + 15, y + h, 5, col::WHITE);
  }
}
static void backdrop(Canvas &g, const char *title) {
  g.fillScreen(SKY);
  awning(g, HUD_H, 16);
  textCentreOutlined(g, HUD_H + 28, 2, col::WHITE, PLUM, title);
}

// An item's picture fitted in a box of size s centred on (cx, cy).
static void thumb(Canvas &g, const Item &it, int cx, int cy, int s) {
  if (it.kind == IK_WALLPAPER || it.kind == IK_FLOOR) {
    g.fillRect(cx - s / 2 - 1, cy - s / 2 - 1, s + 2, s + 2, INK);
    roomSwatch(g, it.kind == IK_FLOOR, it.style, cx - s / 2, cy - s / 2, s, s);
    return;
  }
  if (it.art < 0) return;
  const MarketArt &m = MARKET_ART[it.art];
  float sc = (float)s / (m.w > m.h ? m.w : m.h);
  if (sc > 2) sc = 2;
  marketArtDraw(g, it.art, cx, cy, sc);
}

static void coinPrice(Canvas &g, int xRight, int y, int price, uint16_t c) {
  char p[12];
  snprintf(p, sizeof p, "%d", price);
  textRight(g, xRight, y, 1, c, p);
  drawCoin(g, xRight - textW(p, 1) - 9, y + 4, 5);
}

// A scrolling list of rows: a thumbnail, a name and something on the right.
struct RowList {
  int sel = 0, top = 0;
  static const int Y0 = 74, RH = 42, SHOWN = 5;
  void clamp(int n) {
    if (sel >= n) sel = n - 1;
    if (sel < 0) sel = 0;
    if (sel < top) top = sel;
    if (sel >= top + SHOWN) top = sel - SHOWN + 1;
  }
  bool turn(Ev e, int n) {
    if (e != EV_CW && e != EV_CCW) return false;
    sel += e == EV_CW ? 1 : -1;
    if (sel < 0) sel = n - 1;
    if (sel >= n) sel = 0;
    clamp(n);
    return true;
  }
  int y(int i) const { return Y0 + (i - top) * RH; }
  bool visible(int i) const { return i >= top && i < top + SHOWN; }
  void frame(Canvas &g, int i) const {
    bool on = i == sel;
    panel(g, 8, y(i), SCREEN_W - 16, RH - 4, on ? GOLD_ROW : CREAM, on ? INK : STALL_BLUE);
  }
  void scrollMarks(Canvas &g, int n) const {
    if (top > 0) g.fillTriangle(SCREEN_W / 2 - 6, Y0 - 3, SCREEN_W / 2 + 6, Y0 - 3, SCREEN_W / 2, Y0 - 9, PLUM);
    if (top + SHOWN < n) {
      int yb = Y0 + SHOWN * RH - 2;
      g.fillTriangle(SCREEN_W / 2 - 6, yb, SCREEN_W / 2 + 6, yb, SCREEN_W / 2, yb + 6, PLUM);
    }
  }
};

// A short message over the screen for a moment.
struct Toast {
  char text[40] = "";
  uint32_t at = 0;
  void show(const char *s) { snprintf(text, sizeof text, "%s", s); at = hal_millis(); }
  bool on() const { return at && hal_millis() - at < 1600; }
  void draw(Canvas &g) const {
    if (!on()) return;
    panel(g, 24, 132, SCREEN_W - 48, 40, PLUM, col::GOLD);
    textCentre(g, 146, 1, col::WHITE, text);
  }
};

// ---------------------------------------------------------------- try-on: the pet wearing it
static void drawPetWearing(Canvas &g, int cx, int groundY, int tryId) {
  const Sprite &s = petSprite();
  if (!petAlive() || !s.loaded || !s.has(ACT_IDLE)) return;
  uint8_t f = s.frameAt(ACT_IDLE, hal_millis());
  g.fillRoundRect(cx - 50, groundY - 4, 100, 8, 4, 0x6C18);   // its shadow
  spriteDraw(g, s, ACT_IDLE, f, cx, groundY, 1);
  wearPreview(tryId);
  wearDraw(g, s, ACT_IDLE, f, cx, groundY, false);
  wearPreview(0);
}

// ---------------------------------------------------------------- buying (spec 18.5)
struct BuyScreen : Screen {
  int id = 0, choice = 0;      // 0 Buy / 1 Cancel, then 0 Use now / 1 Save for later
  bool bought = false;
  Toast toast;
  BuyScreen() : Screen("Buy") {}
  const Item &item() const { return *itemById(id); }
  bool afford() const { return walletCoins() >= item().price; }
  void enter() override { choice = 0; bought = false; toast.at = 0; }
  bool coversScreen() const override { return true; }
  bool zoomable() const override { return false; }
  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    if (e == EV_CW || e == EV_CCW) { choice ^= 1; return true; }
    if (e == EV_A) { app_pop(); return true; }
    if (e != EV_CLICK) return true;
    if (!bought) {
      if (choice == 1 || !afford()) { app_pop(); return true; }
      if (itemBuy(id)) { bought = true; choice = 0; }
      return true;
    }
    if (choice == 0) itemUse(id);
    app_pop();
    return true;
  }
  bool animate(uint32_t now) override {
    static uint32_t last;
    if (now / 100 != last) { last = now / 100; return true; }   // the pet breathes
    return false;
  }
  void draw(Canvas &g) override {
    const Item &it = item();
    backdrop(g, bought ? "Bought!" : it.name);
    bool worn = it.kind <= IK_NECK;
    if (worn && petAlive() && petSprite().loaded) drawPetWearing(g, SCREEN_W / 2, 176, id);
    else {
      panel(g, SCREEN_W / 2 - 52, 70, 104, 104, CREAM, STALL_BLUE);
      thumb(g, it, SCREEN_W / 2, 122, 80);
    }
    char line[48];
    if (bought) {
      snprintf(line, sizeof line, "%s is yours", it.name);
      textCentreOutlined(g, 200, 1, col::WHITE, PLUM, line);
      if (worn && !wearShows()) textCentreOutlined(g, 214, 1, col::GOLD, PLUM, "It shows from adult days");
    } else {
      coinPrice(g, SCREEN_W / 2 + 30, 198, it.price, col::WHITE);
      if (afford()) snprintf(line, sizeof line, "%lu coins left after", (unsigned long)(walletCoins() - it.price));
      else snprintf(line, sizeof line, "Not enough coins (you have %lu)", (unsigned long)walletCoins());
      textCentreOutlined(g, 214, 1, afford() ? col::WHITE : col::GOLD, PLUM, line);
    }
    const char *opt[2];
    if (bought) {
      opt[0] = worn ? "Wear it now" : it.kind >= IK_WALLDECOR ? "Put it out now" : "Use it now";
      opt[1] = "Save for later";
    } else if (afford()) { opt[0] = "Buy"; opt[1] = "Cancel"; }
    else { opt[0] = "Back"; opt[1] = "Back"; }
    int n = (!bought && !afford()) ? 1 : 2;
    for (int k = 0; k < n; k++) {
      int y = 232 + k * 28;
      bool on = k == choice || n == 1;
      panel(g, 40, y, SCREEN_W - 80, 24, on ? GOLD_ROW : CREAM, on ? INK : STALL_BLUE);
      textCentre(g, y + 7, 1, PLUM, opt[k]);
    }
    drawKeys(g, "turn", "pick", "click", "ok", "A", "back");
  }
} buyScreen;

// ---------------------------------------------------------------- one category's items
struct ShopListScreen : Screen {
  ShopCat cat = SC_WEAR;
  int ids[32], n = 0;
  RowList list;
  Toast toast;
  ShopListScreen() : Screen("Shop") {}
  bool coversScreen() const override { return true; }
  bool zoomable() const override { return false; }
  void open(ShopCat c) {
    cat = c; n = 0; list = RowList();
    for (int i = 0; i < itemCount() && n < 32; i++)
      if (itemCat(itemAt(i)) == c && itemAt(i).price > 0) ids[n++] = itemAt(i).id;
  }
  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    if (list.turn(e, n)) return true;
    if (e == EV_A) { app_pop(); return true; }
    if (e == EV_CLICK && n) {
      int id = ids[list.sel];
      const Item *it = itemById(id);
      if (!itemOwned(id)) { buyScreen.id = id; app_push(&buyScreen); }
      else if (itemInUse(id) && it->kind <= IK_NECK) { itemTakeOff(it->kind); toast.show("Taken off"); }
      else if (itemInUse(id)) toast.show("Already in your room");
      else { itemUse(id); toast.show(it->kind <= IK_NECK ? "Wearing it now" : "In your room now"); }
      return true;
    }
    return true;
  }
  bool animate(uint32_t now) override {
    static bool was;
    bool on = toast.on();
    if (on != was) { was = on; return true; }
    (void)now;
    return false;
  }
  void draw(Canvas &g) override {
    backdrop(g, shopCatName(cat));
    for (int i = 0; i < n; i++) {
      if (!list.visible(i)) continue;
      const Item &it = *itemById(ids[i]);
      int y = list.y(i);
      list.frame(g, i);
      thumb(g, it, 32, y + 19, 30);
      textAt(g, 56, y + 9, 1, PLUM, it.name);
      if (it.kind <= IK_NECK) textAt(g, 56, y + 22, 1, col::GREY, itemKindName(it.kind));
      if (itemInUse(it.id)) textRight(g, SCREEN_W - 18, y + 14, 1, MINT, it.kind <= IK_NECK ? "Wearing" : "In use");
      else if (itemOwned(it.id)) textRight(g, SCREEN_W - 18, y + 14, 1, STALL_DARK, "Owned");
      else coinPrice(g, SCREEN_W - 18, y + 14, it.price, walletCoins() >= it.price ? PLUM : 0xB000);
    }
    list.scrollMarks(g, n);
    toast.draw(g);
    const char *act = "look";
    if (n) {
      int id = ids[list.sel];
      const Item *it = itemById(id);
      act = !itemOwned(id) ? "buy" : itemInUse(id) ? (it->kind <= IK_NECK ? "take off" : "-") : it->kind <= IK_NECK ? "wear" : "use";
    }
    drawKeys(g, "turn", "pick", "click", act, "A", "back");
  }
} shopListScreen;

// ---------------------------------------------------------------- the Market's front
struct MarketScreen : Screen {
  RowList list;
  MarketScreen() : Screen("Market") {}
  bool coversScreen() const override { return true; }
  void enter() override { list = RowList(); }
  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    if (list.turn(e, SC_COUNT)) return true;
    if (e == EV_A) { app_pop(); return true; }
    if (e == EV_CLICK) { shopListScreen.open((ShopCat)list.sel); app_push(&shopListScreen); }
    return true;
  }
  void draw(Canvas &g) override {
    backdrop(g, "Market");
    static const int8_t ICON[SC_COUNT] = {ART_CROWN, ART_ARCADE, -1, -1};
    static const char *const WHAT[SC_COUNT] = {"Hats, glasses, neckwear", "For the Living Room",
                                               "For the Living Room", "For the Living Room"};
    for (int i = 0; i < SC_COUNT; i++) {
      int y = list.y(i);
      list.frame(g, i);
      if (ICON[i] >= 0) {
        const MarketArt &m = MARKET_ART[ICON[i]];
        marketArtDraw(g, ICON[i], 32, y + 19, 30.0f / (m.w > m.h ? m.w : m.h));
      } else {
        g.fillRect(17, y + 4, 30, 30, INK);
        roomSwatch(g, i == SC_FLOOR, 1, 18, y + 5, 28, 28);
      }
      textAt(g, 56, y + 9, 1, PLUM, shopCatName((ShopCat)i));
      textAt(g, 56, y + 22, 1, col::GREY, WHAT[i]);
    }
    char line[40];
    snprintf(line, sizeof line, "You have %lu coins", (unsigned long)walletCoins());
    textCentreOutlined(g, 270, 1, col::WHITE, PLUM, line);
    drawKeys(g, "turn", "pick", "click", "open", "A", "outside");
  }
} marketScreen;

// ---------------------------------------------------------------- choosing from what you own
// One list for the wardrobe's slots and the Living Room's spots: the owned items that fit,
// and a first row that empties it.
struct PickScreen : Screen {
  enum Mode : uint8_t { WEAR, SPOT, WALLPAPER, FLOOR } mode = WEAR;
  int which = 0;                 // the wear slot (ItemKind) or decor spot
  int ids[32], n = 0;            // ids[0] = 0: take off / empty (not for wallpaper and floor)
  RowList list;
  PickScreen() : Screen("Pick") {}
  bool coversScreen() const override { return true; }
  bool zoomable() const override { return false; }
  bool fits(const Item &it) const {
    switch (mode) {
      case WEAR: return it.kind == which;
      case SPOT: return itemFits(it.id, (DecorSpot)which);
      case WALLPAPER: return it.kind == IK_WALLPAPER;
      default: return it.kind == IK_FLOOR;
    }
  }
  int current() const {
    const Inventory &v = inventory();
    switch (mode) {
      case WEAR: return itemWorn((ItemKind)which);
      case SPOT: return v.spot[which];
      case WALLPAPER: return v.wallpaper;
      default: return v.floor;
    }
  }
  void open(Mode m, int w) {
    mode = m; which = w; n = 0; list = RowList();
    if (m == WEAR || m == SPOT) ids[n++] = 0;
    for (int i = 0; i < itemCount() && n < 32; i++) {
      const Item &it = itemAt(i);
      if (fits(it) && itemOwned(it.id)) ids[n++] = it.id;
    }
    for (int i = 0; i < n; i++) if (ids[i] == current()) list.sel = i;
    list.clamp(n);
  }
  bool owned() const { return n > ((mode == WEAR || mode == SPOT) ? 1 : 0); }
  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    if (owned() && list.turn(e, n)) return true;
    if (e == EV_A) { app_pop(); return true; }
    if (e == EV_CLICK) {
      if (!owned()) { app_pop(); return true; }
      int id = ids[list.sel];
      if (mode == WEAR) { if (id) itemUse(id); else itemTakeOff((ItemKind)which); }
      else if (mode == SPOT) itemPlace((DecorSpot)which, id);
      else itemUse(id);
      app_pop();
    }
    return true;
  }
  bool animate(uint32_t now) override {
    static uint32_t last;
    if (mode == WEAR && now / 100 != last) { last = now / 100; return true; }
    return false;
  }
  void draw(Canvas &g) override {
    char title[32];
    if (mode == WEAR) snprintf(title, sizeof title, "%s", itemKindName((ItemKind)which));
    else if (mode == SPOT) snprintf(title, sizeof title, "%s", spotName((DecorSpot)which));
    else snprintf(title, sizeof title, "%s", mode == WALLPAPER ? "Wallpaper" : "Flooring");
    backdrop(g, title);
    if (!owned()) {
      panel(g, 20, 110, SCREEN_W - 40, 70, CREAM, STALL_BLUE);
      textCentre(g, 128, 1, PLUM, "Nothing owned yet.");
      textCentre(g, 146, 1, PLUM, "Visit the Market!");
      textCentre(g, 160, 1, col::GREY, "(Front Door)");
      drawKeys(g, "A", "back");
      return;
    }
    for (int i = 0; i < n; i++) {
      if (!list.visible(i)) continue;
      int y = list.y(i);
      list.frame(g, i);
      if (!ids[i]) {
        textAt(g, 56, y + 14, 1, PLUM, mode == WEAR ? "Take it off" : "Leave it empty");
        g.drawLine(22, y + 9, 42, y + 29, 0xB000);
        g.drawLine(42, y + 9, 22, y + 29, 0xB000);
      } else {
        const Item &it = *itemById(ids[i]);
        thumb(g, it, 32, y + 19, 30);
        textAt(g, 56, y + 14, 1, PLUM, it.name);
      }
      if (ids[i] == current()) textRight(g, SCREEN_W - 18, y + 14, 1, MINT, "now");
    }
    list.scrollMarks(g, n);
    drawKeys(g, "turn", "pick", "click", "choose", "A", "back");
  }
} pickScreen;

// ---------------------------------------------------------------- adjusting the fit by hand
// Turn moves the accessory, click picks what turning does (left/right, up/down, size),
// B goes to the next thing worn, a long click puts it back where it was worked out. Saved as it changes.
struct FitScreen : Screen {
  int slot = 0, axis = FIT_X;
  FitScreen() : Screen("Adjust fit") {}
  bool coversScreen() const override { return true; }
  bool zoomable() const override { return false; }
  // the first worn slot from `from` on; false if nothing is worn
  bool open(int from) {
    for (int k = 0; k < 3; k++) {
      int s = (from + k) % 3;
      if (itemWorn((ItemKind)s)) { slot = s; axis = FIT_X; return true; }
    }
    return false;
  }
  bool event(Ev e) override {
    ItemKind k = (ItemKind)slot;
    if (e == EV_CW || e == EV_CCW) {
      int d = e == EV_CW ? 1 : -1;
      if (axis == FIT_X) {   // the screen's left/right; saved as "forward" so it turns with the pet
        const Sprite &s = petSprite();
        if (s.loaded && spriteFacesLeft(s, ACT_IDLE)) d = -d;
      } else if (axis == FIT_Y) d = -d;   // turning right lifts it
      itemSetFit(k, (FitAxis)axis, itemFit(k, (FitAxis)axis) + d);
      return true;
    }
    if (e == EV_CLICK) { axis = (axis + 1) % FIT_AXES; return true; }
    if (e == EV_LONG_CLICK) { itemFitReset(k); return true; }
    if (e == EV_B) { open(slot + 1); return true; }
    if (e == EV_A) { app_pop(); return true; }
    return true;
  }
  bool animate(uint32_t now) override {
    static uint32_t last;
    if (now / 100 != last) { last = now / 100; return true; }
    return false;
  }
  void draw(Canvas &g) override {
    backdrop(g, "Adjust fit");
    drawPetWearing(g, SCREEN_W / 2, 196, 0);
    const Item *it = itemById(itemWorn((ItemKind)slot));
    panel(g, 8, 206, SCREEN_W - 16, 84, CREAM, STALL_BLUE);
    if (it) {
      thumb(g, *it, 30, 222, 22);
      textAt(g, 48, 218, 1, PLUM, it->name);
      textRight(g, SCREEN_W - 18, 218, 1, col::GREY, itemKindName((ItemKind)slot));
    }
    static const char *const NAME[FIT_AXES] = {"Left/right", "Up/down", "Size"};
    for (int a = 0; a < FIT_AXES; a++) {
      int x = 11 + a * 74, y = 238;
      bool on = a == axis;
      panel(g, x, y, 70, 30, on ? GOLD_ROW : CREAM, on ? INK : STALL_BLUE);
      textAt(g, x + 35 - textW(NAME[a], 1) / 2, y + 5, 1, on ? INK : col::GREY, NAME[a]);
      char v[12];
      int n = itemFit((ItemKind)slot, (FitAxis)a);
      if (a == FIT_Y) n = -n;   // shown as on screen: + is right and up
      if (a == FIT_X && petSprite().loaded && spriteFacesLeft(petSprite(), ACT_IDLE)) n = -n;
      if (a == FIT_SIZE) snprintf(v, sizeof v, "%d%%", 100 + 10 * n);
      else if (n) snprintf(v, sizeof v, "%+d", n);
      else snprintf(v, sizeof v, "auto");
      textAt(g, x + 35 - textW(v, 1) / 2, y + 17, 1, PLUM, v);
    }
    textCentre(g, 274, 1, col::GREY, "Hold click: back to automatic");
    drawKeys(g, "turn", "move", "click", "switch", "B", "next", "A", "done");
  }
} fitScreen;

// ---------------------------------------------------------------- the wardrobe (spec 18.6)
struct WardrobeScreen : Screen {
  int sel = 0;
  WardrobeScreen() : Screen("Wardrobe") {}
  bool coversScreen() const override { return true; }
  void enter() override { sel = 0; }
  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    if (e == EV_CW) { sel = (sel + 1) % 3; return true; }
    if (e == EV_CCW) { sel = (sel + 2) % 3; return true; }
    if (e == EV_A) { app_pop(); return true; }
    if (e == EV_CLICK) { pickScreen.open(PickScreen::WEAR, sel); app_push(&pickScreen); }
    if (e == EV_B && fitScreen.open(sel)) app_push(&fitScreen);
    return true;
  }
  bool animate(uint32_t now) override {
    static uint32_t last;
    if (now / 100 != last) { last = now / 100; return true; }
    return false;
  }
  void draw(Canvas &g) override {
    backdrop(g, "Wardrobe");
    drawPetWearing(g, SCREEN_W / 2, 170, 0);
    if (!wearShows()) textCentreOutlined(g, 176, 1, col::GOLD, PLUM, "Shows on Home from adult days");
    for (int i = 0; i < 3; i++) {
      int y = 192 + i * 32;
      bool on = i == sel;
      panel(g, 8, y, SCREEN_W - 16, 28, on ? GOLD_ROW : CREAM, on ? INK : STALL_BLUE);
      textAt(g, 18, y + 10, 1, col::GREY, itemKindName((ItemKind)i));
      const Item *it = itemById(itemWorn((ItemKind)i));
      if (it) {
        thumb(g, *it, 84, y + 14, 22);
        textAt(g, 102, y + 10, 1, PLUM, it->name);
      } else textAt(g, 102, y + 10, 1, col::GREY, "[ empty ]");
    }
    drawKeys(g, "turn", "pick", "click", "change", "B", "fit", "A", "back");
  }
} wardrobeScreen;

// ---------------------------------------------------------------- Living Room: Decorate
// The room as it is, with the three spots, the wallpaper and the flooring to choose.
struct DecorateScreen : Screen {
  int sel = 0;   // the spots, then wallpaper, then flooring
  static const int N = SPOT_COUNT + 2;
  // left to right along the wall, then the floor
  static constexpr DecorSpot ORDER[SPOT_COUNT] = {SPOT_WALL, SPOT_WALL_R, SPOT_FLOOR_L, SPOT_FLOOR_R};
  DecorateScreen() : Screen("Decorate") {}
  bool coversScreen() const override { return true; }
  void enter() override { sel = 0; }
  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    if (e == EV_CW) { sel = (sel + 1) % N; return true; }
    if (e == EV_CCW) { sel = (sel + N - 1) % N; return true; }
    if (e == EV_A) { app_pop(); return true; }
    if (e == EV_CLICK) {
      if (sel < SPOT_COUNT) pickScreen.open(PickScreen::SPOT, ORDER[sel]);
      else pickScreen.open(sel == SPOT_COUNT ? PickScreen::WALLPAPER : PickScreen::FLOOR, 0);
      app_push(&pickScreen);
    }
    return true;
  }
  bool animate(uint32_t now) override {
    static uint32_t last;
    if (now / 120 != last) { last = now / 120; return true; }
    return false;
  }
  void draw(Canvas &g) override {
    Light light = app_time_ok() ? lightAt(app_now()) : LIGHT_DAY;
    roomDraw(g, HUD_H, light);
    // a bobbing marker over the chosen place
    static const int16_t AT[N][2] = {{116, 104}, {194, 54}, {26, 222}, {170, 222}, {150, 40}, {120, 236}};
    int bob = (int)((hal_millis() / 120) % 6);
    bob = bob < 3 ? bob : 6 - bob;
    int x = AT[sel][0], y = AT[sel][1] + HUD_H + bob * 2;
    g.fillTriangle(x - 11, y - 2, x + 11, y - 2, x, y + 12, INK);
    g.fillTriangle(x - 8, y, x + 8, y, x, y + 9, col::GOLD);
    const Inventory &v = inventory();
    const char *what = sel < SPOT_COUNT ? spotName(ORDER[sel]) : sel == SPOT_COUNT ? "Wallpaper" : "Flooring";
    int id = sel < SPOT_COUNT ? v.spot[ORDER[sel]] : sel == SPOT_COUNT ? v.wallpaper : v.floor;
    const Item *it = itemById(id);
    panel(g, 20, HUD_H + 6, SCREEN_W - 40, 44, CREAM, STALL_BLUE);
    textCentre(g, HUD_H + 13, 1, col::GREY, what);
    textCentre(g, HUD_H + 28, 1, PLUM, it ? it->name : "[ empty ]");
    drawKeys(g, "turn", "pick", "click", "change", "A", "back");
  }
} decorateScreen;

Screen *scrMarket = &marketScreen;
Screen *scrWardrobe = &wardrobeScreen;
Screen *scrDecorate = &decorateScreen;
