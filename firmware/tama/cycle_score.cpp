#include "cycle_score.h"
#include "checkin.h"

// spec 11.3; food's pair is provisional (decision 19 left its overlays to the art pass)
static const char *const OVERLAY_NAMES[HABIT_COUNT][2] = {
  {"Hydration Glow", "Dehydration Pallor"},   // water
  {"Well-Fed Glow", "Hungry Rumble"},         // food
  {"Energized Aura", "Drowsy Droop"},         // coffee
  {"Dental Shine", "Stink Lines"},            // teeth
  {"Fresh Sparkle", "Grime Layer"},           // shower
  {"Neat Aura", "Clutter Cloud"},             // tidy
  {"Scholar Halo", "Fog of Distraction"},     // focus
  {"", ""},                                   // entertainment: not scored
  {"Athletic Build", "Sluggish Slump"},       // steps
};

uint8_t overlayId(HabitID h, bool bad) { return (uint8_t)(h * 2 + (bad ? 1 : 0)); }
HabitID overlayHabit(uint8_t id) { return (HabitID)(id / 2); }
bool overlayBad(uint8_t id) { return id & 1; }
const char *overlayName(uint8_t id) { return id / 2 < HABIT_COUNT ? OVERLAY_NAMES[id / 2][id & 1] : "?"; }

int habitScore(const HabitState &st, HabitID h, int days) {
  if (h >= HABIT_COUNT || h == HABIT_ENTERTAIN) return SCORE_NONE;
  if (days > HABIT_LOG_DAYS) days = HABIT_LOG_DAYS;
  bool every = h == HABIT_SHOWER || h == HABIT_TIDY;   // the goal is hours between them
  float done = 0, expected = 0;
  int on = 0;
  for (int d = 0; d < days; d++) {
    uint16_t goal = st.goalLog[d][h];
    if (!goal) continue;   // off that day: not counted either way
    on++;
    done += st.log[d][h];
    expected += every ? 24.0f / goal : goal;
  }
  if (!on || expected <= 0) return SCORE_NONE;
  int s = (int)(done * 100 / expected + 0.5f);
  return s > 100 ? 100 : s;
}

PetMood dominantMood(int32_t bornDay, int days, int *count) {
  int n[MOOD_COUNT] = {};
  int32_t last[MOOD_COUNT];
  for (int m = 0; m < MOOD_COUNT; m++) last[m] = -1;
  for (int d = 0; d < days; d++) {
    CheckIn c;
    if (!checkinGet(bornDay + d, c)) continue;
    CheckInMore more;
    checkinGetMore(bornDay + d, more);
    PetMood f = checkinFeeling(c, &more);
    if (f >= MOOD_COUNT) continue;
    n[f]++;
    last[f] = bornDay + d;
  }
  int best = -1;
  for (int m = 0; m < MOOD_COUNT; m++) {
    if (!n[m]) continue;
    if (best < 0 || n[m] > n[best] || (n[m] == n[best] && last[m] > last[best])) best = m;
  }
  if (count) *count = best < 0 ? 0 : n[best];
  return best < 0 ? MOOD_MEH : (PetMood)best;
}

void cycleScore(const HabitState &st, int32_t bornDay, int days, CycleScores &out) {
  out = CycleScores();
  out.days = (uint8_t)days;
  for (int h = 0; h < HABIT_COUNT; h++) out.score[h] = (int8_t)habitScore(st, (HabitID)h, days);
  // the candidates in priority order, so equal scores keep the order needs are shown in
  HabitID order[HABIT_COUNT];
  int n = 0;
  for (int i = 0; i < HABIT_COUNT - 1; i++) order[n++] = HABIT_PRIORITY[i];
  for (int h = 0; h < HABIT_COUNT; h++) {   // any habit the priority list leaves out goes last
    bool in = false;
    for (int i = 0; i < n; i++) in |= order[i] == h;
    if (!in) order[n++] = (HabitID)h;
  }
  for (int bad = 0; bad < 2; bad++) {
    HabitID pick[HABIT_COUNT];
    int np = 0;
    for (int i = 0; i < n; i++) {
      int s = out.score[order[i]];
      if (s == SCORE_NONE) continue;
      if (bad ? s <= OVERLAY_BAD_AT : s >= OVERLAY_GOOD_AT) pick[np++] = order[i];
    }
    for (int i = 1; i < np; i++)   // a stable insertion sort: best first, or worst first
      for (int j = i; j > 0; j--) {
        int a = out.score[pick[j - 1]], b = out.score[pick[j]];
        if (bad ? b < a : b > a) { HabitID t = pick[j]; pick[j] = pick[j - 1]; pick[j - 1] = t; }
        else break;
      }
    for (int i = 0; i < np && i < 2; i++) out.overlay[out.nOverlays++] = overlayId(pick[i], bad);
  }
  int c = 0;
  out.mood = dominantMood(bornDay, days, &c);
  out.moodDays = (uint8_t)c;
}
