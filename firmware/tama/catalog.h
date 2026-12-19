// The library's catalog (docs/ereader.md §3, §7.1): /books/catalog.tsv from Tama Helper, one book a line,
// sorted by title. It's read whole into memory (a few hundred books is tens of KB) and indexed three ways.
#pragma once
#include <stdint.h>
#include <vector>

struct CatBook {
  const char *id, *title, *author, *series, *seriesIndex, *subtitle, *added;   // "" when empty
  uint32_t words, size;
  const char *titleKey;   // the title without a leading The / A / An
  char authorKey[32];     // the first author's surname, lower case (for sorting)
};

enum CatOrder : uint8_t { CAT_TITLE, CAT_AUTHOR, CAT_NEWEST, CAT_ORDERS };

class Catalog {
 public:
  bool load(const char *path = "/books/catalog.tsv");
  void clear();
  ~Catalog() { clear(); }
  int count() const { return (int)books.size(); }
  const CatBook &book(int i) const { return books[i]; }
  // The books in an order, filtered by a search (title or author holding all of it, any case) if there is one
  const std::vector<int> &list(CatOrder o, const char *search = nullptr);
  // In a list: the first book whose key starts at or after this letter ('#' = a digit or other)
  int letterAt(const std::vector<int> &lst, CatOrder o, char letter) const;
  static char letterOf(const CatBook &b, CatOrder o);   // 'A'..'Z' or '#'
  int find(const char *id) const;   // its index, -1 if not in the catalog

 private:
  char *text = nullptr;
  std::vector<CatBook> books;
  std::vector<int> orders[CAT_ORDERS];
  std::vector<int> found;
};

// "~N h" or "~N min" at 250 words a minute (docs/ereader.md §7.1)
void catReadingTime(uint32_t words, char *out, int n);
