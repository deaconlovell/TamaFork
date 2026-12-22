// The e-reader (docs/ereader.md): themes, settings, and opening a book.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

// A colour theme's six colours (RGB565), docs/ereader.md §5.
struct ReaderTheme {
  const char *name;
  uint16_t text, bg, highlight, ruler, cursor, pictureBg;
};
enum : uint8_t { THEME_DAY, THEME_SEPIA, THEME_NIGHT, THEME_LOW, THEME_PRESETS, THEME_CUSTOM = THEME_PRESETS };
extern const ReaderTheme READER_THEMES[THEME_PRESETS];

#define RGB565(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))

struct ReaderLayout {
  uint8_t margin = 10;        // side margins, px (0..24)
  uint8_t spacing10 = 13;     // line spacing x 10 (10..18)
  bool indent = true;         // first lines of paragraphs set in by about an em
  bool paraSpace = false;     // a gap between paragraphs
};

enum : uint8_t { RULER_LINES, RULER_SENTENCES };

// The reader's settings (docs/ereader.md §5, §11): for every book. Saved in NVS ("rdprefs").
struct ReaderPrefs {
  uint8_t version = 1;
  char face[24] = "literata";
  uint8_t size = 18;
  uint8_t theme = THEME_DAY;  // THEME_CUSTOM: the colours below
  uint8_t ruler = RULER_LINES;
  bool sideways = true;       // wide pictures turned sideways when that's bigger
  bool customSet = false;
  ReaderLayout layout;
  uint16_t custom[6] = {0};   // text, bg, highlight, ruler, cursor, picture bg
  bool focus = true;          // reading time counts toward the Focus habit
};
extern ReaderPrefs readerPrefs;
// /books/state.json: the settings above, how many books the Tama holds, and each book's progress
void readerPrefsLoad();   // reads all of it
void readerPrefsSave();   // writes all of it

struct BookState {
  char id[13];
  uint32_t position;      // the start of the page last on screen
  char anchor[33];        // the text there
  uint8_t percent;
  bool finished;
  char lastRead[20];      // "YYYY-MM-DD HH:MM:SS"
  uint32_t secondsRead;   // active reading (docs/ereader.md §8)
};
extern uint8_t readerMaxBooks;              // 1-10
std::vector<BookState> &readerBooks();
BookState *readerBook(const char *id, bool create);
// A book's progress, for returning it: the page it's on, its anchor, %, finished
void readerProgress(const char *id, uint32_t &pos, char anchor[33], int &percent, bool &finished);
void readerSetPosition(const char *id, uint32_t pos);   // a borrowed book opens here
void readerForget(const char *id);                      // a returned book: its saved page and state go
// Borrowing (borrow.cpp): a screen that returns returnId (if any), then borrows borrowId (if any), then opens it
void libTaskStart(const char *borrowId, const char *borrowTitle, const char *returnId, const char *returnTitle);
const char *libTaskOutcome();               // (tests) "working", "done", "failed"
const char *libTaskMessage();
bool libTaskShowing();
extern uint32_t libChanges;                 // goes up when a book comes or goes
void myBooksOpen();                         // Library > Books
void browseOpen();                          // My Books > Borrow a book: the catalog (docs/ereader.md §7.1)
int browseShown();                          // (tests) the books listed, after any search
const char *browseShownId(int i);
int browseSelected();                       // -1: the Search row
const char *browseMode();                   // "list", "letter", "search", "detail"
int browseOrder();                          // CatOrder
int browseTradeChoices();                   // (tests) the books offered for a trade
int myBooksCount();                         // (tests) the books listed
const char *myBooksId(int i);
int myBooksPercent(int i);
const char *readerFaceName(const char *face);          // "Literata", "Atkinson Hyperlegible", or a custom set's name
void readerFaces(std::vector<std::string> &out);      // the built-in faces, then /books/fonts/custom/*
bool readerHasSize(const char *face, int size);       // its regular style at that size is on the card
int readerNearestSize(const char *face, int want);
const ReaderTheme &readerTheme();   // the theme in use (a preset, or the custom colours)

bool readerFirstBook(char id[13]);         // a book on the Tama, if there is one
bool readerOpen(const char *id);          // opens /books/lib/<id>.tbk at its saved page
uint32_t readerSavedPos(const char *id);  // where it was left (0 if never opened)
struct Page;
const Page &readerPage();                 // the page on screen (tests)
int readerRuler();                        // the ruler's line or sentence on it, -1 for none (tests)
const char *readerMode();                 // "read", "menu", "list", ... (tests)
