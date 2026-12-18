// A book's bookmarks and highlights (docs/ereader.md §6.5, §11): /books/lib/<id>.notes.json,
// {"highlights":[{"start","end","text","created"}],"bookmarks":[{"pos","anchor","label","created"}]}.
// The server gets these whole with each sync and gives them back when the book is borrowed again.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

struct Bookmark {
  uint32_t pos;
  char anchor[33];
  char label[40];
  char created[20];   // "YYYY-MM-DD HH:MM:SS", local time
};

struct Highlight {
  uint32_t start, end;
  std::string text;   // the plain text, up to 2000 bytes
  char created[20];
};

struct BookNotes {
  static const int MAX_MARKS = 500, MAX_HIGHLIGHTS = 2000;
  std::vector<Bookmark> marks;        // in book order
  std::vector<Highlight> highlights;  // in book order
  bool load(const char *id);          // false (and empty) if there's no file
  bool save(const char *id) const;
  void clear() { marks.clear(); highlights.clear(); }
  int markOn(uint32_t from, uint32_t to) const;   // a bookmark in [from, to), or -1
  int highlightAt(uint32_t pos) const;           // the highlight holding pos, or -1
  void addMark(const Bookmark &b);
  void addHighlight(const Highlight &h);
};
