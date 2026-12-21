// Small drawing helpers shared by the e-reader's list screens (My Books, Browse): text in the
// reader's fonts cut to fit, titles over a few lines, covers and their stand-ins, a toast.
#pragma once
#include <stdint.h>
#include <vector>
#include "gfx.h"
#include "reader.h"
#include "tfn.h"

// Text from x (px) on baseline y, cut with an ellipsis to end before maxW; the default font if f isn't loaded
void uiText(Canvas &g, const Tfn &f, int x, int y, const char *s, uint16_t c, int maxW);
// The same, but sliding sideways to show all of it when too long (the picked row; decision 132)
void uiTextLive(Canvas &g, const Tfn &f, int x, int y, const char *s, uint16_t c, int maxW);
// Text broken between words over at most maxLines lines; returns the lines used
int uiLines(Canvas &g, const Tfn &f, int x, int y, const char *s, uint16_t c, int maxW, int maxLines,
            bool live = false);   // live: the last line slides instead of being cut
int uiWidth(const Tfn &f, const char *s);   // px
// A 60 x 90 thumbnail from /books/thumbs/<id>.565 (raw RGB565); false if there's none
bool uiLoadThumb(const char *id, std::vector<uint16_t> &px);
// Pixels at scale x 1 (or x 1.5 / x 2: scale2 = 3 or 4 halves)
void uiPixels(Canvas &g, int x, int y, const uint16_t *px, int w, int h, int scale2 = 2);
// No cover: a block in a colour from the id, with the title on it
void uiNoCover(Canvas &g, const Tfn &f, int x, int y, int w, int h, const char *id, const char *title);
void uiToast(Canvas &g, const Tfn &f, const ReaderTheme &t, int y, const char *msg);
