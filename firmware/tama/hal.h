// The hardware, as the app sees it. hw_esp32.cpp implements this on the board;
// tools/emu/tama/emu_hal.cpp implements it on the desktop. Nothing else in the
// app touches pins, registers or Arduino libraries.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "gfx.h"
#include "clock.h"

#define SCREEN_W 240
#define SCREEN_H 320

// Raw button bits (held right now, before debouncing)
enum : uint8_t { BTN_PUSH = 1, BTN_A = 2, BTN_B = 4 };

void hal_begin();
uint32_t hal_millis();

Canvas &hal_canvas();
void hal_present();                 // push the canvas to the screen
void hal_backlight(uint8_t level);  // 0 = off .. 255 = full

int hal_enc_take();       // encoder clicks since the last call (+ = clockwise)
uint8_t hal_buttons();    // BTN_* bits held right now

bool hal_rtc_read(DateTime &t);
bool hal_rtc_write(const DateTime &t);

uint32_t hal_random(uint32_t n);  // 0 .. n-1

int hal_battery_pct();    // 0..100, or -1 if unknown
int hal_battery_mv();     // battery millivolts, or -1
bool hal_charging();        // USB power present (approximation: see hw_esp32.cpp)

// Small saved records (NVS on the board, a file in the emulator)
size_t hal_load(const char *key, void *buf, size_t len);  // bytes read, 0 if none
void hal_save(const char *key, const void *buf, size_t len);
inline bool hal_practice = false;   // Dean's tours: saves (here and hal_data_write) are dropped, it's only practice

// The SD card (FAT32). Files are loaded whole into PSRAM.
bool hal_sd_ok();
bool hal_sd_space(uint32_t &usedMB, uint32_t &totalMB);  // the card's use; false = no card
uint8_t *hal_file_load(const char *path, size_t *size, size_t maxSize);  // nullptr if missing/too big
void hal_file_free(uint8_t *p);
void *hal_big_alloc(size_t n);  // a big buffer, kept until hal_big_free (PSRAM on the board)
void hal_big_free(void *p);
size_t hal_big_largest();       // the biggest one that can be had now
inline bool (*hal_low_memory)() = nullptr;   // hal_big_alloc and hal_file_load, out of memory: free something and say true to try again
bool hal_file_exists(const char *path);

// Fresh start (decision 130): forget every small saved record except the ones named, and every file
// in the board's flash (below) except those in the folder keepDir ("/checkin"); then restart.
void hal_saved_reset(const char *const *keep, int n);
void hal_data_wipe(const char *keepDir);
void hal_restart();

// Ber's own data that must outlive the SD card (check-ins): the board's flash FAT partition.
// Whole files only. read returns the bytes read (0 = missing); write replaces the file.
size_t hal_data_read(const char *path, void *buf, size_t len);
bool hal_data_write(const char *path, const void *buf, size_t len);

// Screen is already dark. Sleep until the knob is clicked or about a minute passes.
// Returns true if the click woke it. (The emulator returns false at once.)
bool hal_idle_sleep();

// Wi-Fi (2.4 GHz station). Off unless a sync is running (spec 20.1). These block, for a few
// seconds at most, so the app calls them only with the screen off or with "Syncing..." showing.
struct WifiAp { char ssid[33]; int8_t rssi; bool open; };
int hal_wifi_scan(WifiAp *out, int max);   // strongest first; turns the radio on. Returns how many
bool hal_wifi_connect(const char *ssid, const char *pass, uint32_t timeoutMs);
void hal_wifi_off();
// A GET over the connection (http:// or https://): the body, cut to cap-1 bytes and ended with 0.
// Returns its length, or -1 on any failure (no connection, not 200, timeout).
int hal_http_get(const char *url, char *buf, size_t cap, uint32_t timeoutMs = 8000);
// A download, read a piece at a time (the music sync, spec 20.4). One at a time. from > 0 asks for the
// rest of the file from that byte (an HTTP Range request). status: the HTTP code (200, 206, 404...),
// length: the bytes still to come (-1 if not told). False if it couldn't connect.
bool hal_http_open(const char *url, uint32_t from, int &status, int32_t &length, uint32_t timeoutMs = 10000);
int hal_http_read(void *buf, int n, uint32_t timeoutMs = 10000);   // bytes; 0 = the end, -1 = it broke off
void hal_http_close();
// A POST of a JSON body over the connection (the library's API, docs/ereader.md §9): the reply's body into
// buf (cut to cap-1 bytes, ended with 0). Returns the HTTP status (200, 400, 401...), or -1 if it couldn't
// connect. token: sent as X-Tama-Token when not empty.
int hal_http_post(const char *url, const char *json, const char *token, char *buf, size_t cap, uint32_t timeoutMs = 15000);
// The time from the internet (SNTP), as seconds since 2000-01-01 00:00 UTC; false if none came.
bool hal_ntp_utc(int64_t &secs2000, uint32_t timeoutMs = 6000);

// Streaming reads from the SD card (the music player). Open as few as possible at once.
struct HalFile;
HalFile *hal_fopen(const char *path);          // read only; nullptr if missing
int hal_fread(HalFile *f, void *buf, int n);   // bytes read; 0 at the end
bool hal_fseek(HalFile *f, uint32_t pos);
uint32_t hal_fsize(HalFile *f);
void hal_fclose(HalFile *f);
// Writing to the SD card (the music sync). create makes the folders it's in; append carries on at the end.
struct HalWFile;
HalWFile *hal_fcreate(const char *path, bool append);
bool hal_fwrite(HalWFile *f, const void *buf, int n);
void hal_ls(const char *dir, int max);   // debugging: logs a folder's first max entries and how many there are
// A folder's entries (not . or ..), each passed to cb with its name (no folder), whether it's a folder,
// and its size. Returns how many; -1 if there's no such folder.
typedef void (*HalListFn)(const char *name, bool isDir, uint32_t size, void *user);
int hal_list(const char *dir, HalListFn cb, void *user);
void hal_fwclose(HalWFile *f);
bool hal_fremove(const char *path);                    // true if it's gone (or wasn't there)
bool hal_frename(const char *from, const char *to);    // replaces `to`

// Sound to the headphones (the PCM5102): 16-bit stereo, 44.1 kHz. Once begun, fill is called
// from the audio thread (its own task on the board) for up to n frames (left, right, left...);
// it returns how many it gave, and the rest is silence. It must not touch the SD card or the screen.
typedef int (*AudioFill)(int16_t *lr, int n);
void hal_audio_begin(AudioFill fill);   // safe to call again
void hal_audio_end();                   // off, to save the battery

void hal_log(const char *fmt, ...);
