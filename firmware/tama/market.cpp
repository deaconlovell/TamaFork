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
#include "store_data.h"
#include "hal.h"
#include "games.h"
#include "clock.h"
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
static bool isPaint(const Item &it) { return it.kind >= IK_SIDING && it.kind <= IK_GATE; }
// house paint: a tin of the colour with a picture of the part it's for on its label
static void paintTin(Canvas &g, const Item &it, int cx, int cy, int s) {
  uint16_t c = roomPaintColour(it.kind - IK_SIDING, it.style);
  int w = s * 3 / 4, h = s * 4 / 5, x = cx - w / 2, y = cy - h / 2 + s / 10;
  g.fillRoundRect(x - 1, y - 1, w + 2, h + 2, 4, INK);
  g.fillRoundRect(x, y, w, h, 3, 0xC618);                     // the tin
  g.fillRect(x, y, w, h / 4, c);                              // paint over the rim
  g.fillCircle(x + w / 3, y + h / 4, s / 12 + 1, c);           // a drip
  g.fillRect(x + w / 3 - s / 24, y + h / 4, s / 12 + 1, s / 8, c);
  int lx = x + w / 6, ly = y + h / 2 - 2, lw = w * 2 / 3, lh = h / 2 - 2;
  g.fillRect(lx, ly, lw, lh, col::WHITE);                     // the label
  int mx = lx + lw / 2, my = ly + lh / 2;
  if (it.kind == IK_SIDING) g.fillRect(mx - lw / 3, my - lh / 4, lw * 2 / 3, lh / 2 + 1, c);
  else if (it.kind == IK_ROOF) g.fillTriangle(mx - lw / 3, my + lh / 4, mx + lw / 3, my + lh / 4, mx, my - lh / 3, c);
  else g.fillRoundRect(mx - lw / 6, my - lh / 3, lw / 3 + 1, lh * 2 / 3 + 1, 2, c);
}

static void thumb(Canvas &g, const Item &it, int cx, int cy, int s) {
  if (isPaint(it)) { paintTin(g, it, cx, cy, s); return; }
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

// the 4 am day the shop's prices are for (-1: the clock isn't set, so no specials)
static int today() { return app_time_ok() ? (int)tamaDay(app_now()) : -1; }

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

// ---------------------------------------------------------------- inside the shop (decision 28)
// PixelLab pictures Ber picked: the shop with its cat cashier, and a shelf of nine cubbies.
static void drawStoreArt(Canvas &g, const uint8_t *px, const uint16_t *pal) {
  uint16_t *fb = g.getFramebuffer();
  for (int y = 0; y < STORE_H; y++) {
    uint16_t *row = fb + (HUD_H + y) * SCREEN_W;
    const uint8_t *src = px + y * STORE_W;
    for (int x = 0; x < STORE_W; x++) row[x] = pal[src[x]];
  }
}
static int bob() {   // 0..2..0 for bobbing markers
  int b = (int)((hal_millis() / 120) % 6);
  return b < 3 ? b : 6 - b;
}
static void marker(Canvas &g, int x, int y) {   // a bobbing gold arrow pointing down at (x, y)
  y += bob() * 2;
  g.fillTriangle(x - 11, y - 14, x + 11, y - 14, x, y, INK);
  g.fillTriangle(x - 8, y - 12, x + 8, y - 12, x, y - 3, col::GOLD);
}
// The basket in the top right: how many things and what they come to.
static void basketChip(Canvas &g) {
  char t[16];
  snprintf(t, sizeof t, "%d", cartCount());
  int w = 46 + textW(t, 1);
  int x = SCREEN_W - w - 4, y = HUD_H + 4;
  panel(g, x, y, w, 24, cartCount() ? GOLD_ROW : CREAM, INK);
  // a little basket: a body and a handle
  g.fillRoundRect(x + 8, y + 10, 18, 9, 2, 0x8A22);
  g.drawRoundRect(x + 8, y + 10, 18, 9, 2, INK);
  g.drawLine(x + 11, y + 10, x + 14, y + 5, INK);
  g.drawLine(x + 23, y + 10, x + 20, y + 5, INK);
  g.drawLine(x + 14, y + 5, x + 20, y + 5, INK);
  textAt(g, x + 32, y + 8, 1, PLUM, t);
}
// A speech bubble whose right edge is xr, sized to its words, its tail toward the cat.
static void speech(Canvas &g, int xr, int y, const char *l1, const char *l2 = nullptr) {
  int w = textW(l1, 1);
  if (l2 && textW(l2, 1) > w) w = textW(l2, 1);
  w += 20;
  int x = xr - w;
  int h = l2 ? 36 : 24;
  panel(g, x, y, w, h, col::WHITE, INK);
  g.fillTriangle(x + w - 22, y + h - 2, x + w - 8, y + h - 2, x + w - 4, y + h + 8, INK);   // the tail, to the cat
  g.fillTriangle(x + w - 20, y + h - 3, x + w - 10, y + h - 3, x + w - 6, y + h + 4, col::WHITE);
  textAt(g, x + w / 2 - textW(l1, 1) / 2, y + 7, 1, PLUM, l1);
  if (l2) textAt(g, x + w / 2 - textW(l2, 1) / 2, y + 20, 1, col::GREY, l2);
}

// ---------------------------------------------------------------- trying something on
// From a shelf: the pet wearing it (or the thing itself), its price, and into the basket or out.
struct TryScreen : Screen {
  int id = 0, choice = 0;      // 0 add / remove, 1 back
  TryScreen() : Screen("Try") {}
  const Item &item() const { return *itemById(id); }
  void enter() override { choice = 0; }
  bool coversScreen() const override { return true; }
  bool zoomable() const override { return false; }
  bool event(Ev e) override;
  bool animate(uint32_t now) override {
    static uint32_t last;
    if (now / 100 != last) { last = now / 100; return true; }   // the pet breathes
    return false;
  }
  void draw(Canvas &g) override {
    const Item &it = item();
    backdrop(g, it.name);
    basketChip(g);
    bool worn = itemIsWorn((ItemKind)it.kind);
    if (worn && petAlive() && petSprite().loaded) drawPetWearing(g, SCREEN_W / 2, 176, id);
    else {
      panel(g, SCREEN_W / 2 - 52, 70, 104, 104, CREAM, STALL_BLUE);
      thumb(g, it, SCREEN_W / 2, 122, 80);
    }
    coinPrice(g, SCREEN_W / 2 + 30, 194, itemPrice(id), itemOnSpecial(id) ? col::GOLD : col::WHITE);
    bool in = cartHas(id);
    char line[48];
    uint32_t total = cartTotal() + (in ? 0 : itemPrice(id));
    snprintf(line, sizeof line, "Basket %s %lu, you have %lu", in ? "is" : "would be", (unsigned long)total,
             (unsigned long)walletCoins());
    textCentreOutlined(g, 210, 1, total <= walletCoins() ? col::WHITE : col::GOLD, PLUM, line);
    const char *opt[2] = {in ? "Take out of basket" : "Put in basket", "Back to the shelf"};
    for (int k = 0; k < 2; k++) {
      int y = 236 + k * 28;
      bool on = k == choice;
      panel(g, 36, y, SCREEN_W - 72, 24, on ? GOLD_ROW : CREAM, on ? INK : STALL_BLUE);
      textCentre(g, y + 7, 1, PLUM, opt[k]);
    }
    drawKeys(g, "turn", "pick", "click", "ok", "A", "back");
  }
} tryScreen;

// ---------------------------------------------------------------- a shelf of cubbies
struct ShelfScreen : Screen {
  ShopCat cat = SC_WEAR;
  static const int MAX = 96;   // nine to a page: turning past the ninth goes on to the next
  int ids[MAX], n = 0, sel = 0;
  Toast toast;
  // each cubby's middle and the top of its shelf board, in screen rows
  static int cubX(int i) { static const int16_t X[3] = {51, 120, 190}; return X[i % 3]; }
  static int cubFloor(int i) { static const int16_t Y[3] = {95, 175, 252}; return HUD_H + Y[i / 3]; }
  ShelfScreen() : Screen("Shelf") {}
  bool coversScreen() const override { return true; }
  bool zoomable() const override { return false; }
  void open(ShopCat c) {
    cat = c; n = 0; sel = 0; toast.at = 0;
    if (c == SC_SPECIALS) {   // today's few, wherever they live
      int sp[SPECIALS];
      itemSpecials(today(), sp);
      for (int k = 0; k < SPECIALS; k++) if (sp[k] && today() >= 0) ids[n++] = sp[k];
      return;
    }
    for (int i = 0; i < itemCount() && n < MAX; i++)
      if (itemCat(itemAt(i)) == c && (itemAt(i).price > 0 || c == SC_PAINT)) ids[n++] = itemAt(i).id;   // paint: the house's own colours too, to go back
  }
  bool event(Ev e) override;
  bool animate(uint32_t now) override {
    static uint32_t last;
    if (now / 120 != last) { last = now / 120; return true; }   // the marker bobs
    return false;
  }
  void draw(Canvas &g) override {
    drawStoreArt(g, STORE_SHELF, STORE_PAL_SHELF);
    const int base = sel / 9 * 9, pages = (n + 8) / 9;
    for (int i = base; i < n && i < base + 9; i++) {
      const Item &it = *itemById(ids[i]);
      int cx = cubX(i - base), fl = cubFloor(i - base);
      if (i == sel) g.fillRoundRect(cx - 28, fl - 6, 56, 8, 4, GOLD_ROW);   // a pool of light on the shelf
      if (it.kind == IK_WALLPAPER || it.kind == IK_FLOOR || isPaint(it)) thumb(g, it, cx, fl - 26, 40);
      else if (it.art >= 0) {   // standing on the shelf, as big as the cubby allows
        const MarketArt &m = MARKET_ART[it.art];
        float sc = it.kind == IK_RUG ? 60.0f / m.w : 46.0f / (m.w > m.h ? m.w : m.h);   // rugs: as wide as the cubby
        if (sc > 2) sc = 2;
        marketArtDraw(g, it.art, cx, fl - 3 - (int)(m.h * sc) / 2, sc);
      }
      if (itemOnSpecial(it.id) && !itemOwned(it.id)) {   // on special: a little red sale tag
        g.fillRoundRect(cx - 30, fl - 60, 26, 12, 3, INK);
        g.fillRoundRect(cx - 29, fl - 59, 24, 10, 3, 0xD8A7);
        textAt(g, cx - 27, fl - 57, 1, col::WHITE, "-30");
      }
      if (itemOwned(it.id) || cartHas(it.id)) {   // a tick: yours, or in the basket
        uint16_t c = itemOwned(it.id) ? MINT : col::GOLD;
        g.fillCircle(cx + 24, fl - 52, 7, INK);
        g.fillCircle(cx + 24, fl - 52, 5, c);
      }
    }
    if (pages > 1)   // which page: a dot each, this one gold
      for (int k = 0; k < pages; k++) {
        int x = SCREEN_W / 2 + (2 * k - (pages - 1)) * 7, y = cubFloor(8) + 12;
        g.fillCircle(x, y, 4, INK);
        g.fillCircle(x, y, 2, k == sel / 9 ? col::GOLD : CREAM);
      }
    if (n) {
      const Item &it = *itemById(ids[sel]);
      int cx = cubX(sel % 9), fl = cubFloor(sel % 9);
      marker(g, cx, fl - 60);
      // the tag: under the cubby, or above it on the bottom row
      int tw = 120, tx = cx - tw / 2;
      if (tx < 4) tx = 4;
      if (tx + tw > SCREEN_W - 4) tx = SCREEN_W - 4 - tw;
      int ty = sel % 9 / 3 < 2 ? fl + 4 : fl - 104;
      panel(g, tx, ty, tw, 34, CREAM, INK);
      textBox(g, tx + 6, ty + 6, tw - 12, 1, PLUM, it.name, true, TA_CENTRE);
      if (itemInUse(it.id)) textCentreIn(g, tx, tw, ty + 19, MINT, itemIsWorn((ItemKind)it.kind) ? "Wearing" : "In use");
      else if (itemOwned(it.id)) textCentreIn(g, tx, tw, ty + 19, STALL_DARK, "Yours");
      else if (cartHas(it.id)) textCentreIn(g, tx, tw, ty + 19, 0x8A22, "In your basket");
      else coinPrice(g, tx + tw / 2 + 16, ty + 19, itemPrice(it.id), itemOnSpecial(it.id) ? 0xB000 : PLUM);
    }
    basketChip(g);
    toast.draw(g);
    const char *act = "look";
    if (n) {
      const Item &it = *itemById(ids[sel]);
      act = !itemOwned(it.id) ? "try on" : itemInUse(it.id) ? (itemIsWorn((ItemKind)it.kind) ? "take off" : "-")
                                                             : itemIsWorn((ItemKind)it.kind) ? "wear" : "use";
      if (!itemOwned(it.id) && !itemIsWorn((ItemKind)it.kind)) act = "look";
    }
    drawKeys(g, "turn", "browse", "click", act, "B", "till", "A", "back");
  }
  static void textCentreIn(Canvas &g, int x, int w, int y, uint16_t c, const char *s) {
    textAt(g, x + w / 2 - textW(s, 1) / 2, y, 1, c, s);
  }
} shelfScreen;

// ---------------------------------------------------------------- the till: the cat cashier
struct TillScreen : Screen {
  enum Stage : uint8_t { BASKET, PAID, SHORT } stage = BASKET;
  int sel = 0;      // BASKET: 0 Pay, then each thing (click takes it out); PAID: 0 use now, 1 later
  uint32_t shortBy = 0;
  TillScreen() : Screen("Till") {}
  bool coversScreen() const override { return true; }
  bool zoomable() const override { return false; }
  void enter() override { stage = BASKET; sel = 0; }
  bool event(Ev e) override;
  bool animate(uint32_t now) override {
    static uint32_t last;
    if (now / 120 != last) { last = now / 120; return true; }
    return false;
  }
  void draw(Canvas &g) override {
    drawStoreArt(g, STORE_SHOP, STORE_PAL_SHOP);
    basketChip(g);
    int n = cartCount();
    char a[40], b[40];
    if (stage == PAID) {
      speech(g, 220, HUD_H + 78, "Thank you!", "Come again soon");
    } else if (stage == SHORT) {
      snprintf(b, sizeof b, "%lu more coins", (unsigned long)shortBy);
      speech(g, 220, HUD_H + 78, "Not quite enough:", b);
    } else if (!n) {
      speech(g, 220, HUD_H + 78, "Your basket is empty", "Pick things off the shelves");
    } else {
      speech(g, 220, HUD_H + 78, "Hello! Ready to pay?");
    }
    // the receipt
    int rows = stage == PAID ? 2 : n + 1;
    int top = 0, shown = 4;
    if (stage == BASKET && sel > shown - 1) top = sel - shown + 1;
    int h = 34 + (rows < shown ? rows : shown) * 22;
    int y0 = HINT_Y - 6 - h;
    panel(g, 10, y0, SCREEN_W - 20, h, CREAM, INK);
    if (stage == PAID) {
      textCentre(g, y0 + 8, 1, col::GREY, "Put them on / out now?");
      static const char *const O[2] = {"Yes, use them now", "Later"};
      for (int k = 0; k < 2; k++) {
        int y = y0 + 26 + k * 22;
        if (k == sel) g.fillRoundRect(16, y - 3, SCREEN_W - 32, 20, 5, GOLD_ROW);
        textCentre(g, y + 2, 1, PLUM, O[k]);
      }
    } else {
      snprintf(a, sizeof a, "Basket: %d", n);
      textAt(g, 20, y0 + 8, 1, col::GREY, a);
      snprintf(b, sizeof b, "You have %lu", (unsigned long)walletCoins());
      textRight(g, SCREEN_W - 20, y0 + 8, 1, col::GREY, b);
      for (int r = top; r < rows && r < top + shown; r++) {
        int y = y0 + 26 + (r - top) * 22;
        if (r == sel) g.fillRoundRect(16, y - 3, SCREEN_W - 32, 20, 5, GOLD_ROW);
        if (r == 0) {
          snprintf(a, sizeof a, n ? "Pay" : "Back to the shop");
          textAt(g, 24, y + 2, 1, PLUM, a);
          if (n) coinPrice(g, SCREEN_W - 24, y + 2, (int)cartTotal(), PLUM);
        } else {
          const Item &it = *itemById(cartAt(r - 1));
          thumb(g, it, 30, y + 6, 16);
          textBox(g, 44, y + 2, SCREEN_W - 24 - 44 - 40, 1, PLUM, it.name, r == sel);
          coinPrice(g, SCREEN_W - 24, y + 2, itemPrice(it.id), col::GREY);
        }
      }
    }
    if (stage == PAID) drawKeys(g, "turn", "pick", "click", "ok");
    else if (stage == BASKET && sel > 0) drawKeys(g, "turn", "pick", "click", "take out", "A", "back");
    else drawKeys(g, "turn", "pick", "click", n ? "pay" : "back", "A", "back");
  }
} tillScreen;

bool TillScreen::event(Ev e) {
  if (e == EV_LONG_CLICK) e = EV_CLICK;
  int n = cartCount();
  if (stage == PAID) {
    if (e == EV_CW || e == EV_CCW) { sel ^= 1; return true; }
    if (e == EV_CLICK || e == EV_A) {
      if (e == EV_CLICK && sel == 0)
        for (int i = 0; i < cartCount(); i++) itemUse(cartAt(i));
      cartClear();
      app_pop();
    }
    return true;
  }
  if (e == EV_A) { app_pop(); return true; }
  if (e == EV_CW || e == EV_CCW) {
    stage = BASKET;
    sel = (sel + (e == EV_CW ? 1 : n)) % (n + 1);
    return true;
  }
  if (e != EV_CLICK) return true;
  if (sel > 0) {   // take it out of the basket
    cartRemove(cartAt(sel - 1));
    if (sel > cartCount()) sel = cartCount();
    stage = BASKET;
    return true;
  }
  if (!n) { app_pop(); return true; }
  if (cartPay()) { stage = PAID; sel = 0; }
  else { stage = SHORT; shortBy = cartTotal() - walletCoins(); }
  return true;
}

bool TryScreen::event(Ev e) {
  if (e == EV_LONG_CLICK) e = EV_CLICK;
  if (e == EV_CW || e == EV_CCW) { choice ^= 1; return true; }
  if (e == EV_A) { app_pop(); return true; }
  if (e != EV_CLICK) return true;
  if (choice == 0) {
    bool in = cartHas(id);
    if (in) cartRemove(id); else cartAdd(id);
    shelfScreen.toast.show(in ? "Taken out of the basket" : "In the basket");
  }
  app_pop();
  return true;
}

bool ShelfScreen::event(Ev e) {
  if (e == EV_LONG_CLICK) e = EV_CLICK;
  if ((e == EV_CW || e == EV_CCW) && n) { sel = (sel + (e == EV_CW ? 1 : n - 1)) % n; return true; }
  if (e == EV_A) { app_pop(); return true; }
  if (e == EV_B) { app_push(&tillScreen); return true; }
  if (e == EV_CLICK && n) {
    int id = ids[sel];
    const Item *it = itemById(id);
    if (!itemOwned(id)) { tryScreen.id = id; app_push(&tryScreen); }
    else if (itemInUse(id) && itemIsWorn((ItemKind)it->kind)) { itemTakeOff(it->kind); toast.show("Taken off"); }
    else if (itemInUse(id)) toast.show(isPaint(*it) ? "Already painted" : "Already in your room");
    else { itemUse(id); toast.show(itemIsWorn((ItemKind)it->kind) ? "Wearing it now" : isPaint(*it) ? "Painted!" : "In your room now"); }
  }
  return true;
}

// ---------------------------------------------------------------- the shop: walk up to a spot
struct MarketScreen : Screen {
  const char *music() const override { return "market"; }
  int sel = 0;
  void tourDo(int what) override { if (what >= 0) sel = what; }
  static const int N = SC_COUNT + 1;    // the shelves, then the till
  MarketScreen() : Screen("Market") {}
  bool coversScreen() const override { return true; }
  void enter() override { sel = 0; itemSetDay(today()); }
  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    if (e == EV_CW) { sel = (sel + 1) % N; return true; }
    if (e == EV_CCW) { sel = (sel + N - 1) % N; return true; }
    if (e == EV_A) { outdoorZoomOut(); app_pop(); return true; }
    if (e == EV_B) { app_push(&tillScreen); return true; }
    if (e == EV_CLICK) {
      if (sel < SC_COUNT) { shelfScreen.open((ShopCat)sel); app_push(&shelfScreen); }
      else app_push(&tillScreen);
    }
    return true;
  }
  bool animate(uint32_t now) override {
    static uint32_t last;
    if (now / 120 != last) { last = now / 120; return true; }
    return false;
  }
  void draw(Canvas &g) override {
    drawStoreArt(g, STORE_SHOP, STORE_PAL_SHOP);
    // where each thing is in the picture (screen x, the y the arrow points at)
    static const int16_t AT[N][2] = {{60, 74}, {60, 150}, {125, 96}, {167, 114}, {70, 236}, {24, 196}, {172, 166}, {216, 132}};
    static const char *const WHAT[N] = {"For your pet to wear", "Worn, or held beside it", "For the Living Room",
                                        "For the Living Room", "For the Living Room", "For the house outside",
                                        "A few things, 30% off today", "Pay for your basket"};
    marker(g, AT[sel][0], HUD_H + AT[sel][1] - 4);
    const char *name = sel < SC_COUNT ? shopCatName((ShopCat)sel) : "The till";
    int w = (textW(WHAT[sel], 1) > textW(name, 1) ? textW(WHAT[sel], 1) : textW(name, 1)) + 24;
    panel(g, 6, HUD_H + 4, w, 38, CREAM, STALL_BLUE);
    textAt(g, 6 + w / 2 - textW(name, 1) / 2, HUD_H + 10, 1, PLUM, name);
    textAt(g, 6 + w / 2 - textW(WHAT[sel], 1) / 2, HUD_H + 24, 1, col::GREY, WHAT[sel]);
    basketChip(g);
    drawKeys(g, "turn", "walk", "click", "look", "B", "till", "A", "outside");
  }
} marketScreen;

// ---------------------------------------------------------------- choosing from what you own
// One list for the wardrobe's slots and the Living Room's spots: the owned items that fit,
// and a first row that empties it.
struct PickScreen : Screen {
  enum Mode : uint8_t { WEAR, SPOT, WALLPAPER, FLOOR } mode = WEAR;
  int which = 0;                 // the wear slot (ItemKind) or decor spot
  int ids[64], n = 0;            // ids[0] = 0: take off / empty (not for wallpaper and floor)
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
    for (int i = 0; i < itemCount() && n < 64; i++) {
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
        textBox(g, 56, y + 14, SCREEN_W - 20 - 56, 1, PLUM, it.name, i == list.sel);
      }
      if (ids[i] == current()) textRight(g, SCREEN_W - 18, y + 14, 1, MINT, "now");
    }
    list.scrollMarks(g, n);
    drawKeys(g, "turn", "pick", "click", "choose", "A", "back");
  }
} pickScreen;

// ---------------------------------------------------------------- adjusting the fit by hand
// The four things turning can do, in a row: the chosen one gold.
static void axisTiles(Canvas &g, int y, int axis, const char v[FIT_AXES][12]) {
  static const char *const NAME[FIT_AXES] = {"Across", "Up/down", "Size", "Tilt"};
  for (int a = 0; a < FIT_AXES; a++) {
    int x = 12 + a * 55;
    bool on = a == axis;
    panel(g, x, y, 52, 30, on ? GOLD_ROW : CREAM, on ? INK : STALL_BLUE);
    textAt(g, x + 26 - textW(NAME[a], 1) / 2, y + 5, 1, on ? INK : col::GREY, NAME[a]);
    textAt(g, x + 26 - textW(v[a], 1) / 2, y + 17, 1, PLUM, v[a]);
  }
}
// Turn moves the accessory, click picks what turning does (across, up/down, size, tilt),
// B goes to the next thing worn, a long click puts it back where it was worked out. Saved as it changes.
struct FitScreen : Screen {
  int slot = 0, axis = FIT_X;
  FitScreen() : Screen("Adjust fit") {}
  bool coversScreen() const override { return true; }
  bool zoomable() const override { return false; }
  // the first worn slot from `from` on; false if nothing is worn
  bool open(int from) {
    for (int k = 0; k < WEAR_SLOTS; k++) {
      int s = (from + k) % WEAR_SLOTS;
      if (itemWorn((ItemKind)s)) { slot = s; axis = FIT_X; return true; }
    }
    return false;
  }
  bool event(Ev e) override {
    ItemKind k = (ItemKind)slot;
    if (e == EV_CW || e == EV_CCW) {
      int d = e == EV_CW ? 1 : -1;
      if (axis == FIT_X || axis == FIT_ROT) {   // as on screen; saved as "forward" so it turns with the pet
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
      int kw = textW(itemKindName((ItemKind)slot), 1);
      textBox(g, 48, 218, SCREEN_W - 18 - kw - 6 - 48, 1, PLUM, it->name, true);
      textRight(g, SCREEN_W - 18, 218, 1, col::GREY, itemKindName((ItemKind)slot));
    }
    char vals[FIT_AXES][12];
    for (int a = 0; a < FIT_AXES; a++) {
      char (&v)[12] = vals[a];
      int n = itemFit((ItemKind)slot, (FitAxis)a);
      if (a == FIT_Y) n = -n;   // shown as on screen: + is right and up
      if ((a == FIT_X || a == FIT_ROT) && petSprite().loaded && spriteFacesLeft(petSprite(), ACT_IDLE)) n = -n;
      if (a == FIT_ROT) n *= 5;   // degrees, + = clockwise
      if (a == FIT_SIZE) snprintf(v, sizeof v, "%d%%", 100 + 10 * n);
      else if (n) snprintf(v, sizeof v, "%+d", n);
      else snprintf(v, sizeof v, "auto");
    }
    axisTiles(g, 238, axis, vals);
    textCentre(g, 274, 1, col::GREY, "Hold click: back to automatic");
    drawKeys(g, "turn", "move", "click", "switch", "B", "next", "A", "done");
  }
} fitScreen;

// ---------------------------------------------------------------- the wardrobe (spec 18.6)
struct WardrobeScreen : Screen {
  const char *music() const override { return "wardrobe"; }
  int sel = 0;
  WardrobeScreen() : Screen("Wardrobe") {}
  bool coversScreen() const override { return true; }
  void enter() override { sel = 0; }
  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    if (e == EV_CW) { sel = (sel + 1) % WEAR_SLOTS; return true; }
    if (e == EV_CCW) { sel = (sel + WEAR_SLOTS - 1) % WEAR_SLOTS; return true; }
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
    drawPetWearing(g, SCREEN_W / 2, 160, 0);
    for (int i = 0; i < WEAR_SLOTS; i++) {
      int y = 170 + i * 30;
      bool on = i == sel;
      panel(g, 8, y, SCREEN_W - 16, 28, on ? GOLD_ROW : CREAM, on ? INK : STALL_BLUE);
      textAt(g, 18, y + 10, 1, col::GREY, itemKindName((ItemKind)i));
      const Item *it = itemById(itemWorn((ItemKind)i));
      if (it) {
        thumb(g, *it, 84, y + 14, 22);
        textBox(g, 102, y + 10, SCREEN_W - 14 - 102, 1, PLUM, it->name, on);
      } else textAt(g, 102, y + 10, 1, col::GREY, "[ empty ]");
    }
    drawKeys(g, "turn", "pick", "click", "change", "B", "fit", "A", "back");
  }
} wardrobeScreen;

// ---------------------------------------------------------------- Living Room: Decorate
// left to right along the wall, then the floor
static constexpr DecorSpot SPOT_ORDER[SPOT_COUNT] = {SPOT_WALL, SPOT_WALL_R, SPOT_LAMP, SPOT_TV, SPOT_SOFA,
                                                     SPOT_PLANT, SPOT_FLOOR_L, SPOT_FLOOR_R, SPOT_RUG};
static Light roomLight() { return app_time_ok() ? lightAt(app_now()) : LIGHT_DAY; }

// Adjust fit for the room's things (decision 145), worked like the wardrobe's: turn changes it, click
// picks what turning does, B goes to the next thing set out, a long click puts it back. Saved as it changes.
struct RoomFitScreen : Screen {
  int at = 0, axis = FIT_X;   // at: into SPOT_ORDER
  RoomFitScreen() : Screen("Adjust") {}
  bool coversScreen() const override { return true; }
  bool zoomable() const override { return false; }
  // the first filled spot from `from` on; false if the room is empty
  bool open(int from) {
    for (int k = 0; k < SPOT_COUNT; k++) {
      int s = (from + k) % SPOT_COUNT;
      if (inventory().spot[SPOT_ORDER[s]]) { at = s; axis = FIT_X; return true; }
    }
    return false;
  }
  bool event(Ev e) override {
    DecorSpot s = SPOT_ORDER[at];
    if (e == EV_CW || e == EV_CCW) {
      int d = (e == EV_CW) == (axis != FIT_Y) ? 1 : -1;   // turning right lifts it
      itemSetRoomFit(s, (FitAxis)axis, itemRoomFit(s, (FitAxis)axis) + d);
    } else if (e == EV_CLICK) axis = (axis + 1) % FIT_AXES;
    else if (e == EV_LONG_CLICK) itemRoomFitReset(s);
    else if (e == EV_B) open(at + 1);
    else if (e == EV_A) app_pop();
    return true;
  }
  void draw(Canvas &g) override {
    DecorSpot s = SPOT_ORDER[at];
    const Item *it = itemById(inventory().spot[s]);
    roomDraw(g, HUD_H, roomLight());
    // the panel keeps out of its way: at the bottom for things high on the wall, else at the top
    Rect16 r = {0, 0, 0, 0};
    roomSpotBox(s, r);
    int y = r.y + r.h / 2 < 130 ? 214 : HUD_H + 4;
    panel(g, 8, y, SCREEN_W - 16, 72, CREAM, STALL_BLUE);
    if (it) textBox(g, 18, y + 7, SCREEN_W - 36, 1, PLUM, it->name, true);
    char v[FIT_AXES][12];
    for (int a = 0; a < FIT_AXES; a++) {
      int n = itemRoomFit(s, (FitAxis)a);
      if (a == FIT_X) n *= ROOM_FIT_PX;
      if (a == FIT_Y) n *= -ROOM_FIT_PX;   // shown as on screen: + is right and up
      if (a == FIT_ROT) n *= 5;            // degrees, + = clockwise
      if (a == FIT_SIZE) snprintf(v[a], sizeof v[a], "%d%%", 100 + 10 * n);
      else snprintf(v[a], sizeof v[a], n ? "%+d" : "%d", n);
    }
    axisTiles(g, y + 21, axis, v);
    textCentre(g, y + 57, 1, col::GREY, "Hold click: put it back");
    drawKeys(g, "turn", "move", "click", "switch", "B", "next", "A", "done");
  }
} roomFitScreen;

// The room as it is, with its spots and furniture places, the wallpaper and the flooring to choose.
struct DecorateScreen : Screen {
  const char *music() const override { return "decorate"; }
  int sel = 0;   // the spots, then wallpaper, then flooring
  static const int N = SPOT_COUNT + 2;
  DecorateScreen() : Screen("Decorate") {}
  bool adjustable() const { return sel < SPOT_COUNT && inventory().spot[SPOT_ORDER[sel]]; }
  bool coversScreen() const override { return true; }
  void enter() override { sel = 0; }
  bool event(Ev e) override {
    if (e == EV_LONG_CLICK) e = EV_CLICK;
    if (e == EV_CW) { sel = (sel + 1) % N; return true; }
    if (e == EV_CCW) { sel = (sel + N - 1) % N; return true; }
    if (e == EV_A) { app_pop(); return true; }
    if (e == EV_CLICK) {
      if (sel < SPOT_COUNT) pickScreen.open(PickScreen::SPOT, SPOT_ORDER[sel]);
      else pickScreen.open(sel == SPOT_COUNT ? PickScreen::WALLPAPER : PickScreen::FLOOR, 0);
      app_push(&pickScreen);
    }
    if (e == EV_B && adjustable() && roomFitScreen.open(sel)) app_push(&roomFitScreen);
    return true;
  }
  bool animate(uint32_t now) override {
    static uint32_t last;
    if (now / 120 != last) { last = now / 120; return true; }
    return false;
  }
  void draw(Canvas &g) override {
    roomDraw(g, HUD_H, roomLight());
    // a bobbing marker over the chosen place
    static const int16_t AT[N][2] = {{116, 104}, {194, 54}, {26, 126}, {78, 146}, {200, 160}, {220, 200},
                                     {26, 222}, {170, 222}, {120, 214}, {150, 40}, {96, 262}};
    int bob = (int)((hal_millis() / 120) % 6);
    bob = bob < 3 ? bob : 6 - bob;
    int x = AT[sel][0], y = AT[sel][1];
    Rect16 r;
    if (adjustable() && roomSpotBox(SPOT_ORDER[sel], r)) {   // it may have been moved
      bool moved = false;
      for (int a = 0; a < FIT_AXES; a++) moved |= itemRoomFit(SPOT_ORDER[sel], (FitAxis)a) != 0;
      if (moved) { x = r.x + r.w / 2; y = r.y - 14 < 40 ? 40 : r.y - 14; }
    }
    y += HUD_H + bob * 2;
    g.fillTriangle(x - 11, y - 2, x + 11, y - 2, x, y + 12, INK);
    g.fillTriangle(x - 8, y, x + 8, y, x, y + 9, col::GOLD);
    const Inventory &v = inventory();
    const char *what = sel < SPOT_COUNT ? spotName(SPOT_ORDER[sel]) : sel == SPOT_COUNT ? "Wallpaper" : "Flooring";
    int id = sel < SPOT_COUNT ? v.spot[SPOT_ORDER[sel]] : sel == SPOT_COUNT ? v.wallpaper : v.floor;
    const Item *it = itemById(id);
    panel(g, 20, HUD_H + 6, SCREEN_W - 40, 44, CREAM, STALL_BLUE);
    textCentre(g, HUD_H + 13, 1, col::GREY, what);
    textCentre(g, HUD_H + 28, 1, PLUM, it ? it->name : "[ empty ]");
    if (adjustable()) drawKeys(g, "turn", "pick", "click", "change", "B", "adjust", "A", "back");
    else drawKeys(g, "turn", "pick", "click", "change", "A", "back");
  }
} decorateScreen;

Screen *scrMarket = &marketScreen, *scrShelf = &shelfScreen, *scrTry = &tryScreen, *scrTill = &tillScreen;
Screen *scrPick = &pickScreen, *scrFit = &fitScreen, *scrRoomFit = &roomFitScreen;
Screen *scrWardrobe = &wardrobeScreen;
Screen *scrDecorate = &decorateScreen;
