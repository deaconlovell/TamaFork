// The Home room behind the pet (spec 18.4): wallpaper, wainscoting, floor and a window,
// lit for the time of day. Wallpaper and floor are colour indices plus a palette, so a shop
// colourway is just another palette. The room is drawn once into a buffer and reused until the
// style or the light changes.
#pragma once
#include "gfx.h"
#include "clock.h"

enum Light : uint8_t { LIGHT_DAY, LIGHT_GOLDEN, LIGHT_NIGHT, LIGHT_COUNT };
// Which room. Home is the Living Room: it wears the wallpaper and floor chosen in the shop.
enum RoomKind : uint8_t { RK_LIVING, RK_BEDROOM, RK_BATHROOM, RK_KITCHEN, RK_ATTIC, RK_LIBRARY, RK_HOME = RK_LIVING };
// Where the pet's feet are in Home, counted from the room's top (screen row = 20 + this).
const int HOME_FEET = 236;

// Dawn 06:00-07:59 and dusk 18:00-19:59 are golden, 08:00-17:59 is day, the rest is night.
// (Later the weather's sunrise and sunset can move these.)
Light lightAt(const DateTime &t);
const char *lightName(Light l);

int roomWallpaperCount();
int roomFloorCount();
const char *roomWallpaperName(int i);
const char *roomFloorName(int i);
void roomStyle(int wallpaper, int floor);   // colourways (indices into the lists above; past the recoloured ones, patterns)
// The Living Room's bought decor: spot 0 the wall above the TV, 1 and 2 the floor's left and
// right. art = a MARKET_ART index (market_data.h), -1 = empty.
void roomDecor(int spot, int art);
// Which of the Living Room's big pieces are set out: bit 0 lamp, 1 TV, 2 sofa, 3 plant (bought, decision 128).
void roomFurniture(uint8_t mask);
// Moving, sizing and tilting them (decision 145). Spots as in items.h: 0..4 as roomDecor (3 the wall's
// right, 4 the rug), then the four pieces. dx, dy in pixels, size in 10% steps, tilt in 5 degree steps.
const int ROOM_SPOTS = 9;
void roomFit(int spot, int dx, int dy, int size, int tilt);
struct Rect16 { int16_t x, y, w, h; };
bool roomSpotBox(int spot, Rect16 &r);           // the box it fills now, in room coordinates; false if empty
bool roomSpotMiddle(int spot, int &x, int &y);   // its middle before any adjusting; false if empty
// House paint (the Market's paint shelf): the cottage's siding, roof (and ledges) and front gate.
// Style 0 is each one's own colour.
enum PaintPart : uint8_t { PAINT_SIDING, PAINT_ROOF, PAINT_GATE, PAINT_PARTS };
const int PAINT_STYLES = 7;   // each part's colours (style 0 the cottage's own)
void roomHousePaint(int siding, int roof, int gate);
uint16_t roomPaintColour(int part, int style);   // RGB565, for swatches
// A patch of wallpaper (floor = false) or flooring in colourway i, for the Market.
void roomSwatch(Canvas &g, bool floor, int i, int x, int y, int w, int h);

// Draws the room into rows y0 .. y0 + roomHeight() - 1.
void roomDraw(Canvas &g, int y0, Light l, RoomKind kind = RK_HOME);
// The room on the whole screen (no HUD or hint): ceiling above it, more floor below.
void roomDrawFull(Canvas &g, Light l, RoomKind kind);
int roomHeight();
int roomFloorTop();   // first floor row, counted from the room's top

// How a sprite in this light should be tinted: 256 = unchanged per channel. Gentler than the
// room's own tint, so the pet stays easy to see.
void lightSpriteTint(Light l, int &r, int &g, int &b);

// ---- The floor plan as a dollhouse: glassy red behind a tan brick house whose openings show
// live miniatures of each room. Rooms 0..5 in floor-plan order (Bedroom, Bathroom, Kitchen, Attic,
// Living Room, Library); 6 is the front of the ground floor with the door.
Rect16 houseSlot(int i);     // a room's opening, in screen coordinates
Rect16 houseCrop();          // the part of a room (room coordinates) its miniature shows
// Draws screen rows 20..295. Rebuilt only when the light or `shift` (the glass's shine) changes.
void houseDraw(Canvas &g, Light l, int shift = 0);
// Does one small step of rebuilding the house if it is out of date (call while idle, so the
// first zoom out doesn't stall). True when it is up to date.
bool housePrepare(Light l);
void roomsRest();   // gives back the memory of the composed rooms (app_make_room)

// ---- The zoom between the dollhouse (t = 0) and a room (t = 1): the camera flies into the room's
// opening while it opens out to the whole screen. Draws screen rows 20..295. `slot` is the
// opening (0..5 as above); the Living Room's is Home's.
const int HOME_SLOT = 4;
void zoomDraw(Canvas &g, Light l, float t, int slot = HOME_SLOT);
// Where a point of the room (room coordinates) lands at zoom t, how big it is there, and the
// window it must stay inside (for drawing the pet).
void zoomPlace(float t, int rx, int ry, int &sx, int &sy, float &scale, Rect16 &clip, int slot = HOME_SLOT);
