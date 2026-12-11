#include "music.h"
#include <mutex>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include "hal.h"
#include "json.h"
#include "minimp3.h"

// ---------------------------------------------------------------- text
static int utf8Next(const unsigned char *s, int len, int &i) {   // a code point, or -1
  unsigned c = s[i++];
  if (c < 0x80) return c;
  int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
  if (!more) return -1;
  unsigned cp = c & (0x3F >> more);
  for (int k = 0; k < more; k++) {
    if (i >= len || (s[i] & 0xC0) != 0x80) return -1;
    cp = (cp << 6) | (s[i++] & 0x3F);
  }
  return (int)cp;
}
static const char *fold(int cp) {   // Latin letters without their accents, and common punctuation
  static const char *const L1 = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";   // U+00C0..U+00FF
  static char one[2];
  if (cp >= 0xC0 && cp <= 0xFF) { one[0] = L1[cp - 0xC0]; one[1] = 0; return cp == 0xC6 ? "AE" : cp == 0xE6 ? "ae" : cp == 0xDF ? "ss" : one; }
  switch (cp) {
    case 0x2018: case 0x2019: case 0x201B: case 0x2032: return "'";
    case 0x201C: case 0x201D: case 0x2033: return "\"";
    case 0x2013: case 0x2014: case 0x2212: return "-";
    case 0x2026: return "...";
    case 0x00A0: case 0x2009: case 0x200A: return " ";
    case 0x0152: return "OE";
    case 0x0153: return "oe";
    case 0x0160: return "S";
    case 0x0161: return "s";
    case 0x017D: return "Z";
    case 0x017E: return "z";
    case 0x0141: return "L";
    case 0x0142: return "l";
    case 0x00A1: return "!";
    case 0x00BF: return "?";
    case 0x00B4: return "'";
  }
  if (cp >= 0x100 && cp <= 0x17F) {   // Latin Extended-A: pairs of upper/lower case of a few bases
    static const char *const EA = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiJjJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    one[0] = EA[cp - 0x100];
    one[1] = 0;
    return one;
  }
  return nullptr;
}
void musicAscii(char *out, int cap, const char *in, int len) {
  if (cap <= 0) return;
  if (len < 0) len = (int)strlen(in);
  int o = 0, i = 0;
  const unsigned char *s = (const unsigned char *)in;
  while (i < len && o < cap - 1) {
    int cp = utf8Next(s, len, i);
    if (cp >= 0x20 && cp < 0x7F) { out[o++] = (char)cp; continue; }
    if (cp < 0x20 && cp >= 0) continue;
    const char *f = cp > 0 ? fold(cp) : nullptr;
    bool symbol = (cp >= 0x2000 && cp < 0x2C00) || (cp >= 0xFE00 && cp < 0xFE10) || cp >= 0x1F000;
    if (!f) f = symbol ? "" : "?";   // emoji and symbols are left out; other letters show as ?
    while (*f && o < cap - 1) out[o++] = *f++;
  }
  out[o] = 0;
  // tidy what leaving things out left behind: doubled spaces, and spaces at the ends
  int w = 0;
  for (int r = 0; out[r]; r++)
    if (out[r] != ' ' || (w && out[w - 1] != ' ')) out[w++] = out[r];
  while (w && out[w - 1] == ' ') w--;
  out[w] = 0;
}

// ---------------------------------------------------------------- the library
static const int MAX_PLAYLISTS = 256, MAX_SONGS = 8192;
static Playlist *lists = nullptr;
static int nLists = 0;
static Song *browse = nullptr, *queue = nullptr;
static int nBrowse = 0, browseIdx = -1;

static const char *ALL = "*all";   // the slug of "All songs", made from tracks.tsv
static bool isMaster(const Playlist &p) { return !strcmp(p.slug, "tree-sap"); }   // Ber's master playlist
static int rank(const Playlist &p) { return isMaster(p) ? 0 : !strcmp(p.slug, ALL) ? 1 : 2; }
static int cmpName(const Playlist &a, const Playlist &b) {
  if (rank(a) != rank(b)) return rank(a) - rank(b);
  for (int i = 0;; i++) {
    int x = tolower((unsigned char)a.name[i]), y = tolower((unsigned char)b.name[i]);
    if (x != y || !x) return x - y;
  }
}

bool musicLoad() {
  if (!lists) lists = (Playlist *)hal_big_alloc(sizeof(Playlist) * MAX_PLAYLISTS);
  nLists = 0;
  browseIdx = -1;
  nBrowse = 0;
  if (!lists) return false;
  size_t n = 0;
  uint8_t *doc = hal_file_load("/music/playlists.json", &n, 512 * 1024);
  if (!doc) return false;
  // the loader doesn't promise a 0 at the end: make one
  char *s = (char *)doc;
  static char *buf = nullptr;
  static size_t bufCap = 0;
  if (n + 1 > bufCap) {
    bufCap = n + 1 > 64 * 1024 ? n + 1 : 64 * 1024;
    buf = (char *)hal_big_alloc(bufCap);
  }
  if (!buf) { hal_file_free(doc); return false; }
  memcpy(buf, s, n);
  buf[n] = 0;
  hal_file_free(doc);
  char tmp[160];
  for (int i = 0; nLists < MAX_PLAYLISTS; i++) {
    const char *o = jsonAt(buf, i);
    if (!o) break;
    Playlist &p = lists[nLists];
    if (!jsonStr(jsonKey(o, "slug"), p.slug, sizeof p.slug)) continue;
    jsonStr(jsonKey(o, "name"), tmp, sizeof tmp);
    musicAscii(p.name, sizeof p.name, tmp);
    for (int k = (int)strlen(p.name) - 1; k >= 0 && p.name[k] == ' '; k--) p.name[k] = 0;   // "tree sap "
    if (isMaster(p)) snprintf(p.name, sizeof p.name, "Tree Sap");
    long c = jsonNum(jsonKey(o, "count"));
    p.count = (uint16_t)(c < 0 ? 0 : c > 65535 ? 65535 : c);
    if (p.count) nLists++;   // an empty playlist has nothing to play
  }
  // every song on the card, from the manifest's count (the list itself is read when it's opened)
  if (nLists < MAX_PLAYLISTS) {
    uint8_t *m = hal_file_load("/music/manifest.json", &n, 16 * 1024);
    long count = 0;
    if (m) {
      char mb[1024];
      size_t k = n < sizeof mb - 1 ? n : sizeof mb - 1;
      memcpy(mb, m, k);
      mb[k] = 0;
      count = jsonNum(jsonKey(jsonKey(mb, "tracks"), "count"));
      hal_file_free(m);
    }
    if (count > 0) {
      Playlist &p = lists[nLists++];
      snprintf(p.name, sizeof p.name, "All songs");
      snprintf(p.slug, sizeof p.slug, "%s", ALL);
      p.count = (uint16_t)(count > 65535 ? 65535 : count);
    }
  }
  for (int i = 1; i < nLists; i++)   // insertion sort: a few hundred at most
    for (int j = i; j > 0 && cmpName(lists[j], lists[j - 1]) < 0; j--) {
      Playlist t = lists[j];
      lists[j] = lists[j - 1];
      lists[j - 1] = t;
    }
  hal_log("[music] %d playlists\n", nLists);
  return nLists > 0;
}
int musicPlaylistCount() { return nLists; }
const Playlist &musicPlaylist(int i) { return lists[i < 0 ? 0 : i >= nLists ? nLists - 1 : i]; }
int musicSongCount() { return nBrowse; }
const Song &musicSong(int k) { return browse[k < 0 ? 0 : k >= nBrowse ? nBrowse - 1 : k]; }
int musicOpenIndex() { return browseIdx; }

// One .m3u into songs; returns how many.
static int readM3u(const char *slug, Song *out) {
  char path[80];
  snprintf(path, sizeof path, "/music/playlists/%s.m3u", slug);
  HalFile *f = hal_fopen(path);
  if (!f) return 0;
  int n = 0;
  static char chunk[4096];
  char line[512];
  int ll = 0, got;
  Song pending;
  memset(&pending, 0, sizeof pending);
  bool haveInfo = false;
  auto take = [&](char *l, int len) {
    while (len && (l[len - 1] == '\r' || l[len - 1] == ' ')) l[--len] = 0;
    if (!strncmp(l, "#EXTINF:", 8)) {
      memset(&pending, 0, sizeof pending);
      char *comma = strchr(l + 8, ',');
      pending.secs = (uint16_t)atoi(l + 8);
      if (comma) {
        const char *at = comma + 1, *dash = strstr(at, " - ");
        if (dash) {
          musicAscii(pending.artist, sizeof pending.artist, at, (int)(dash - at));
          musicAscii(pending.title, sizeof pending.title, dash + 3);
        } else musicAscii(pending.title, sizeof pending.title, at);
      }
      haveInfo = true;
    } else if (len && l[0] != '#' && n < MAX_SONGS) {
      const char *slash = strrchr(l, '/');
      const char *name = slash ? slash + 1 : l;
      const char *dot = strrchr(name, '.');
      int idLen = dot ? (int)(dot - name) : (int)strlen(name);
      if (idLen <= 0 || idLen > 23) return;
      Song &s = out[n++];
      s = haveInfo ? pending : Song{};
      memcpy(s.id, name, idLen);
      s.id[idLen] = 0;
      if (!s.title[0]) snprintf(s.title, sizeof s.title, "%s", s.id);
      haveInfo = false;
    }
  };
  while ((got = hal_fread(f, chunk, sizeof chunk)) > 0) {
    for (int i = 0; i < got; i++) {
      char c = chunk[i];
      if (c == '\n') { line[ll] = 0; take(line, ll); ll = 0; }
      else if (ll < (int)sizeof line - 1) line[ll++] = c;
    }
  }
  if (ll) { line[ll] = 0; take(line, ll); }
  hal_fclose(f);
  return n;
}

// Every song in tracks.tsv, by artist and then title.
static int cmpSong(const void *a, const void *b) {
  const Song &x = *(const Song *)a, &y = *(const Song *)b;
  int c = strcasecmp(x.artist, y.artist);
  return c ? c : strcasecmp(x.title, y.title);
}
static int readAll(Song *out) {
  HalFile *f = hal_fopen("/music/tracks.tsv");
  if (!f) return 0;
  int n = 0, ll = 0, got;
  static char chunk[4096];
  char line[600];
  auto take = [&](char *l) {
    if (l[0] == '#' || !l[0] || n >= MAX_SONGS) return;
    const char *col[10];
    int c = 0;
    col[c++] = l;
    for (char *p = l; *p && c < 10; p++)
      if (*p == '\t') { *p = 0; col[c++] = p + 1; }
    if (c < 9 || strlen(col[0]) > 23) return;
    Song &s = out[n++];
    memset(&s, 0, sizeof s);
    snprintf(s.id, sizeof s.id, "%s", col[0]);
    s.secs = (uint16_t)atoi(col[4]);
    musicAscii(s.title, sizeof s.title, col[7]);
    musicAscii(s.artist, sizeof s.artist, col[8]);
  };
  while ((got = hal_fread(f, chunk, sizeof chunk)) > 0)
    for (int i = 0; i < got; i++) {
      if (chunk[i] == '\n') { line[ll] = 0; take(line); ll = 0; }
      else if (ll < (int)sizeof line - 1) line[ll++] = chunk[i];
    }
  if (ll) { line[ll] = 0; take(line); }
  hal_fclose(f);
  qsort(out, n, sizeof(Song), cmpSong);
  return n;
}

int musicOpen(int i) {
  if (i < 0 || i >= nLists) return 0;
  if (!browse) browse = (Song *)hal_big_alloc(sizeof(Song) * MAX_SONGS);
  if (!browse) return 0;
  nBrowse = !strcmp(lists[i].slug, ALL) ? readAll(browse) : readM3u(lists[i].slug, browse);
  if (nBrowse) lists[i].count = (uint16_t)nBrowse;
  browseIdx = i;
  return nBrowse;
}

static void trackPath(const char *id, char *out, int cap) {
  snprintf(out, cap, "/music/tracks/%c%c/%s.mp3", tolower((unsigned char)id[0]), tolower((unsigned char)id[1]), id);
}

// tracks.tsv is sorted by id: find a song's line by halving, a few short reads.
static bool tsvLine(const char *id, char *line, int cap) {
  HalFile *f = hal_fopen("/music/tracks.tsv");
  if (!f) return false;
  uint32_t lo = 0, hi = hal_fsize(f);
  bool found = false;
  int idLen = (int)strlen(id);
  for (int step = 0; step < 40 && lo < hi; step++) {
    uint32_t mid = lo + (hi - lo) / 2;
    // the first line that starts after mid (or at 0)
    uint32_t at = mid;
    char b[400];
    hal_fseek(f, at);
    int got = hal_fread(f, b, sizeof b - 1);
    if (got <= 0) break;
    b[got] = 0;
    int start = 0;
    if (at > 0) {
      char *nl = strchr(b, '\n');
      if (!nl) { hi = mid; continue; }
      start = (int)(nl - b) + 1;
      if (at + start >= hi) { hi = mid; continue; }
      if (start > got - 30) {   // too near the end of what was read: read from the line's start
        at += start;
        hal_fseek(f, at);
        got = hal_fread(f, b, sizeof b - 1);
        if (got <= 0) break;
        b[got] = 0;
        start = 0;
      }
    }
    char *l = b + start;
    char *tab = strchr(l, '\t');
    if (!tab) { hi = mid; continue; }
    int c = l[0] == '#' ? -1 : strncmp(l, id, idLen);
    if (c == 0 && tab - l != idLen) c = (int)(tab - l) - idLen;
    if (c == 0) {
      char *end = strchr(l, '\n');
      int len = end ? (int)(end - l) : (int)strlen(l);
      if (len >= cap) len = cap - 1;
      memcpy(line, l, len);
      line[len] = 0;
      found = true;
      break;
    }
    if (c < 0) lo = at + start + (uint32_t)(strchr(l, '\n') ? strchr(l, '\n') - l + 1 : 1);
    else hi = mid;
  }
  hal_fclose(f);
  return found;
}

bool musicArt(const char *id, uint16_t *out) {
  char line[400];
  if (!tsvLine(id, line, sizeof line)) return false;
  // id path size crc32 duration gain album_id ...
  const char *p = line;
  for (int k = 0; k < 6 && p; k++) { p = strchr(p, '\t'); if (p) p++; }
  if (!p) return false;
  const char *e = strchr(p, '\t');
  int len = e ? (int)(e - p) : (int)strlen(p);
  if (len <= 0 || len > 40) return false;
  char path[80];
  snprintf(path, sizeof path, "/music/art/%.*s.565", len, p);
  HalFile *f = hal_fopen(path);
  if (!f) return false;
  int got = hal_fread(f, out, 120 * 120 * 2);
  hal_fclose(f);
  return got == 120 * 120 * 2;
}

// ---------------------------------------------------------------- playing
// The card is read ahead into `buf` (PSRAM) by the app's thread; the audio thread decodes from it.
// Both sides take `lock` for their short moments with the shared state.
static const uint32_t CAP = 256 * 1024, CHUNK = 16 * 1024;
static std::mutex lock;
static uint8_t *buf = nullptr;
static uint32_t rd = 0, wr = 0;        // what's still to decode is buf[rd..wr)
static bool eof = true, ended = false, playing = false, loading = false;   // loading: a song's start is being read
static uint32_t frames = 0;            // played of this song
static uint32_t underruns = 0;         // times the card hadn't kept up (the serial "music" shows it)
static mp3dec_t dec;
static int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
static int pcmAt = 0, pcmN = 0;        // frames of pcm not yet given out
static int gain = 0;                   // 0..256, from the volume
static HalFile *file = nullptr;

static int nQueue = 0, qAt = 0, volume = 12;
static uint16_t *order = nullptr;      // the order to play the queue in
static bool shuffled = false;
static char listName[40] = "", error[48] = "";
static bool volLoaded = false;

struct MusicSaved { uint8_t version, volume, shuffle, pad; };
static void loadVolume() {
  if (volLoaded) return;
  volLoaded = true;
  MusicSaved m;
  if (hal_load("music", &m, sizeof m) == sizeof m && m.version == 1) volume = m.volume > VOLUME_MAX ? VOLUME_MAX : m.volume;
}
static void saveVolume() {
  MusicSaved m = {1, (uint8_t)volume, (uint8_t)shuffled, 0};
  hal_save("music", &m, sizeof m);
}
static void setGain() {   // a gentle curve: the low steps are quiet enough for bed
  int v = volume;
  std::lock_guard<std::mutex> g(lock);
  gain = v * v * 256 / (VOLUME_MAX * VOLUME_MAX);
}

static int audioFill(int16_t *lr, int n) {
  std::lock_guard<std::mutex> g(lock);
  if (!playing || loading) return 0;
  int out = 0;
  while (out < n) {
    if (pcmAt < pcmN) {
      int k = pcmN - pcmAt;
      if (k > n - out) k = n - out;
      for (int i = 0; i < k * 2; i++) lr[out * 2 + i] = (int16_t)((pcm[pcmAt * 2 + i] * gain) >> 8);
      pcmAt += k;
      out += k;
      frames += k;
      continue;
    }
    uint32_t have = wr - rd;
    if (have < 2048 && !eof) { underruns++; break; }   // waiting for the card: a moment of silence
    if (have == 0) { ended = true; break; }
    mp3dec_frame_info_t info;
    int16_t mono[MINIMP3_MAX_SAMPLES_PER_FRAME];
    int samples = mp3dec_decode_frame(&dec, buf + rd, (int)have, mono, &info);
    if (!info.frame_bytes) { if (eof) { rd = wr; ended = true; } break; }   // nothing more it can read
    rd += info.frame_bytes;
    if (samples <= 0) continue;   // a skipped tag or a frame it needed for the next
    if (info.channels == 1)
      for (int i = 0; i < samples; i++) pcm[i * 2] = pcm[i * 2 + 1] = mono[i];
    else memcpy(pcm, mono, samples * 4);
    pcmAt = 0;
    pcmN = samples;
  }
  return out;
}

// Read the next piece of the file in (the app's thread only).
static void readAhead() {
  if (!file || eof) return;
  {
    std::lock_guard<std::mutex> g(lock);
    if (wr - rd > CAP - CHUNK) return;   // full enough
    if (rd > CAP / 2 || wr + CHUNK > CAP) {   // slide what's left to the front
      memmove(buf, buf + rd, wr - rd);
      wr -= rd;
      rd = 0;
    }
  }
  int got = hal_fread(file, buf + wr, CHUNK);   // past wr: the audio thread doesn't look there
  std::lock_guard<std::mutex> g(lock);
  if (got > 0) wr += (uint32_t)got;
  if (got < (int)CHUNK) eof = true;
}

static bool openSong() {   // the song at qAt, from its start
  if (file) { hal_fclose(file); file = nullptr; }
  {
    std::lock_guard<std::mutex> g(lock);
    rd = wr = 0;
    eof = false;
    ended = false;
    loading = true;
    frames = 0;
    pcmAt = pcmN = 0;
    mp3dec_init(&dec);
  }
  char path[80];
  trackPath(queue[order[qAt]].id, path, sizeof path);
  file = hal_fopen(path);
  if (!file) {
    hal_log("[music] missing %s\n", path);
    std::lock_guard<std::mutex> g(lock);
    eof = true;
    loading = false;
    return false;
  }
  // skip an ID3v2 tag at the front (the decoder would only have to hunt past it)
  uint8_t h[10];
  if (hal_fread(file, h, 10) == 10 && h[0] == 'I' && h[1] == 'D' && h[2] == '3') {
    uint32_t sz = ((h[6] & 0x7F) << 21) | ((h[7] & 0x7F) << 14) | ((h[8] & 0x7F) << 7) | (h[9] & 0x7F);
    hal_fseek(file, 10 + sz + ((h[5] & 0x10) ? 10 : 0));
  } else hal_fseek(file, 0);
  for (int k = 0; k < 4; k++) readAhead();   // 64 KB before it starts: about 4 seconds
  {
    std::lock_guard<std::mutex> g(lock);
    loading = false;
  }
  hal_log("[music] %d/%d %s - %s\n", qAt + 1, nQueue, queue[order[qAt]].artist, queue[order[qAt]].title);
  return true;
}

// Moves to queue place `to`, skipping songs not on the card yet in the direction it's going
// (it gives up after a whole lap).
static void goTo(int to, int dir = 1) {
  for (int tries = 0; tries < nQueue; tries++) {
    qAt = ((to + tries * dir) % nQueue + nQueue) % nQueue;
    if (openSong()) { error[0] = 0; return; }
  }
  snprintf(error, sizeof error, "None of these songs are on the card yet");
  playerStop();
}

void playerStart(int playlist, int from, bool shuffle) {
  if (playlist != browseIdx) musicOpen(playlist);
  if (!nBrowse) return;
  loadVolume();
  if (!buf) buf = (uint8_t *)hal_big_alloc(CAP);
  if (!queue) queue = (Song *)hal_big_alloc(sizeof(Song) * MAX_SONGS);
  if (!order) order = (uint16_t *)hal_big_alloc(sizeof(uint16_t) * MAX_SONGS);
  if (!buf || !queue || !order) { snprintf(error, sizeof error, "Out of memory"); return; }
  {
    std::lock_guard<std::mutex> g(lock);
    playing = false;
  }
  memcpy(queue, browse, sizeof(Song) * nBrowse);
  nQueue = nBrowse;
  snprintf(listName, sizeof listName, "%s", lists[playlist].name);
  shuffled = shuffle;
  for (int i = 0; i < nQueue; i++) order[i] = (uint16_t)i;
  int first = from >= 0 && from < nQueue ? from : 0;
  if (shuffle) {   // the picked song first (or any), the rest in a random order
    if (from < 0) first = (int)hal_random(nQueue);
    order[0] = (uint16_t)first;
    order[first] = 0;
    for (int i = nQueue - 1; i > 1; i--) {
      int j = 1 + (int)hal_random(i);
      uint16_t t = order[i];
      order[i] = order[j];
      order[j] = t;
    }
    first = 0;
  }
  saveVolume();
  setGain();
  goTo(first);
  if (!nQueue) return;
  {
    std::lock_guard<std::mutex> g(lock);
    playing = true;
  }
  hal_audio_begin(audioFill);
}

void playerToggle() {
  if (!nQueue) return;
  bool now;
  {
    std::lock_guard<std::mutex> g(lock);
    playing = !playing;
    now = playing;
  }
  if (now) hal_audio_begin(audioFill);
}
void playerNext() { if (nQueue) goTo(qAt + 1); }
void playerPrev() {
  if (!nQueue) return;
  if (playerPosMs() > 3000) goTo(qAt);
  else goTo(qAt - 1, -1);
}
void playerStop() {
  {
    std::lock_guard<std::mutex> g(lock);
    playing = false;
    rd = wr = 0;
    eof = true;
  }
  if (file) { hal_fclose(file); file = nullptr; }
  nQueue = 0;
  hal_audio_end();
}
bool playerActive() { return nQueue > 0; }
bool playerPlaying() {
  std::lock_guard<std::mutex> g(lock);
  return playing && nQueue > 0;
}
bool playerShuffle() { return shuffled; }
const Song *playerSong() { return nQueue ? &queue[order[qAt]] : nullptr; }
const char *playerPlaylistName() { return listName; }
int playerIndex() { return qAt; }
int playerCount() { return nQueue; }
uint32_t playerPosMs() {
  std::lock_guard<std::mutex> g(lock);
  return (uint32_t)((uint64_t)frames * 1000 / 44100);
}
int playerVolume() { loadVolume(); return volume; }
void playerSetVolume(int v) {
  loadVolume();
  volume = v < 0 ? 0 : v > VOLUME_MAX ? VOLUME_MAX : v;
  setGain();
  saveVolume();
}
const char *playerError() { return error; }
uint32_t playerUnderruns() { return underruns; }

void musicService() {
  if (!nQueue) return;
  bool end;
  {
    std::lock_guard<std::mutex> g(lock);
    end = ended && playing;
  }
  if (end) {
    goTo(qAt + 1);   // after the last song, round to the first again
    return;
  }
  readAhead();
}
