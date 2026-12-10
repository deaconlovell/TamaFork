// Screen transitions (spec 5.5): a picture of the screen as it was, blended into the next one.
// Call transStart() just before changing screens: it keeps what is on the screen now; the app then
// draws the new screen once, keeps that too, and plays the move between the two pictures.
// The zoom between the dollhouse and Home, and the flights into rooms, are their own thing (screens.cpp).
#pragma once
#include "hal.h"

enum TransKind {
  TR_FADE_BLACK,  // to black, then up from black (games starting)
  TR_FADE,        // one picture fading into the other (a game's end)
  TR_SLIDE_LEFT,  // the new screen comes in from the right (out of the front door)
  TR_SLIDE_RIGHT, // and back
  TR_ZOOM_IN,     // the old picture grows toward (cx, cy) as the new one fades in
  TR_ZOOM_OUT,    // the new picture shrinks from big around (cx, cy) to its place as the old fades
  TR_HEAD_IN,     // deep into the pet's head at (cx, cy), then the brain fades in
  TR_HEAD_OUT,    // and back out of it
  TR_TURN_RIGHT,  // the camera swings round 180 degrees to the right: the new screen was behind us
  TR_TURN_LEFT,   // and back round to the left (out of the front door, and in again)
};

void transStart(TransKind k, int cx = SCREEN_W / 2, int cy = SCREEN_H / 2);
bool transBusy();          // started and not finished
bool transWantsPicture();  // the new screen has to be drawn once more and kept
void transKeep(Canvas &g); // keep what was just drawn as the new screen
bool transDraw(Canvas &g, uint32_t now);  // a frame of the move; false once it has finished
void transEnd();           // stop now (the new screen is drawn as usual from here)
