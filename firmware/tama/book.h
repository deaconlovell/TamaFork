// A borrowed book: a .tbk v2 file from Tama Helper (docs/ereader.md §4), read from the SD card a
// window at a time (never the whole text in RAM). Positions are byte offsets into the text blob.
#pragma once
#include <stdint.h>
#include <stddef.h>

struct HalFile;

// Control bytes in the text (docs/ereader.md §4)
enum : uint8_t { TBK_ITALIC = 0x01, TBK_BOLD = 0x02, TBK_HEADING = 0x03, TBK_BREAK = 0x04, TBK_QUOTE = 0x05,
                 TBK_PICTURE = 0x07 };

struct TbkChapter { uint32_t start, len; char title[48]; };
struct TbkPicture { uint32_t off, len; uint16_t w, h; uint32_t sideOff, sideLen; uint16_t sideW, sideH; };

class Book {
 public:
  static const int WINDOW = 8192;

  // Opens a book: the header, its details and chapters. checkCrc also reads the whole file once to
  // check it (after a download); otherwise only the header's numbers are checked.
  bool open(const char *path, bool checkCrc = false);
  void close();
  bool ok() const { return f != nullptr || mem != nullptr; }
  // Text from memory instead of a file (a dictionary entry): one chapter, no pictures. Kept, not copied.
  void openText(const char *text, uint32_t len);
  ~Book() { close(); }

  char id[13] = "", title[96] = "", author[64] = "";
  uint32_t textLen = 0, words = 0;
  bool hasCover = false;
  uint16_t coverW = 0, coverH = 0;

  int chapters() const { return nChapters; }
  const TbkChapter &chapter(int i) const { return chap[i]; }
  int chapterAt(uint32_t pos) const;     // the chapter holding pos (0 if none)
  int pictures() const { return nPictures; }
  bool picture(int i, TbkPicture &p);    // its entry in the picture table
  bool readPicture(uint32_t off, uint32_t len, uint8_t *buf);   // a picture's JPEG bytes
  bool readCover(uint16_t *px);          // coverW x coverH RGB565 pixels

  // The text: a pointer to at least min(need, textLen - pos) bytes from pos (need <= WINDOW),
  // valid until the next call; avail says how many follow pos in the window. nullptr past the end.
  const char *text(uint32_t pos, int need, int *avail = nullptr);
  int byteAt(uint32_t pos);              // -1 past the end
  // The first <= 32 bytes from pos, cut at a character boundary, ended with 0 (docs/ereader.md §4)
  void anchor(uint32_t pos, char out[33]);
  // Back to the start of the UTF-8 character pos is in
  uint32_t charStart(uint32_t pos);
  uint32_t paraStart(uint32_t pos);      // the start of the paragraph pos is in

 private:
  HalFile *f = nullptr;
  const char *mem = nullptr;
  uint32_t textOff = 0, coverOff = 0, picOff = 0, fileSize = 0;
  int nChapters = 0, nPictures = 0;
  TbkChapter *chap = nullptr;
  char *win = nullptr;
  uint32_t winPos = 0;
  int winLen = 0;
  bool fill(uint32_t pos, bool exact = false);
};

uint32_t tbkCrc32(uint32_t crc, const void *buf, int n);   // zlib's CRC-32, as the server computes it
