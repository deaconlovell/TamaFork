#include "catalog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include "hal.h"

static char lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static const char *skipArticle(const char *t) {
  static const char *ART[] = {"The ", "A ", "An "};
  for (const char *a : ART)
    if (!strncmp(t, a, strlen(a)) && t[strlen(a)]) return t + strlen(a);
  return t;
}

// The first author's surname: "Lipsky, David" -> lipsky; "Ezra Klein, Derek Thompson" -> klein
static void surname(const char *a, char *out, int n) {
  const char *comma = strstr(a, ", ");
  const char *from = a, *to = a + strlen(a);
  if (comma && !memchr(a, ' ', comma - a) && !strstr(comma + 2, ", ")) to = comma;   // "Surname, Given"
  else {
    const char *cut[] = {", ", " & ", " and ", ";"};
    for (const char *c : cut) { const char *q = strstr(a, c); if (q && q < to) to = q; }   // the first author
    while (to > a && to[-1] == ' ') to--;
    for (const char *p = to; p > a; p--) if (p[-1] == ' ') { from = p; break; }       // the last word
  }
  int k = 0;
  for (const char *p = from; p < to && k < n - 1; p++) out[k++] = lower(*p);
  out[k] = 0;
}

static int nocase(const char *a, const char *b) {
  for (;; a++, b++) {
    char x = lower(*a), y = lower(*b);
    if (x != y || !x) return (unsigned char)x - (unsigned char)y;
  }
}

void Catalog::clear() {
  free(text);
  text = nullptr;
  books.clear();
  for (auto &o : orders) o.clear();
  found.clear();
}

bool Catalog::load(const char *path) {
  clear();
  size_t n = 0;
  uint8_t *raw = hal_file_load(path, &n, 8u << 20);
  if (!raw) return false;
  text = (char *)malloc(n + 1);
  if (!text) { hal_file_free(raw); return false; }
  memcpy(text, raw, n);
  text[n] = 0;
  hal_file_free(raw);
  for (char *line = text; line && *line;) {
    char *nl = strchr(line, '\n');
    if (nl) *nl = 0;
    if (nl && nl > line && nl[-1] == '\r') nl[-1] = 0;
    if (*line && *line != '#') {
      const char *f[9];
      int k = 0;
      char *p = line;
      for (; k < 9; k++) {
        f[k] = p;
        char *tab = strchr(p, '\t');
        if (!tab) { k++; break; }
        *tab = 0;
        p = tab + 1;
      }
      for (int i = k; i < 9; i++) f[i] = "";
      if (strlen(f[0]) == 12 && f[1][0]) {
        CatBook b;
        b.id = f[0]; b.title = f[1]; b.author = f[2]; b.series = f[3]; b.seriesIndex = f[4];
        b.words = strtoul(f[5], nullptr, 10); b.size = strtoul(f[6], nullptr, 10);
        b.added = f[7]; b.subtitle = f[8];
        b.titleKey = skipArticle(b.title);
        surname(b.author, b.authorKey, sizeof b.authorKey);
        books.push_back(b);
      }
    }
    line = nl ? nl + 1 : nullptr;
  }
  int c = books.size();
  for (auto &o : orders) { o.resize(c); for (int i = 0; i < c; i++) o[i] = i; }
  auto titleLess = [this](int a, int b) { return nocase(books[a].titleKey, books[b].titleKey) < 0; };
  std::stable_sort(orders[CAT_TITLE].begin(), orders[CAT_TITLE].end(), titleLess);
  std::stable_sort(orders[CAT_AUTHOR].begin(), orders[CAT_AUTHOR].end(), [&](int a, int b) {
    int k = strcmp(books[a].authorKey, books[b].authorKey);
    return k ? k < 0 : titleLess(a, b);
  });
  std::stable_sort(orders[CAT_NEWEST].begin(), orders[CAT_NEWEST].end(), [&](int a, int b) {
    int k = strcmp(books[a].added, books[b].added);
    return k ? k > 0 : titleLess(a, b);
  });
  return true;
}

static bool holds(const char *hay, const char *needle) {   // any case
  int n = strlen(needle);
  for (const char *h = hay; *h; h++) {
    int i = 0;
    while (i < n && h[i] && lower(h[i]) == lower(needle[i])) i++;
    if (i == n) return true;
  }
  return !n;
}

const std::vector<int> &Catalog::list(CatOrder o, const char *search) {
  if (!search || !*search) return orders[o];
  found.clear();
  for (int i : orders[o])
    if (holds(books[i].title, search) || holds(books[i].author, search)) found.push_back(i);
  return found;
}

char Catalog::letterOf(const CatBook &b, CatOrder o) {
  char c = o == CAT_AUTHOR ? b.authorKey[0] : b.titleKey[0];
  c = c >= 'a' && c <= 'z' ? c - 32 : c;
  return c >= 'A' && c <= 'Z' ? c : '#';
}

int Catalog::letterAt(const std::vector<int> &lst, CatOrder o, char letter) const {
  for (int i = 0; i < (int)lst.size(); i++) {
    char c = letterOf(books[lst[i]], o);
    if (letter == '#' ? c == '#' : (c != '#' && c >= letter)) return i;
  }
  return lst.empty() ? 0 : (int)lst.size() - 1;
}

int Catalog::find(const char *id) const {
  for (int i = 0; i < (int)books.size(); i++) if (!strcmp(books[i].id, id)) return i;
  return -1;
}

void catReadingTime(uint32_t words, char *out, int n) {
  uint32_t mins = (words + 125) / 250;
  if (mins < 60) snprintf(out, n, "~%u min", (unsigned)(mins ? mins : 1));
  else snprintf(out, n, "~%u h", (unsigned)((mins + 30) / 60));
}
