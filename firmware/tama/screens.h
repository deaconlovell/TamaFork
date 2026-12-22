// Every screen, created once and reused.
#pragma once
#include "app.h"

extern Screen *scrHome;       // the pet and the time
extern Screen *scrFloorPlan;  // zoomed out: the rooms (Attic = Settings; the rest arrive in step 4)
extern Screen *scrSettings;   // in the Attic
extern Screen *scrSetClock;
extern Screen *scrStatus;     // click on Home: the pet and today at a glance
extern Screen *scrHatch;      // a new pet hatches from its egg
extern Screen *scrName;       // naming a new pet (or renaming from Settings)
extern Screen *scrEvolve;     // baby -> little guy, little guy -> adult
extern Screen *scrHabits;     // Settings > Habits: the list
extern Screen *scrHabitEdit;  // one habit: on/off, reminders, how much or how often
extern Screen *scrHabitRoom;  // Kitchen, Bathroom, Living Room: log habits
const char *habitRoomName();  // which of them is open
int habitRoomSlot();          // ...as its place in the house
int habitRoomSlotOf(int k);   // 0 Kitchen, 1 Bathroom, 2 Bedroom
void habitRoomOpen(int slot);
extern Screen *scrTutorials;  // Attic > Tutorials: Dean's tours again
extern Screen *scrBedroom, *scrSleepPick, *scrGoodnight;  // put the pet to bed
extern Screen *scrSetup;                                  // the very first time (spec 8.1)
extern Screen *scrLibrary, *scrFocus;
extern Screen *scrMusic, *scrNowPlaying;   // Library > Music (spec 20.3)
extern Screen *scrMusicSync;               // Settings > Wi-Fi > Music sync (spec 20.4)
extern Screen *scrBestiary;    // Library > Bestiary: every pet so far (spec 19)
extern Screen *scrMyBooks, *scrBrowse;     // Library > Books: the books on the Tama (docs/ereader.md §7)
extern Screen *scrReader;      // reading a book (docs/ereader.md §6): readerOpen() opens one
extern Screen *scrFontTest;    // the e-reader's fonts, every size, style and theme (docs/ereader.md)
extern Screen *scrFarewell;    // a pet that moved out says goodbye (spec 11.6)                     // the focus timer

// The fly-in/fly-out between the dollhouse (t = 0) and Home (t = 1).
void homeBubbleRect(int &x0, int &y0, int &x1, int &y1);   // the thought cloud on Home
void homePetHead(int &x, int &y);         // where the pet's head is on Home (the dive into it)
void zoomTransition(bool in);              // the whole way, gliding
void zoomShow(float t);                    // held at t (a step of the knob)
void zoomGlide(float from, float to);      // glide, then leave
void zoomHide();
void zoomRoom(int slot, bool in, int dimA);        // fly into (or out of) a room's opening on the dollhouse
bool zoomInRoom();                        // that is on screen now
void drawBackdrop(Canvas &g, int slot, int dimA);  // a room, dimmed, behind its menus
bool zoomBusy();                           // on screen now
bool zoomGliding();
