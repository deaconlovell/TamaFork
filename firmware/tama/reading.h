// Reading time (docs/ereader.md §8): Focus minutes, reading sessions for the server, and the finish reward.
#pragma once
#include <stdint.h>

// The reader calls these: when a book opens, after every input, and when it closes. Time counts between
// inputs, each gap capped at 3 minutes; after 3 minutes with no input the session ends and the next input
// starts a new one.
void readingStart(const char *id, uint32_t pos, int percent);
void readingInput(uint32_t pos, int percent);
void readingStop(uint32_t pos, int percent);

// Reached the end of a book of `words` words: 30 coins, once per book ever, if it took at least a minute
// per 600 words. Returns the coins paid: 0 (too fast), or -1 (it has paid before).
int readingFinished(const char *id, uint32_t words);
static const int READING_REWARD = 30;

uint16_t readingMinutesToday();    // the Focus minutes that came from reading, today
void readingReset();               // tests: forgets the carried seconds and today's minutes
