#include "notes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include "hal.h"
#include "json.h"

static void notesPath(char *out, size_t n, const char *id, const char *ext) {
  snprintf(out, n, "/books/lib/%s.notes.json%s", id, ext);
}

bool BookNotes::load(const char *id) {
  clear();
  char path[64];
  notesPath(path, sizeof path, id, "");
  size_t n = 0;
  uint8_t *raw = hal_file_load(path, &n, 8u << 20);
  if (!raw) return false;
  char *doc = (char *)malloc(n + 1);
  if (!doc) { hal_file_free(raw); return false; }
  memcpy(doc, raw, n);
  doc[n] = 0;
  hal_file_free(raw);
  static char text[2048 * 2];
  for (const char *e = jsonAt(jsonKey(doc, "bookmarks"), 0); e && (int)marks.size() < MAX_MARKS; e = jsonNext(e)) {
    Bookmark b;
    memset(&b, 0, sizeof b);
    b.pos = jsonNum(jsonKey(e, "pos"));
    jsonStr(jsonKey(e, "anchor"), b.anchor, sizeof b.anchor);
    jsonStr(jsonKey(e, "label"), b.label, sizeof b.label);
    jsonStr(jsonKey(e, "created"), b.created, sizeof b.created);
    marks.push_back(b);
  }
  for (const char *e = jsonAt(jsonKey(doc, "highlights"), 0); e && (int)highlights.size() < MAX_HIGHLIGHTS; e = jsonNext(e)) {
    Highlight h;
    h.start = jsonNum(jsonKey(e, "start"));
    h.end = jsonNum(jsonKey(e, "end"));
    jsonStr(jsonKey(e, "text"), text, sizeof text);
    h.text = text;
    jsonStr(jsonKey(e, "created"), h.created, sizeof h.created);
    if (h.end > h.start) highlights.push_back(h);
  }
  free(doc);
  std::sort(marks.begin(), marks.end(), [](const Bookmark &a, const Bookmark &b) { return a.pos < b.pos; });
  std::sort(highlights.begin(), highlights.end(), [](const Highlight &a, const Highlight &b) { return a.start < b.start; });
  return true;
}

struct Out {
  HalWFile *f;
  bool ok = true;
  void put(const char *s) { if (ok) ok = hal_fwrite(f, s, strlen(s)); }
  void str(const char *s) {
    static char esc[2048 * 6 + 1];
    jsonEscape(s, esc, sizeof esc);
    put("\""); put(esc); put("\"");
  }
};

bool BookNotes::save(const char *id) const {
  char path[64], part[72];
  notesPath(path, sizeof path, id, "");
  notesPath(part, sizeof part, id, ".part");
  HalWFile *f = hal_fcreate(part, false);
  if (!f) return false;
  Out o{f};
  char num[48];
  o.put("{\"highlights\":[");
  for (size_t i = 0; i < highlights.size(); i++) {
    const Highlight &h = highlights[i];
    snprintf(num, sizeof num, "%s{\"start\":%u,\"end\":%u,\"text\":", i ? "," : "", (unsigned)h.start, (unsigned)h.end);
    o.put(num);
    o.str(h.text.c_str());
    o.put(",\"created\":");
    o.str(h.created);
    o.put("}");
  }
  o.put("],\"bookmarks\":[");
  for (size_t i = 0; i < marks.size(); i++) {
    const Bookmark &b = marks[i];
    snprintf(num, sizeof num, "%s{\"pos\":%u,\"anchor\":", i ? "," : "", (unsigned)b.pos);
    o.put(num);
    o.str(b.anchor);
    o.put(",\"label\":");
    o.str(b.label);
    o.put(",\"created\":");
    o.str(b.created);
    o.put("}");
  }
  o.put("]}\n");
  hal_fwclose(f);
  if (!o.ok) { hal_fremove(part); return false; }
  return hal_frename(part, path);
}

int BookNotes::markOn(uint32_t from, uint32_t to) const {
  for (size_t i = 0; i < marks.size(); i++)
    if (marks[i].pos >= from && marks[i].pos < to) return (int)i;
  return -1;
}

int BookNotes::highlightAt(uint32_t pos) const {
  for (size_t i = 0; i < highlights.size(); i++)
    if (highlights[i].start <= pos && pos < highlights[i].end) return i;
  return -1;
}

void BookNotes::addMark(const Bookmark &b) {
  if ((int)marks.size() >= MAX_MARKS) return;
  auto at = std::lower_bound(marks.begin(), marks.end(), b, [](const Bookmark &x, const Bookmark &y) { return x.pos < y.pos; });
  marks.insert(at, b);
}

void BookNotes::addHighlight(const Highlight &h) {
  if ((int)highlights.size() >= MAX_HIGHLIGHTS) return;
  auto at = std::lower_bound(highlights.begin(), highlights.end(), h,
                             [](const Highlight &x, const Highlight &y) { return x.start < y.start; });
  highlights.insert(at, h);
}
