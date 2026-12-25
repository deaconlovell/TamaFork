#include "musicsync.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "hal.h"
#include "json.h"
#include "net.h"
#include "music.h"

static const uint8_t CFG_VERSION = 1, REPORT_VERSION = 2;   // 2: 64-bit byte counts
static const char *CFG_KEY = "msync", *REPORT_KEY = "msyncr", *NEWS_KEY = "msyncn";
static const char *DEFAULT_URL = "http://192.168.4.64:8484/";
static const int MAX_GET = 2048;           // songs per night at most; the rest come the next night
static const int MAX_ALBUMS = 8192;
static const int MAX_BAD = 8192;           // songs the card won't have after tonight (failed, or left for tomorrow)
static const int MAX_LISTS = 256;
static const int ART_BYTES = 120 * 120 * 2;
static const uint32_t RETRY_MS = 20 * 60000u;   // a failed night tries again this much later

static MusicSyncCfg cfg;
static MusicSyncReport last;
static uint32_t lastTryMs = 0;
static bool tried = false;

// ---------------------------------------------------------------- settings
void musicSyncBegin() {
  memset(&cfg, 0, sizeof cfg);
  MusicSyncCfg c;
  if (hal_load(CFG_KEY, &c, sizeof c) == sizeof c && c.version == CFG_VERSION) cfg = c;
  else { cfg.version = CFG_VERSION; cfg.minBattery = 50; snprintf(cfg.url, sizeof cfg.url, "%s", DEFAULT_URL); }
  cfg.url[sizeof cfg.url - 1] = 0;
  memset(&last, 0, sizeof last);
  MusicSyncReport r;
  if (hal_load(REPORT_KEY, &r, sizeof r) == sizeof r && r.version == REPORT_VERSION) last = r;
  tried = false;
}
static void saveCfg() { hal_save(CFG_KEY, &cfg, sizeof cfg); }
const MusicSyncCfg &musicSyncCfg() { return cfg; }
void musicSyncSetNightly(bool on) { cfg.nightly = on; saveCfg(); }
void musicSyncSetMinBattery(int pct) { cfg.minBattery = (uint8_t)(pct < 0 ? 0 : pct > 100 ? 100 : pct); saveCfg(); }
void musicSyncSetUrl(const char *url) {
  int n = snprintf(cfg.url, sizeof cfg.url - 1, "%s", url);
  if (n > 0 && n < (int)sizeof cfg.url - 1 && cfg.url[n - 1] != '/') { cfg.url[n] = '/'; cfg.url[n + 1] = 0; }
  saveCfg();
}
const MusicSyncReport &musicSyncLast() { return last; }
const char *musicSyncResultText(uint8_t r) {
  static const char *const T[MS_COUNT] = {"Never synced", "Up to date", "Synced", "Synced, some songs missing",
                                          "Stopped part way", "Checked", "Couldn't join Wi-Fi",
                                          "Couldn't reach the server", "No SD card", "The server's files look wrong"};
  return r < MS_COUNT ? T[r] : "?";
}
int musicSyncTakeNews() {
  int32_t n = 0;
  if (hal_load(NEWS_KEY, &n, sizeof n) != sizeof n || n <= 0) return 0;
  int32_t z = 0;
  hal_save(NEWS_KEY, &z, sizeof z);
  return n;
}
static void addNews(int k) {
  if (k <= 0) return;
  int32_t n = 0;
  hal_load(NEWS_KEY, &n, sizeof n);
  n += k;
  hal_save(NEWS_KEY, &n, sizeof n);
}

bool musicSyncDue(const DateTime &now, bool timeOk, uint32_t ms) {
  if (!cfg.nightly || !timeOk || !netHasWifi() || !hal_sd_ok() || playerActive()) return false;
  int minute = now.h * 60 + now.mi;
  if (minute < 30 || minute >= 5 * 60) return false;           // about 00:30, until 5 am
  uint32_t day = dtSecs(now) / 86400;
  if (last.at && last.at / 86400 == day && last.result != MS_STOPPED && last.result != MS_CHECKED &&
      last.result != MS_NO_WIFI && last.result != MS_NO_SERVER) return false;   // done tonight
  if (tried && ms - lastTryMs < RETRY_MS) return false;
  if (!hal_charging() && hal_battery_pct() >= 0 && hal_battery_pct() < cfg.minBattery) return false;
  return true;
}

// ---------------------------------------------------------------- CRC-32 (zlib's)
uint32_t musicCrc32(uint32_t crc, const void *buf, int n) {
  static uint32_t table[256];
  static bool made = false;
  if (!made) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    made = true;
  }
  const uint8_t *p = (const uint8_t *)buf;
  crc = ~crc;
  while (n--) crc = table[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

// ---------------------------------------------------------------- downloads
static uint8_t *io = nullptr;   // 16 KB, for the network and the card
static const int IO = 16 * 1024;
static MSyncProgress prog = nullptr;
static uint64_t progDone = 0, progTotal = 0;   // 64 bits: a night can be more than 4 GB
static bool progBytes = false;                 // the progress counts bytes (the songs), not files
static const char *progWhat = "";
static bool stopAsked = false;
static bool keepGoing() {
  if (!stopAsked && prog && !prog(progWhat, progDone, progTotal)) stopAsked = true;
  return !stopAsked;
}

enum Dl { DL_OK, DL_404, DL_FAIL, DL_BAD, DL_STOPPED };

// url to path, by way of path.part (carried on from where it stopped, if it's there).
// size >= 0 and crc are checked when given. bytes: how many came over the network.
static Dl download(const char *url, const char *path, int64_t size, bool checkCrc, uint32_t crc, uint32_t &bytes) {
  char part[120];
  snprintf(part, sizeof part, "%s.part", path);
  uint32_t have = 0, c = 0;
  if (size < 0) hal_fremove(part);   // a size not known (a list): start afresh, it may have changed
  else if (HalFile *f = hal_fopen(part)) {   // what came before: its length and CRC so far
    int n;
    while ((n = hal_fread(f, io, IO)) > 0) { c = musicCrc32(c, io, n); have += n; }
    hal_fclose(f);
    if (size >= 0 && have > size) { hal_fremove(part); have = 0; c = 0; }
  }
  int status = 0;
  int32_t len = -1;
  if (size < 0 || have < size) {
    if (!hal_http_open(url, have, status, len)) { hal_http_close(); return DL_FAIL; }
    if (status == 404) { hal_http_close(); return DL_404; }
    if (status == 416 && have) { hal_http_close(); hal_fremove(part); return DL_FAIL; }   // the next try starts afresh
    if (status == 200 && have) { hal_fremove(part); have = 0; c = 0; }   // the server sent it all again
    if (status != 200 && status != 206) { hal_http_close(); return DL_FAIL; }
    HalWFile *w = hal_fcreate(part, have > 0);
    if (!w) { hal_http_close(); return DL_FAIL; }
    int32_t got = 0;
    Dl r = DL_OK;
    while (len < 0 || got < len) {
      int want = len < 0 || len - got > IO ? IO : len - got;
      int n = hal_http_read(io, want);
      if (n == 0) { if (len >= 0) r = DL_FAIL; break; }   // ended early
      if (n < 0) { r = DL_FAIL; break; }
      if (!hal_fwrite(w, io, n)) { r = DL_FAIL; break; }
      c = musicCrc32(c, io, n);
      got += n;
      bytes += n;
      if (progBytes) progDone += n;
      if (!keepGoing()) { r = DL_STOPPED; break; }
    }
    hal_fwclose(w);
    hal_http_close();
    have += got;
    if (r != DL_OK) return r;   // the .part stays, to carry on from
  }
  if ((size >= 0 && have != size) || (checkCrc && c != crc)) {
    hal_log("[msync] bad copy of %s (%u bytes, crc %08x)\n", path, (unsigned)have, (unsigned)c);
    hal_fremove(part);
    return DL_BAD;
  }
  return hal_frename(part, path) ? DL_OK : DL_FAIL;
}
static Dl downloadTwice(const char *url, const char *path, int64_t size, bool checkCrc, uint32_t crc, uint32_t &bytes) {
  Dl r = download(url, path, size, checkCrc, crc, bytes);
  if (r == DL_FAIL || r == DL_BAD) r = download(url, path, size, checkCrc, crc, bytes);   // once more, carrying on
  return r;
}

// ---------------------------------------------------------------- tracks.tsv, a line at a time
struct Lines {
  HalFile *f = nullptr;
  int at = 0, n = 0;
  char chunk[2048];
  char line[700];
  bool open(const char *path) { f = hal_fopen(path); at = n = 0; return f != nullptr; }
  void close() { if (f) hal_fclose(f); f = nullptr; }
  bool next() {   // false at the end
    int ll = 0;
    if (!f) return false;
    for (;;) {
      if (at >= n) {
        n = hal_fread(f, chunk, sizeof chunk);
        at = 0;
        if (n <= 0) { line[ll] = 0; return ll > 0; }
      }
      char ch = chunk[at++];
      if (ch == '\n') { line[ll] = 0; return true; }
      if (ch != '\r' && ll < (int)sizeof line - 1) line[ll++] = ch;
    }
  }
};
struct Row { char id[24], path[48], album[24]; uint32_t size, crc; bool ok; };
static bool parseRow(const char *l, Row &r) {   // id path size crc32 duration gain album_id ...
  memset(&r, 0, sizeof r);
  if (l[0] == '#' || !l[0]) return false;
  const char *col[8];
  int c = 0;
  col[c++] = l;
  for (const char *p = l; *p && c < 8; p++) if (*p == '\t') col[c++] = p + 1;
  if (c < 7) return false;
  auto cp = [](char *out, int cap, const char *s) {
    int k = 0;
    while (s[k] && s[k] != '\t' && k < cap - 1) { out[k] = s[k]; k++; }
    out[k] = 0;
    return s[k] == '\t' || !s[k];
  };
  if (!cp(r.id, sizeof r.id, col[0]) || !cp(r.path, sizeof r.path, col[1]) || !cp(r.album, sizeof r.album, col[6])) return false;
  if (!r.id[0] || strstr(r.path, "..")) return false;
  r.size = (uint32_t)strtoul(col[2], nullptr, 10);
  r.crc = (uint32_t)strtoul(col[3], nullptr, 16);
  r.ok = true;
  return true;
}
static bool fileIs(const char *path, uint32_t size) {
  HalFile *f = hal_fopen(path);
  if (!f) return false;
  bool same = hal_fsize(f) == size;
  hal_fclose(f);
  return same;
}

// Album ids, sorted, for finding art no song uses any more
typedef char AlbumId[24];
static int cmpAlbum(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }
static int uniq(AlbumId *a, int n) {
  qsort(a, n, sizeof(AlbumId), cmpAlbum);
  int k = 0;
  for (int i = 0; i < n; i++) if (a[i][0] && (!k || strcmp(a[i], a[k - 1]))) memcpy(a[k++], a[i], sizeof(AlbumId));
  return k;
}
static bool hasAlbum(AlbumId *a, int n, const char *id) {
  return bsearch(id, a, n, sizeof(AlbumId), cmpAlbum) != nullptr;
}

// ---------------------------------------------------------------- the sync
static char url[160], path[120];
static const char *at(const char *rel) { snprintf(url, sizeof url, "%s%s", cfg.url, rel); return url; }
static const char *card(const char *rel) { snprintf(path, sizeof path, "/music/%s", rel); return path; }

static void finish(MusicSyncReport &r, uint8_t result, const DateTime &now) {
  hal_http_close();
  hal_wifi_off();
  r.result = result;
  r.at = dtSecs(now);
  r.version = REPORT_VERSION;
  last = r;
  hal_save(REPORT_KEY, &last, sizeof last);
  hal_log("[msync] %s: server v%d, card v%d; %d to get (%u KB), %d to delete; got %d (%u KB), deleted %d, "
          "%d failed, %d art, %d playlists\n", musicSyncResultText(result), (int)r.serverVersion, (int)r.cardVersion,
          (int)r.toGet, (unsigned)(r.bytesToGet / 1024), (int)r.toDelete, (int)r.got, (unsigned)(r.bytesGot / 1024),
          (int)r.deleted, (int)r.failed, (int)r.art, (int)r.playlists);
}

// How many songs a playlist's file on the card lists (-1: no file).
static int m3uSongs(const char *path) {
  HalFile *f = hal_fopen(path);
  if (!f) return -1;
  int songs = 0, n;
  bool start = true;
  while ((n = hal_fread(f, io, IO)) > 0)
    for (int i = 0; i < n; i++) {
      if (start && io[i] != '#' && io[i] != '\r' && io[i] != '\n') songs++;
      start = io[i] == '\n';
    }
  hal_fclose(f);
  return songs;
}

// The playlists whose snapshot changed, or whose file is missing or lists another number of songs than the server
// says: the snapshot is Spotify's, and stays the same while the server is still fetching a playlist's songs.
// Then the ones gone; then playlists.json.
static bool syncPlaylists(MusicSyncReport &r) {
  uint32_t bytes = 0;
  if (downloadTwice(at("playlists.json"), card("playlists.json.new"), -1, false, 0, bytes) != DL_OK) return false;
  size_t nn = 0, no = 0;
  uint8_t *nd = hal_file_load("/music/playlists.json.new", &nn, 512 * 1024);
  if (!nd) return false;
  uint8_t *od = hal_file_load("/music/playlists.json", &no, 512 * 1024);
  // the loader doesn't end them with a 0: copy into ended buffers
  char *nb = (char *)malloc(nn + 1), *ob = od ? (char *)malloc(no + 1) : nullptr;
  if (!nb) { hal_file_free(nd); if (od) hal_file_free(od); free(ob); return false; }
  memcpy(nb, nd, nn); nb[nn] = 0; hal_file_free(nd);
  if (ob) { memcpy(ob, od, no); ob[no] = 0; }
  if (od) hal_file_free(od);
  bool ok = true;
  char slug[48], snap[80], oslug[48], rel[96];
  // the card's playlists, once: slug and snapshot
  struct Old { char slug[48], snap[80]; };
  static Old *olds = nullptr;
  if (!olds) olds = (Old *)hal_big_alloc(sizeof(Old) * MAX_LISTS);
  int nOld = 0;
  if (!olds) { free(nb); free(ob); return false; }
  for (const char *p = ob ? jsonAt(ob, 0) : nullptr; p && nOld < MAX_LISTS; p = jsonAt(ob, nOld)) {
    Old &x = olds[nOld++];
    x.slug[0] = x.snap[0] = 0;
    jsonStr(jsonKey(p, "slug"), x.slug, sizeof x.slug);
    jsonStr(jsonKey(p, "snapshot"), x.snap, sizeof x.snap);
  }
  int total = 0;
  for (int i = 0; jsonAt(nb, i); i++) total++;
  progWhat = "Playlists";
  progBytes = false;
  progDone = 0;
  progTotal = total;
  for (int i = 0; i < total && ok; i++) {
    const char *o = jsonAt(nb, i);
    if (!jsonStr(jsonKey(o, "slug"), slug, sizeof slug) || strchr(slug, '/') || strstr(slug, "..")) continue;
    snap[0] = 0;
    jsonStr(jsonKey(o, "snapshot"), snap, sizeof snap);
    bool same = false;
    for (int k = 0; k < nOld && !same; k++) same = !strcmp(olds[k].slug, slug) && !strcmp(olds[k].snap, snap);
    snprintf(rel, sizeof rel, "playlists/%s.m3u", slug);
    if (same && m3uSongs(card(rel)) == (int)jsonNum(jsonKey(o, "count"), 0)) {
      progDone++;
      if (!keepGoing()) ok = false;
      continue;
    }
    char dst[120];
    snprintf(dst, sizeof dst, "%s", card(rel));
    Dl d = downloadTwice(at(rel), dst, -1, false, 0, bytes);
    if (d == DL_OK) r.playlists++;
    else if (d != DL_404) ok = false;
    progDone++;
    if (!keepGoing()) ok = false;
  }
  for (int k = 0; ok && k < nOld; k++) {   // playlists that are gone
    snprintf(oslug, sizeof oslug, "%s", olds[k].slug);
    if (!oslug[0] || strchr(oslug, '/') || strstr(oslug, "..")) continue;
    bool still = false;
    for (int i = 0; i < total && !still; i++)
      if (jsonStr(jsonKey(jsonAt(nb, i), "slug"), slug, sizeof slug) && !strcmp(slug, oslug)) still = true;
    if (!still) { snprintf(rel, sizeof rel, "playlists/%s.m3u", oslug); hal_fremove(card(rel)); }
  }
  free(nb);
  free(ob);
  r.bytesGot += bytes;
  if (!ok) return false;
  return hal_frename("/music/playlists.json.new", "/music/playlists.json");
}

static Row *toFetch = nullptr;
static AlbumId *oldAlbums = nullptr, *newAlbums = nullptr;
static char *bad = nullptr;   // ids of songs that didn't come (sorted, as toFetch is)
static MusicSyncReport syncRun(bool checkOnly, const DateTime &now, MSyncProgress progress);
MusicSyncReport musicSyncRun(bool checkOnly, const DateTime &now, MSyncProgress progress) {
  app_make_room(1536 * 1024);   // its lists, and playlists.json old and new
  MusicSyncReport r = syncRun(checkOnly, now, progress);
  hal_big_free(toFetch); hal_big_free(oldAlbums); hal_big_free(newAlbums); hal_big_free(bad);   // 800 KB: not kept (decision 144)
  toFetch = nullptr;
  oldAlbums = newAlbums = nullptr;
  bad = nullptr;
  return r;
}
static MusicSyncReport syncRun(bool checkOnly, const DateTime &now, MSyncProgress progress) {
  MusicSyncReport r;
  memset(&r, 0, sizeof r);
  prog = progress;
  stopAsked = false;
  progWhat = "Joining Wi-Fi";
  progDone = progTotal = 0;
  tried = true;
  lastTryMs = hal_millis();
  if (!hal_sd_ok()) { finish(r, MS_NO_CARD, now); return r; }
  if (!io) io = (uint8_t *)hal_big_alloc(IO);
  if (!toFetch) toFetch = (Row *)hal_big_alloc(sizeof(Row) * MAX_GET);
  if (!oldAlbums) oldAlbums = (AlbumId *)hal_big_alloc(sizeof(AlbumId) * MAX_ALBUMS);
  if (!newAlbums) newAlbums = (AlbumId *)hal_big_alloc(sizeof(AlbumId) * MAX_ALBUMS);
  if (!bad) bad = (char *)hal_big_alloc(24 * MAX_BAD);
  if (!io || !toFetch || !oldAlbums || !newAlbums || !bad) { finish(r, MS_NO_CARD, now); return r; }
  keepGoing();
  if (!netJoin()) { finish(r, MS_NO_WIFI, now); return r; }

  // 1. the manifest
  progWhat = "Asking the server";
  keepGoing();
  static char manifest[8192];
  int mlen = hal_http_get(at("manifest.json"), manifest, sizeof manifest);
  if (mlen <= 0) { finish(r, MS_NO_SERVER, now); return r; }
  r.serverVersion = (int32_t)jsonNum(jsonKey(manifest, "version"), -1);
  if (r.serverVersion < 0) { finish(r, MS_BAD_DATA, now); return r; }
  r.cardVersion = -1;
  size_t ln = 0;
  if (uint8_t *lm = hal_file_load("/music/manifest.json", &ln, 64 * 1024)) {
    char b[1024];
    size_t k = ln < sizeof b - 1 ? ln : sizeof b - 1;
    memcpy(b, lm, k);
    b[k] = 0;
    hal_file_free(lm);
    r.cardVersion = (int32_t)jsonNum(jsonKey(b, "version"), -1);
  }
  // The same version isn't taken on trust: the walk below also looks for each song's file (a card can be
  // copied with its lists but not all its songs). It costs the list (about 1 MB) and a few minutes.

  // 2. tracks.tsv, beside the card's, and the two walked together
  progWhat = "Song list";
  progBytes = true;
  uint32_t bytes = 0;
  Dl d = downloadTwice(at("tracks.tsv"), "/music/tracks.tsv.new", -1, false, 0, bytes);
  r.bytesGot += bytes;
  if (d == DL_STOPPED) { finish(r, MS_STOPPED, now); return r; }
  if (d != DL_OK) { finish(r, d == DL_404 ? MS_BAD_DATA : MS_NO_SERVER, now); return r; }
  static Lines oldL, newL;   // static: too big for the loop's stack
  oldL.open("/music/tracks.tsv");   // none yet: everything is new
  if (!newL.open("/music/tracks.tsv.new")) { finish(r, MS_NO_CARD, now); return r; }
  Row o, n;
  bool haveO = false, haveN = false;
  auto nextO = [&]() { while ((haveO = oldL.next()) && !parseRow(oldL.line, o)) {} };
  auto nextN = [&]() { while ((haveN = newL.next()) && !parseRow(newL.line, n)) {} };
  nextO();
  nextN();
  int nGet = 0, nOld = 0, nNew = 0, nBad = 0, rows = 0;
  progWhat = "Comparing";
  progBytes = false;
  progDone = progTotal = 0;
  while (haveO || haveN) {
    int c = !haveO ? 1 : !haveN ? -1 : strcmp(o.id, n.id);
    if (c < 0) {   // gone from the server: delete it
      r.toDelete++;
      if (!checkOnly) { hal_fremove(card(o.path)); r.deleted++; }
      if (nOld < MAX_ALBUMS) memcpy(oldAlbums[nOld++], o.album, sizeof(AlbumId));
      nextO();
      continue;
    }
    if (nNew < MAX_ALBUMS) memcpy(newAlbums[nNew++], n.album, sizeof(AlbumId));
    bool want;
    if (c > 0) want = !fileIs(card(n.path), n.size);   // new (or fetched on a night cut short)
    else want = o.size != n.size || o.crc != n.crc      // changed,
                || !fileIs(card(n.path), n.size);       // or listed but not on the card (copied without its file)
    if (c == 0 && nOld < MAX_ALBUMS) memcpy(oldAlbums[nOld++], o.album, sizeof(AlbumId));
    if (want) {
      r.toGet++;
      r.bytesToGet += n.size;
      if (nGet < MAX_GET) toFetch[nGet++] = n;
      else if (nBad < MAX_BAD) memcpy(bad + 24 * nBad++, n.id, 24);   // too many for one night: the next
    }
    if (c == 0) nextO();
    nextN();
    if ((++rows & 255) == 0 && !keepGoing()) break;
  }
  oldL.close();
  newL.close();
  if (stopAsked) { finish(r, MS_STOPPED, now); return r; }
  nOld = uniq(oldAlbums, nOld);
  nNew = uniq(newAlbums, nNew);
  if (checkOnly) {
    hal_fremove("/music/tracks.tsv.new");
    finish(r, MS_CHECKED, now);
    return r;
  }
  for (int i = 0; i < nOld; i++)   // art no song uses any more
    if (!hasAlbum(newAlbums, nNew, oldAlbums[i])) {
      char rel[48];
      snprintf(rel, sizeof rel, "art/%s.565", oldAlbums[i]);
      hal_fremove(card(rel));
    }

  // 3. the songs and their art
  progWhat = "Songs";
  progBytes = true;
  progDone = 0;
  progTotal = 0;
  for (int i = 0; i < nGet; i++) progTotal += toFetch[i].size;
  for (int i = 0; i < nGet && !stopAsked; i++) {
    Row &g = toFetch[i];
    char dst[120];
    snprintf(dst, sizeof dst, "%s", card(g.path));
    uint32_t b = 0;
    Dl dd = downloadTwice(at(g.path), dst, g.size, true, g.crc, b);
    r.bytesGot += b;
    if (dd == DL_OK) {
      r.got++;
      char rel[48];
      snprintf(rel, sizeof rel, "art/%s.565", g.album);
      if (g.album[0] && !strchr(g.album, '/') && !hal_file_exists(card(rel))) {
        snprintf(dst, sizeof dst, "%s", card(rel));
        uint32_t ab = 0;
        if (download(at(rel), dst, ART_BYTES, false, 0, ab) == DL_OK) r.art++;
        r.bytesGot += ab;
      }
    } else if (dd != DL_STOPPED) {
      r.failed++;
      hal_log("[msync] couldn't get %s (%s)\n", g.path, dd == DL_404 ? "not on the server" : "broke off");
    }
    if (dd != DL_OK && nBad < MAX_BAD) memcpy(bad + 24 * nBad++, g.id, 24);
    // a battery that's running down stops it (charging never does)
    if (!hal_charging() && hal_battery_pct() >= 0 && hal_battery_pct() < (cfg.minBattery > 10 ? cfg.minBattery - 10 : 0))
      stopAsked = true;
    keepGoing();
  }
  addNews(r.got);
  if (stopAsked) { finish(r, MS_STOPPED, now); return r; }   // tracks.tsv and the manifest stay old: on, next night

  // 4. playlists, then tracks.tsv (only the songs the card really has), then the manifest
  if (!syncPlaylists(r)) { finish(r, stopAsked ? MS_STOPPED : MS_NO_SERVER, now); return r; }
  qsort(bad, nBad, 24, cmpAlbum);
  HalWFile *w = hal_fcreate("/music/tracks.tsv.next", false);
  if (!w || !newL.open("/music/tracks.tsv.new")) { hal_fwclose(w); finish(r, MS_NO_CARD, now); return r; }
  bool wrote = true;
  while (newL.next()) {
    Row x;
    if (parseRow(newL.line, x) && bsearch(x.id, bad, nBad, 24, cmpAlbum)) continue;   // not on the card
    int len = (int)strlen(newL.line);
    newL.line[len] = '\n';
    wrote &= hal_fwrite(w, newL.line, len + 1);
    newL.line[len] = 0;
  }
  newL.close();
  hal_fwclose(w);
  if (!wrote || !hal_frename("/music/tracks.tsv.next", "/music/tracks.tsv")) { finish(r, MS_NO_CARD, now); return r; }
  hal_fremove("/music/tracks.tsv.new");
  if (nBad == 0) {   // all of it: the manifest last. With songs missing it stays old, so the next night tries them again
    HalWFile *m = hal_fcreate("/music/manifest.json.part", false);
    bool ok = m && hal_fwrite(m, manifest, mlen);
    hal_fwclose(m);
    if (ok) hal_frename("/music/manifest.json.part", "/music/manifest.json");
  }
  finish(r, nBad ? MS_PARTLY : !r.toGet && !r.toDelete && !r.playlists ? MS_UP_TO_DATE : MS_DONE, now);
  return r;
}

// ---------------------------------------------------------------- checking what's on the card
MusicVerify musicSyncVerify(bool crc, MSyncProgress progress) {
  MusicVerify v = {};
  prog = progress;
  stopAsked = false;
  progBytes = false;
  progWhat = crc ? "Checking songs (CRC)" : "Checking songs";
  progDone = progTotal = 0;
  static Lines L;
  if (!L.open("/music/tracks.tsv")) { v.noList = true; return v; }
  while (L.next()) if (L.line[0] && L.line[0] != '#') progTotal++;
  L.close();
  if (crc && !io) io = (uint8_t *)hal_big_alloc(IO);
  L.open("/music/tracks.tsv");
  Row r;
  while (L.next() && !stopAsked) {
    if (!parseRow(L.line, r)) continue;
    v.songs++;
    progDone++;
    HalFile *f = hal_fopen(card(r.path));
    if (!f) { v.missing++; hal_log("[msync] missing: %s\n", r.path); keepGoing(); continue; }
    if (hal_fsize(f) != r.size) {
      v.wrongSize++;
      hal_log("[msync] wrong size: %s (%u, should be %u)\n", r.path, (unsigned)hal_fsize(f), (unsigned)r.size);
    } else if (crc && io) {
      uint32_t c = 0;
      int n;
      while ((n = hal_fread(f, io, IO)) > 0) { c = musicCrc32(c, io, n); if (!keepGoing()) break; }
      if (!stopAsked && c != r.crc) { v.badCrc++; hal_log("[msync] bad CRC: %s\n", r.path); }
    }
    hal_fclose(f);
    keepGoing();
  }
  L.close();
  v.stopped = stopAsked;
  hal_log("[msync] verify: %d songs, %d missing, %d wrong size, %d bad CRC%s\n", (int)v.songs, (int)v.missing,
          (int)v.wrongSize, (int)v.badCrc, v.stopped ? " (stopped part way)" : "");
  return v;
}
