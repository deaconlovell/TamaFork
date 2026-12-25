// The music player (spec 20.3): the songs the server mirrors onto the card's /music (spec 20.4),
// read straight from its files, and played through the headphones.
//
// The card's /music:  playlists.json   [{name, slug, count, ...}]
//                     playlists/<slug>.m3u   "#EXTINF:secs,Artist - Title" then "../tracks/xx/<id>.mp3"
//                     tracks.tsv       id path size crc32 duration gain album_id title artist album, sorted by id
//                     tracks/xx/<id>.mp3, art/<album_id>.565 (120x120 RGB565)
//
// Threads: the app's own thread reads the card ahead into a big buffer (musicService, every
// loop, screen on or off); the audio thread only decodes from that buffer (the HAL's fill).
// Pure C++ behind hal.h: tested on the desktop.
#pragma once
#include <stdint.h>

struct Playlist {
  char name[40];   // ASCII and emoji (musicAscii)
  char slug[44];
  uint16_t count;
};
struct Song {
  char id[24];     // the Spotify id: the file is /music/tracks/<first two, lower case>/<id>.mp3
  char artist[36];
  char title[48];
  uint16_t secs;
};

// ---- the library
void musicHold(bool on);      // the jukebox is open: the song lists are in use
bool musicRest();             // gives back the memory of the lists (and the player's, with nothing on); false = nothing to give
bool musicHasSongs();         // is there a song list on the card?
bool musicLoad();                 // reads playlists.json (again); false = no music on the card
int musicPlaylistCount();
const Playlist &musicPlaylist(int i);   // "Tree Sap" (Ber's master playlist), "All songs", then by name
int musicOpen(int playlist);      // reads its .m3u for browsing; returns how many songs
int musicSongCount();             // in the playlist being browsed
const Song &musicSong(int k);
int musicOpenIndex();             // the playlist being browsed, -1 = none
// The index (decision 101): artists ("The" ignored when sorting) and albums, from tracks.tsv
int musicArtistCount();
const char *musicArtistName(int a);
int musicArtistSongs(int a);
int musicAlbumCount();
const char *musicAlbumName(int b);
const char *musicAlbumArtist(int b);
int musicAlbumSongs(int b);
int musicOpenArtist(int a);       // browse an artist's songs (by album, then title)
int musicOpenAlbum(int b);        // browse an album's songs
const char *musicSongAlbum(int k);
int musicArtistOf(const char *id);   // a song's artist in the Artists list, -1 if it's not in the index
int musicAlbumOf(const char *id);    // and its album in the Albums list   // a browsed song's album, "" if not known
// Search (case ignored, anywhere in the name): up to 20 artists, 20 albums, 10 playlists, then up to
// 100 songs by title. The songs found become the browsed list (HIT_SONG's idx is a place in it).
enum MusicHitKind : uint8_t { HIT_ARTIST, HIT_ALBUM, HIT_LIST, HIT_SONG };
struct MusicHit { uint8_t kind; uint16_t idx; };
int musicSearch(const char *q, MusicHit *out, int cap);
// The album art for a song: 120x120 RGB565 into out; false if there's none
bool musicArt(const char *id, uint16_t *out);
// Turns UTF-8 into what the fonts can draw: accents dropped, curly quotes straightened, emoji kept as
// UTF-8 (decision 126: the UI draws them), other letters '?'; doubled spaces tidied.
void musicAscii(char *out, int cap, const char *in, int len = -1);

// ---- playing (the queue is a copy, so browsing another playlist doesn't change it)
void playerStart(int playlist, int from, bool shuffle);   // a playlist, from song `from` (-1: any)
void playerStartBrowse(int from, bool shuffle);          // whatever is browsed (an artist, an album, search)
void playerToggle();              // pause / carry on
void playerNext();
void playerPrev();                // back to the start, or the song before if it's only just begun
bool playerResume();              // the song last playing, from the same list (playerStop keeps it); false = none
void playerStop();                // the queue is dropped and the DAC turned off
// The queue (decision 104): Up next (picked songs, played first, in order, never shuffled), then Later
// (the rest of the list). Places in it count Up next first: 0..playerUpCount()-1, then Later.
int playerQueueBrowse(int from, int n, bool next);   // browsed songs from..from+n onto Up next: at its front, or end
int playerUpCount();
const Song &playerUpSong(int i);
int playerLaterCount();
const Song &playerLaterSong(int k);
void playerQueueRemove(int i);
bool playerQueueMove(int i, int dir);   // a step up (-1) or down (+1), within Up next or within Later
void playerQueueJump(int i);            // play it now
void playerSetShuffle(bool on);         // the songs still to come in the list: shuffled, or back in order
enum Repeat : uint8_t { REPEAT_ALL, REPEAT_ONE, REPEAT_OFF };   // REPEAT_ALL: round again after the last (kept)
int playerRepeat();
void playerSetRepeat(int r);
bool playerActive();              // a queue (playing or paused)
bool playerPlaying();
bool playerShuffle();
const Song *playerSong();         // the song now, or nullptr
const char *playerPlaylistName();
int playerIndex();                // its place in the queue, from 0
int playerCount();
uint32_t playerPosMs();           // how far into the song
int playerVolume();               // 0..VOLUME_MAX
void playerSetVolume(int v);
const char *playerError();        // why it stopped, or ""
uint32_t playerUnderruns();       // times the card didn't keep up (for the serial console)
const int VOLUME_MAX = 20;

void musicService();              // every loop: reads ahead, moves on at the end of a song
