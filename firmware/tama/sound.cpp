#include "sound.h"
#include "hal.h"
#include "settings.h"
#include "music.h"
#include "sfx_data.h"   // the recorded ones (tools/sound/make_sfx.py)

const char *const SFX_NAMES[SFX_COUNT] = {"tick", "click", "back", "zoom in", "zoom out", "coin", "log", "need met",
                                          "game over", "evolve", "cycle end", "right", "wrong", "jump", "point", "throw",
                                          "thunk", "clang", "crash", "bounce", "spin", "place", "choo"};
// Who gives way to whom (see sound.h)
static const uint8_t SFX_PRIO[SFX_COUNT] = {0, 1, 1, 1, 1, 3, 4, 5, 6, 7, 8, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2};

// ---------------------------------------------------------------- the sound chip
// Two pulse voices and a noise voice with retro volume envelopes, as in Tamanimals' gbsynth.cpp (MIT),
// rendered at the headphones' 44.1 kHz and given in Hz instead of the old chip's register values.
namespace {
const uint32_t RATE = 44100, ENV_SAMPLES = RATE / 64;   // the envelope steps at 64 Hz, as on the old chip
const uint32_t DUTY[4] = {0x2000u, 0x4000u, 0x8000u, 0xC000u};   // 12.5, 25, 50, 75 %
struct Voice {
  uint32_t phase = 0, step = 0, envCount = 0, left = 0;
  float stepF = 0, slideF = 0;   // a pulse voice's step, and its change each block of 32 samples (a slide)
  uint8_t duty = 2, vol = 0, envPeriod = 0;
  int8_t envDir = 0;
  bool noise = false;
  uint16_t lfsr = 0x7FFF;
};
Voice v[3];
// The envelope's step: envPeriod 1..99 in 64ths of a second (the old chip's), 100 + n in milliseconds (a click's).
uint32_t envSamples(uint8_t p) { return p >= 100 ? (p - 100) * (RATE / 1000) + 1 : p * ENV_SAMPLES; }
void voiceStart(int ch, uint16_t hz, uint8_t duty, uint8_t vol, int8_t envDir, uint8_t envPeriod, uint16_t ms, int16_t slide) {
  Voice &g = v[ch];
  g.noise = ch == 2;
  g.lfsr = 0x7FFF;
  g.step = g.noise ? (hz ? 65536u / hz : 0) : (uint32_t)((uint64_t)hz * 65536u / RATE);   // noise: hz is samples a clock
  g.stepF = (float)g.step;
  g.slideF = g.noise ? 0 : slide * 32.0f / (RATE / 10) * 65536.0f / RATE;   // slide: Hz per 100 ms
  g.duty = duty & 3;
  g.vol = vol > 15 ? 15 : vol;
  g.envDir = envDir;
  g.envPeriod = envPeriod;
  g.envCount = envPeriod ? envSamples(envPeriod) : 0;
  g.left = (uint32_t)ms * RATE / 1000;
  g.phase = 0;
}
int16_t sample(int32_t scale) {
  int32_t mix = 0;
  for (Voice &g : v) {
    if (!g.left) continue;
    int32_t s = 0;
    if (g.noise) {
      g.phase += g.step;
      while (g.phase >= 0x10000u) {
        g.phase -= 0x10000u;
        uint16_t x = (g.lfsr ^ (g.lfsr >> 1)) & 1;
        g.lfsr = (uint16_t)((g.lfsr >> 1) | (x << 14));
      }
      s = g.step ? ((g.lfsr & 1) ? 1 : -1) : 0;
    } else if (g.step) {
      g.phase = (g.phase + g.step) & 0xFFFFu;
      s = g.phase < DUTY[g.duty] ? 1 : -1;
    }
    mix += s * g.vol;
    if (g.envPeriod && g.envDir && g.envCount && --g.envCount == 0) {
      int nv = g.vol + g.envDir;
      g.vol = nv < 0 ? 0 : nv > 15 ? 15 : nv;
      g.envCount = envSamples(g.envPeriod);
    }
    g.left--;
  }
  int32_t o = mix * scale;
  return (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
}

// ---------------------------------------------------------------- the jingles
// Each is up to three tracks (pulse, pulse, noise) of notes played one after another.
struct Note { uint16_t hz; uint8_t duty, vol; int8_t envDir; uint8_t envPeriod; uint16_t ms; int16_t slide; };
// Fast envelopes for clicks: 100 + n steps the volume every n ms.
enum : uint8_t { MS1 = 101, MS2 = 102, MS3 = 103, MS5 = 105 };
enum : uint16_t { G3 = 196, C4 = 262, D4 = 294, E4 = 330, F4 = 349, G4 = 392, A4 = 440, B4 = 494, C5 = 523, D5 = 587,
                  E5 = 659, F5 = 698, G5 = 784, A5 = 880, B5 = 988, C6 = 1047, D6 = 1175, E6 = 1319, G6 = 1568, C7 = 2093 };
#define N(hz, ms) {hz, 1, 10, -1, 2, ms}    // a plucked lead: 25 %, fading
#define S(hz, ms) {hz, 2, 6, -1, 4, ms}     // a soft square under it
#define R(ms) {0, 0, 0, 0, 0, ms}            // a rest
// The knob: a switch's click is a crack of noise over a low knock, and a smaller one as it springs back
const Note TICK0[] = {{2600, 1, 3, -1, MS1, 3}};
const Note TICK2[] = {{1, 0, 7, -1, MS1, 5}};
const Note CLICK0[] = {{240, 2, 10, -1, MS1, 16, -1200}};
const Note CLICK2[] = {{2, 0, 12, -1, MS1, 9}, {0, 0, 0, 0, 0, 34}, {1, 0, 6, -1, MS1, 5}};
const Note BACK0[] = {{170, 2, 10, -1, MS1, 18, -900}};
const Note BACK2[] = {{4, 0, 11, -1, MS1, 9}, {0, 0, 0, 0, 0, 26}, {3, 0, 6, -1, MS1, 6}};
// Zooming: a breath of air rising (in) or falling (out), and a faint tone sliding with it
const Note ZIN0[] = {{320, 1, 3, 0, 0, 210, 330}};
const Note ZIN2[] = {{14, 0, 3, 0, 0, 40}, {10, 0, 5, 0, 0, 40}, {7, 0, 6, 0, 0, 40}, {5, 0, 6, 0, 0, 40}, {4, 0, 5, -1, MS5, 70}};
const Note ZOUT0[] = {{950, 1, 3, 0, 0, 210, -330}};
const Note ZOUT2[] = {{4, 0, 3, 0, 0, 40}, {5, 0, 5, 0, 0, 40}, {7, 0, 6, 0, 0, 40}, {10, 0, 6, 0, 0, 40}, {14, 0, 5, -1, MS5, 70}};
const Note COIN[] = {{B5, 1, 9, 0, 0, 60}, {E6, 1, 9, -1, 3, 280}};
const Note LOG[] = {N(E5, 55), N(G5, 55), N(C6, 140)};
const Note MET1[] = {N(C6, 70), N(E6, 70), N(G6, 70), {C7, 1, 10, -1, 4, 320}};
const Note MET2[] = {S(C5, 140), S(E5, 140), {G5, 2, 6, -1, 5, 260}};
const Note OVER1[] = {N(G5, 180), N(E5, 180), N(C5, 180), {G4, 1, 10, -1, 6, 520}};
const Note OVER2[] = {S(C4, 360), {G3, 2, 6, -1, 7, 700}};
const Note OVER3[] = {R(540), {40, 0, 5, -1, 3, 160}};   // a soft thud at the last note
const Note EVO1[] = {N(C5, 75), N(E5, 75), N(G5, 75), N(C6, 75), N(E6, 75), N(G6, 75), {C7, 1, 11, -1, 6, 600}};
const Note EVO2[] = {S(C4, 225), S(G4, 225), {C5, 2, 7, -1, 7, 750}};
const Note EVO3[] = {R(450), {3, 0, 4, -1, 4, 400}};      // a shimmer as it lands
const Note END1[] = {N(E5, 320), N(G5, 320), N(A5, 320), N(G5, 320), N(E5, 320), N(D5, 320), {C5, 1, 10, -1, 7, 1100}};
const Note END2[] = {S(C4, 640), S(F4, 640), S(C4, 640), {G3, 2, 6, -1, 7, 1180}};
// The games
const Note RIGHT0[] = {{C6, 1, 10, 0, 0, 55}, {G6, 1, 10, -1, 3, 200}};
const Note RIGHT1[] = {{0, 0, 0, 0, 0, 55}, {C6, 2, 5, -1, 3, 200}};
const Note WRONG0[] = {{150, 3, 10, 0, 0, 110}, R(30), {120, 3, 10, -1, 4, 200}};
const Note WRONG1[] = {{156, 2, 6, 0, 0, 110}, R(30), {125, 2, 6, -1, 4, 200}};
const Note JUMP0[] = {{280, 1, 9, -1, 4, 150, 1100}};
const Note POINT0[] = {{B5, 1, 7, 0, 0, 40}, {E6, 1, 7, -1, 2, 110}};
const Note THROW0[] = {{500, 1, 4, 0, 0, 110, 1100}};
const Note THROW2[] = {{8, 0, 4, 0, 0, 30}, {5, 0, 6, 0, 0, 30}, {3, 0, 7, 0, 0, 30}, {2, 0, 5, -1, MS3, 30}};
const Note THUNK0[] = {{130, 2, 11, -1, MS3, 60, -500}};
const Note THUNK2[] = {{6, 0, 12, -1, MS1, 16}};
const Note CLANG0[] = {{1800, 1, 10, -1, 3, 420}};
const Note CLANG1[] = {{2450, 1, 8, -1, 2, 360}};
const Note CLANG2[] = {{1, 0, 10, -1, MS2, 30}};
const Note CRASH0[] = {{110, 2, 10, -1, 4, 320, -400}};
const Note CRASH2[] = {{9, 0, 13, -1, 3, 380}};
const Note BOUNCE0[] = {{190, 2, 8, -1, MS5, 70, 900}};
const Note SPIN0[] = {{600, 1, 6, -1, MS5, 80, 1600}};
const Note PLACE0[] = {{330, 2, 8, -1, MS2, 30}};
const Note PLACE2[] = {{3, 0, 9, -1, MS1, 10}};
const Note CHOO0[] = {{E6, 2, 8, 0, 0, 230}, R(50), {D6, 2, 8, -1, 4, 330}};
const Note CHOO1[] = {{C6, 2, 6, 0, 0, 230}, R(50), {B5, 2, 6, -1, 4, 330}};
const Note CHOO2[] = {{6, 0, 4, 0, 0, 230}, R(50), {6, 0, 4, -1, 4, 330}};
#undef N
#undef S
#undef R
struct Track { const Note *n; uint8_t count; };
#define T(a) {a, (uint8_t)(sizeof a / sizeof a[0])}
const Track TRACKS[SFX_COUNT][3] = {
  {T(TICK0), {}, T(TICK2)}, {T(CLICK0), {}, T(CLICK2)}, {T(BACK0), {}, T(BACK2)}, {T(ZIN0), {}, T(ZIN2)},
  {T(ZOUT0), {}, T(ZOUT2)}, {T(COIN), {}, {}}, {T(LOG), {}, {}}, {T(MET1), T(MET2), {}},
  {T(OVER1), T(OVER2), T(OVER3)}, {T(EVO1), T(EVO2), T(EVO3)}, {T(END1), T(END2), {}},
  {T(RIGHT0), T(RIGHT1), {}}, {T(WRONG0), T(WRONG1), {}}, {T(JUMP0), {}, {}}, {T(POINT0), {}, {}},
  {T(THROW0), {}, T(THROW2)}, {T(THUNK0), {}, T(THUNK2)}, {T(CLANG0), T(CLANG1), T(CLANG2)},
  {T(CRASH0), {}, T(CRASH2)}, {T(BOUNCE0), {}, {}}, {T(SPIN0), {}, {}}, {T(PLACE0), {}, T(PLACE2)},
  {T(CHOO0), T(CHOO1), T(CHOO2)},
};
#undef T

// What the audio thread is playing. soundPlay (the app's thread) only writes `pending`.
volatile int8_t pending = -1;
volatile uint8_t level = 5;   // 1..10
volatile int8_t playing = -1;
volatile uint32_t recAt = 0;          // how far into a recording
volatile uint32_t pendingFrom = 0;    // where a new one starts
volatile uint32_t recEnd = 0xFFFFFFFF;   // where it stops for now (soundScrub moves it on); waits there
bool parked = false;                  // waiting at recEnd: fade back in when it moves on
const int EDGE = 96;                  // samples of fade where a part stops and starts (2 ms: no click)
uint8_t at[3];

int fill(int16_t *lr, int n) {
  int8_t p = pending;
  if (p >= 0) {
    pending = -1;
    playing = p;
    for (int c = 0; c < 3; c++) { at[c] = 0; v[c].left = 0; }
    recAt = pendingFrom;
    parked = recAt > 0;   // starting part way in: fade in
  }
  if (playing < 0) return 0;
  const Recording &rec = RECORDINGS[playing];
  if (rec.pcm) {   // a recording: as loud as it was made at 10, quieter below
    uint32_t end = recEnd < rec.n ? recEnd : rec.n, from = recAt;
    if (from >= end) {   // the end, or waiting for the next part (soundScrub)
      if (end >= rec.n) playing = -1;
      else parked = true;
      return 0;
    }
    int m = end - from < (uint32_t)n ? (int)(end - from) : n;
    bool fadeIn = parked, fadeOut = from + m == end && end < rec.n;
    parked = false;
    for (int i = 0; i < m; i++) {
      int32_t x = rec.pcm[from + i] * level / 10;
      if (fadeIn && i < EDGE) x = x * i / EDGE;
      if (fadeOut && m - i <= EDGE) x = x * (m - i - 1) / EDGE;
      lr[2 * i] = lr[2 * i + 1] = (int16_t)x;
    }
    recAt = from + m;
    return m;
  }
  const int32_t scale = level * 50;   // one voice at full: 7500 at level 10, gentle in headphones
  int done = 0;
  while (done < n) {
    bool any = false;
    for (int c = 0; c < 3; c++) {   // each track's next note, once the last has ended
      const Track &t = TRACKS[playing][c];
      if (!v[c].left && at[c] < t.count) {
        const Note &k = t.n[at[c]++];
        voiceStart(c, k.hz, k.duty, k.vol, k.envDir, k.envPeriod, k.ms, k.slide);
      }
      if (v[c].left) any = true;
    }
    if (!any) { playing = -1; break; }
    for (Voice &g : v)   // slides move once a block
      if (g.left && g.slideF != 0) {
        g.stepF += g.slideF;
        if (g.stepF < 0) g.stepF = 0;
        g.step = (uint32_t)g.stepF;
      }
    int m = n - done < 32 ? n - done : 32;
    for (int i = 0; i < m; i++, done++) lr[2 * done] = lr[2 * done + 1] = sample(scale);
  }
  return done;
}

bool outputOn = false;   // the headphone output is ours (not the music's)
uint32_t until = 0;      // when the last sound ends
int8_t lastSfx = -1;
}  // namespace

uint32_t soundLengthMs(Sfx s) {
  if (RECORDINGS[s].pcm) return RECORDINGS[s].n * 1000 / RATE;
  uint32_t longest = 0;
  for (const Track &t : TRACKS[s]) {
    uint32_t ms = 0;
    for (int i = 0; i < t.count; i++) ms += t.n[i].ms;
    if (ms > longest) longest = ms;
  }
  return longest;
}

static bool mayPlay(Sfx s, uint32_t now) {
  if (s >= SFX_COUNT || !settings.sound || playerActive()) return false;
  if (lastSfx >= 0 && SFX_PRIO[lastSfx] > SFX_PRIO[s] && (int32_t)(until - now) > 0 && until - now < 10000)
    return false;   // something more important is playing
  return true;
}

void soundPlay(Sfx s) {
  uint32_t now = hal_millis();
  if (!mayPlay(s, now)) return;
  level = settings.sound;
  lastSfx = s;
  until = now + soundLengthMs(s) + 60;
  pendingFrom = 0;
  recEnd = 0xFFFFFFFF;
  pending = s;
  hal_audio_begin(fill);
  outputOn = true;
}

void soundScrub(Sfx s, int from, int to, int parts) {
  const Recording &rec = RECORDINGS[s < SFX_COUNT ? s : 0];
  if (!rec.pcm) { if (from == 0) soundPlay(s); return; }   // a synth sound: all of it, at the start
  uint32_t now = hal_millis();
  if (!mayPlay(s, now)) return;
  uint32_t a = rec.n * from / parts, b = rec.n * to / parts;
  int8_t p = pending, cur = p >= 0 ? p : playing;   // (about to start, or playing)
  uint32_t here = p >= 0 ? pendingFrom : recAt;
  level = settings.sound;
  // carrying on: this sound is already going to play up to (about) where this part starts: move its end on
  uint32_t goingTo = recEnd;
  bool carryOn = cur == s && here <= b && goingTo != 0xFFFFFFFF && goingTo + RATE / 50 >= a && goingTo <= a + RATE / 50;
  recEnd = b;
  if (!carryOn) {
    pendingFrom = a;
    pending = s;
    here = a;
  }
  lastSfx = s;
  until = now + (b > here ? (b - here) * 1000 / RATE : 0) + 60;
  hal_audio_begin(fill);
  outputOn = true;
}

void soundService(uint32_t now) {
  if (!outputOn) return;
  if (playerActive()) { outputOn = false; return; }   // the music has the output now
  if ((int32_t)(now - until) > 3000) {                // a few seconds after: off, for the battery
    hal_audio_end();
    outputOn = false;
  }
}
