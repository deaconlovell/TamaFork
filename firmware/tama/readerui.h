// Small drawing helpers for the e-reader: text in the reader's fonts cut to fit, covers.
// The book screens' look is in bookui.h.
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
// A 60 x 90 thumbnail from /books/thumbs/<id>.565 (raw RGB565); false if there's none
bool uiLoadThumb(const char *id, std::vector<uint16_t> &px);
// Pixels at scale x 1 (or x 1.5 / x 2: scale2 = 3 or 4 halves)
void uiPixels(Canvas &g, int x, int y, const uint16_t *px, int w, int h, int scale2 = 2);
