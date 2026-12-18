// The offline dictionary (docs/ereader.md §6.4): /books/dict/en.tdx, TDX v1, from Open English
// WordNet. Keys are sorted bytewise, so a lookup is a binary search: about 18 small reads.
// Entries are text in the same codes as a book, so the reader lays them out like a page.
#pragma once
#include <stdint.h>
#include <string>

struct HalFile;

#define DICT_PATH "/books/dict/en.tdx"

class Dict {
 public:
  bool open(const char *path = DICT_PATH);   // checks the header (not the CRC: it's 19 MB)
  void close();
  bool ok() const { return f != nullptr; }
  ~Dict() { close(); }
  uint32_t keys() const { return nKeys; }

  // A word as it is on the page (it may hold style codes): lower-cased, ’ turned into ', the
  // punctuation around it and a trailing 's taken off. Returns its length.
  static int normalize(const char *w, int n, char *out, int max);
  // The entries for a word as it is on the page, one after another (empty if none). A hyphenated
  // word with no entry is looked up a part at a time. key gets the word that was looked up.
  bool lookup(const char *w, int n, std::string &out, char *key = nullptr, int keyMax = 0);
  bool find(const char *key, std::string &out);   // exactly this key

 private:
  HalFile *f = nullptr;
  uint32_t nKeys = 0, offsOff = 0, entOff = 0, entLen = 0, size = 0;
  bool u32At(uint32_t pos, uint32_t &v);
};
