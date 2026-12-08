// The Home room behind the pet (spec 18.4): wallpaper, wainscoting, floor and a window,
// lit for the time of day. Wallpaper and floor are colour indices plus a palette, so a shop
// colourway is just another palette. The room is drawn once into a buffer and reused until the
// style or the light changes.
#pragma once
#include "gfx.h"
#include "clock.h"

enum Light : uint8_t { LIGHT_DAY, LIGHT_GOLDEN, LIGHT_NIGHT, LIGHT_COUNT };
// Which room: Home (the shop's wallpaper and floor) or the Living Room (fixed, with furniture).
enum RoomKind : uint8_t { RK_HOME, RK_LIVING };

// Dawn 06:00-07:59 and dusk 18:00-19:59 are golden, 08:00-17:59 is day, the rest is night.
// (Later the weather's sunrise and sunset can move these.)
Light lightAt(const DateTime &t);
const char *lightName(Light l);

int roomWallpaperCount();
int roomFloorCount();
const char *roomWallpaperName(int i);
const char *roomFloorName(int i);
void roomStyle(int wallpaper, int floor);   // colourways (indices into the lists above)

// Draws the room into rows y0 .. y0 + roomHeight() - 1.
void roomDraw(Canvas &g, int y0, Light l, RoomKind kind = RK_HOME);
// The room on the whole screen (no HUD or hint): ceiling above it, more floor below.
void roomDrawFull(Canvas &g, Light l, RoomKind kind);
int roomHeight();
int roomFloorTop();   // first floor row, counted from the room's top

// How a sprite in this light should be tinted: 256 = unchanged per channel. Gentler than the
// room's own tint, so the pet stays easy to see.
void lightSpriteTint(Light l, int &r, int &g, int &b);
