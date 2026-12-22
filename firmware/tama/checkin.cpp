#include "checkin.h"
#include "hal.h"
#include "clock.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

// Check-ins from 2024 (so older data can be brought in) for 16 years: a year a file,
// /checkin/YYYY.bin, 366 records, record n = day n of that year.
static const int FIRST_YEAR = 2024, YEARS = 16, PER_YEAR = 366;
static CheckIn *days = nullptr;   // YEARS * PER_YEAR records
static CheckInMore *more[YEARS];   // the follow-up answers, a year at a time (only years that have any)
static uint32_t version = 1;

static int yearOf(int32_t day, int &yday) {
  for (int y = FIRST_YEAR; y < FIRST_YEAR + YEARS; y++) {
    int32_t d0 = dayNumber(y, 1, 1), d1 = dayNumber(y + 1, 1, 1);
    if (day >= d0 && day < d1) { yday = day - d0; return y; }
  }
  return -1;
}
static CheckIn *slot(int32_t day) {
  int yd, y = yearOf(day, yd);
  if (y < 0 || !days) return nullptr;
  return &days[(y - FIRST_YEAR) * PER_YEAR + yd];
}
static void path(int y, char *buf, size_t n) { snprintf(buf, n, "/checkin/%d.bin", y); }
static void pathMore(int y, char *buf, size_t n) { snprintf(buf, n, "/checkin/%dm.bin", y); }
static CheckInMore *moreYear(int y, bool make) {
  CheckInMore *&m = more[y - FIRST_YEAR];
  if (!m && make) {
    m = (CheckInMore *)hal_big_alloc(sizeof(CheckInMore) * PER_YEAR);
    if (m) memset(m, 0, sizeof(CheckInMore) * PER_YEAR);
  }
  return m;
}

CkDetail *ckDetail(CheckInMore &m, int item, bool make) {
  for (int i = 0; i < m.n; i++) if (m.e[i].item == item) return &m.e[i];
  if (!make || m.n >= 30) return nullptr;
  m.e[m.n] = {(uint8_t)item, 0, 0};
  return &m.e[m.n++];
}
const CkDetail *ckDetail(const CheckInMore &m, int item) {
  for (int i = 0; i < m.n && i < 30; i++) if (m.e[i].item == item) return &m.e[i];
  return nullptr;
}
void ckDetailDrop(CheckInMore &m, int item) {
  for (int i = 0; i < m.n; i++)
    if (m.e[i].item == item) { m.e[i] = m.e[--m.n]; m.e[m.n] = {}; return; }
}
int ckQBit0(int item, int q) {
  int b = 0;
  for (int j = 0; j < q && j < 4; j++) {
    uint8_t k = CK_ITEM_QS[item][j];
    if (k != 0xFF && (CK_QS[k].kind == CKQ_ONE || CK_QS[k].kind == CKQ_MANY)) b += CK_QS[k].n;
  }
  return b;
}

int ckScale(int item) {
  for (int j = 0; j < 4; j++) {
    uint8_t k = CK_ITEM_QS[item][j];
    if (k == 0xFF) break;
    if (CK_QS[k].kind == CKQ_DIAL) return 10;
    if (CK_QS[k].kind == CKQ_SEV) return 3;
  }
  return 0;
}
bool ckStrong(int item, int sev) {
  int s = ckScale(item);
  return s && sev && (s == 10 ? sev >= 7 : sev >= 3);
}

void checkinLoad() {
  if (!days) days = (CheckIn *)hal_big_alloc(sizeof(CheckIn) * YEARS * PER_YEAR);
  memset(days, 0, sizeof(CheckIn) * YEARS * PER_YEAR);
  int n = 0;
  for (int y = FIRST_YEAR; y < FIRST_YEAR + YEARS; y++) {
    char p[32];
    path(y, p, sizeof p);
    size_t got = hal_data_read(p, &days[(y - FIRST_YEAR) * PER_YEAR], sizeof(CheckIn) * PER_YEAR);
    for (size_t i = 0; i < got / sizeof(CheckIn); i++) n += days[(y - FIRST_YEAR) * PER_YEAR + i].logged == 1;
    pathMore(y, p, sizeof p);
    CheckInMore probe;
    if (more[y - FIRST_YEAR]) memset(more[y - FIRST_YEAR], 0, sizeof(CheckInMore) * PER_YEAR);
    if (hal_data_read(p, &probe, sizeof probe) > 0 && moreYear(y, true))
      hal_data_read(p, more[y - FIRST_YEAR], sizeof(CheckInMore) * PER_YEAR);
  }
  version++;
  hal_log("[checkin] %d days loaded\n", n);
}

bool checkinGet(int32_t day, CheckIn &out) {
  CheckIn *s = slot(day);
  if (s && s->logged == 1) { out = *s; return true; }
  memset(&out, 0, sizeof out);
  return false;
}

bool checkinGetMore(int32_t day, CheckInMore &out) {
  memset(&out, 0, sizeof out);
  int yd, y = yearOf(day, yd);
  if (y < 0) return false;
  CheckInMore *m = moreYear(y, false);
  if (!m || !m[yd].n) return false;
  out = m[yd];
  if (out.n > 30) out.n = 30;
  return true;
}

void checkinPut(int32_t day, const CheckIn &c, const CheckInMore *mo) {
  if (!days) checkinLoad();
  int yd, y = yearOf(day, yd);
  if (y < 0) return;
  days[(y - FIRST_YEAR) * PER_YEAR + yd] = c;
  days[(y - FIRST_YEAR) * PER_YEAR + yd].logged = 1;
  char p[32];
  path(y, p, sizeof p);
  if (!hal_data_write(p, &days[(y - FIRST_YEAR) * PER_YEAR], sizeof(CheckIn) * PER_YEAR))
    hal_log("[checkin] could not save %s\n", p);
  CheckInMore *m = moreYear(y, mo && mo->n);
  if (m) {   // a day saved without answers clears any it had
    if (mo) m[yd] = *mo;
    else memset(&m[yd], 0, sizeof(CheckInMore));
    pathMore(y, p, sizeof p);
    if (!hal_data_write(p, m, sizeof(CheckInMore) * PER_YEAR)) hal_log("[checkin] could not save %s\n", p);
  }
  version++;
}

void checkinClearAll() {
  if (!days) checkinLoad();
  memset(days, 0, sizeof(CheckIn) * YEARS * PER_YEAR);
  for (CheckInMore *m : more) if (m) memset(m, 0, sizeof(CheckInMore) * PER_YEAR);
  version++;
}

void checkinErase(int32_t day) {
  int yd, y = yearOf(day, yd);
  if (y < 0 || !days) return;
  memset(&days[(y - FIRST_YEAR) * PER_YEAR + yd], 0, sizeof(CheckIn));
  char p[32];
  path(y, p, sizeof p);
  hal_data_write(p, &days[(y - FIRST_YEAR) * PER_YEAR], sizeof(CheckIn) * PER_YEAR);
  if (CheckInMore *m = moreYear(y, false)) {
    memset(&m[yd], 0, sizeof(CheckInMore));
    pathMore(y, p, sizeof p);
    hal_data_write(p, m, sizeof(CheckInMore) * PER_YEAR);
  }
  version++;
}

int checkinMerge(int32_t day, const CheckIn &c, const CheckInMore *mo) {
  int yd;
  if (yearOf(day, yd) < 0) return -1;
  CheckIn was, now;
  CheckInMore m;
  bool had = checkinGet(day, was);
  checkinGetMore(day, m);
  now = had ? was : c;
  now.logged = 1;
  now.cats |= c.cats;
  for (int i = 0; i < CK_ITEM_COUNT; i++) {
    if (!ckHas(c, i)) continue;
    bool mine = had && ckHas(was, i);
    ckSet(now, i, true);
    const CkDetail *d = mo && !mine ? ckDetail(*mo, i) : nullptr;   // an item it had keeps its own answers
    if (d)
      if (CkDetail *to = ckDetail(m, i, true)) *to = *d;
  }
  if (had && !memcmp(&was, &now, sizeof now)) return 0;
  checkinPut(day, now, &m);
  return had ? 2 : 1;
}

int checkinImportLine(const char *line, int32_t today) {
  int y, mo, d, flow, dis, at = 0;
  if (sscanf(line, "%d-%d-%d %d %d %n", &y, &mo, &d, &flow, &dis, &at) != 5 || !at) return -1;
  DateTime t = {(int16_t)y, (int8_t)mo, (int8_t)d, 12, 0, 0};
  if (!dtValid(t) || flow < 0 || flow >= CK_FLOW_COUNT || dis < 0 || dis >= CK_DIS_COUNT) return -1;
  int32_t day = dayNumber(y, mo, d);
  if (day > today) return -1;
  CheckIn c = {};
  CheckInMore m = {};
  c.flow = flow;
  c.discharge = dis;
  const char *p = line + at;
  if (!strcmp(p, "-")) p++;
  else for (;;) {
    char *e;
    long it = strtol(p, &e, 10), sev = 0;
    if (e == p || it < 0 || it >= CK_ITEM_COUNT) return -1;
    p = e;
    if (*p == ':') {
      sev = strtol(++p, &e, 10);
      if (e == p || sev < 1 || sev > ckScale(it)) return -1;
      p = e;
    }
    ckSet(c, it, true);
    if (CK_ITEMS[it].cat != CK_CAT_BLEED) c.cats |= 1u << CK_ITEMS[it].cat;
    if (sev) {
      CkDetail *q = ckDetail(m, it, true);
      if (!q) return -1;
      q->sev = sev;
    }
    if (*p != ',') break;
    p++;
  }
  if (*p) return -1;
  return checkinMerge(day, c, &m);
}

uint32_t checkinVersion() { return version; }

PetMood checkinFeeling(const CheckIn &c, const CheckInMore *mo) {
  int n[MOOD_COUNT] = {};
  for (int i = 0; i < CK_ITEM_COUNT; i++)
    if (ckHas(c, i) && CK_ITEMS[i].feeling < MOOD_COUNT) {
      const CkDetail *d = mo ? ckDetail(*mo, i) : nullptr;   // a little 1, moderate or not said 2, strong 3
      n[CK_ITEMS[i].feeling] += d && d->sev && d->sev <= 3 ? d->sev : 2;
    }
  static const PetMood order[] = {MOOD_SAD, MOOD_ANXIOUS, MOOD_ANGRY, MOOD_STRESSED, MOOD_TIRED, MOOD_MEH,
                                  MOOD_BORED, MOOD_LOVED, MOOD_EXCITED, MOOD_GRATEFUL, MOOD_CALM, MOOD_HAPPY};
  PetMood best = MOOD_NONE;
  int most = 0;
  for (PetMood m : order)
    if (n[m] > most) { most = n[m]; best = m; }
  return best;
}

// ------------------------------------------------------------- learning (spec 13.2)
const char *const PHASE_NAMES[] = {"", "Menstrual", "Follicular", "Ovulatory", "Luteal"};

static bool bleeding(int32_t d) { CheckIn *s = slot(d); return s && s->logged == 1 && s->flow >= 2; }
// a sign of ovulation that day: egg-white discharge, ovulation pain, mid-cycle spotting
static bool ovSign(int32_t d) {
  CheckIn *s = slot(d);
  return s && s->logged == 1 && (s->discharge == 5 || ckHas(*s, CK_OVPAIN) || ckHas(*s, CK_MIDSPOT));
}

static const int MAXP = 200;
static int32_t pStart[MAXP], pEnd[MAXP];
static int nP = 0;

// Periods up to `today`: runs of bleeding days, one-day gaps allowed; a run within 10 days of the
// last one's end belongs to it.
static void findPeriods(int32_t today) {
  nP = 0;
  int32_t first = dayNumber(FIRST_YEAR, 1, 1);
  for (int32_t d = first; d <= today; d++) {
    if (!bleeding(d)) continue;
    if (nP && d - pEnd[nP - 1] <= 2) { pEnd[nP - 1] = d; continue; }   // same run (a one-day gap)
    if (nP && d - pEnd[nP - 1] < 10) { pEnd[nP - 1] = d; continue; }   // too soon: still that period
    if (nP == MAXP) { memmove(pStart, pStart + 1, sizeof pStart - sizeof pStart[0]); memmove(pEnd, pEnd + 1, sizeof pEnd - sizeof pEnd[0]); nP--; }
    pStart[nP] = d;
    pEnd[nP] = d;
    nP++;
  }
}

static int icmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

// The weighted average of the last (up to) 6 values, newest weighs most; outliers more than 7 from the
// median dropped once there are 3 or more. spread = the weighted spread, rounded.
static bool learn(const int *v, int n, int &avg, int &spread) {
  if (n <= 0) return false;
  if (n > 6) { v += n - 6; n = 6; }
  int s[6];
  memcpy(s, v, n * sizeof(int));
  qsort(s, n, sizeof(int), icmp);
  int med = s[n / 2];
  float sw = 0, sx = 0;
  for (int i = 0; i < n; i++) {
    if (n >= 3 && abs(v[i] - med) > 7) continue;
    float w = i + 1;
    sw += w;
    sx += w * v[i];
  }
  if (sw == 0) return false;
  float m = sx / sw, var = 0;
  for (int i = 0; i < n; i++) {
    if (n >= 3 && abs(v[i] - med) > 7) continue;
    var += (i + 1) * (v[i] - m) * (v[i] - m);
  }
  avg = (int)(m + 0.5f);
  float sd = 0;
  if (var > 0) { sd = var / sw; float r = sd; for (int k = 0; k < 20; k++) r = 0.5f * (r + sd / r); sd = r; }
  spread = (int)(sd + 0.5f);
  return true;
}

// ------------------------------------------------------------- the symptom model (spec 13.2)
// Ber: "account for ALL of the check-in symptoms when predicting and tracking cycles". Every signal
// (each item, each kind of discharge, spotting) is learned against the days before the period that
// followed it, from every complete cycle: on which of those days it tends to show up, and how often it
// does generally. For today, each guess "the period starts in h days" is scored by how well the last
// 10 days of check-ins fit it, and the scores are combined with the calendar's guess (a bell around
// its estimate). A signal that happens just as often at any time of the cycle carries no weight; one
// that clusters (acne two days before, egg-white mid-cycle, a low mood in the last week) pulls the
// estimate toward where it fits. Rare signals (under 3 days seen) are left out.
// items, discharge 1..5, spotting, then each item again when it was strong (7+ of 10, severe, strong):
// a bad day of cramps can say something a mild one doesn't
static const int SIG = CK_ITEM_COUNT + 5 + 1 + CK_ITEM_COUNT;
static const int KB = 46;                         // days before the next period, 1..45 (0 unused)
static uint16_t (*sigHit)[KB] = nullptr, sigAll[SIG];   // sigHit (28 KB, made when first needed, so in PSRAM): days a signal was seen, by days-before; in all
static uint16_t dayObs[KB], dayAll;                // check-ins by days-before; in all
static float belief[CYCLE_H + 1];
static bool beliefOk = false;

static bool signalOn(const CheckIn &c, const CheckInMore &m, int f) {
  if (f < CK_ITEM_COUNT) return ckHas(c, f);
  if (f < CK_ITEM_COUNT + 5) return c.discharge == f - CK_ITEM_COUNT + 1;
  if (f == CK_ITEM_COUNT + 5) return c.flow == 1;
  int it = f - CK_ITEM_COUNT - 6;
  if (!ckHas(c, it)) return false;
  const CkDetail *d = ckDetail(m, it);
  return d && ckStrong(it, d->sev);
}
static void learnSignals() {
  if (!sigHit) sigHit = new uint16_t[SIG][KB];
  memset(sigHit, 0, sizeof(uint16_t) * SIG * KB);
  memset(sigAll, 0, sizeof sigAll);
  memset(dayObs, 0, sizeof dayObs);
  dayAll = 0;
  int from = nP > 13 ? nP - 13 : 0;   // the last 12 complete cycles
  for (int i = from; i + 1 < nP; i++) {
    int L = pStart[i + 1] - pStart[i];
    if (L < 15 || L > 60) continue;
    for (int32_t d = pStart[i]; d < pStart[i + 1]; d++) {
      CheckIn *s = slot(d);
      if (!s || s->logged != 1) continue;
      int k = pStart[i + 1] - d;
      if (k >= KB) continue;
      dayObs[k]++;
      dayAll++;
      CheckInMore m;
      checkinGetMore(d, m);
      for (int f = 0; f < SIG; f++)
        if (signalOn(*s, m, f)) { sigHit[f][k]++; sigAll[f]++; }
    }
  }
}
// how likely signal f shows up k days before a period, smoothed over the days either side and pulled
// toward its usual rate where there is little to go on
static float sigRate(int f, int k, float base) {
  float h = 0, n = 0;
  for (int j = -1; j <= 1; j++) {
    int kk = k + j;
    if (kk < 1 || kk >= KB) continue;
    float w = j ? 1 : 2;
    h += w * sigHit[f][kk];
    n += w * dayObs[kk];
  }
  float p = (h + 2 * base) / (n + 2);
  return p < 0.02f ? 0.02f : p > 0.98f ? 0.98f : p;
}

// c holds the calendar's estimate; this adds the symptoms' and updates the period guess
static void applySymptoms(CycleInfo &c, int32_t today, int32_t start) {
  beliefOk = false;
  learnSignals();
  if (c.cycles < 2 || dayAll < 20) return;
  // the calendar's guess: a bell around its estimate (later than predicted: around tomorrow)
  // (a loose bell: bodies vary more than a few even cycles show, and the symptoms should be able to move it)
  float centre = c.calIn > 1 ? c.calIn : 1, sd = (c.spread < 3 ? 3 : c.spread) + 1;
  for (int h = 1; h <= CYCLE_H; h++) {
    float z = (h - centre) / sd;
    belief[h] = -0.5f * z * z;
    if (c.cycleDay - 1 + h < 15) belief[h] = -1e9f;   // a cycle can't be that short
  }
  bool use[SIG];
  float base[SIG];
  c.signals = 0;
  for (int f = 0; f < SIG; f++) {
    use[f] = sigAll[f] >= 3;
    base[f] = (sigAll[f] + 0.5f) / (dayAll + 1.0f);
    c.signals += use[f];
  }
  bool clue[SIG] = {};
  for (int j = 0; j < 10 && j < c.cycleDay; j++) {   // the last 10 days of this cycle
    CheckIn *s = slot(today - j);
    if (!s || s->logged != 1) continue;
    CheckInMore m;
    checkinGetMore(today - j, m);
    bool on[SIG];
    for (int f = 0; f < SIG; f++) { on[f] = use[f] && signalOn(*s, m, f); if (on[f]) clue[f] = true; }
    // how well this day fits being k days before a period, for every k
    float fit[KB];
    for (int k = 1; k < KB; k++) {
      float score = 0;
      for (int f = 0; f < SIG; f++) {
        if (!use[f]) continue;
        float p = sigRate(f, k, base[f]);
        score += on[f] ? logf(p / base[f]) : logf((1 - p) / (1 - base[f]));
      }
      if (score > 4) score = 4;    // one day can't decide it all: symptoms come in clumps
      if (score < -4) score = -4;
      fit[k] = 0.8f * score;
    }
    for (int h = 1; h <= CYCLE_H; h++)
      if (h + j < KB && belief[h] > -1e8f) belief[h] += fit[h + j];
  }
  c.clues = 0;
  for (int f = 0; f < SIG; f++) c.clues += clue[f] && use[f];
  // to chances that add to 1
  float top = -1e9f;
  for (int h = 1; h <= CYCLE_H; h++) if (belief[h] > top) top = belief[h];
  float sum = 0;
  for (int h = 1; h <= CYCLE_H; h++) { belief[h] = belief[h] < -1e8f ? 0 : expf(belief[h] - top); sum += belief[h]; }
  if (sum <= 0) return;
  for (int h = 1; h <= CYCLE_H; h++) belief[h] /= sum;
  belief[0] = 0;
  beliefOk = true;
  // where 10% and 90% of the belief lie, and its most likely day
  float acc = 0;
  int lo = 1, mid = 1, hi = CYCLE_H;
  bool gotLo = false, gotMid = false;
  for (int h = 1; h <= CYCLE_H; h++) {
    acc += belief[h];
    if (!gotLo && acc >= 0.1f) { lo = h; gotLo = true; }
    if (!gotMid && acc >= 0.5f) { mid = h; gotMid = true; }
    if (acc >= 0.9f) { hi = h; break; }
  }
  (void)gotMid;
  // when the belief has two humps (the dates say one thing, a strong sign another) the middle falls
  // between them on a day neither supports: report the most likely day instead
  mid = 1;
  for (int h = 2; h <= CYCLE_H; h++) if (belief[h] > belief[mid]) mid = h;
  float near = 0;
  for (int h = mid - 2; h <= mid + 2; h++) if (h >= 1 && h <= CYCLE_H) near += belief[h];
  c.sure = (int)(near * 100 + 0.5f);
  // nothing seen lately, or the symptoms agree with the calendar: the calendar's guess stands
  if (!c.clues || mid == (c.calIn > 1 ? c.calIn : 1)) return;
  c.bySymptoms = true;
  (void)start;
  c.periodIn = mid;
  c.periodLo = lo;
  c.periodHi = hi;
  c.lateBy = 0;
}

const float *cycleBelief(int32_t today) {
  cycleInfo(today);
  return beliefOk ? belief : nullptr;
}

static CycleInfo info;
static int32_t infoDay = -1;
static uint32_t infoVer = 0;

static void computeInfo(int32_t today) {
  CycleInfo c;
  memset(&c, 0, sizeof c);
  findPeriods(today);
  c.cycleLen = 28;
  c.periodLen = 5;
  c.luteal = 14;
  c.spread = 3;
  c.known = nP > 0;
  // cycle and period lengths
  int lens[MAXP], nl = 0, plen[MAXP], np = 0, lut[MAXP], nlu = 0;
  for (int i = 0; i + 1 < nP; i++) {
    int L = pStart[i + 1] - pStart[i];
    if (L >= 15 && L <= 60) lens[nl++] = L;
  }
  for (int i = 0; i < nP; i++) {
    bool ongoing = i == nP - 1 && today - pEnd[i] <= 1;
    int L = pEnd[i] - pStart[i] + 1;
    if (!ongoing && L >= 2 && L <= 10) plen[np++] = L;
  }
  int a, sp;
  if (learn(lens, nl, a, sp)) { c.cycleLen = a; c.spread = nl >= 2 ? (sp < 1 ? 1 : sp) : 3; }
  if (learn(plen, np, a, sp)) c.periodLen = a;
  c.cycles = nl;
  // the luteal length, from cycles where ovulation showed itself
  for (int i = 0; i + 1 < nP; i++) {
    int L = pStart[i + 1] - pStart[i];
    if (L < 15 || L > 60) continue;
    int expect = L - 14, seen = -1;
    for (int k = expect - 5; k <= expect + 3; k++)
      if (k > 0 && ovSign(pStart[i] + k)) seen = k;
    if (seen > 0 && L - seen - 1 >= 9 && L - seen - 1 <= 18) lut[nlu++] = L - seen - 1;  // days after ovulation
  }
  if (learn(lut, nlu, a, sp)) c.luteal = a;
  if (!c.known) { info = c; return; }

  int32_t start = pStart[nP - 1];
  c.cycleDay = today - start + 1;
  c.ovDay = c.cycleLen - c.luteal;
  if (c.ovDay < c.periodLen + 2) c.ovDay = c.periodLen + 2;
  // this cycle's own signs move ovulation (0-based offsets from the start)
  for (int k = c.ovDay - 1 - 5; k <= c.ovDay - 1 + 3; k++)
    if (k > 0 && start + k <= today && ovSign(start + k)) { c.ovDay = k + 1; c.ovSeen = true; }
  int len = c.ovSeen ? c.ovDay + c.luteal : c.cycleLen;
  bool inPeriod = today - pEnd[nP - 1] <= 1 && c.cycleDay <= 10;
  // the calendar's guess, then what the symptoms say (not during a period: it has started)
  c.calIn = len + 1 - c.cycleDay;
  c.periodIn = c.calIn < 0 ? 0 : c.calIn;
  c.periodLo = c.periodIn - c.spread < 0 ? 0 : c.periodIn - c.spread;
  c.periodHi = c.periodIn + c.spread;
  if (!inPeriod) applySymptoms(c, today, start);
  if (c.bySymptoms) {   // the cycle is as long as the symptoms say; ovulation sits a luteal phase before its end
    len = c.cycleDay - 1 + c.periodIn;
    if (!c.ovSeen) {
      c.ovDay = len - c.luteal;
      if (c.ovDay < c.periodLen + 2) c.ovDay = c.periodLen + 2;
    }
  }
  int menEnd = inPeriod ? (c.cycleDay > c.periodLen ? c.cycleDay : c.periodLen) : c.periodLen;
  int ovStart = c.ovDay - 1, lutStart = c.ovDay + 2;
  if (ovStart <= menEnd) ovStart = menEnd + 1;
  if (lutStart <= ovStart) lutStart = ovStart + 1;
  c.ring[0] = menEnd + 1;
  c.ring[1] = ovStart;
  c.ring[2] = lutStart;
  c.ring[3] = len;
  int cd = c.cycleDay;
  if (!c.bySymptoms) {
    c.periodIn = len + 1 - cd;
    if (c.periodIn < 0) { c.lateBy = -c.periodIn; c.periodIn = 0; }
    c.periodLo = c.periodIn - c.spread;
    if (c.periodLo < 0) c.periodLo = 0;
    c.periodHi = c.periodIn + c.spread;
  }
  if (cd <= menEnd) {
    c.phase = PH_MENSTRUAL; c.phaseDay = cd; c.phaseLen = menEnd;
    c.nextPhase = ovStart > menEnd + 1 ? PH_FOLLICULAR : PH_OVULATORY; c.nextIn = menEnd + 1 - cd;
  } else if (cd < ovStart) {
    c.phase = PH_FOLLICULAR; c.phaseDay = cd - menEnd; c.phaseLen = ovStart - menEnd - 1;
    c.nextPhase = PH_OVULATORY; c.nextIn = ovStart - cd;
  } else if (cd < lutStart) {
    c.phase = PH_OVULATORY; c.phaseDay = cd - ovStart + 1; c.phaseLen = lutStart - ovStart;
    c.nextPhase = PH_LUTEAL; c.nextIn = lutStart - cd;
  } else {
    c.phase = PH_LUTEAL; c.phaseDay = cd - lutStart + 1; c.phaseLen = len - lutStart + 1;
    if (c.phaseDay > c.phaseLen) c.phaseLen = c.phaseDay;
    c.nextPhase = PH_MENSTRUAL; c.nextIn = c.periodIn;
  }
  c.fertileFrom = c.ovDay - 5 - cd;
  c.fertileTo = c.ovDay + 1 - cd;
  info = c;
}

const CycleInfo &cycleInfo(int32_t today) {
  if (!days) checkinLoad();
  if (today != infoDay || version != infoVer) {
    computeInfo(today);
    infoDay = today;
    infoVer = version;
  }
  return info;
}

// ------------------------------------------------------------- patterns (spec 13.3)
static const int NTHINGS = CK_ITEM_COUNT + MOOD_COUNT;
static Pattern pats[NTHINGS];
static int nPats = 0;
static int32_t patDay = -1;
static uint32_t patVer = 0;

static uint64_t bitsS[NTHINGS][6], bitsE[NTHINGS][6];
static uint16_t thingDays[NTHINGS];

// how strong the item usually is in the pattern's days, and the day it peaks
static void patternSev(Pattern &p, int first, int nc) {
  int sum[3] = {}, cnt[3] = {};
  for (int i = first; i < nc; i++) {
    int L = pStart[i + 1] - pStart[i];
    for (int w = 0; w < 3; w++) {
      int v = p.lo + w;                          // days before the period / cycle day
      int32_t d = p.fromEnd ? pStart[i + 1] - v : pStart[i] + v - 1;
      if (v > L) continue;
      CheckIn c;
      CheckInMore m;
      if (!checkinGet(d, c) || !ckHas(c, p.item) || !checkinGetMore(d, m)) continue;
      const CkDetail *e = ckDetail(m, p.item);
      if (e && e->sev) { sum[w] += e->sev; cnt[w]++; }
    }
  }
  int S = sum[0] + sum[1] + sum[2], C = cnt[0] + cnt[1] + cnt[2];
  if (!C) return;
  p.sev10 = (uint8_t)((S * 10 + C / 2) / C);
  int best = -1;
  for (int w = 0; w < 3; w++)
    if (cnt[w] && (best < 0 || sum[w] * cnt[best] > sum[best] * cnt[w])) best = w;
  p.peak = p.lo + best;
}

static void computePatterns(int32_t today) {
  nPats = 0;
  findPeriods(today);
  int nc = nP - 1;    // complete cycles
  if (nc < 3) return;
  int first = nc > 6 ? nc - 6 : 0;
  int of = nc - first, logged = 0;
  memset(bitsS, 0, sizeof bitsS);
  memset(bitsE, 0, sizeof bitsE);
  memset(thingDays, 0, sizeof thingDays);
  for (int i = first; i < nc; i++) {
    int L = pStart[i + 1] - pStart[i];
    if (L > 64) continue;
    for (int k = 0; k < L; k++) {
      CheckIn *s = slot(pStart[i] + k);
      if (!s || s->logged != 1) continue;
      logged++;
      PetMood f = checkinFeeling(*s);
      for (int t = 0; t < NTHINGS; t++) {
        if (!(t < CK_ITEM_COUNT ? ckHas(*s, t) : f == t - CK_ITEM_COUNT)) continue;
        thingDays[t]++;
        bitsS[t][i - first] |= 1ULL << k;          // bit 0: the first day of the period
        bitsE[t][i - first] |= 1ULL << (L - k - 1);  // bit 0: the day before the next period
      }
    }
  }
  for (int t = 0; t < NTHINGS; t++) {
    if (thingDays[t] < 3 || thingDays[t] * 2 > logged) continue;   // rare, or nearly every day: not a pattern
    Pattern best = {};
    for (int end = 1; end >= 0; end--)   // ties go to "before your period"
      for (int lo = 0; lo < 40; lo++) {
        uint64_t win = 7ULL << lo;
        int hits = 0;
        for (int i = 0; i < of; i++) hits += ((end ? bitsE[t][i] : bitsS[t][i]) & win) != 0;
        if (hits > best.hits) {
          best.item = t < CK_ITEM_COUNT ? t : PAT_FEELING + t - CK_ITEM_COUNT;
          best.fromEnd = end;
          best.lo = lo + 1;
          best.hi = lo + 3;
          best.hits = hits;
          best.of = of;
        }
      }
    if (best.hits >= 3 && best.hits * 10 >= best.of * 6) {
      if (t < CK_ITEM_COUNT && ckScale(t)) patternSev(best, first, nc);
      pats[nPats++] = best;
    }
  }
}

int cyclePatterns(int32_t today, const Pattern *&out) {
  if (!days) checkinLoad();
  if (today != patDay || version != patVer) {
    computePatterns(today);
    patDay = today;
    patVer = version;
  }
  out = pats;
  return nPats;
}

int cycleComingUp(int32_t today, Pattern *out, int max) {
  const Pattern *p;
  int n = cyclePatterns(today, p), got = 0;
  const CycleInfo &c = cycleInfo(today);
  if (!c.known) return 0;
  for (int i = 0; i < n && got < max; i++) {
    bool due = false;
    for (int k = 0; k <= 3 && !due; k++) {
      int v = p[i].fromEnd ? c.periodIn - k : c.cycleDay + k;   // days before the period / cycle day
      if (p[i].fromEnd && c.lateBy) v = 0;
      due = v >= p[i].lo && v <= p[i].hi;
    }
    if (due) out[got++] = p[i];
  }
  return got;
}

const char *patternName(const Pattern &p) {
  static char buf[32];
  if (p.item >= PAT_FEELING) {
    snprintf(buf, sizeof buf, "Feeling %s", MOOD_NAMES[p.item - PAT_FEELING]);
    return buf;
  }
  return CK_ITEMS[p.item].full;
}

void patternWhen(const Pattern &p, char *buf, int n) {
  if (p.fromEnd) snprintf(buf, n, "%d-%d days before period", p.lo, p.hi);
  else snprintf(buf, n, "Cycle days %d-%d", p.lo, p.hi);
}

bool patternStrength(const Pattern &p, char *buf, int n) {
  if (!p.sev10 || p.item >= PAT_FEELING) return false;
  int s = ckScale(p.item);
  if (s == 10) snprintf(buf, n, "~%d/10", (p.sev10 + 5) / 10);
  else {
    int k = (p.sev10 + 5) / 10;
    k = k < 1 ? 1 : k > 3 ? 3 : k;
    const char *word = "";
    for (int j = 0; j < 4; j++) {   // the item's own words: "Mild" .. "Severe" or "A little" .. "Strong"
      uint8_t q = CK_ITEM_QS[p.item][j];
      if (q == 0xFF) break;
      if (CK_QS[q].kind == CKQ_SEV) { word = CK_QS[q].opt[k - 1]; break; }
    }
    snprintf(buf, n, "%s", word);
    if (buf[0] >= 'A' && buf[0] <= 'Z') buf[0] += 32;
  }
  return true;
}

void patternText(const Pattern &p, char *buf, int n) {
  if (p.fromEnd) snprintf(buf, n, "%d-%d days before your period: %d of %d cycles", p.lo, p.hi, p.hits, p.of);
  else snprintf(buf, n, "Cycle days %d-%d: %d of %d cycles", p.lo, p.hi, p.hits, p.of);
  char st[16];
  if (!patternStrength(p, st, sizeof st)) return;
  int l = strlen(buf);
  if (p.fromEnd) snprintf(buf + l, n - l, ", usually %s, worst %d day%s before", st, p.peak, p.peak == 1 ? "" : "s");
  else snprintf(buf + l, n - l, ", usually %s, worst on day %d", st, p.peak);
}

// ------------------------------------------------------------- settings
static CycleCfg cfg;
static bool cfgLoaded = false;
CycleCfg &cycleCfg() {
  if (!cfgLoaded) {
    cfgLoaded = true;
    if (!(hal_load("cyclecfg", &cfg, sizeof cfg) == sizeof cfg && cfg.version == 1)) {
      cfg.version = 1;
      cfg.fertility = 0;
      cfg.remindMin = 18 * 60 + 30;
    }
  }
  return cfg;
}
void cycleCfgSave() { hal_save("cyclecfg", &cycleCfg(), sizeof cfg); }
