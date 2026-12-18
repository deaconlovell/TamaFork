#include "book.h"
#include <stdlib.h>
#include <string.h>
#include "hal.h"
#include "json.h"
#include "musicsync.h"

static uint16_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

uint32_t tbkCrc32(uint32_t crc, const void *buf, int n) { return musicCrc32(crc, buf, n); }

static const uint32_t MAX_META = 512 * 1024;

bool Book::open(const char *path, bool checkCrc) {
  close();
  HalFile *h = hal_fopen(path);
  if (!h) return false;
  uint8_t hd[64];
  uint32_t size = hal_fsize(h);
  bool good = size >= 64 && hal_fread(h, hd, 64) == 64 && !memcmp(hd, "TBK2", 4) && rd16(hd + 4) == 2;
  uint32_t metaOff = 0, metaLen = 0;
  if (good) {
    metaOff = rd32(hd + 8); metaLen = rd32(hd + 12);
    textOff = rd32(hd + 16); textLen = rd32(hd + 20);
    coverOff = rd32(hd + 24); coverW = rd16(hd + 28); coverH = rd16(hd + 30);
    picOff = rd32(hd + 36); nPictures = rd16(hd + 40);
    hasCover = (rd16(hd + 6) & 1) && coverOff && coverW && coverH;
    good = metaOff >= 64 && metaLen > 0 && metaLen <= MAX_META && (uint64_t)metaOff + metaLen <= size &&
           (uint64_t)textOff + textLen <= size && (!hasCover || (uint64_t)coverOff + 2u * coverW * coverH <= size) &&
           (!nPictures || (uint64_t)picOff + 24u * nPictures <= size);
  }
  if (good && checkCrc) {   // every byte after the header
    uint32_t want = rd32(hd + 32), crc = 0;
    static uint8_t buf[4096];
    int n;
    while ((n = hal_fread(h, buf, sizeof buf)) > 0) crc = tbkCrc32(crc, buf, n);
    good = crc == want;
    if (!good) hal_log("[book] %s: bad CRC (%08x, should be %08x)\n", path, (unsigned)crc, (unsigned)want);
  }
  char *meta = good ? (char *)malloc(metaLen + 1) : nullptr;
  if (meta) {
    good = hal_fseek(h, metaOff) && hal_fread(h, meta, metaLen) == (int)metaLen;
    meta[metaLen] = 0;
  } else good = false;
  if (good) {
    jsonStr(jsonKey(meta, "id"), id, sizeof id);
    jsonStr(jsonKey(meta, "title"), title, sizeof title);
    jsonStr(jsonKey(meta, "author"), author, sizeof author);
    words = jsonNum(jsonKey(meta, "words"));
    const char *ch = jsonKey(meta, "chapters");
    int n = 0;
    for (const char *c = jsonAt(ch, 0); c; c = jsonNext(c)) n++;
    chap = (TbkChapter *)malloc(sizeof(TbkChapter) * (n ? n : 1));
    good = chap != nullptr;
    const char *c = jsonAt(ch, 0);
    for (int i = 0; good && i < n && c; i++) {
      TbkChapter &t = chap[nChapters];
      t.start = jsonNum(jsonKey(c, "start"));
      t.len = jsonNum(jsonKey(c, "len"));
      if (!jsonStr(jsonKey(c, "title"), t.title, sizeof t.title)) t.title[0] = 0;
      if (t.start < textLen || (t.start == textLen && t.len == 0)) nChapters++;
      c = jsonNext(c);
    }
    if (!nChapters) { chap[0] = {0, textLen, ""}; nChapters = 1; }
  }
  free(meta);
  win = good ? (char *)malloc(WINDOW) : nullptr;
  if (!win) {
    if (good) hal_log("[book] no memory\n");
    hal_fclose(h);
    free(chap); chap = nullptr; nChapters = 0; nPictures = 0;
    return false;
  }
  f = h;
  fileSize = size;
  winLen = 0;
  return true;
}

void Book::openText(const char *t, uint32_t len) {
  close();
  mem = t;
  textLen = len;
  chap = (TbkChapter *)malloc(sizeof(TbkChapter));
  if (chap) { chap[0] = {0, len, ""}; nChapters = 1; }
}

void Book::close() {
  mem = nullptr;
  if (f) hal_fclose(f);
  f = nullptr;
  free(chap); chap = nullptr;
  free(win); win = nullptr;
  nChapters = nPictures = 0;
  winLen = 0;
  id[0] = title[0] = author[0] = 0;
  textLen = words = 0;
  hasCover = false;
}

int Book::chapterAt(uint32_t pos) const {
  int lo = 0, hi = nChapters - 1, at = 0;
  while (lo <= hi) {   // the last chapter starting at or before pos
    int mid = (lo + hi) / 2;
    if (chap[mid].start <= pos) { at = mid; lo = mid + 1; } else hi = mid - 1;
  }
  return at;
}

bool Book::picture(int i, TbkPicture &p) {
  if (!f || i < 0 || i >= nPictures) return false;
  uint8_t e[24];
  if (!hal_fseek(f, picOff + 24u * i) || hal_fread(f, e, 24) != 24) return false;
  p.off = rd32(e); p.len = rd32(e + 4); p.w = rd16(e + 8); p.h = rd16(e + 10);
  p.sideOff = rd32(e + 12); p.sideLen = rd32(e + 16); p.sideW = rd16(e + 20); p.sideH = rd16(e + 22);
  if ((uint64_t)p.off + p.len > fileSize) return false;
  if (p.sideLen && (uint64_t)p.sideOff + p.sideLen > fileSize) p.sideLen = 0;
  winLen = 0;   // the file moved: the window is still right, but keep it simple
  return true;
}

bool Book::readPicture(uint32_t off, uint32_t len, uint8_t *buf) {
  if (!f || (uint64_t)off + len > fileSize) return false;
  return hal_fseek(f, off) && hal_fread(f, buf, len) == (int)len;
}

bool Book::readCover(uint16_t *px) {
  if (!f || !hasCover) return false;
  int n = 2 * coverW * coverH;
  if (!hal_fseek(f, coverOff) || hal_fread(f, px, n) != n) return false;
  // little-endian on the card; the ESP32 and the PC are little-endian too
  return true;
}

bool Book::fill(uint32_t pos, bool exact) {
  if (!f || pos >= textLen) return false;
  uint32_t start = exact ? pos : pos > 256 ? pos - 256 : 0;   // a little before, for stepping back
  int n = textLen - start < (uint32_t)WINDOW ? textLen - start : WINDOW;
  if (!hal_fseek(f, textOff + start) || hal_fread(f, win, n) != n) { winLen = 0; return false; }
  winPos = start;
  winLen = n;
  return true;
}

const char *Book::text(uint32_t pos, int need, int *avail) {
  if (mem) {
    if (pos >= textLen) { if (avail) *avail = 0; return nullptr; }
    if (avail) *avail = textLen - pos;
    return mem + pos;
  }
  if (!f || pos >= textLen) { if (avail) *avail = 0; return nullptr; }
  if (need > WINDOW - 256) need = WINDOW - 256;
  uint32_t want = textLen - pos < (uint32_t)need ? textLen - pos : need;
  if (!winLen || pos < winPos || pos + want > winPos + winLen) {
    // stepping back (finding a paragraph's start): put pos near the window's end instead
    bool back = winLen && pos < winPos;
    uint32_t from = back ? (pos + want + 64 > (uint32_t)WINDOW ? pos + want + 64 - WINDOW : 0) : pos;
    if (!fill(from, back)) { if (avail) *avail = 0; return nullptr; }
  }
  if (avail) *avail = winPos + winLen - pos;
  return win + (pos - winPos);
}

int Book::byteAt(uint32_t pos) {
  const char *p = text(pos, 1);
  return p ? (uint8_t)*p : -1;
}

uint32_t Book::charStart(uint32_t pos) {
  if (pos > textLen) pos = textLen;
  for (int i = 0; i < 3 && pos > 0; i++) {
    int c = byteAt(pos);
    if (c < 0 || (c & 0xC0) != 0x80) break;
    pos--;
  }
  return pos;
}

uint32_t Book::paraStart(uint32_t pos) {
  if (pos > textLen) pos = textLen;
  while (pos > 0) {
    int avail = 0;
    uint32_t from = pos > 1024 ? pos - 1024 : 0;
    const char *p = text(from, pos - from, &avail);
    if (!p) return 0;
    for (uint32_t i = pos; i > from; i--)
      if (p[i - 1 - from] == '\n') return i;
    pos = from;
  }
  return 0;
}

void Book::anchor(uint32_t pos, char out[33]) {
  int avail = 0;
  const char *p = text(pos, 40, &avail);
  int n = p ? (avail < 32 ? avail : 32) : 0;
  if (n == 32 && avail > 32) {   // don't cut a character in two
    while (n > 0 && ((uint8_t)p[n] & 0xC0) == 0x80) n--;
  }
  if (n) memcpy(out, p, n);
  out[n] = 0;
}
