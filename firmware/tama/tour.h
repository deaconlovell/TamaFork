// Dean's tours (decision 136): the first time a room or app is opened after a Fresh start, Dean
// explains it a step at a time. The rest of the screen goes dim, the thing explained stays bright,
// and each step waits for the real control. Hold A (after a question) skips. Attic > Tutorials
// shows any of them again.
//
//   tour_data.h   what Dean says (made by tools/tour/make_tours.py)
//   tour.cpp      what each step waits for, in the same order
//
// Practice: during a tour of a room that saves things, hal_practice drops every save; at the end
// the habits, coins, items, pet and check-ins are read back as they were.
#pragma once
#include "app.h"
#include "tour_data.h"

extern bool tourAuto;            // false: no tour ever starts by itself (tests)

void tourBegin();                // after the saved records are loaded
void tourTick(uint32_t now, bool clockOk);   // once a loop, before drawing
Ev tourFilter(Ev e);             // an input, before the app gets it: what it may do now (EV_NONE = nothing)
void tourAfter();                // after the app has used an input
void tourDraw(Canvas &g);        // over the finished screen
bool tourShowing();              // Dean is on the screen
bool tourWantsRich();            // hold A must be told from a press of A
int tourBottom(int y);           // where a list should end: above Dean's box, or y when he isn't at the bottom
int tourTop(int y);              // where it should start: under his box, or y when he isn't at the top
bool tourPractising();           // things on a timer wait (a room's undo bar)
bool tourBubble();               // Home shows its cloud even with nothing due
void tourSleep();                // the screen is going off

int tourNow();                   // the tour running (TourID), or -1
int tourStep();                  // its step, from 0
bool tourAsking();               // "Skip this tour?" is on the screen
bool tourSeen(int id);
bool tourAutoOn();
void tourSetAuto(bool on);       // Attic > Tutorials: tours the first time a room is opened
const char *tourReplay(int id);  // goes there and starts it; else why it can't (a short line)
