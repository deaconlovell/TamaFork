#include "sound.h"
#include "hal.h"
#include "settings.h"
#include "music.h"

const char *const SFX_NAMES[SFX_COUNT] = {"click", "back", "coin", "log", "need met", "game over", "evolve", "cycle end"};

// ---------------------------------------------------------------- the sound chip
// Two pulse voices and a noise voice with retro volume envelopes, as in Tamanimals' gbsynth.cpp (MIT),
// rendered at the headphones' 44.1 kHz and given in Hz instead of the old chip's register values.
namespace {
const uint32_t RATE = 44100, ENV_SAMPLES = RATE / 64;   // the envelope steps at 64 Hz, as on the old chip
const uint32_t DUTY[4] = {0x2000u, 0x4000u, 0x8000u, 0xC000u};   // 12.5, 25, 50, 75 %
struct Voice {
  uint32_t phase = 0, step = 0, envCount = 0, left = 0;
  uint8_t duty = 2, vol = 0, envPeriod = 0;
  int8_t envDir = 0;
  bool noise = false;
  uint16_t lfsr = 0x7FFF;
};
Voice v[3];
void voiceStart(int ch, uint16_t hz, uint8_t duty, uint8_t vol, int8_t envDir, uint8_t envPeriod, uint16_t ms) {
  Voice &g = v[ch];
  g.noise = ch == 2;
  g.lfsr = 0x7FFF;
  g.step = g.noise ? (hz ? 65536u / hz : 0) : (uint32_t)((uint64_t)hz * 65536u / RATE);   // noise: hz is samples a clock
  g.duty = duty & 3;
  g.vol = vol > 15 ? 15 : vol;
  g.envDir = envDir;
  g.envPeriod = envPeriod;
  g.envCount = envPeriod ? envPeriod * ENV_SAMPLES : 0;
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
      g.envCount = g.envPeriod * ENV_SAMPLES;
    }
    g.left--;
  }
  int32_t o = mix * scale;
  return (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
}

// ---------------------------------------------------------------- the jingles
// Each is up to three tracks (pulse, pulse, noise) of notes played one after another.
struct Note { uint16_t hz; uint8_t duty, vol; int8_t envDir; uint8_t envPeriod; uint16_t ms; };
enum : uint16_t { G3 = 196, C4 = 262, D4 = 294, E4 = 330, F4 = 349, G4 = 392, A4 = 440, B4 = 494, C5 = 523, D5 = 587,
                  E5 = 659, F5 = 698, G5 = 784, A5 = 880, B5 = 988, C6 = 1047, D6 = 1175, E6 = 1319, G6 = 1568, C7 = 2093 };
#define N(hz, ms) {hz, 1, 10, -1, 2, ms}    // a plucked lead: 25 %, fading
#define S(hz, ms) {hz, 2, 6, -1, 4, ms}     // a soft square under it
#define R(ms) {0, 0, 0, 0, 0, ms}            // a rest
const Note CLICK[] = {{G6, 1, 6, -1, 1, 22}};
const Note BACK[] = {{C6, 1, 5, -1, 1, 18}, {G5, 1, 5, -1, 1, 30}};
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
#undef N
#undef S
#undef R
struct Track { const Note *n; uint8_t count; };
#define T(a) {a, (uint8_t)(sizeof a / sizeof a[0])}
const Track TRACKS[SFX_COUNT][3] = {
  {T(CLICK), {}, {}}, {T(BACK), {}, {}}, {T(COIN), {}, {}}, {T(LOG), {}, {}}, {T(MET1), T(MET2), {}},
  {T(OVER1), T(OVER2), T(OVER3)}, {T(EVO1), T(EVO2), T(EVO3)}, {T(END1), T(END2), {}},
};
#undef T

// What the audio thread is playing. soundPlay (the app's thread) only writes `pending`.
volatile int8_t pending = -1;
volatile uint8_t level = 5;   // 1..10
int8_t playing = -1;
uint8_t at[3];

int fill(int16_t *lr, int n) {
  int8_t p = pending;
  if (p >= 0) {
    pending = -1;
    playing = p;
    for (int c = 0; c < 3; c++) { at[c] = 0; v[c].left = 0; }
  }
  if (playing < 0) return 0;
  const int32_t scale = level * 50;   // one voice at full: 7500 at level 10, gentle in headphones
  int done = 0;
  while (done < n) {
    bool any = false;
    for (int c = 0; c < 3; c++) {   // each track's next note, once the last has ended
      const Track &t = TRACKS[playing][c];
      if (!v[c].left && at[c] < t.count) {
        const Note &k = t.n[at[c]++];
        voiceStart(c, k.hz, k.duty, k.vol, k.envDir, k.envPeriod, k.ms);
      }
      if (v[c].left) any = true;
    }
    if (!any) { playing = -1; break; }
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
  uint32_t longest = 0;
  for (const Track &t : TRACKS[s]) {
    uint32_t ms = 0;
    for (int i = 0; i < t.count; i++) ms += t.n[i].ms;
    if (ms > longest) longest = ms;
  }
  return longest;
}

void soundPlay(Sfx s) {
  if (s >= SFX_COUNT || !settings.sound || playerActive()) return;
  uint32_t now = hal_millis();
  if (lastSfx > s && (int32_t)(until - now) > 0 && until - now < 10000) return;   // something more important is playing
  level = settings.sound;
  lastSfx = s;
  until = now + soundLengthMs(s) + 60;
  pending = s;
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
