#include "library.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "app.h"
#include "hal.h"
#include "json.h"
#include "musicsync.h"
#include "reader.h"

static const uint32_t REPLY_CAP = 512 * 1024;   // a checkout's reply carries the book's notes
static const size_t ROOM = 1024 * 1024;          // the reply, and its notes copied out of it
static const char *TOKEN = "";                   // none on the home network (SPEC §20)

const char *libDevice() { return "tama"; }

struct IdList { char (*ids)[13]; int max, n; };
static void found(const char *name, bool isDir, uint32_t, void *u) {
  IdList *l = (IdList *)u;
  if (!isDir && strlen(name) == 16 && !strcmp(name + 12, ".tbk") && l->n < l->max) snprintf(l->ids[l->n++], 13, "%.12s", name);
}
int libBooksOnCard(char ids[][13], int max) {
  IdList l{ids, max, 0};
  hal_list("/books/lib", found, &l);
  return l.n;
}

static void haveJson(std::string &out) {
  char ids[32][13];
  int n = libBooksOnCard(ids, 32);
  out += "\"have\":[";
  for (int i = 0; i < n; i++) { if (i) out += ","; out += "\""; out += ids[i]; out += "\""; }
  out += "]";
}

static LibReply reply(LibResult r, const char *msg) {
  LibReply x;
  memset(&x, 0, sizeof x);
  x.result = r;
  snprintf(x.message, sizeof x.message, "%s", msg);
  return x;
}

// POSTs to api/tama/books/<call>; the answer in buf. LIB_OK only for a 200 with "ok".
static LibResult post(const char *call, const std::string &body, char *buf, LibReply &r) {
  char url[160];
  snprintf(url, sizeof url, "%sapi/tama/books/%s", musicSyncCfg().url, call);
  int code = hal_http_post(url, body.c_str(), TOKEN, buf, REPLY_CAP);
  hal_log("[library] %s: %d\n", call, code);
  if (code < 0) { snprintf(r.message, sizeof r.message, "Couldn't reach the library. Try again when you're home."); return LIB_NO_SERVER; }
  if (code == 401) { snprintf(r.message, sizeof r.message, "The library didn't accept the Tama's token."); return LIB_BAD_TOKEN; }
  if (code != 200) {
    char e[100] = "";
    jsonStr(jsonKey(buf, "error"), e, sizeof e);
    snprintf(r.message, sizeof r.message, "%s", e[0] ? e : "The library said no.");
    return LIB_REFUSED;
  }
  const char *ok = jsonKey(buf, "ok");
  if (!ok || strncmp(ok, "true", 4)) { snprintf(r.message, sizeof r.message, "The library's answer made no sense."); return LIB_REFUSED; }
  return LIB_OK;
}

// The download to <path>.part (resuming one left from before), checked, then renamed
static LibResult download(const char *url, const char *path, uint32_t size, uint32_t crc, LibProgress progress) {
  char part[64];
  snprintf(part, sizeof part, "%s.part", path);
  uint32_t have = 0;
  if (HalFile *f = hal_fopen(part)) { have = hal_fsize(f); hal_fclose(f); }
  if (have > size) { hal_fremove(part); have = 0; }
  static uint8_t io[4096];
  for (int attempt = 0; attempt < 3 && have < size; attempt++) {
    int status;
    int32_t len;
    if (!hal_http_open(url, have, status, len)) { hal_http_close(); continue; }
    if (status == 416 && have) { hal_http_close(); hal_fremove(part); have = 0; continue; }
    if (status != 200 && status != 206) { hal_http_close(); return LIB_DOWNLOAD; }
    if (status == 200 && have) { hal_fremove(part); have = 0; }   // the server sent it all again
    HalWFile *w = hal_fcreate(part, have > 0);
    if (!w) { hal_http_close(); return LIB_NO_CARD; }
    bool broke = false;
    while (have < size) {
      int n = hal_http_read(io, sizeof io);
      if (n <= 0) { broke = n < 0 || have < size; break; }
      if (!hal_fwrite(w, io, n)) { hal_fwclose(w); hal_http_close(); return LIB_NO_CARD; }
      have += n;
      if (progress && !progress(have, size)) { hal_fwclose(w); hal_http_close(); return LIB_STOPPED; }
    }
    hal_fwclose(w);
    hal_http_close();
    (void)broke;
  }
  if (have != size) return LIB_DOWNLOAD;
  // the whole file's CRC
  HalFile *f = hal_fopen(part);
  if (!f) return LIB_NO_CARD;
  uint32_t c = 0;
  for (int n; (n = hal_fread(f, io, sizeof io)) > 0;) c = musicCrc32(c, io, n);
  hal_fclose(f);
  if (c != crc) { hal_fremove(part); hal_log("[library] CRC %08x, wanted %08x\n", (unsigned)c, (unsigned)crc); return LIB_BAD_FILE; }
  return hal_frename(part, path) ? LIB_OK : LIB_NO_CARD;
}

LibReply libCheckout(const char *id, LibProgress progress) {
  app_make_room(ROOM);
  LibReply r = reply(LIB_OK, "");
  char *buf = (char *)malloc(REPLY_CAP);
  if (!buf) return reply(LIB_NO_CARD, "Not enough memory.");
  std::string body = std::string("{\"device\":\"") + libDevice() + "\",\"id\":\"" + id + "\",";
  haveJson(body);
  body += "}";
  r.result = post("checkout", body, buf, r);
  if (r.result != LIB_OK) { free(buf); return r; }
  char rel[96] = "", crcHex[16] = "";
  jsonStr(jsonKey(buf, "url"), rel, sizeof rel);
  jsonStr(jsonKey(buf, "crc32"), crcHex, sizeof crcHex);
  jsonStr(jsonKey(buf, "title"), r.title, sizeof r.title);
  uint32_t size = jsonNum(jsonKey(buf, "size"));
  r.position = jsonNum(jsonKey(buf, "position"));
  if (!rel[0] || !size || !crcHex[0]) { free(buf); return reply(LIB_REFUSED, "The library's answer made no sense."); }
  char url[200], path[48];
  snprintf(url, sizeof url, "%s%s", musicSyncCfg().url, rel);
  snprintf(path, sizeof path, "/books/lib/%s.tbk", id);
  // the notes come back with it: kept, to write once the book is here
  std::string notes = "{\"highlights\":";
  const char *h = jsonKey(buf, "highlights"), *b = jsonKey(buf, "bookmarks");
  notes += h ? std::string(h, jsonEnd(h) - h) : "[]";
  notes += ",\"bookmarks\":";
  notes += b ? std::string(b, jsonEnd(b) - b) : "[]";
  notes += "}\n";
  free(buf);
  LibResult d = download(url, path, size, (uint32_t)strtoul(crcHex, nullptr, 16), progress);
  if (d != LIB_OK) {
    r.result = d;
    snprintf(r.message, sizeof r.message, "%s",
             d == LIB_BAD_FILE ? "The book came damaged. Try again." :
             d == LIB_NO_CARD ? "Couldn't write the book to the card." :
             d == LIB_STOPPED ? "Stopped. Borrowing again carries on." : "The download broke off. Try again: it carries on.");
    return r;
  }
  char np[64];
  snprintf(np, sizeof np, "/books/lib/%s.notes.json", id);
  if (HalWFile *w = hal_fcreate(np, false)) { hal_fwrite(w, notes.data(), notes.size()); hal_fwclose(w); }
  readerSetPosition(id, r.position);
  hal_log("[library] borrowed %s (%s), at %u\n", id, r.title, (unsigned)r.position);
  return r;
}

LibReply libReturn(const char *id) {
  app_make_room(ROOM);
  LibReply r = reply(LIB_OK, "");
  uint32_t pos = 0;
  char anchor[33] = "";
  int percent = 0;
  bool finished = false;
  readerProgress(id, pos, anchor, percent, finished);
  char esc[200];
  jsonEscape(anchor, esc, sizeof esc);
  char head[400];
  snprintf(head, sizeof head, "{\"device\":\"%s\",\"id\":\"%s\",\"position\":%u,\"anchor\":\"%s\",\"percent\":%d,\"finished\":%s,",
           libDevice(), id, (unsigned)pos, esc, percent, finished ? "true" : "false");
  std::string body = head;
  // the notes file is {"highlights":[...],"bookmarks":[...]}: its inside goes in whole
  char np[64];
  snprintf(np, sizeof np, "/books/lib/%s.notes.json", id);
  size_t n = 0;
  uint8_t *raw = hal_file_load(np, &n, 8u << 20);
  std::string notes = raw ? std::string((const char *)raw, n) : std::string();
  if (raw) hal_file_free(raw);
  size_t open = notes.find('{'), close = notes.rfind('}');
  if (open != std::string::npos && close != std::string::npos && close > open + 1)
    body += notes.substr(open + 1, close - open - 1);
  else body += "\"highlights\":[],\"bookmarks\":[]";
  body += "}";
  char *buf = (char *)malloc(REPLY_CAP);
  if (!buf) return reply(LIB_NO_CARD, "Not enough memory.");
  r.result = post("return", body, buf, r);
  free(buf);
  if (r.result != LIB_OK) return r;
  // only now: the book and everything kept about it goes
  char p[64];
  snprintf(p, sizeof p, "/books/lib/%s.tbk", id);
  hal_fremove(p);
  hal_fremove(np);
  readerForget(id);
  hal_log("[library] returned %s\n", id);
  return r;
}

// ---------------------------------------------------------------------------------------------
// The nightly books sync (docs/ereader.md §9.1)

#include "catalog.h"
#include "net.h"

static const char *NEWS_KEY = "libnews";
int libSyncTakeNews() {
  int32_t n = 0;
  if (hal_load(NEWS_KEY, &n, sizeof n) != sizeof n || !n) return 0;
  int32_t z = 0;
  hal_save(NEWS_KEY, &z, sizeof z);
  return n;
}
static void addNews(int k) {
  int32_t n = 0;
  hal_load(NEWS_KEY, &n, sizeof n);
  n += k;
  hal_save(NEWS_KEY, &n, sizeof n);
}

// GET a small file (rel to the server) into buf, 0-terminated: its length, -404, or -1
static int getSmall(const char *rel, char *buf, int cap) {
  char url[200];
  snprintf(url, sizeof url, "%s%s", musicSyncCfg().url, rel);
  int status;
  int32_t len;
  if (!hal_http_open(url, 0, status, len)) { hal_http_close(); return -1; }
  if (status == 404) { hal_http_close(); return -404; }
  if (status != 200) { hal_http_close(); return -1; }
  int n = 0;
  for (int k; n < cap - 1 && (len < 0 || n < len) && (k = hal_http_read((uint8_t *)buf + n, cap - 1 - n)) > 0;) n += k;
  hal_http_close();
  buf[n] = 0;
  return n;
}

// GET a file whose size may not be known (size < 0) to path, by way of path.part
static int fetch(const char *rel, const char *path, int32_t size) {
  char url[200], part[80];
  snprintf(url, sizeof url, "%s%s", musicSyncCfg().url, rel);
  snprintf(part, sizeof part, "%s.part", path);
  int status;
  int32_t len;
  if (!hal_http_open(url, 0, status, len)) { hal_http_close(); return -1; }
  if (status != 200) { hal_http_close(); return status == 404 ? -404 : -1; }
  HalWFile *w = hal_fcreate(part, false);
  if (!w) { hal_http_close(); return -1; }
  static uint8_t io[4096];
  int32_t got = 0;
  bool ok = true;
  while (len < 0 || got < len) {   // a kept-alive connection stays open after the file: stop at its length
    int want = len < 0 || len - got > (int32_t)sizeof io ? (int)sizeof io : (int)(len - got);
    int n = hal_http_read(io, want);
    if (n == 0) break;
    if (n < 0 || !hal_fwrite(w, io, n)) { ok = false; break; }
    got += n;
  }
  hal_fwclose(w);
  hal_http_close();
  if (!ok || (len >= 0 && got != len) || (size >= 0 && got != size)) { hal_fremove(part); return -1; }
  return hal_frename(part, path) ? got : -1;
}

static void notesInside(const char *id, std::string &out) {   // the notes file's inside, or empty lists
  char np[64];
  snprintf(np, sizeof np, "/books/lib/%s.notes.json", id);
  size_t n = 0;
  uint8_t *raw = hal_file_load(np, &n, 8u << 20);
  std::string notes = raw ? std::string((const char *)raw, n) : std::string();
  if (raw) hal_file_free(raw);
  size_t open = notes.find('{'), close = notes.rfind('}');
  if (open != std::string::npos && close != std::string::npos && close > open + 1) out += notes.substr(open + 1, close - open - 1);
  else out += "\"highlights\":[],\"bookmarks\":[]";
}

struct ThumbSweep { const Catalog *cat; int gone; };
static void sweepThumb(const char *name, bool isDir, uint32_t, void *u) {
  ThumbSweep *s = (ThumbSweep *)u;
  if (isDir || strlen(name) != 16 || strcmp(name + 12, ".565")) return;
  char id[13];
  snprintf(id, sizeof id, "%.12s", name);
  if (s->cat->find(id) >= 0) return;
  char p[48];
  snprintf(p, sizeof p, "/books/thumbs/%s", name);
  if (hal_fremove(p)) s->gone++;
}

static void syncCatalog(LibSyncReport &r, char *buf) {
  if (getSmall("books/catalog.json", buf, 4096) <= 0) return;
  r.catalogVersion = jsonNum(jsonKey(buf, "version"), -1);
  if (r.catalogVersion < 0) return;
  std::string meta = buf;
  size_t n = 0;
  int mine = -1;
  if (char *local = (char *)hal_file_load("/books/catalog.json", &n, 4096)) {
    std::string s(local, n);
    hal_file_free((uint8_t *)local);
    mine = jsonNum(jsonKey(s.c_str(), "version"), -1);
  }
  if (mine == r.catalogVersion) return;
  Catalog before;
  bool hadOne = before.load();
  if (fetch("books/catalog.tsv", "/books/catalog.tsv", -1) <= 0) { hal_log("[library] couldn't get catalog.tsv\n"); return; }
  Catalog now;
  if (!now.load()) return;
  r.catalogChanged = true;
  for (int i = 0; i < now.count(); i++) {
    const char *id = now.book(i).id;
    if (hadOne && before.find(id) < 0) r.newBooks++;
    char p[48], rel[48];
    snprintf(p, sizeof p, "/books/thumbs/%s.565", id);
    if (HalFile *f = hal_fopen(p)) { hal_fclose(f); continue; }
    snprintf(rel, sizeof rel, "books/thumbs/%s.565", id);
    if (fetch(rel, p, 60 * 90 * 2) > 0) r.thumbsGot++;   // a 404: no cover
  }
  ThumbSweep s{&now, 0};
  hal_list("/books/thumbs", sweepThumb, &s);
  r.thumbsGone = s.gone;
  if (HalWFile *w = hal_fcreate("/books/catalog.json", false)) { hal_fwrite(w, meta.data(), meta.size()); hal_fwclose(w); }
  if (r.newBooks) addNews(r.newBooks);
  hal_log("[library] catalog v%d (was v%d): %d new, %d covers got, %d gone\n", r.catalogVersion, mine, r.newBooks,
          r.thumbsGot, r.thumbsGone);
}

static void syncDict(LibSyncReport &r, char *buf, bool dictOk, LibProgress progress) {
  if (getSmall("books/dict/dict.json", buf, 4096) <= 0) { r.dict = DICT_NONE; return; }
  std::string meta = buf;
  char crc[16] = "", file[32] = "en.tdx";
  jsonStr(jsonKey(buf, "crc32"), crc, sizeof crc);
  jsonStr(jsonKey(buf, "file"), file, sizeof file);
  uint32_t size = jsonNum(jsonKey(buf, "size"));
  if (!crc[0] || !size || strchr(file, '/')) { r.dict = DICT_NONE; return; }
  size_t n = 0;
  char mine[16] = "";
  if (char *local = (char *)hal_file_load("/books/dict/dict.json", &n, 4096)) {
    std::string s(local, n);
    hal_file_free((uint8_t *)local);
    jsonStr(jsonKey(s.c_str(), "crc32"), mine, sizeof mine);
  }
  if (!strcmp(mine, crc)) { r.dict = DICT_SAME; return; }
  char url[200], path[64];
  snprintf(url, sizeof url, "%sbooks/dict/%s", musicSyncCfg().url, file);
  snprintf(path, sizeof path, "/books/dict/%s", file);
  if (!mine[0]) {   // no dict.json (copied over USB): if the card's copy is the server's, just note it
    HalFile *f = hal_fopen(path);
    if (f && hal_fsize(f) == size) {
      static uint8_t io[4096];
      uint32_t c = 0;
      for (int k; (k = hal_fread(f, io, sizeof io)) > 0;) c = musicCrc32(c, io, k);
      hal_fclose(f);
      f = nullptr;
      if (c == (uint32_t)strtoul(crc, nullptr, 16)) {
        if (HalWFile *w = hal_fcreate("/books/dict/dict.json", false)) { hal_fwrite(w, meta.data(), meta.size()); hal_fwclose(w); }
        r.dict = DICT_SAME;
        hal_log("[library] the card's dictionary is the server's\n");
        return;
      }
    }
    if (f) hal_fclose(f);
  }
  if (!dictOk) { r.dict = DICT_WAITING; return; }
  LibResult d = download(url, path, size, (uint32_t)strtoul(crc, nullptr, 16), progress);
  if (d != LIB_OK) { r.dict = DICT_FAILED; return; }
  if (HalWFile *w = hal_fcreate("/books/dict/dict.json", false)) { hal_fwrite(w, meta.data(), meta.size()); hal_fwclose(w); }
  r.dict = DICT_GOT;
  hal_log("[library] dictionary updated (%u KB)\n", (unsigned)(size >> 10));
}

LibSyncReport libSync(bool dictOk, LibProgress progress, bool keepWifi) {
  LibSyncReport r;
  memset(&r, 0, sizeof r);
  r.catalogVersion = -1;
  r.dict = DICT_NONE;
  if (!hal_sd_ok()) { r.result = LIB_NO_CARD; snprintf(r.message, sizeof r.message, "No card."); return r; }
  if (!netHasWifi() || !netJoin()) {
    r.result = LIB_NO_WIFI;
    snprintf(r.message, sizeof r.message, "Couldn't join Wi-Fi.");
    if (!keepWifi) hal_wifi_off();
    return r;
  }
  app_make_room(ROOM);
  char *buf = (char *)malloc(REPLY_CAP);
  if (!buf) { r.result = LIB_NO_CARD; snprintf(r.message, sizeof r.message, "Not enough memory."); if (!keepWifi) hal_wifi_off(); return r; }
  LibReply x = reply(LIB_OK, "");
  // 1. progress, and the reading sessions
  char ids[32][13];
  int nb = libBooksOnCard(ids, 32);
  std::string body = std::string("{\"device\":\"") + libDevice() + "\",\"books\":[";
  for (int i = 0; i < nb; i++) {
    uint32_t pos = 0;
    char anchor[33] = "", esc[200];
    int percent = 0;
    bool finished = false;
    readerProgress(ids[i], pos, anchor, percent, finished);
    jsonEscape(anchor, esc, sizeof esc);
    const BookState *b = readerBook(ids[i], false);
    char head[420];
    snprintf(head, sizeof head, "%s{\"id\":\"%s\",\"position\":%u,\"anchor\":\"%s\",\"percent\":%d,\"finished\":%s,",
             i ? "," : "", ids[i], (unsigned)pos, esc, percent, finished ? "true" : "false");
    body += head;
    if (b && b->lastRead[0]) { body += "\"last_read\":\""; body += b->lastRead; body += "\","; }
    notesInside(ids[i], body);
    body += "}";
  }
  body += "],\"reading_sessions\":";
  size_t sn = 0;
  uint8_t *ses = hal_file_load("/books/sessions.json", &sn, 256 * 1024);
  std::string sessions = ses ? std::string((const char *)ses, sn) : std::string("[]");
  if (ses) hal_file_free(ses);
  size_t a = sessions.find('['), z = sessions.rfind(']');
  if (a == std::string::npos || z == std::string::npos || z < a) sessions = "[]";
  else sessions = sessions.substr(a, z - a + 1);
  for (char c : sessions) if (c == '{') r.sessions++;
  body += sessions;
  body += "}";
  r.result = post("progress", body, buf, x);
  if (r.result == LIB_OK) {
    r.books = nb;
    if (r.sessions) hal_fremove("/books/sessions.json");
    // 2. status: the server's loan list made honest
    std::string st = std::string("{\"device\":\"") + libDevice() + "\",";
    haveJson(st);
    st += "}";
    post("status", st, buf, x);
    // 3. the catalog and covers; 4. the dictionary
    syncCatalog(r, buf);
    syncDict(r, buf, dictOk, progress);
  } else {
    r.sessions = 0;
    snprintf(r.message, sizeof r.message, "%s", x.message);
  }
  free(buf);
  if (!keepWifi) hal_wifi_off();
  hal_log("[library] sync: %s; %d books, %d sessions sent; catalog v%d%s, %d new; dictionary %d\n",
          r.result == LIB_OK ? "ok" : r.message, r.books, r.sessions, r.catalogVersion, r.catalogChanged ? " (new)" : "",
          r.newBooks, (int)r.dict);
  return r;
}
