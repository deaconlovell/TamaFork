// The board: Waveshare ESP32-S3-LCD-2 with our encoder, buttons and DS3231.
// Everything here was proven on the bring-up sketch (firmware/bringup).
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <FFat.h>
#include <Preferences.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <mbedtls/platform.h>
#include <time.h>
#include <ESP_I2S.h>
#include <stdarg.h>
#include <vector>
#include "esp_sleep.h"
#include "esp_heap_caps.h"
#include "freertos/idf_additions.h"
#include "driver/gpio.h"
#include "soc/gpio_reg.h"
#include "soc/usb_serial_jtag_struct.h"
#include "esp_system.h"
#include "hal.h"

// The screen's SPI clock. 80 MHz roughly halves the time to send a frame; 40 MHz is the safe fallback.
#ifndef LCD_SPI_HZ
#define LCD_SPI_HZ 80000000
#endif

// ---------------------------------------------------------------- pins
#define PIN_LCD_MOSI 38
#define PIN_LCD_SCLK 39
#define PIN_LCD_MISO 40
#define PIN_LCD_CS   45
#define PIN_LCD_DC   42
#define PIN_LCD_BL   1
#define PIN_SD_CS    41
#define PIN_I2C_SDA  48
#define PIN_I2C_SCL  47
#define PIN_BAT_ADC  5
#define PIN_ENC_A    4    // GPIO 16 pad damaged; moved here
#define PIN_ENC_B    2    // GPIO 17 stuck to GND; moved here
#define PIN_ENC_SW   18
#define PIN_BTN_A    14
#define PIN_BTN_B    21
#define PIN_I2S_BCK  13   // the PCM5102 (its SCK pin tied to GND; XSMT high)
#define PIN_I2S_LCK  11
#define PIN_I2S_DIN  12
#define DS3231_ADDR  0x68
#define ENC_STEPS_PER_CLICK 4

// ---------------------------------------------------------------- display
// Same bus setup as Waveshare's factory demo: the LCD and SD card share FSPI.
static Arduino_DataBus *bus = new Arduino_ESP32SPI(PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_MOSI, PIN_LCD_MISO, FSPI, true);
static Arduino_GFX *panel = new Arduino_ST7789(bus, GFX_NOT_DEFINED, 0, true, SCREEN_W, SCREEN_H);
static Arduino_Canvas *canvas = new Arduino_Canvas(SCREEN_W, SCREEN_H, panel);  // 150 KB, lands in PSRAM

Canvas &hal_canvas() { return *canvas; }
// Sending a whole frame takes ~40 ms (the library feeds the SPI 32 pixels at a time), so only
// the rows that changed since the last frame are sent: a copy of what's on the glass is kept
// in PSRAM to compare with. Bands closer than a few rows are sent together.
static uint16_t *shown = nullptr;
static bool shownValid = false;
void hal_present() {
  uint16_t *fb = canvas->getFramebuffer();
  const size_t ROW = SCREEN_W * 2;
  if (!shown) shown = (uint16_t *)ps_malloc((size_t)SCREEN_W * SCREEN_H * 2);
  if (!shown || !shownValid) {
    canvas->flush();
    if (shown) { memcpy(shown, fb, ROW * SCREEN_H); shownValid = true; }
    return;
  }
  int y = 0;
  while (y < SCREEN_H) {
    if (!memcmp(fb + y * SCREEN_W, shown + y * SCREEN_W, ROW)) { y++; continue; }
    int y0 = y, same = 0;
    for (y++; y < SCREEN_H && same < 6; y++) {   // carry on through short runs of unchanged rows
      if (memcmp(fb + y * SCREEN_W, shown + y * SCREEN_W, ROW)) same = 0;
      else same++;
    }
    int y1 = y - same;   // last changed row + 1
    panel->draw16bitRGBBitmap(0, y0, fb + y0 * SCREEN_W, SCREEN_W, y1 - y0);
    memcpy(shown + y0 * SCREEN_W, fb + y0 * SCREEN_W, ROW * (y1 - y0));
  }
}
// The panel itself sleeps too once the board does (its picture memory stays): it uses several mA even when dark.
static bool panelOff = false;
static uint32_t darkAt = 0;
void hal_backlight(uint8_t level) {
  if (level && panelOff) { panel->displayOn(); panelOff = false; }   // (120 ms to come back)
  if (!level) darkAt = millis();
  ledcWrite(PIN_LCD_BL, level * 1023 / 255);
}
uint32_t hal_millis() { return millis(); }
uint32_t hal_random(uint32_t n) { return n ? esp_random() % n : 0; }  // hardware random numbers

// ---------------------------------------------------------------- encoder
static volatile int32_t encRaw = 0;
static volatile uint8_t encPrev = 0;
static int32_t encUsed = 0;
static const int8_t QDEC[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
#define ENC_PINS() ((uint8_t)((((REG_READ(GPIO_IN_REG) >> PIN_ENC_A) & 1) << 1) | ((REG_READ(GPIO_IN_REG) >> PIN_ENC_B) & 1)))

static void IRAM_ATTR encISR() {
  uint8_t s = ENC_PINS();
  encRaw += QDEC[(encPrev << 2) | s];
  encPrev = s;
}
static void encAttach() {
  encPrev = ENC_PINS();
  attachInterrupt(PIN_ENC_A, encISR, CHANGE);
  attachInterrupt(PIN_ENC_B, encISR, CHANGE);
}

int hal_enc_take() {
  int32_t d = encRaw - encUsed;
  int n = d / ENC_STEPS_PER_CLICK;  // rounds toward zero, keeps the remainder
  encUsed += n * ENC_STEPS_PER_CLICK;
  return -n;   // as this knob is wired, clockwise counts down (Ber: it all moved the wrong way)
}

uint8_t hal_buttons() {
  uint8_t b = 0;
  if (digitalRead(PIN_ENC_SW) == LOW) b |= BTN_PUSH;
  if (digitalRead(PIN_BTN_A) == LOW) b |= BTN_A;
  if (digitalRead(PIN_BTN_B) == LOW) b |= BTN_B;
  return b;
}

// ---------------------------------------------------------------- DS3231
static uint8_t bcd2dec(uint8_t b) { return (b >> 4) * 10 + (b & 15); }
static uint8_t dec2bcd(uint8_t d) { return ((d / 10) << 4) | (d % 10); }
static bool rtcRegs(uint8_t reg, uint8_t *buf, size_t n) {
  Wire.beginTransmission(DS3231_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint16_t)DS3231_ADDR, n) != n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

bool hal_rtc_read(DateTime &t) {
  uint8_t r[7];
  if (!rtcRegs(0x00, r, 7)) return false;
  t.s = bcd2dec(r[0] & 0x7F);
  t.mi = bcd2dec(r[1] & 0x7F);
  if (r[2] & 0x40) t.h = bcd2dec(r[2] & 0x1F) % 12 + ((r[2] & 0x20) ? 12 : 0);  // 12-hour mode
  else t.h = bcd2dec(r[2] & 0x3F);
  t.d = bcd2dec(r[4] & 0x3F);
  t.mo = bcd2dec(r[5] & 0x1F);
  t.y = 2000 + bcd2dec(r[6]);
  uint8_t st;  // "oscillator stopped" = the time can't be trusted (coin cell was flat)
  if (rtcRegs(0x0F, &st, 1) && (st & 0x80)) return false;
  return true;
}

bool hal_rtc_write(const DateTime &t) {
  Wire.beginTransmission(DS3231_ADDR);
  Wire.write(0x00);
  Wire.write(dec2bcd(t.s)); Wire.write(dec2bcd(t.mi)); Wire.write(dec2bcd(t.h));
  Wire.write(dayOfWeek(t.y, t.mo, t.d) + 1);
  Wire.write(dec2bcd(t.d)); Wire.write(dec2bcd(t.mo)); Wire.write(dec2bcd(t.y - 2000));
  if (Wire.endTransmission() != 0) return false;
  uint8_t st;
  if (rtcRegs(0x0F, &st, 1)) {  // clear "oscillator stopped": the time is good now
    Wire.beginTransmission(DS3231_ADDR);
    Wire.write(0x0F); Wire.write(st & ~0x80);
    Wire.endTransmission();
  }
  return true;
}

// ---------------------------------------------------------------- battery
int hal_battery_mv() {
  uint32_t mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_BAT_ADC);
  return (int)(mv / 8 * 3);  // the board divides the battery voltage by 3 before the ADC
}

// No PMU and no charge-status pin: USB being plugged in to a computer stands in for
// "charging" (spec 2.4, TBD: a wall charger without data is not seen).
bool hal_charging() { return Serial.isPlugged(); }

int hal_battery_pct() {
  // A typical LiPo under light load: millivolts -> percent, straight lines in between.
  static const int16_t mv[] = {3300, 3500, 3600, 3700, 3750, 3800, 3900, 4000, 4100, 4180};
  static const int8_t pc[] = {0, 5, 10, 25, 35, 45, 60, 75, 90, 100};
  int v = hal_battery_mv();
  if (v < 2500) return -1;  // nothing there
  if (v <= mv[0]) return 0;
  for (int i = 1; i < 10; i++)
    if (v <= mv[i]) return pc[i - 1] + (pc[i] - pc[i - 1]) * (v - mv[i - 1]) / (mv[i] - mv[i - 1]);
  return 100;
}

// ---------------------------------------------------------------- saved records
static Preferences prefs;
size_t hal_load(const char *key, void *buf, size_t len) {
  if (prefs.getBytesLength(key) != len) return 0;
  return prefs.getBytes(key, buf, len);
}
void hal_save(const char *key, const void *buf, size_t len) { if (!hal_practice) prefs.putBytes(key, buf, len); }

// ---------------------------------------------------------------- SD card
// On the same SPI bus as the LCD. Everything runs on one thread, so the canvas
// flush and file reads simply take turns.
static bool sdOk = false;
bool hal_sd_ok() { return sdOk; }
bool hal_sd_space(uint32_t &usedMB, uint32_t &totalMB) {
  if (!sdOk) return false;
  usedMB = (uint32_t)(SD.usedBytes() >> 20);
  totalMB = (uint32_t)(SD.totalBytes() >> 20);
  return true;
}
void *hal_big_alloc(size_t n) { return ps_malloc(n); }

static bool ffatOk = false;
size_t hal_data_read(const char *path, void *buf, size_t len) {
  if (!ffatOk) return 0;
  // a power cut between the remove and the rename below leaves only the new copy,
  // which is complete: finish the swap. (A .new beside the real file is a half-written
  // one from a cut during the write: ignore it, the next save replaces it.)
  String tmp = String(path) + ".new";
  if (!FFat.exists(path) && FFat.exists(tmp)) {
    FFat.rename(tmp, path);
    hal_log("[ffat] recovered %s\n", path);
  }
  File f = FFat.open(path, FILE_READ);
  if (!f) return 0;
  size_t n = f.read((uint8_t *)buf, len);
  f.close();
  return n;
}
void hal_saved_reset(const char *const *keep, int n) {
  std::vector<std::vector<uint8_t>> kept(n);
  for (int i = 0; i < n; i++) {
    size_t len = prefs.getBytesLength(keep[i]);
    if (len) { kept[i].resize(len); prefs.getBytes(keep[i], kept[i].data(), len); }
  }
  prefs.clear();
  for (int i = 0; i < n; i++)
    if (!kept[i].empty()) prefs.putBytes(keep[i], kept[i].data(), kept[i].size());
}
// every file and folder under dir, except the folder `keep` (the names first, then the removing, so the listing isn't disturbed)
static void ffatWipe(const char *dir, const char *keep) {
  std::vector<String> files, dirs;
  File d = FFat.open(dir);
  if (!d || !d.isDirectory()) return;
  for (File f = d.openNextFile(); f; f = d.openNextFile()) {
    String p = f.path();
    (f.isDirectory() ? dirs : files).push_back(p);
    f.close();
  }
  d.close();
  for (auto &p : files) FFat.remove(p);
  for (auto &p : dirs)
    if (p != keep) { ffatWipe(p.c_str(), keep); FFat.rmdir(p); }
}
void hal_data_wipe(const char *keepDir) {
  if (!ffatOk) return;
  ffatWipe("/", keepDir);
  FFat.mkdir("/checkin");
  FFat.mkdir("/bestiary");
}
void hal_restart() { Serial.flush(); delay(300); ESP.restart(); }

bool hal_data_write(const char *path, const void *buf, size_t len) {
  if (hal_practice) return true;
  if (!ffatOk) return false;
  // write beside it, then swap, so a power cut never leaves half a file
  String tmp = String(path) + ".new";
  File f = FFat.open(tmp, FILE_WRITE);
  if (!f) return false;
  bool ok = f.write((const uint8_t *)buf, len) == len;
  f.close();
  if (!ok) return false;
  FFat.remove(path);
  return FFat.rename(tmp, path);
}

bool hal_file_exists(const char *path) { return sdOk && SD.exists(path); }

// Writing (the music sync): the app's thread only, like the reads.
struct HalWFile { File f; };
HalWFile *hal_fcreate(const char *path, bool append) {
  if (!sdOk) return nullptr;
  String p(path);
  for (int k = p.indexOf('/', 1); k > 0; k = p.indexOf('/', k + 1)) {   // its folders
    String d = p.substring(0, k);
    if (!SD.exists(d)) SD.mkdir(d);
  }
  File f = SD.open(path, append ? FILE_APPEND : FILE_WRITE);
  if (!f) return nullptr;
  return new HalWFile{f};
}
bool hal_fwrite(HalWFile *f, const void *buf, int n) { return f && f->f.write((const uint8_t *)buf, n) == (size_t)n; }
void hal_fwclose(HalWFile *f) { if (f) { f->f.close(); delete f; } }
void hal_ls(const char *dir, int max) {
  File d = sdOk ? SD.open(dir) : File();
  if (!d || !d.isDirectory()) { hal_log("[ls] no folder %s\n", dir); return; }
  int n = 0, dirs = 0;
  uint64_t bytes = 0;
  for (File f = d.openNextFile(); f; f = d.openNextFile()) {
    if (n < max) hal_log("[ls] %s%s %u\n", f.name(), f.isDirectory() ? "/" : "", (unsigned)f.size());
    if (f.isDirectory()) dirs++; else bytes += f.size();
    n++;
    f.close();
  }
  hal_log("[ls] %s: %d entries (%d folders), %u MB in files; card %u of %u MB used\n", dir, n, dirs, (unsigned)(bytes >> 20),
          (unsigned)(SD.usedBytes() >> 20), (unsigned)(SD.totalBytes() >> 20));
}
int hal_list(const char *dir, HalListFn cb, void *user) {
  File d = sdOk ? SD.open(dir) : File();
  if (!d || !d.isDirectory()) return -1;
  int n = 0;
  for (File f = d.openNextFile(); f; f = d.openNextFile()) {
    const char *nm = f.name();
    const char *slash = strrchr(nm, '/');
    if (slash) nm = slash + 1;
    if (cb) cb(nm, f.isDirectory(), (uint32_t)f.size(), user);
    n++;
    f.close();
  }
  return n;
}
bool hal_fremove(const char *path) { return !sdOk ? false : !SD.exists(path) || SD.remove(path); }
bool hal_frename(const char *from, const char *to) {
  if (!sdOk) return false;
  if (SD.exists(to)) SD.remove(to);
  return SD.rename(from, to);
}

// Streaming reads (the music). Only the app's own thread calls these, so the LCD and the card still take turns.
struct HalFile { File f; };
HalFile *hal_fopen(const char *path) {
  if (!sdOk) return nullptr;
  File f = SD.open(path, FILE_READ);
  if (!f || f.isDirectory()) return nullptr;
  HalFile *h = new HalFile;
  h->f = f;
  return h;
}
int hal_fread(HalFile *h, void *buf, int n) { return h ? (int)h->f.read((uint8_t *)buf, n) : 0; }
bool hal_fseek(HalFile *h, uint32_t pos) { return h && h->f.seek(pos); }
uint32_t hal_fsize(HalFile *h) { return h ? (uint32_t)h->f.size() : 0; }
void hal_fclose(HalFile *h) {
  if (!h) return;
  h->f.close();
  delete h;
}

// ---------------------------------------------------------------- sound
// Its own task on core 0 (the app runs on core 1): it asks the app for samples and writes them
// to the I2S DAC, whose write waits while the DMA buffers are full, which sets the pace. The
// task never touches the SD card: the app reads ahead into PSRAM from its own thread.
static I2SClass i2s;
static AudioFill audioFill = nullptr;
static volatile bool audioWanted = false;
static TaskHandle_t audioTask = nullptr;
static void audioLoop(void *) {
  static int16_t buf[576 * 2];
  bool up = false;
  for (;;) {
    if (!audioWanted) {
      if (up) { i2s.end(); up = false; Serial.println("[audio] off"); }
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    if (!up) {
      i2s.setPins(PIN_I2S_BCK, PIN_I2S_LCK, PIN_I2S_DIN);
      up = i2s.begin(I2S_MODE_STD, 44100, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
      Serial.printf("[audio] on%s\n", up ? "" : ": I2S FAILED");
      if (!up) { audioWanted = false; continue; }
    }
    AudioFill f = audioFill;
    int n = f ? f(buf, 576) : 0;
    if (n < 576) memset(buf + n * 2, 0, (576 - n) * 4);
    i2s.write((uint8_t *)buf, sizeof buf);
  }
}
void hal_audio_begin(AudioFill fill) {
  audioFill = fill;
  audioWanted = true;
  // minimp3 keeps about 16 KB of scratch on the stack. The stack goes in PSRAM: internal RAM is short and
  // Wi-Fi needs it (decision 121). Internal RAM only if PSRAM can't have it; no sound rather than a crash.
  if (!audioTask) {
    if (xTaskCreatePinnedToCoreWithCaps(audioLoop, "audio", 32768, nullptr, 3, &audioTask, 0,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) audioTask = nullptr;
    if (!audioTask && xTaskCreatePinnedToCore(audioLoop, "audio", 32768, nullptr, 3, &audioTask, 0) != pdPASS) audioTask = nullptr;
    if (!audioTask) {
      Serial.printf("[audio] no room for the sound task (internal RAM: %u free, %u in one piece)\n",
                    (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
      audioWanted = false;
      return;
    }
  }
  xTaskNotifyGive(audioTask);
}
void hal_audio_end() { audioWanted = false; }
void hal_file_free(uint8_t *p) { free(p); }

uint8_t *hal_file_load(const char *path, size_t *size, size_t maxSize) {
  if (!sdOk) return nullptr;
  File f = SD.open(path, FILE_READ);
  if (!f) return nullptr;
  size_t n = f.size();
  uint8_t *buf = (n && n <= maxSize) ? (uint8_t *)ps_malloc(n) : nullptr;
  if (buf && f.read(buf, n) != n) { free(buf); buf = nullptr; }
  f.close();
  if (buf && size) *size = n;
  return buf;
}

// USB upload, so the card can be filled without taking it out (tools/sd/sd_upload.py):
//   PUT /animals/<name> <bytes>\n   -> OK, then 4096-byte blocks each answered "#", then DONE
//   LS [/folder]\n                 -> "<name> <bytes>" per file in /animals (or the folder), then DONE
bool sdSerialCommand(const String &line) {
  if (line.startsWith("PUT ")) {
    int sp = line.lastIndexOf(' ');
    String path = line.substring(4, sp);
    uint32_t size = line.substring(sp + 1).toInt();
    if (!sdOk || size == 0 || size > 32UL * 1024 * 1024 || !(path.startsWith("/animals/") || path.startsWith("/music/") || path.startsWith("/bgm/") || path.startsWith("/books/") || path.startsWith("/fonts/")) ||
        path.indexOf("..") >= 0) {
      Serial.println("ERR");
      return true;
    }
    for (int k = path.indexOf('/', 1); k > 0; k = path.indexOf('/', k + 1)) {   // its folders
      String d = path.substring(0, k);
      if (!SD.exists(d)) SD.mkdir(d);
    }
    SD.remove(path);  // a retry replaces a half-sent file
    File f = SD.open(path, FILE_WRITE);
    if (!f) { Serial.println("ERR"); return true; }
    Serial.println("OK");
    static uint8_t buf[4096];
    uint32_t left = size;
    Serial.setTimeout(5000);
    while (left) {
      size_t want = left > sizeof buf ? sizeof buf : left;
      size_t n = Serial.readBytes(buf, want);
      if (n == 0 || f.write(buf, n) != n) break;
      left -= n;
      if (n == want) Serial.println("#");
    }
    f.close();
    if (left) SD.remove(path);  // never leave a cut file behind
    Serial.setTimeout(1000);
    Serial.println(left ? "ERR" : "DONE");
    return true;
  }
  if (line == "LS" || line.startsWith("LS /")) {
    File dir = SD.open(line == "LS" ? String("/animals") : line.substring(3));
    if (dir) {
      for (File e = dir.openNextFile(); e; e = dir.openNextFile()) {
        Serial.printf("%s %u\n", e.name(), (unsigned)e.size());
        e.close();
      }
      dir.close();
    }
    Serial.println("DONE");
    return true;
  }
  return false;
}

// ---------------------------------------------------------------- sleep
// The chip's USB doesn't pick up again after a real sleep: let go of the line for a moment, as if unplugged,
// so the computer finds it afresh.
static void usbAgain() {
  USB_SERIAL_JTAG.conf0.dp_pullup = 0;
  USB_SERIAL_JTAG.conf0.pad_pull_override = 1;
  delay(20);
  Serial.begin(115200);   // (puts the line's pull-up back)
}

static bool lightSleep(uint32_t seconds) {
  // The screen is dark already. Wake on any button, any turn of the knob, or after a while.
  const gpio_num_t buttons[] = {(gpio_num_t)PIN_BTN_A, (gpio_num_t)PIN_BTN_B, (gpio_num_t)PIN_ENC_SW};
  const gpio_num_t knob[] = {(gpio_num_t)PIN_ENC_A, (gpio_num_t)PIN_ENC_B};
  detachInterrupt(PIN_ENC_A);
  detachInterrupt(PIN_ENC_B);
  for (gpio_num_t p : buttons) {
    gpio_sleep_sel_dis(p);  // keep the normal pull-up while asleep
    gpio_wakeup_enable(p, GPIO_INTR_LOW_LEVEL);
  }
  for (gpio_num_t p : knob) {  // the knob may rest on either level: wake when it changes
    gpio_sleep_sel_dis(p);
    gpio_wakeup_enable(p, gpio_get_level(p) ? GPIO_INTR_LOW_LEVEL : GPIO_INTR_HIGH_LEVEL);
  }
  esp_sleep_enable_gpio_wakeup();
  esp_sleep_enable_timer_wakeup(seconds * 1000000ULL);
  // these keep their level: the backlight dark, the screen and the card off the bus
  for (int p : {PIN_LCD_BL, PIN_LCD_CS, PIN_SD_CS}) gpio_sleep_sel_dis((gpio_num_t)p);
  if (!panelOff) { panel->displayOff(); panelOff = true; }
  Serial.flush();

  esp_light_sleep_start();  // ---- stops here until something happens ----

  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  for (gpio_num_t p : buttons) gpio_wakeup_disable(p);
  for (gpio_num_t p : knob) gpio_wakeup_disable(p);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  encAttach();
  if (cause == ESP_SLEEP_WAKEUP_GPIO) usbAgain();
  return cause == ESP_SLEEP_WAKEUP_GPIO;
}

bool hal_idle_sleep() {
  // Plugged into a computer: stay awake (screen still off) so USB keeps working
  // and the board can be flashed without waking it first.
  if (Serial.isPlugged()) { delay(20); return false; }
  if (audioWanted && millis() - darkAt < 6000) { delay(5); return false; }   // let the sound fade and switch off
  bool input = lightSleep(60);
  // Plugged in while asleep? USB can't tell by itself, so on the minute's wake-up ask the computer to look again,
  // and stay awake if one answers. Half a second each time costs battery: only when the voltage has jumped (it's
  // being charged), or every fifth minute.
  static int lastMv = 0, quiet = 0;
  int mv = hal_battery_mv();
  bool jumped = lastMv && mv > lastMv + 25;
  lastMv = mv;
  if (!input && (jumped || ++quiet >= 5)) {
    quiet = 0;
    usbAgain();
    for (int i = 0; i < 50 && !Serial.isPlugged() && !hal_buttons(); i++) delay(10);
    if (Serial.isPlugged()) Serial.println("[sleep] a computer is there: only the screen stays off");
  }
  return input;
}

// The serial command `nap N`: really sleep, though plugged in, and say how it went. (USB drops out meanwhile.)
void hw_nap(uint32_t seconds) {
  uint32_t t0 = millis();
  DateTime a = {}, b = {};
  hal_rtc_read(a);
  bool input = lightSleep(seconds);
  hal_rtc_read(b);
  uint32_t slept = millis() - t0;
  char t[180] = {};
  snprintf(t, sizeof t, "slept %u ms, %u s by the clock chip, woken by %s; internal RAM %u free, card %s", (unsigned)slept,
           (unsigned)(dtSecs(b) - dtSecs(a)), input ? "a control" : "the timer",
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), SD.exists("/animals") ? "ok" : "NOT READABLE");
  prefs.putBytes("nap", t, sizeof t);   // kept, in case USB doesn't come back: `nap` says it again
  if (!input) usbAgain();
  delay(4000);   // (the computer takes a moment to find it)
  Serial.printf("[nap] %s\n", t);
}
void hw_nap_last() {
  char t[180] = {};
  if (prefs.getBytesLength("nap") == sizeof t) prefs.getBytes("nap", t, sizeof t);
  Serial.printf("[nap] last: %s\n", t[0] ? t : "none");
}

// ---------------------------------------------------------------- Wi-Fi (spec 20.1: on only while syncing)
static bool wifiUp = false;
static void radioOn() {
  if (wifiUp) return;
  WiFi.persistent(false);   // our own copy of the password lives in NVS; don't keep another
  WiFi.mode(WIFI_STA);
  wifiUp = true;
}
int hal_wifi_scan(WifiAp *out, int max) {
  radioOn();
  WiFi.disconnect();
  int n = WiFi.scanNetworks();
  int k = 0;
  for (int i = 0; i < n && k < max; i++) {   // the ESP returns them strongest first
    String ss = WiFi.SSID(i);
    if (!ss.length()) continue;   // hidden networks
    bool dup = false;
    for (int j = 0; j < k; j++) if (ss == out[j].ssid) dup = true;   // one row per name (mesh routers)
    if (dup) continue;
    strncpy(out[k].ssid, ss.c_str(), 32);
    out[k].ssid[32] = 0;
    out[k].rssi = (int8_t)WiFi.RSSI(i);
    out[k].open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    k++;
  }
  WiFi.scanDelete();
  return k;
}
bool hal_wifi_connect(const char *ssid, const char *pass, uint32_t timeoutMs) {
  radioOn();
  WiFi.begin(ssid, pass);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs) delay(50);
  bool ok = WiFi.status() == WL_CONNECTED;
  hal_log("[wifi] %s %s\n", ok ? "connected to" : "could not join", ssid);
  return ok;
}
void hal_wifi_off() {
  if (!wifiUp) return;
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiUp = false;
}
// Secure connections want two 16 KB buffers. Arduino's build takes them from the internal RAM, which is
// too full for that, so the weather's connection failed; give them PSRAM.
static void *tlsCalloc(size_t n, size_t size) {
  void *p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}
int hal_http_get(const char *url, char *buf, size_t cap, uint32_t timeoutMs) {
  if (!cap) return -1;
  buf[0] = 0;
  if (WiFi.status() != WL_CONNECTED) return -1;
  WiFiClientSecure tls;
  WiFiClient plain;
  bool https = !strncmp(url, "https:", 6);
  static bool tlsMem = false;
  if (https && !tlsMem) { mbedtls_platform_set_calloc_free(tlsCalloc, heap_caps_free); tlsMem = true; }
  if (https) tls.setInsecure();   // the weather is public: no certificate store on the device
  HTTPClient http;
  http.setTimeout(timeoutMs);
  http.useHTTP10(true);   // the answer in one piece: HTTP 1.1 may send it in chunks, with their sizes in between
  http.setConnectTimeout(timeoutMs);
  if (!(https ? http.begin(tls, url) : http.begin(plain, url))) return -1;
  int code = http.GET();
  int n = -1;
  if (code == 200) {
    WiFiClient *st = http.getStreamPtr();
    size_t got = 0;
    int left = http.getSize();   // -1: not told (chunked)
    uint32_t t0 = millis();
    while (http.connected() && got < cap - 1 && (left < 0 || got < (size_t)left) && millis() - t0 < timeoutMs) {
      int a = st->available();
      if (a <= 0) { delay(5); continue; }
      int r = st->readBytes(buf + got, a < (int)(cap - 1 - got) ? a : (int)(cap - 1 - got));
      if (r > 0) got += r;
    }
    buf[got] = 0;
    n = (int)got;
  }
  if (https && code < 0) {
    char why[96] = "";
    int e = tls.lastError(why, sizeof why);
    hal_log("[http] secure connection: %d %s; internal RAM %u free, largest %u\n", e, why,
            (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
  }
  http.end();
  hal_log("[http] %d, %d bytes: %.60s\n", code, n, url);
  return n;
}
static HTTPClient *dl = nullptr;
static WiFiClient *dlNet = nullptr;
bool hal_http_open(const char *url, uint32_t from, int &status, int32_t &length, uint32_t timeoutMs) {
  hal_http_close();
  status = 0;
  length = -1;
  if (WiFi.status() != WL_CONNECTED) return false;
  dlNet = new WiFiClient();   // the music server is on the home network: plain http
  dl = new HTTPClient();
  dl->setTimeout(timeoutMs);
  dl->setConnectTimeout(timeoutMs);
  if (!dl->begin(*dlNet, url)) { hal_http_close(); return false; }
  if (from) { char r[32]; snprintf(r, sizeof r, "bytes=%u-", (unsigned)from); dl->addHeader("Range", r); }
  status = dl->GET();
  if (status <= 0) { hal_http_close(); return false; }
  length = dl->getSize();
  return true;
}
int hal_http_read(void *buf, int n, uint32_t timeoutMs) {
  if (!dl) return -1;
  WiFiClient *st = dl->getStreamPtr();
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    int a = st->available();
    if (a > 0) return st->read((uint8_t *)buf, a < n ? a : n);
    if (!st->connected()) return 0;   // all of it came
    delay(2);
  }
  return -1;
}
void hal_http_close() {
  if (dl) { dl->end(); delete dl; dl = nullptr; }
  if (dlNet) { delete dlNet; dlNet = nullptr; }
}
int hal_http_post(const char *url, const char *json, const char *token, char *buf, size_t cap, uint32_t timeoutMs) {
  if (!cap) return -1;
  buf[0] = 0;
  if (WiFi.status() != WL_CONNECTED) return -1;
  WiFiClient plain;   // the library is on the home network: plain http
  HTTPClient http;
  http.setTimeout(timeoutMs);
  http.setConnectTimeout(timeoutMs);
  if (!http.begin(plain, url)) return -1;
  http.addHeader("Content-Type", "application/json");
  if (token && *token) http.addHeader("X-Tama-Token", token);
  int code = http.POST((uint8_t *)json, strlen(json));
  if (code <= 0) { http.end(); return -1; }
  WiFiClient *st = http.getStreamPtr();
  size_t got = 0;
  int left = http.getSize();
  uint32_t t0 = millis();
  while (got < cap - 1 && (left < 0 || got < (size_t)left) && millis() - t0 < timeoutMs) {
    int a = st->available();
    if (a <= 0) { if (!http.connected()) break; delay(5); continue; }
    int r = st->readBytes(buf + got, a < (int)(cap - 1 - got) ? a : (int)(cap - 1 - got));
    if (r <= 0) break;
    got += r;
  }
  buf[got] = 0;
  http.end();
  return code;
}
bool hal_ntp_utc(int64_t &secs, uint32_t timeoutMs) {
  if (WiFi.status() != WL_CONNECTED) return false;
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  uint32_t t0 = millis();
  time_t now = 0;
  while (millis() - t0 < timeoutMs) {
    time(&now);
    if (now > 1700000000) break;   // set (after late 2023)
    delay(100);
  }
  if (now <= 1700000000) return false;
  secs = (int64_t)now - 946684800LL;   // 1970 -> 2000
  return true;
}

// ---------------------------------------------------------------- log + start-up
void hal_log(const char *fmt, ...) {
  char buf[192];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  Serial.print(buf);
}

void hal_begin() {
  Serial.setRxBufferSize(16384);  // room for whole upload blocks (before begin)
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 1500) delay(10);
  Serial.println("\n=== ApPal ===");
  Serial.printf("[start] reason %d (1 power on, 3 restart, 4 crash, 5-7 watchdog, 9 power dipped, 11 USB)\n", (int)esp_reset_reason());

  for (int p : {PIN_ENC_A, PIN_ENC_B, PIN_ENC_SW, PIN_BTN_A, PIN_BTN_B}) pinMode(p, INPUT_PULLUP);
  encAttach();

  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);  // keep the SD card off the shared bus
  ledcAttach(PIN_LCD_BL, 5000, 10);
  ledcWrite(PIN_LCD_BL, 0);       // dark until the first frame is drawn
  if (!canvas->begin(LCD_SPI_HZ)) Serial.println("[lcd] canvas begin FAILED (out of memory?)");

  SPI.begin(PIN_LCD_SCLK, PIN_LCD_MISO, PIN_LCD_MOSI, -1);  // the SD card's side of the shared bus
  sdOk = SD.begin(PIN_SD_CS, SPI, 20000000);
  Serial.printf("[sd] %s\n", sdOk ? "card mounted" : "no card (or not FAT32)");
  ffatOk = FFat.begin(true);  // the flash partition: formatted the very first time (takes a few seconds)
  if (ffatOk && !FFat.exists("/checkin")) FFat.mkdir("/checkin");
  if (ffatOk && !FFat.exists("/bestiary")) FFat.mkdir("/bestiary");
  Serial.printf("[ffat] %s, %u KB free\n", ffatOk ? "mounted" : "FAILED", ffatOk ? (unsigned)(FFat.freeBytes() / 1024) : 0u);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  analogSetPinAttenuation(PIN_BAT_ADC, ADC_11db);
  prefs.begin("tama", false);
}
