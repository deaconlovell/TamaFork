// The check-in and cycle screens (spec 12, 13), and the bits other screens borrow.
#pragma once
#include "app.h"
#include "checkin.h"

extern Screen *scrCheckin, *scrPastDays;
extern Screen *scrCycle;      // zoomed in: the cycle dashboard
extern Screen *scrCkHistory;  // Attic > Cycle > History: the month calendar

void checkinOpen(int32_t day);                 // walk the check-in for that day (today or earlier)
bool checkinNudgeDue();                        // past the reminder time, no check-in today
bool checkinToday(CheckIn &c);                 // today's check-in, if there is one
int32_t checkinTodayDay();                     // tamaDay(now), or -1 before the clock is set
void drawCkIcon(Canvas &g, int icon, int cx, int cy, int scale = 1);  // CKI_* / CK_*.icon / CKI_FACE0 + mood
int ckFaceIcon(PetMood m);                      // the icon number of a feeling face
uint16_t phaseColour(uint8_t phase);
// The phase ring: four arcs sized to the phases, a notch at today. rIn = 0: a pie.
void drawPhaseRing(Canvas &g, int cx, int cy, int rOut, int rIn, const CycleInfo &c);
