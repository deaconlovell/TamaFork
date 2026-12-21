// /books/state.json (docs/ereader.md §11): the reader's settings and every book's progress.
// {"max":3,"face":"literata","size":18,"theme":"day","ruler":"lines","sideways":true,"focus":true,
//  "custom_theme":{"text","bg","highlight","ruler","cursor","picture_bg"},
//  "layout":{"margin":10,"line_spacing":1.3,"indent":true,"para_space":false,"justify":false},
//  "books":{id:{"position","anchor","percent","finished","last_read","seconds_read"}}}
// The page on screen is also saved in NVS at every turn; this file is written when something changes
// in the settings and when a book closes.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hal.h"
#include "json.h"
#include "reader.h"

#define STATE_PATH "/books/state.json"

uint8_t readerMaxBooks = 3;
static std::vector<BookState> books;
std::vector<BookState> &readerBooks() { return books; }

BookState *readerBook(const char *id, bool create) {
  for (auto &b : books) if (!strcmp(b.id, id)) return &b;
  if (!create) return nullptr;
  BookState b;
  memset(&b, 0, sizeof b);
  snprintf(b.id, sizeof b.id, "%s", id);
  books.push_back(b);
  return &books.back();
}

static const char *THEME_KEYS[] = {"day", "sepia", "night", "low", "custom"};
static const char *CUSTOM_KEYS[6] = {"text", "bg", "highlight", "ruler", "cursor", "picture_bg"};

static bool jsonBool(const char *v, bool def) {
  if (!v) return def;
  return !strncmp(v, "true", 4) ? true : !strncmp(v, "false", 5) ? false : def;
}

void readerPrefsLoad() {
  size_t n = 0;
  uint8_t *raw = hal_file_load(STATE_PATH, &n, 4u << 20);
  if (!raw) {   // none yet: the settings as they were kept before (NVS), if any
    books.clear();
    ReaderPrefs p;
    if (hal_load("rdprefs", &p, sizeof p) == sizeof p && p.version == 1) readerPrefs = p;
    return;
  }
  char *doc = (char *)malloc(n + 1);
  if (!doc) { hal_file_free(raw); return; }
  memcpy(doc, raw, n);
  doc[n] = 0;
  hal_file_free(raw);
  ReaderPrefs p;
  char s[48];
  long max = jsonNum(jsonKey(doc, "max"), 3);
  readerMaxBooks = max < 1 ? 1 : max > 10 ? 10 : max;
  if (jsonStr(jsonKey(doc, "face"), s, sizeof s) && s[0]) snprintf(p.face, sizeof p.face, "%s", s);
  long sz = jsonNum(jsonKey(doc, "size"), 18);
  p.size = sz < 8 ? 8 : sz > 60 ? 60 : sz;
  if (jsonStr(jsonKey(doc, "theme"), s, sizeof s))
    for (int i = 0; i <= THEME_PRESETS; i++) if (!strcmp(s, THEME_KEYS[i])) p.theme = i;
  if (jsonStr(jsonKey(doc, "ruler"), s, sizeof s)) p.ruler = !strcmp(s, "sentences") ? RULER_SENTENCES : RULER_LINES;
  p.sideways = jsonBool(jsonKey(doc, "sideways"), true);
  p.focus = jsonBool(jsonKey(doc, "focus"), true);
  const char *c = jsonKey(doc, "custom_theme");
  if (c) {
    p.customSet = true;
    for (int i = 0; i < 6; i++) p.custom[i] = jsonNum(jsonKey(c, CUSTOM_KEYS[i]), 0);
  }
  const char *l = jsonKey(doc, "layout");
  if (l) {
    long m = jsonNum(jsonKey(l, "margin"), 10);
    p.layout.margin = m < 0 ? 0 : m > 40 ? 40 : m;
    long sp = (long)(jsonFloat(jsonKey(l, "line_spacing"), 1.3) * 10 + 0.5);
    p.layout.spacing10 = sp < 10 ? 10 : sp > 20 ? 20 : sp;
    p.layout.indent = jsonBool(jsonKey(l, "indent"), true);
    p.layout.paraSpace = jsonBool(jsonKey(l, "para_space"), false);
  }
  if (p.theme == THEME_CUSTOM && !p.customSet) p.theme = THEME_DAY;
  readerPrefs = p;
  // the books: an object of objects, keyed by id
  books.clear();
  const char *b = jsonKey(doc, "books");
  if (b && *b == '{') {
    for (const char *q = b + 1; *q;) {
      while (*q == ' ' || *q == '\n' || *q == ',' || *q == '\r' || *q == '\t') q++;
      if (*q != '"') break;
      char id[16];
      if (!jsonStr(q, id, sizeof id)) break;
      const char *v = jsonKey(b, id);
      if (!v) break;
      if (strlen(id) == 12) {
        BookState *t = readerBook(id, true);
        t->position = jsonNum(jsonKey(v, "position"));
        jsonStr(jsonKey(v, "anchor"), t->anchor, sizeof t->anchor);
        t->percent = jsonNum(jsonKey(v, "percent"));
        t->finished = jsonBool(jsonKey(v, "finished"), false);
        jsonStr(jsonKey(v, "last_read"), t->lastRead, sizeof t->lastRead);
        t->secondsRead = jsonNum(jsonKey(v, "seconds_read"));
      }
      // past this book's object: find its closing brace
      int depth = 0;
      bool inStr = false;
      for (q = v; *q; q++) {
        if (inStr) { if (*q == '\\' && q[1]) q++; else if (*q == '"') inStr = false; continue; }
        if (*q == '"') inStr = true;
        else if (*q == '{') depth++;
        else if (*q == '}' && --depth == 0) { q++; break; }
      }
    }
  }
  free(doc);
}

struct StateOut {
  HalWFile *f;
  bool ok = true;
  void put(const char *s) { if (ok) ok = hal_fwrite(f, s, strlen(s)); }
  void str(const char *s) {
    char esc[256];
    jsonEscape(s, esc, sizeof esc);
    put("\""); put(esc); put("\"");
  }
};

void readerPrefsSave() {
  HalWFile *f = hal_fcreate(STATE_PATH ".part", false);
  if (!f) { hal_log("[books] couldn't write %s\n", STATE_PATH); return; }
  StateOut o{f};
  const ReaderPrefs &p = readerPrefs;
  char b[200];
  snprintf(b, sizeof b, "{\"max\":%d,\"face\":", readerMaxBooks);
  o.put(b);
  o.str(p.face);
  snprintf(b, sizeof b, ",\"size\":%d,\"theme\":\"%s\",\"ruler\":\"%s\",\"sideways\":%s,\"focus\":%s", p.size,
           THEME_KEYS[p.theme <= THEME_PRESETS ? p.theme : 0], p.ruler == RULER_SENTENCES ? "sentences" : "lines",
           p.sideways ? "true" : "false", p.focus ? "true" : "false");
  o.put(b);
  if (p.customSet) {
    o.put(",\"custom_theme\":{");
    for (int i = 0; i < 6; i++) {
      snprintf(b, sizeof b, "%s\"%s\":%u", i ? "," : "", CUSTOM_KEYS[i], p.custom[i]);
      o.put(b);
    }
    o.put("}");
  }
  snprintf(b, sizeof b, ",\"layout\":{\"margin\":%d,\"line_spacing\":%d.%d,\"indent\":%s,\"para_space\":%s,\"justify\":false}",
           p.layout.margin, p.layout.spacing10 / 10, p.layout.spacing10 % 10, p.layout.indent ? "true" : "false",
           p.layout.paraSpace ? "true" : "false");
  o.put(b);
  o.put(",\"books\":{");
  for (size_t i = 0; i < books.size(); i++) {
    const BookState &t = books[i];
    snprintf(b, sizeof b, "%s\n\"%s\":{\"position\":%u,\"anchor\":", i ? "," : "", t.id, (unsigned)t.position);
    o.put(b);
    o.str(t.anchor);
    snprintf(b, sizeof b, ",\"percent\":%u,\"finished\":%s,\"last_read\":", t.percent, t.finished ? "true" : "false");
    o.put(b);
    o.str(t.lastRead);
    snprintf(b, sizeof b, ",\"seconds_read\":%u}", (unsigned)t.secondsRead);
    o.put(b);
  }
  o.put("}}\n");
  hal_fwclose(f);
  if (!o.ok || !hal_frename(STATE_PATH ".part", STATE_PATH)) { hal_fremove(STATE_PATH ".part"); hal_log("[books] couldn't write %s\n", STATE_PATH); }
}
