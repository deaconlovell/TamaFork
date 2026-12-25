#include "music.h"
#include "sound.h"
#include <mutex>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include "hal.h"
#include "json.h"
#include "minimp3.h"
#include "emoji.h"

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
    int at = i, cp = utf8Next(s, len, i);
    if (cp >= 0x20 && cp < 0x7F) { out[o++] = (char)cp; continue; }
    if (cp < 0x20 && cp >= 0) continue;
    const char *f = cp > 0 ? fold(cp) : nullptr;
    if (!f && cp > 0 && emojiCodepoint(cp)) {   // emoji stay, as UTF-8 (decision 126), and whole or not at all
      if (o + (i - at) > cap - 1) break;
      memcpy(out + o, s + at, i - at);
      o += i - at;
      continue;
    }
    bool symbol = (cp >= 0xFE00 && cp < 0xFE10) || (cp >= 0xE0000 && cp < 0xE0080);
    if (!f) f = symbol ? "" : "?";   // other symbols are left out; other letters show as ?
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

// ---- The library index (decision 101): every song in tracks.tsv, read once into PSRAM (again only if
// the file changes), grouped by artist and by album, so big libraries browse and search quickly.
struct LibSong { Song s; char album[40]; char albumId[24]; };
struct Group { uint16_t first, count; };   // a run in byArtist / byAlbum
static LibSong *lib = nullptr;             // in tracks.tsv's order: by id
static int nLib = 0;
static uint32_t libSize = 0xFFFFFFFF;      // tracks.tsv's size when it was read
static uint16_t *byArtist = nullptr, *byAlbum = nullptr;   // places in lib, in each order
static Group *artists = nullptr, *albums = nullptr;
static int nArtists = 0, nAlbums = 0;
static int16_t *browseLib = nullptr;       // each browsed song's place in lib (-1: not in it)
static char browseName[40] = "";           // what's browsed, for the player ("Tree Sap", an artist...)
// where the browsed songs came from, so the jukebox can pick up where it left off (decision 112)
enum Src : uint8_t { SRC_NONE, SRC_LIST, SRC_ARTIST, SRC_ALBUM, SRC_SEARCH };
struct Source { uint8_t kind; char key[48]; char by[36]; };   // a playlist's slug, an artist, an album (by its artist)
static Source browseSrc = {}, queueSrc = {};
static const char *sortKey(const char *s) { return !strncasecmp(s, "the ", 4) && s[4] ? s + 4 : s; }   // The Killers: under K
static int cmpByArtist(const void *a, const void *b) {
  const LibSong &x = lib[*(const uint16_t *)a], &y = lib[*(const uint16_t *)b];
  int c = strcasecmp(sortKey(x.s.artist), sortKey(y.s.artist));
  if (!c) c = strcasecmp(x.s.artist, y.s.artist);
  if (!c) c = strcasecmp(sortKey(x.album), sortKey(y.album));
  return c ? c : strcasecmp(x.s.title, y.s.title);
}
static int cmpByAlbum(const void *a, const void *b) {
  const LibSong &x = lib[*(const uint16_t *)a], &y = lib[*(const uint16_t *)b];
  int c = strcasecmp(sortKey(x.album), sortKey(y.album));
  if (!c) c = strcmp(x.albumId, y.albumId);
  return c ? c : strcasecmp(x.s.title, y.s.title);
}
static bool libLoad() {
  HalFile *f = hal_fopen("/music/tracks.tsv");
  if (!f) { nLib = nArtists = nAlbums = 0; libSize = 0xFFFFFFFF; return false; }
  uint32_t size = hal_fsize(f);
  if (size == libSize && nLib) { hal_fclose(f); return true; }
  if (!lib) lib = (LibSong *)hal_big_alloc(sizeof(LibSong) * MAX_SONGS);
  if (!byArtist) byArtist = (uint16_t *)hal_big_alloc(sizeof(uint16_t) * MAX_SONGS);
  if (!byAlbum) byAlbum = (uint16_t *)hal_big_alloc(sizeof(uint16_t) * MAX_SONGS);
  if (!artists) artists = (Group *)hal_big_alloc(sizeof(Group) * MAX_SONGS);
  if (!albums) albums = (Group *)hal_big_alloc(sizeof(Group) * MAX_SONGS);
  if (!lib || !byArtist || !byAlbum || !artists || !albums) { hal_fclose(f); return false; }
  uint32_t t0 = hal_millis();
  nLib = 0;
  int ll = 0, got;
  static char chunk[4096];
  char line[600];
  auto take = [&](char *l) {
    if (l[0] == '#' || !l[0] || nLib >= MAX_SONGS) return;
    const char *col[10];
    int c = 0;
    col[c++] = l;
    for (char *p = l; *p && c < 10; p++)
      if (*p == '\t') { *p = 0; col[c++] = p + 1; }
    if (c < 9 || strlen(col[0]) > 23) return;
    LibSong &t = lib[nLib++];
    memset(&t, 0, sizeof t);
    snprintf(t.s.id, sizeof t.s.id, "%s", col[0]);
    t.s.secs = (uint16_t)atoi(col[4]);
    snprintf(t.albumId, sizeof t.albumId, "%s", col[6]);
    musicAscii(t.s.title, sizeof t.s.title, col[7]);
    musicAscii(t.s.artist, sizeof t.s.artist, col[8]);
    if (c > 9) musicAscii(t.album, sizeof t.album, col[9]);
  };
  while ((got = hal_fread(f, chunk, sizeof chunk)) > 0)
    for (int i = 0; i < got; i++) {
      if (chunk[i] == '\n') { line[ll] = 0; take(line); ll = 0; }
      else if (ll < (int)sizeof line - 1) line[ll++] = chunk[i];
    }
  if (ll) { line[ll] = 0; take(line); }
  hal_fclose(f);
  libSize = size;
  for (int i = 0; i < nLib; i++) byArtist[i] = byAlbum[i] = (uint16_t)i;
  qsort(byArtist, nLib, sizeof(uint16_t), cmpByArtist);
  qsort(byAlbum, nLib, sizeof(uint16_t), cmpByAlbum);
  nArtists = nAlbums = 0;
  for (int i = 0; i < nLib; i++) {
    if (!i || strcasecmp(lib[byArtist[i]].s.artist, lib[byArtist[i - 1]].s.artist)) artists[nArtists++] = {(uint16_t)i, 0};
    artists[nArtists - 1].count++;
    const LibSong &a = lib[byAlbum[i]];
    if (!i || strcmp(a.albumId, lib[byAlbum[i - 1]].albumId) || (!a.albumId[0] && strcasecmp(a.album, lib[byAlbum[i - 1]].album)))
      albums[nAlbums++] = {(uint16_t)i, 0};
    albums[nAlbums - 1].count++;
  }
  hal_log("[music] index: %d songs, %d artists, %d albums in %u ms\n", nLib, nArtists, nAlbums, (unsigned)(hal_millis() - t0));
  return nLib > 0;
}
static int libFind(const char *id) {   // a song's place in lib (sorted by id), or -1
  int lo = 0, hi = nLib - 1;
  while (lo <= hi) {
    int m = (lo + hi) / 2, c = strcmp(lib[m].s.id, id);
    if (!c) return m;
    if (c < 0) lo = m + 1; else hi = m - 1;
  }
  return -1;
}
static bool isMaster(const Playlist &p) { return !strcmp(p.slug, "tree-sap"); }   // Ber's master playlist
static int rank(const Playlist &p) { return isMaster(p) ? 0 : !strcmp(p.slug, ALL) ? 1 : 2; }
static int cmpName(const Playlist &a, const Playlist &b) {
  if (rank(a) != rank(b)) return rank(a) - rank(b);
  for (int i = 0;; i++) {
    int x = tolower((unsigned char)a.name[i]), y = tolower((unsigned char)b.name[i]);
    if (x != y || !x) return x - y;
  }
}

// The lists and the player take about 3.6 MB of the 8, and used to keep it for good: borrowing a book then
// had no room (decision 144). Outside the jukebox they can go; musicLoad() reads them again (2 to 3 s).
static bool held = false;
void musicHold(bool on) { held = on; }
template <class T> static bool give(T *&p) {
  if (!p) return false;
  hal_big_free(p);
  p = nullptr;
  return true;
}
bool musicHasSongs() { return hal_file_exists("/music/playlists.json"); }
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
  // every song on the card: the index (or, if it can't be read, the manifest's count)
  libLoad();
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
    if (nLib) count = nLib;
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

static bool browseAlloc() {
  if (!browse) browse = (Song *)hal_big_alloc(sizeof(Song) * MAX_SONGS);
  if (!browseLib) browseLib = (int16_t *)hal_big_alloc(sizeof(int16_t) * MAX_SONGS);
  return browse && browseLib;
}
static void browseAdd(int li) {   // a song from the index onto the browsed list
  browse[nBrowse] = lib[li].s;
  browseLib[nBrowse++] = (int16_t)li;
}
int musicOpen(int i) {
  if (i < 0 || i >= nLists || !browseAlloc()) return 0;
  nBrowse = 0;
  if (!strcmp(lists[i].slug, ALL)) for (int k = 0; k < nLib; k++) browseAdd(byArtist[k]);   // by artist, album, title
  else {
    nBrowse = readM3u(lists[i].slug, browse);
    for (int k = 0; k < nBrowse; k++) browseLib[k] = (int16_t)libFind(browse[k].id);
  }
  if (nBrowse) lists[i].count = (uint16_t)nBrowse;
  browseIdx = i;
  snprintf(browseName, sizeof browseName, "%s", lists[i].name);
  browseSrc = {SRC_LIST, "", ""};
  snprintf(browseSrc.key, sizeof browseSrc.key, "%s", lists[i].slug);
  return nBrowse;
}
int musicArtistCount() { return nArtists; }
const char *musicArtistName(int a) { return a >= 0 && a < nArtists ? lib[byArtist[artists[a].first]].s.artist : ""; }
int musicArtistSongs(int a) { return a >= 0 && a < nArtists ? artists[a].count : 0; }
int musicAlbumCount() { return nAlbums; }
const char *musicAlbumName(int b) { return b >= 0 && b < nAlbums ? lib[byAlbum[albums[b].first]].album : ""; }
const char *musicAlbumArtist(int b) { return b >= 0 && b < nAlbums ? lib[byAlbum[albums[b].first]].s.artist : ""; }
int musicAlbumSongs(int b) { return b >= 0 && b < nAlbums ? albums[b].count : 0; }
int musicOpenArtist(int a) {
  if (a < 0 || a >= nArtists || !browseAlloc()) return 0;
  nBrowse = 0;
  for (int k = 0; k < artists[a].count; k++) browseAdd(byArtist[artists[a].first + k]);   // by album, then title
  browseIdx = -1;
  snprintf(browseName, sizeof browseName, "%s", musicArtistName(a));
  browseSrc = {SRC_ARTIST, "", ""};
  snprintf(browseSrc.key, sizeof browseSrc.key, "%s", musicArtistName(a));
  return nBrowse;
}
int musicOpenAlbum(int b) {
  if (b < 0 || b >= nAlbums || !browseAlloc()) return 0;
  nBrowse = 0;
  for (int k = 0; k < albums[b].count; k++) browseAdd(byAlbum[albums[b].first + k]);
  browseIdx = -1;
  snprintf(browseName, sizeof browseName, "%s", musicAlbumName(b));
  browseSrc = {SRC_ALBUM, "", ""};
  snprintf(browseSrc.key, sizeof browseSrc.key, "%s", musicAlbumName(b));
  snprintf(browseSrc.by, sizeof browseSrc.by, "%s", musicAlbumArtist(b));
  return nBrowse;
}
const char *musicSongAlbum(int k) { return k >= 0 && k < nBrowse && browseLib && browseLib[k] >= 0 ? lib[browseLib[k]].album : ""; }
int musicArtistOf(const char *id) {
  int li = libFind(id);
  if (li < 0) return -1;
  for (int a = 0; a < nArtists; a++)
    if (!strcasecmp(lib[byArtist[artists[a].first]].s.artist, lib[li].s.artist)) return a;
  return -1;
}
int musicAlbumOf(const char *id) {
  int li = libFind(id);
  if (li < 0) return -1;
  for (int b = 0; b < nAlbums; b++)
    for (int k = 0; k < albums[b].count; k++)
      if (byAlbum[albums[b].first + k] == li) return b;
  return -1;
}
// Does hay hold q, ignoring case?
static bool holds(const char *hay, const char *q) {
  if (!*q) return false;
  for (; *hay; hay++) {
    int i = 0;
    while (q[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)q[i])) i++;
    if (!q[i]) return true;
  }
  return false;
}
int musicSearch(const char *q, MusicHit *out, int cap) {
  int n = 0, k;
  if (!q[0] || !browseAlloc()) return 0;
  for (int a = 0, c = 0; a < nArtists && c < 20 && n < cap; a++)
    if (holds(musicArtistName(a), q)) { out[n++] = {HIT_ARTIST, (uint16_t)a}; c++; }
  for (int b = 0, c = 0; b < nAlbums && c < 20 && n < cap; b++)
    if (holds(musicAlbumName(b), q)) { out[n++] = {HIT_ALBUM, (uint16_t)b}; c++; }
  for (int i = 0, c = 0; i < nLists && c < 10 && n < cap; i++)
    if (strcmp(lists[i].slug, ALL) && holds(lists[i].name, q)) { out[n++] = {HIT_LIST, (uint16_t)i}; c++; }
  nBrowse = 0;   // the songs found become the browsed list, so one can be played from them
  for (k = 0; k < nLib && nBrowse < 100 && n < cap; k++)
    if (holds(lib[byArtist[k]].s.title, q)) { browseAdd(byArtist[k]); out[n++] = {HIT_SONG, (uint16_t)(nBrowse - 1)}; }
  browseIdx = -1;
  snprintf(browseName, sizeof browseName, "Search");
  browseSrc = {SRC_SEARCH, "", ""};
  return n;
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
static uint16_t *order = nullptr;      // the order to play the queue in (songs taken out are taken out of this)
static bool shuffled = false;
// Up next (decision 104): songs picked to play next or added to the queue. They play before the list
// carries on, in the order they're in here, and shuffle leaves them be.
static const int MAX_UP = 512;
static Song *upNext = nullptr;
static int nUp = 0;
static Song cur;                       // the Up next song playing (onUp)
static bool onUp = false;
static uint8_t repeatMode = REPEAT_ALL;
static char listName[40] = "", error[48] = "";
static bool volLoaded = false;

struct MusicSaved { uint8_t version, volume, shuffle, repeat; };
static void loadVolume() {
  if (volLoaded) return;
  volLoaded = true;
  MusicSaved m;
  if (hal_load("music", &m, sizeof m) == sizeof m && m.version == 1) {
    volume = m.volume > VOLUME_MAX ? VOLUME_MAX : m.volume;
    repeatMode = m.repeat <= REPEAT_OFF ? m.repeat : REPEAT_ALL;
  }
}
static void saveVolume() {
  MusicSaved m = {1, (uint8_t)volume, (uint8_t)shuffled, repeatMode};
  hal_save("music", &m, sizeof m);
}
static void setGain() {   // a gentle curve: the low steps are quiet enough for bed
  int v = volume;
  std::lock_guard<std::mutex> g(lock);
  gain = v * v * 256 / (VOLUME_MAX * VOLUME_MAX);
}

static int songFill(int16_t *lr, int n) {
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
static int audioFill(int16_t *lr, int n) { return soundOverMusic(lr, songFill(lr, n), n); }   // the sounds on top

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

static bool openSong(const Song &song) {   // from its start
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
  trackPath(song.id, path, sizeof path);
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
  hal_log("[music] %s%d/%d %s - %s\n", onUp ? "up next, " : "", qAt + 1, nQueue, song.artist, song.title);
  return true;
}

// Moves to queue place `to`, skipping songs not on the card yet in the direction it's going
// (it gives up after a whole lap).
static void goTo(int to, int dir = 1) {
  for (int tries = 0; tries < nQueue; tries++) {
    qAt = ((to + tries * dir) % nQueue + nQueue) % nQueue;
    onUp = false;
    if (openSong(queue[order[qAt]])) { error[0] = 0; return; }
  }
  snprintf(error, sizeof error, "None of these songs are on the card yet");
  playerStop();
}

void playerStart(int playlist, int from, bool shuffle) {
  if (playlist != browseIdx) musicOpen(playlist);
  playerStartBrowse(from, shuffle);
}
void playerStartBrowse(int from, bool shuffle) {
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
  queueSrc = browseSrc;
  snprintf(listName, sizeof listName, "%s", browseName);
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
// The first of Up next that's on the card, taken off the list; false if none.
static bool playUp() {
  while (nUp > 0) {
    cur = upNext[0];
    memmove(upNext, upNext + 1, sizeof(Song) * --nUp);
    onUp = true;
    if (openSong(cur)) { error[0] = 0; return true; }
  }
  onUp = false;
  return false;
}
// On from the song playing: repeat one (only when it ends by itself), Up next, then the list.
static void advance(bool byHand) {
  if (!byHand && repeatMode == REPEAT_ONE) { Song s = *playerSong(); openSong(s); return; }
  if (playUp()) return;
  if (!byHand && repeatMode == REPEAT_OFF && qAt + 1 >= nQueue) { playerStop(); return; }   // the end
  goTo(qAt + 1);
}
void playerNext() { if (nQueue) advance(true); }
void playerPrev() {
  if (!nQueue) return;
  if (playerPosMs() > 3000) { Song s = *playerSong(); openSong(s); }   // to its start
  else if (onUp) goTo(qAt);   // from Up next: back to the list's song before it
  else goTo(qAt - 1, -1);
}
static bool upAlloc() {
  if (!upNext) upNext = (Song *)hal_big_alloc(sizeof(Song) * MAX_UP);
  return upNext != nullptr;
}
int playerQueueBrowse(int from, int n, bool next) {
  if (!nQueue || !upAlloc() || from < 0) return 0;
  if (from + n > nBrowse) n = nBrowse - from;
  if (n > MAX_UP - nUp) n = MAX_UP - nUp;
  if (n <= 0) return 0;
  if (next) {   // in front of the rest, in their own order
    memmove(upNext + n, upNext, sizeof(Song) * nUp);
    memcpy(upNext, browse + from, sizeof(Song) * n);
  } else memcpy(upNext + nUp, browse + from, sizeof(Song) * n);
  nUp += n;
  return n;
}
int playerUpCount() { return nUp; }
const Song &playerUpSong(int i) { return upNext[i < 0 ? 0 : i >= nUp ? nUp - 1 : i]; }
int playerLaterCount() { return nQueue ? nQueue - qAt - 1 : 0; }
const Song &playerLaterSong(int k) { int at = qAt + 1 + k; return queue[order[at < nQueue ? at : nQueue - 1]]; }
void playerQueueRemove(int i) {   // a place in the queue as seen: Up next first, then Later
  if (i < 0) return;
  if (i < nUp) { memmove(upNext + i, upNext + i + 1, sizeof(Song) * (nUp - i - 1)); nUp--; return; }
  int at = qAt + 1 + (i - nUp);
  if (at >= nQueue) return;
  memmove(order + at, order + at + 1, sizeof(uint16_t) * (nQueue - at - 1));
  nQueue--;
}
bool playerQueueMove(int i, int dir) {   // within Up next, or within Later
  int j = i + dir;
  if (i < 0 || j < 0) return false;
  if (i < nUp) {
    if (j >= nUp) return false;
    Song t = upNext[i]; upNext[i] = upNext[j]; upNext[j] = t;
    return true;
  }
  if (j < nUp) return false;
  int a = qAt + 1 + (i - nUp), b = qAt + 1 + (j - nUp);
  if (a >= nQueue || b >= nQueue) return false;
  uint16_t t = order[a]; order[a] = order[b]; order[b] = t;
  return true;
}
void playerQueueJump(int i) {   // play it now: an Up next song comes off the list; Later skips to it
  if (i < 0) return;
  if (i < nUp) {
    Song s = upNext[i];
    playerQueueRemove(i);
    cur = s;
    onUp = true;
    if (openSong(cur)) error[0] = 0; else advance(true);
    return;
  }
  int at = qAt + 1 + (i - nUp);
  if (at < nQueue) goTo(at);
}
static int cmpU16(const void *a, const void *b) { return (int)*(const uint16_t *)a - (int)*(const uint16_t *)b; }
void playerSetShuffle(bool on) {
  if (!nQueue || on == shuffled) { shuffled = on; return; }
  shuffled = on;
  int from = qAt + 1, n = nQueue - from;
  if (n < 2) return;
  if (on) for (int i = n - 1; i > 0; i--) {   // the rest in a random order
    int j = (int)hal_random(i + 1);
    uint16_t t = order[from + i]; order[from + i] = order[from + j]; order[from + j] = t;
  }
  else qsort(order + from, n, sizeof(uint16_t), cmpU16);   // the rest back in the list's order
}
int playerRepeat() { loadVolume(); return repeatMode; }
void playerSetRepeat(int r) {
  loadVolume();
  repeatMode = (uint8_t)(r < 0 || r > REPEAT_OFF ? REPEAT_ALL : r);
  saveVolume();
}
// The song playing and where it came from, kept for next time (decision 112).
struct Resume { uint8_t version, shuffle; Source src; char id[24]; };
static void remember() {
  const Song *s = playerSong();
  if (!s || queueSrc.kind == SRC_NONE) return;
  Resume r = {};
  r.version = 1;
  r.shuffle = shuffled;
  r.src = queueSrc;
  snprintf(r.id, sizeof r.id, "%s", s->id);
  hal_save("mresume", &r, sizeof r);
}
bool playerResume() {
  Resume r;
  if (hal_load("mresume", &r, sizeof r) != sizeof r || r.version != 1) return false;
  r.src.key[sizeof r.src.key - 1] = r.src.by[sizeof r.src.by - 1] = r.id[sizeof r.id - 1] = 0;
  int n = 0;
  if (r.src.kind == SRC_LIST) {
    for (int i = 0; i < nLists; i++) if (!strcmp(lists[i].slug, r.src.key)) { n = musicOpen(i); break; }
  } else if (r.src.kind == SRC_ARTIST) {
    for (int a = 0; a < nArtists; a++) if (!strcmp(musicArtistName(a), r.src.key)) { n = musicOpenArtist(a); break; }
  } else if (r.src.kind == SRC_ALBUM) {
    for (int b = 0; b < nAlbums; b++)
      if (!strcmp(musicAlbumName(b), r.src.key) && !strcmp(musicAlbumArtist(b), r.src.by)) { n = musicOpenAlbum(b); break; }
  }
  int from = -1;
  for (int k = 0; k < n; k++) if (!strcmp(browse[k].id, r.id)) { from = k; break; }
  if (from < 0) {   // a search, an Up next song from elsewhere, or the list has gone: the song, in All songs
    n = 0;
    for (int i = 0; i < nLists; i++) if (!strcmp(lists[i].slug, ALL)) { n = musicOpen(i); break; }
    for (int k = 0; k < n; k++) if (!strcmp(browse[k].id, r.id)) { from = k; break; }
  }
  if (from < 0) return false;   // the song is gone: start fresh
  playerStartBrowse(from, r.shuffle);
  return playerActive();
}

void playerStop() {
  remember();
  {
    std::lock_guard<std::mutex> g(lock);
    playing = false;
    rd = wr = 0;
    eof = true;
  }
  if (file) { hal_fclose(file); file = nullptr; }
  nQueue = 0;
  nUp = 0;
  onUp = false;
  hal_audio_end();
}
bool playerActive() { return nQueue > 0; }
bool musicRest() {
  if (held) return false;
  bool any = give(lib) | give(byArtist) | give(byAlbum) | give(artists) | give(albums) | give(browse) | give(browseLib);
  nLib = nArtists = nAlbums = nBrowse = nLists = 0;
  browseIdx = -1;
  libSize = 0xFFFFFFFF;   // read tracks.tsv again next time
  if (!nQueue) {   // nothing on: the player's too (the queue has its own copies of the songs)
    any |= give(queue) | give(order) | give(upNext);
    std::lock_guard<std::mutex> g(lock);
    rd = wr = 0;
    any |= give(buf);
  }
  if (any) hal_log("[music] its memory given back\n");
  return any;
}
bool playerPlaying() {
  std::lock_guard<std::mutex> g(lock);
  return playing && nQueue > 0;
}
bool playerShuffle() { return shuffled; }
const Song *playerSong() { return !nQueue ? nullptr : onUp ? &cur : &queue[order[qAt]]; }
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
    advance(false);   // after the last song: round to the first again, unless repeat is off
    return;
  }
  readAhead();
}
