// The weather where Ber can see it (spec 20.2; Ber picked outside the house and the window):
// the sky goes grey for cloud, rain and snow, and rain, drizzle, snow, fog or a storm moves over
// the window's glass, the cottage on the floor plan and the street outside. Pure C++.
#pragma once
#include <stdint.h>
#include "gfx.h"
#include "net.h"

WeatherKind weatherNow();            // what to show: the synced weather, or one forced for a look
void weatherForce(int kind);         // tests and the serial console ("weather rain"); -1: the real one
// How the sky looks: 0 clear, 1 some cloud, 2 grey (rain, snow, fog, overcast).
int weatherSky(WeatherKind k);
// Rain, snow, fog... over the rectangle, at time t (ms). inside(x, y): only where it says (the glass);
// null: the whole rectangle. night: dimmer drops.
void weatherFx(Canvas &g, WeatherKind k, int x0, int y0, int w, int h, uint32_t t, bool (*inside)(int, int) = nullptr,
               bool night = false);
