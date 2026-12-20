#include "library.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "hal.h"
#include "json.h"
#include "musicsync.h"
#include "reader.h"

static const uint32_t REPLY_CAP = 512 * 1024;   // a checkout's reply carries the book's notes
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
