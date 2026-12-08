/*
  Ber's ESP32 Tama — step 1: hardware bring-up
  ---------------------------------------------
  Board : Waveshare ESP32-S3-LCD-2 (ST7789T3 240x320, portrait, non-touch)
  FQBN  : esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,CDCOnBoot=cdc,PartitionScheme=app3M_fat9M_16MB
  Libs  : GFX Library for Arduino, SensorLib (ESP_I2S, SD, Wire come with the core)

  A menu you scroll with the encoder, plus one test page per part.
    Turn  = move / adjust        Click = open / act
    A     = back                 B     = page shortcut (where a page has one)
  On the Buttons page A is being tested, so there you HOLD A for 1 second to go back.

  Serial monitor (115200): every press, turn and test result is logged.
  Type "help" there for commands (set the clock, open a page, fake a button press...).
*/
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <SPI.h>
#include <SD.h>
#include <Wire.h>
#include <ESP_I2S.h>
#include <ImuDrv.hpp>  // SensorLib 0.5 driver (the old SensorQMI8658.hpp crashed on begin)
#include <stdarg.h>
#include "esp_sleep.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "soc/gpio_reg.h"
#include "soc/gpio_periph.h"  // GPIO_PIN_MUX_REG, for audiowatch
#include "soc/io_mux_reg.h"
#include "types.h"

// ---------------------------------------------------------------- pins
#define LCD_MOSI 38
#define LCD_SCLK 39
#define LCD_MISO 40
#define LCD_CS   45
#define LCD_DC   42
#define LCD_BL   1
#define SD_CS    41
#define I2C_SDA  48
#define I2C_SCL  47
#define BAT_ADC  5
#define ENC_A    4    // moved from 16 (pad suspected damaged)
#define ENC_B    2    // moved from 17 (stuck at GND)
#define ENC_SW   18
#define BTN_A    14
#define BTN_B    21
#define I2S_BCK  13
#define I2S_LCK  11
#define I2S_DIN  12
#define DS3231_ADDR 0x68

// Raw quadrature steps per encoder click. Most EC11s give 4, some give 2.
// The Encoder page shows how much "Raw steps" changes for one click: put that number here.
#define ENC_STEPS_PER_DETENT 4
#define ENC_REVERSE 0  // set to 1 if turning right moves the menu up

// ---------------------------------------------------------------- colours (RGB565)
static const uint16_t C_BLACK = 0x0000, C_WHITE = 0xFFFF, C_RED = 0xF800, C_GREEN = 0x07E0,
                      C_BLUE = 0x001F, C_YELLOW = 0xFFE0, C_CYAN = 0x07FF, C_MAGENTA = 0xF81F,
                      C_GREY = 0x8410, C_DARK = 0x2124, C_NAVY = 0x0010, C_ORANGE = 0xFD20;

// The LCD and the SD card share one SPI bus. This is the same setup as Waveshare's own
// factory demo for this board: the LCD on Arduino_ESP32SPI (FSPI host, shared = true),
// then SPI.begin() on the same pins in setup(), then SD.begin(SD_CS, SPI).
Arduino_DataBus *bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCLK, LCD_MOSI, LCD_MISO, FSPI, true);
Arduino_GFX *gfx = new Arduino_ST7789(bus, GFX_NOT_DEFINED /*RST*/, 0 /*rotation*/, true /*IPS*/, 240, 320);

static int backlight = 200;  // 0..255
static void setBacklight(int v) {
  backlight = constrain(v, 0, 255);
  ledcWrite(LCD_BL, backlight * 1023 / 255);  // 5 kHz, 10-bit PWM (Waveshare's settings)
}

// ---------------------------------------------------------------- events
static Ev evq[16];
static uint8_t evHead = 0, evTail = 0;
static void pushEv(Ev e) {
  uint8_t n = (evHead + 1) & 15;
  if (n != evTail) { evq[evHead] = e; evHead = n; }
}
static Ev popEv() {
  if (evTail == evHead) return EV_NONE;
  Ev e = evq[evTail];
  evTail = (evTail + 1) & 15;
  return e;
}

// ---------------------------------------------------------------- encoder (interrupts)
static volatile int32_t encRaw = 0;
static volatile uint8_t encPrev = 0;
static int32_t encUsed = 0;
static const int8_t QDEC[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
#define ENC_PINS() ((uint8_t)((((REG_READ(GPIO_IN_REG) >> ENC_A) & 1) << 1) | ((REG_READ(GPIO_IN_REG) >> ENC_B) & 1)))

void IRAM_ATTR encISR() {
  uint8_t s = ENC_PINS();
  encRaw += QDEC[(encPrev << 2) | s];
  encPrev = s;
}

static void pollEncoder() {
  int32_t d = encRaw - encUsed;
  while (d >= ENC_STEPS_PER_DETENT) {
    encUsed += ENC_STEPS_PER_DETENT; d -= ENC_STEPS_PER_DETENT;
    pushEv(ENC_REVERSE ? EV_CCW : EV_CW);
    Serial.printf("[enc] %s  raw=%ld\n", ENC_REVERSE ? "left" : "right", (long)encRaw);
  }
  while (d <= -ENC_STEPS_PER_DETENT) {
    encUsed -= ENC_STEPS_PER_DETENT; d += ENC_STEPS_PER_DETENT;
    pushEv(ENC_REVERSE ? EV_CW : EV_CCW);
    Serial.printf("[enc] %s  raw=%ld\n", ENC_REVERSE ? "right" : "left", (long)encRaw);
  }
}

// ---------------------------------------------------------------- buttons (polled, debounced)
struct Btn {
  uint8_t pin; const char *name; Ev ev;
  bool raw, down; uint32_t tChange, tDown; bool longSent; uint32_t count;
};
static Btn btns[3] = {{ENC_SW, "Push", EV_CLICK}, {BTN_A, "A", EV_A}, {BTN_B, "B", EV_B}};

static void pollButtons() {
  uint32_t now = millis();
  for (auto &b : btns) {
    bool raw = digitalRead(b.pin) == LOW;  // buttons pull to GND when pressed
    if (raw != b.raw) { b.raw = raw; b.tChange = now; }
    if (now - b.tChange >= 20 && b.down != b.raw) {
      b.down = b.raw;
      if (b.down) {
        b.tDown = now; b.longSent = false; b.count++;
        pushEv(b.ev);
        Serial.printf("[btn] %s pressed (#%lu)\n", b.name, (unsigned long)b.count);
      } else {
        Serial.printf("[btn] %s released after %lu ms\n", b.name, (unsigned long)(now - b.tDown));
      }
    }
    if (b.down && !b.longSent && b.pin == BTN_A && now - b.tDown >= 1000) {
      b.longSent = true;
      pushEv(EV_A_LONG);
      Serial.println("[btn] A held 1 s");
    }
  }
}

// After sleep: wait for every button to be let go, then forget the press.
static void swallowButtons() {
  uint32_t t0 = millis();
  while (millis() - t0 < 3000 &&
         (digitalRead(BTN_A) == LOW || digitalRead(BTN_B) == LOW || digitalRead(ENC_SW) == LOW)) delay(5);
  for (auto &b : btns) { b.raw = b.down = false; b.tChange = millis(); }
  evHead = evTail = 0;
}

// ---------------------------------------------------------------- drawing helpers
static void header(const char *title) {
  gfx->fillRect(0, 0, 240, 30, C_NAVY);
  gfx->setTextSize(2); gfx->setTextColor(C_WHITE, C_NAVY);
  gfx->setCursor(6, 8); gfx->print(title);
}
static void footer(const char *l1, const char *l2 = "") {
  gfx->fillRect(0, 298, 240, 22, C_DARK);
  gfx->setTextSize(1); gfx->setTextColor(C_WHITE, C_DARK);
  gfx->setCursor(4, 300); gfx->print(l1);
  gfx->setCursor(4, 310); gfx->print(l2);
}
static void clearBody() { gfx->fillRect(0, 30, 240, 268, C_BLACK); }

// One text row (20 characters at size 2), padded so old text is overwritten.
static void row(int r, uint16_t fg, const char *fmt, ...) {
  char s[64];
  va_list ap; va_start(ap, fmt); vsnprintf(s, sizeof s, fmt, ap); va_end(ap);
  int n = strlen(s);
  while (n < 20) s[n++] = ' ';
  s[20] = 0;
  gfx->setTextSize(2); gfx->setTextColor(fg, C_BLACK);
  gfx->setCursor(0, 36 + r * 20); gfx->print(s);
}

// ---------------------------------------------------------------- I2C scan
static void i2cScan() {
  Serial.print("[i2c] devices:");
  int n = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.printf(" 0x%02X", a); n++;
      if (a == 0x68) Serial.print("(DS3231)");
      if (a == 0x6A || a == 0x6B) Serial.print("(QMI8658)");
      if (a == 0x57) Serial.print("(DS3231 module EEPROM)");
    }
  }
  Serial.printf("  -> %d found\n", n);
}

// ================================================================ DS3231 (own tiny driver)
static const char *WDAY[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static uint8_t bcd2dec(uint8_t b) { return (b >> 4) * 10 + (b & 15); }
static uint8_t dec2bcd(uint8_t d) { return ((d / 10) << 4) | (d % 10); }
static int dayOfWeek(int y, int m, int d) {  // 0 = Sunday
  static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) y--;
  return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}
static int daysIn(int y, int m) {
  static const int dm[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
  return dm[m - 1];
}
static bool validDT(const DT &t) {
  return t.y >= 2000 && t.y <= 2099 && t.mo >= 1 && t.mo <= 12 && t.d >= 1 && t.d <= daysIn(t.y, t.mo) &&
         t.h >= 0 && t.h <= 23 && t.mi >= 0 && t.mi <= 59 && t.s >= 0 && t.s <= 59;
}
static bool rtcRegs(uint8_t reg, uint8_t *buf, size_t n) {
  Wire.beginTransmission(DS3231_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint16_t)DS3231_ADDR, n) != n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}
static bool rtcPut(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(DS3231_ADDR);
  Wire.write(reg); Wire.write(v);
  return Wire.endTransmission() == 0;
}
static bool rtcRead(DT &t) {
  uint8_t r[7];
  if (!rtcRegs(0x00, r, 7)) return false;
  t.s = bcd2dec(r[0] & 0x7F);
  t.mi = bcd2dec(r[1] & 0x7F);
  if (r[2] & 0x40) {  // 12-hour mode (we always write 24-hour, but be safe)
    t.h = bcd2dec(r[2] & 0x1F) % 12 + ((r[2] & 0x20) ? 12 : 0);
  } else {
    t.h = bcd2dec(r[2] & 0x3F);
  }
  t.d = bcd2dec(r[4] & 0x3F);
  t.mo = bcd2dec(r[5] & 0x1F);
  t.y = 2000 + bcd2dec(r[6]);
  return true;
}
static bool rtcWrite(const DT &t) {
  Wire.beginTransmission(DS3231_ADDR);
  Wire.write(0x00);
  Wire.write(dec2bcd(t.s)); Wire.write(dec2bcd(t.mi)); Wire.write(dec2bcd(t.h));  // 24-hour
  Wire.write(dayOfWeek(t.y, t.mo, t.d) + 1);
  Wire.write(dec2bcd(t.d)); Wire.write(dec2bcd(t.mo)); Wire.write(dec2bcd(t.y - 2000));
  if (Wire.endTransmission() != 0) return false;
  uint8_t st;  // clear the "oscillator stopped" flag: the time is valid now
  if (rtcRegs(0x0F, &st, 1)) rtcPut(0x0F, st & ~0x80);
  Serial.printf("[rtc] set to %04d-%02d-%02d %02d:%02d:%02d\n", t.y, t.mo, t.d, t.h, t.mi, t.s);
  return true;
}
static bool rtcLostPower() {
  uint8_t st;
  return rtcRegs(0x0F, &st, 1) && (st & 0x80);
}
static float rtcTemp() {
  uint8_t r[2];
  if (!rtcRegs(0x11, r, 2)) return NAN;
  return (int8_t)r[0] + (r[1] >> 6) * 0.25f;
}
static DT buildTime() {  // when this sketch was compiled
  static const char *mons = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = {0};
  DT t;
  sscanf(__DATE__, "%3s %d %d", mon, &t.d, &t.y);
  sscanf(__TIME__, "%d:%d:%d", &t.h, &t.mi, &t.s);
  const char *p = strstr(mons, mon);
  t.mo = p ? (p - mons) / 3 + 1 : 1;
  return t;
}

// ================================================================ pages
struct Page { const char *name; void (*enter)(); bool (*update)(Ev); void (*leave)(); };
static void noLeave() {}

// ---------------------------------------------------------------- Display
static int dispMode = 0;
static void dispDraw() {
  if (dispMode == 0) {
    gfx->fillScreen(C_BLACK);
    header("Display");
    const uint16_t c[] = {C_RED, C_GREEN, C_BLUE, C_WHITE, C_YELLOW, C_CYAN, C_MAGENTA, C_GREY};
    for (int i = 0; i < 8; i++) gfx->fillRect(i * 30, 30, 30, 120, c[i]);
    for (int x = 0; x < 240; x++) {
      uint8_t v = x * 255 / 239;
      gfx->drawFastVLine(x, 155, 30, gfx->color565(v, v, v));
      gfx->drawFastVLine(x, 190, 15, gfx->color565(v, 0, 0));
      gfx->drawFastVLine(x, 205, 15, gfx->color565(0, v, 0));
      gfx->drawFastVLine(x, 220, 15, gfx->color565(0, 0, v));
    }
    row(10, C_WHITE, "Backlight %3d/255", backlight);
    footer("Turn: brightness   Click: next pattern", "A: back");
  } else if (dispMode == 1) {
    gfx->fillScreen(C_WHITE);  // look for dead or stuck pixels
  } else if (dispMode == 2) {
    gfx->fillScreen(C_BLACK);  // look for light bleed
  } else {
    gfx->fillScreen(C_BLACK);  // edges and grid: is the picture centred, nothing cut off?
    for (int x = 0; x < 240; x += 20) gfx->drawFastVLine(x, 0, 320, C_DARK);
    for (int y = 0; y < 320; y += 20) gfx->drawFastHLine(0, y, 240, C_DARK);
    gfx->drawRect(0, 0, 240, 320, C_RED);
    gfx->drawRect(1, 1, 238, 318, C_YELLOW);
    gfx->setTextSize(1); gfx->setTextColor(C_WHITE, C_BLACK);
    gfx->setCursor(4, 4); gfx->print("top-left");
    gfx->setCursor(178, 308); gfx->print("bot-right");
  }
  Serial.printf("[display] pattern %d, backlight %d\n", dispMode, backlight);
}
static void dispEnter() { dispMode = 0; dispDraw(); }
static bool dispUpdate(Ev e) {
  if (e == EV_CW || e == EV_CCW) {
    setBacklight(backlight + (e == EV_CW ? 16 : -16));
    if (backlight < 8) setBacklight(8);  // never fully dark here, or you can't see the page
    if (dispMode == 0) row(10, C_WHITE, "Backlight %3d/255", backlight);
    Serial.printf("[display] backlight %d\n", backlight);
    return true;
  }
  if (e == EV_CLICK) { dispMode = (dispMode + 1) % 4; dispDraw(); return true; }
  return false;
}

// ---------------------------------------------------------------- Encoder
static int32_t encDetents = 0;
static uint32_t encT = 0;
static const char *encLast = "-";
static void encEnter() {
  clearBody(); header("Encoder");
  encDetents = 0; encLast = "-";
  row(8, C_GREY, "Turn ONE click and");
  row(9, C_GREY, "see how much raw");
  row(10, C_GREY, "changes (4 or 2).");
  footer("Turn / click to test", "A: back");
}
static bool encUpdate(Ev e) {
  if (e == EV_CW) { encDetents++; encLast = "right (CW)"; }
  if (e == EV_CCW) { encDetents--; encLast = "left (CCW)"; }
  if (e == EV_CLICK) Serial.println("[enc] push click");
  if (e != EV_NONE || millis() - encT > 50) {
    encT = millis();
    int32_t r = encRaw;
    uint8_t p = ENC_PINS();
    row(0, C_WHITE, "Raw steps: %ld", (long)r);
    row(1, C_WHITE, "Clicks:    %ld", (long)encDetents);
    row(2, C_WHITE, "Last: %s", encLast);
    row(3, C_WHITE, "Pins A=%d B=%d", (p >> 1) & 1, p & 1);
    row(4, digitalRead(ENC_SW) == LOW ? C_GREEN : C_WHITE, "Push: %s", digitalRead(ENC_SW) == LOW ? "DOWN" : "up");
    row(5, C_WHITE, "Push count: %lu", (unsigned long)btns[0].count);
  }
  return e == EV_CW || e == EV_CCW || e == EV_CLICK;
}

// ---------------------------------------------------------------- Buttons
static uint32_t btnT = 0;
static void btnEnter() {
  clearBody(); header("Buttons");
  row(6, C_GREY, "Press each button.");
  row(7, C_GREY, "It turns green while");
  row(8, C_GREY, "held down.");
  footer("Here A is tested, so:", "HOLD A for 1 second to go back");
}
static bool btnUpdate(Ev e) {
  if (e != EV_NONE || millis() - btnT > 30) {
    btnT = millis();
    for (int i = 0; i < 3; i++) {
      Btn &b = btns[i];
      bool dn = digitalRead(b.pin) == LOW;
      row(i, dn ? C_GREEN : C_WHITE, "%-4s %-4s x%lu", b.name, dn ? "DOWN" : "up", (unsigned long)b.count);
    }
    row(4, C_GREY, "GPIO 18 / 14 / 21");
  }
  return e == EV_A || e == EV_B || e == EV_CLICK || e == EV_CW || e == EV_CCW;  // A_LONG falls through = back
}

// ---------------------------------------------------------------- SD card
static bool sdMounted = false;
static int sdRow = 0;
static void sdLine(uint16_t c, const char *fmt, ...) {
  char s[64];
  va_list ap; va_start(ap, fmt); vsnprintf(s, sizeof s, fmt, ap); va_end(ap);
  Serial.printf("[sd] %s\n", s);
  if (sdRow < 13) row(sdRow++, c, "%s", s);
}
static void sdRun() {
  clearBody(); sdRow = 0;
  if (sdMounted) { SD.end(); sdMounted = false; }
  sdLine(C_GREY, "Mounting...");
  sdRow = 0;
  uint32_t freq = 20000000;
  sdMounted = SD.begin(SD_CS, SPI, freq);
  if (!sdMounted) { freq = 4000000; sdMounted = SD.begin(SD_CS, SPI, freq); }  // slow retry
  if (!sdMounted) {
    sdLine(C_RED, "Mount FAILED");
    sdLine(C_WHITE, "Is it FAT32? Big");
    sdLine(C_WHITE, "cards come as exFAT,");
    sdLine(C_WHITE, "which won't mount.");
    sdLine(C_WHITE, "Is a card in?");
    return;
  }
  uint8_t ct = SD.cardType();
  const char *ts = ct == CARD_MMC ? "MMC" : ct == CARD_SD ? "SD" : ct == CARD_SDHC ? "SDHC" : ct == CARD_NONE ? "none" : "?";
  sdLine(C_GREEN, "Mounted @ %lu MHz", (unsigned long)(freq / 1000000));
  sdLine(C_WHITE, "Type: %s", ts);
  sdLine(C_WHITE, "Card: %llu MB", SD.cardSize() / (1024ULL * 1024ULL));
  sdLine(C_WHITE, "FS:   %llu MB", SD.totalBytes() / (1024ULL * 1024ULL));
  sdLine(C_WHITE, "Used: %llu MB", SD.usedBytes() / (1024ULL * 1024ULL));
  File root = SD.open("/");
  int n = 0;
  if (root) {
    File f;
    while ((f = root.openNextFile()) && n < 4) {
      sdLine(C_CYAN, "%s%.18s", f.isDirectory() ? "/" : " ", f.name());
      f.close(); n++;
    }
    root.close();
  }
  if (n == 0) sdLine(C_GREY, "(card is empty)");
  File w = SD.open("/bringup.txt", FILE_APPEND);
  if (w) {
    w.printf("bring-up test at %lu ms\n", (unsigned long)millis());
    w.close();
    File rd = SD.open("/bringup.txt");
    size_t sz = rd ? rd.size() : 0;
    if (rd) rd.close();
    sdLine(sz ? C_GREEN : C_RED, "Write+read OK %u B", (unsigned)sz);
  } else {
    sdLine(C_RED, "Write FAILED");
  }
}
static void sdEnter() {
  clearBody(); header("SD card");
  footer("Click: run test again", "A: back");
  sdRun();
}
static bool sdUpdate(Ev e) {
  if (e == EV_CLICK) { sdRun(); return true; }
  return false;
}

// ---------------------------------------------------------------- IMU
static SensorQMI8658 qmi;
static bool imuOk = false, imuTried = false;
static uint8_t imuAddr = 0;
static uint32_t imuT = 0;
static void imuEnter() {
  clearBody(); header("IMU QMI8658");
  footer("Tilt and shake the board", "A: back");
  if (!imuTried) {
    imuTried = true;
    for (uint8_t a : {QMI8658_L_SLAVE_ADDRESS, QMI8658_H_SLAVE_ADDRESS}) {
      if (qmi.begin(Wire, a, I2C_SDA, I2C_SCL)) { imuOk = true; imuAddr = a; break; }
    }
    if (imuOk) {
      qmi.configAccel(AccelFullScaleRange::FS_4G, 62.5f, SensorQMI8658::LpfMode::MODE_0);
      qmi.configGyro(GyroFullScaleRange::FS_500_DPS, 56.0f, SensorQMI8658::LpfMode::MODE_0);
      qmi.enableAccel();
      qmi.enableGyro();
      Serial.printf("[imu] QMI8658 found at 0x%02X, chip id 0x%02X\n", imuAddr, qmi.getChipID());
    } else {
      Serial.println("[imu] QMI8658 NOT found at 0x6B or 0x6A");
    }
  }
  if (!imuOk) { row(0, C_RED, "QMI8658 not found"); row(1, C_WHITE, "(I2C 0x6B / 0x6A)"); }
}
static bool imuUpdate(Ev e) {
  if (!imuOk || millis() - imuT < 100) return false;
  imuT = millis();
  AccelerometerData acc;
  GyroscopeData gyr;
  if (!qmi.readAccel(acc) || !qmi.readGyro(gyr)) return false;
  const float G = 9.80665f;  // the driver gives m/s^2; show g (1 g = gravity)
  float ax = acc.mps2.x / G, ay = acc.mps2.y / G, az = acc.mps2.z / G;
  float gx = gyr.dps.x, gy = gyr.dps.y, gz = gyr.dps.z;
  float mag = sqrtf(ax * ax + ay * ay + az * az);
  float t = qmi.getTemperature();
  row(0, C_GREEN, "Found at 0x%02X", imuAddr);
  row(2, C_WHITE, "Accel (g)");
  row(3, C_CYAN, " x %+6.2f", ax);
  row(4, C_CYAN, " y %+6.2f", ay);
  row(5, C_CYAN, " z %+6.2f  |%.2f|", az, mag);
  row(6, C_WHITE, "Gyro (deg/s)");
  row(7, C_YELLOW, " x %+7.1f", gx);
  row(8, C_YELLOW, " y %+7.1f", gy);
  row(9, C_YELLOW, " z %+7.1f", gz);
  row(10, C_WHITE, "Temp %.1f C", t);
  const char *up = fabsf(az) > 0.8f ? (az > 0 ? "screen up?" : "screen down?") : fabsf(ax) > 0.8f ? "on a side (x)" : fabsf(ay) > 0.8f ? "upright (y)" : "tilted";
  row(11, C_GREY, "%s", up);
  static uint32_t logT = 0;
  if (millis() - logT > 1000) {
    logT = millis();
    Serial.printf("[imu] acc %+.2f %+.2f %+.2f g  gyro %+.1f %+.1f %+.1f dps  %.1f C\n", ax, ay, az, gx, gy, gz, t);
  }
  return false;
}

// ---------------------------------------------------------------- RTC (DS3231)
static bool rtcEditing = false;
static int rtcField = 0;
static int rtcF[6];
static const char *RTC_FIELDS[] = {"Year", "Month", "Day", "Hour", "Minute", "Second"};
static uint32_t rtcT = 0;
static void rtcDrawHelp() {
  for (int r = 0; r < 13; r++) row(r, C_WHITE, "");
  if (rtcEditing) footer("Turn: change   Click: next field", "A: cancel (nothing is saved)");
  else footer("Click: set by hand   B: set to build time", "A: back     Serial: time YYYY-MM-DD HH:MM:SS");
}
static void rtcEnter() {
  clearBody(); header("Clock DS3231");
  rtcEditing = false; rtcT = 0;
  rtcDrawHelp();
}
static void rtcShowEdit() {
  row(0, C_ORANGE, "Setting the clock");
  row(2, C_WHITE, "%04d-%02d-%02d", rtcF[0], rtcF[1], rtcF[2]);
  row(3, C_WHITE, "%02d:%02d:%02d", rtcF[3], rtcF[4], rtcF[5]);
  // underline the field being edited
  gfx->fillRect(0, 36 + 4 * 20, 240, 4, C_BLACK);
  static const int fx[] = {0, 60, 96, 0, 36, 72}, fw[] = {48, 24, 24, 24, 24, 24}, fr[] = {2, 2, 2, 3, 3, 3};
  gfx->fillRect(0, 36 + 2 * 20 + 17, 240, 2, C_BLACK);
  gfx->fillRect(0, 36 + 3 * 20 + 17, 240, 2, C_BLACK);
  gfx->fillRect(fx[rtcField], 36 + fr[rtcField] * 20 + 17, fw[rtcField], 2, C_ORANGE);
  row(5, C_ORANGE, "Now: %s", RTC_FIELDS[rtcField]);
}
static bool rtcUpdate(Ev e) {
  bool present = false;
  if (rtcEditing) {
    static const int lo[] = {2000, 1, 1, 0, 0, 0}, hi[] = {2099, 12, 31, 23, 59, 59};
    if (e == EV_CW || e == EV_CCW) {
      int h = rtcField == 2 ? daysIn(rtcF[0], rtcF[1]) : hi[rtcField];
      int v = rtcF[rtcField] + (e == EV_CW ? 1 : -1);
      if (v > h) v = lo[rtcField];
      if (v < lo[rtcField]) v = h;
      rtcF[rtcField] = v;
      if (rtcF[2] > daysIn(rtcF[0], rtcF[1])) rtcF[2] = daysIn(rtcF[0], rtcF[1]);
      rtcShowEdit();
      return true;
    }
    if (e == EV_CLICK) {
      if (++rtcField >= 6) {
        DT t = {rtcF[0], rtcF[1], rtcF[2], rtcF[3], rtcF[4], rtcF[5]};
        rtcWrite(t);
        rtcEditing = false;
        rtcDrawHelp();
      } else {
        rtcShowEdit();
      }
      return true;
    }
    if (e == EV_A) {
      Serial.println("[rtc] edit cancelled");
      rtcEditing = false; rtcDrawHelp();
      return true;
    }
    return false;
  }
  Wire.beginTransmission(DS3231_ADDR);
  present = Wire.endTransmission() == 0;
  if (e == EV_CLICK && present) {
    DT t;
    if (!rtcRead(t) || !validDT(t)) t = buildTime();
    rtcF[0] = t.y; rtcF[1] = t.mo; rtcF[2] = t.d; rtcF[3] = t.h; rtcF[4] = t.mi; rtcF[5] = t.s;
    rtcEditing = true; rtcField = 0;
    Serial.println("[rtc] editing by hand");
    rtcDrawHelp(); rtcShowEdit();
    return true;
  }
  if (e == EV_B && present) {
    rtcWrite(buildTime());
    rtcT = 0;
    return true;
  }
  if (e == EV_NONE && millis() - rtcT < 250) return false;
  rtcT = millis();
  if (!present) {
    row(0, C_RED, "DS3231 not found");
    row(1, C_WHITE, "Check SDA 48, SCL 47");
    row(2, C_WHITE, "VCC 3V3 and GND.");
    return false;
  }
  DT t;
  if (!rtcRead(t)) { row(0, C_RED, "Read failed"); return false; }
  bool lost = rtcLostPower();
  row(0, C_GREEN, "DS3231 at 0x68: OK");
  row(2, C_WHITE, "%04d-%02d-%02d  %s", t.y, t.mo, t.d, validDT(t) ? WDAY[dayOfWeek(t.y, t.mo, t.d)] : "???");
  gfx->setTextSize(4); gfx->setTextColor(C_CYAN, C_BLACK);
  gfx->setCursor(24, 36 + 3 * 20 + 4); gfx->printf("%02d:%02d:%02d", t.h, t.mi, t.s);
  row(6, C_WHITE, "Chip temp %.2f C", rtcTemp());
  row(7, lost ? C_RED : C_GREEN, lost ? "Time lost! Set it." : "Time is valid");
  row(9, C_GREY, "Build time is a few");
  row(10, C_GREY, "minutes behind; use");
  row(11, C_GREY, "the serial command");
  row(12, C_GREY, "for the exact time.");
  static int lastS = -1;
  if (t.s % 10 == 0 && t.s != lastS) {
    Serial.printf("[rtc] %04d-%02d-%02d %02d:%02d:%02d%s\n", t.y, t.mo, t.d, t.h, t.mi, t.s, lost ? " (LOST POWER - not set)" : "");
  }
  lastS = t.s;
  return false;
}

// ---------------------------------------------------------------- Tone (PCM5102 over I2S)
static I2SClass i2s;
static bool i2sOk = false;
static volatile bool toneOn = false, toneTaskRun = false, toneTaskDone = true;
static volatile int toneVol = 10;  // percent; start low!
static int16_t sine48[48];         // one 1 kHz cycle at 48 kHz

static void toneTask(void *) {
  static int16_t buf[192 * 2];  // 4 cycles, stereo
  while (toneTaskRun) {
    int v = toneOn ? toneVol : 0;
    for (int i = 0; i < 192; i++) {
      int16_t s = (int32_t)sine48[i % 48] * v / 100;
      buf[2 * i] = s; buf[2 * i + 1] = s;
    }
    i2s.write((uint8_t *)buf, sizeof buf);  // blocks until the DMA has room
  }
  toneTaskDone = true;
  vTaskDelete(NULL);
}
static void toneDraw() {
  row(0, i2sOk ? C_GREEN : C_RED, i2sOk ? "I2S running 48 kHz" : "I2S start FAILED");
  row(2, toneOn ? C_GREEN : C_WHITE, "Tone 1 kHz: %s", toneOn ? "ON" : "off");
  row(3, C_WHITE, "Volume: %3d%%", toneVol);
  gfx->fillRect(0, 36 + 4 * 20 + 2, 240, 12, C_DARK);
  gfx->fillRect(0, 36 + 4 * 20 + 2, toneVol * 240 / 100, 12, toneVol > 40 ? C_RED : C_CYAN);
  row(6, C_ORANGE, "Headphones NOT on");
  row(7, C_ORANGE, "your ears at first!");
  row(9, C_GREY, "BCK 13 LCK 11 DIN 12");
  row(10, C_GREY, "PCM5102: SCK to GND,");
  row(11, C_GREY, "XSMT to 3V3.");
}
static void toneEnter() {
  clearBody(); header("Tone 1 kHz");
  footer("Click: tone on/off   Turn: volume", "A: back (stops the tone)");
  for (int i = 0; i < 48; i++) sine48[i] = (int16_t)(32767.0f * sinf(2.0f * PI * i / 48.0f));
  toneOn = false;
  i2s.setPins(I2S_BCK, I2S_LCK, I2S_DIN);
  i2sOk = i2s.begin(I2S_MODE_STD, 48000, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  Serial.printf("[tone] I2S begin: %s\n", i2sOk ? "ok" : "FAILED");
  if (i2sOk) {
    toneTaskRun = true; toneTaskDone = false;
    xTaskCreate(toneTask, "tone", 4096, NULL, 5, NULL);
  }
  toneDraw();
}
static bool toneUpdate(Ev e) {
  if (e == EV_CLICK) {
    toneOn = !toneOn;
    Serial.printf("[tone] %s at %d%%\n", toneOn ? "ON" : "off", toneVol);
    toneDraw(); return true;
  }
  if (e == EV_CW || e == EV_CCW) {
    toneVol = constrain(toneVol + (e == EV_CW ? 5 : -5), 0, 100);
    Serial.printf("[tone] volume %d%%\n", toneVol);
    toneDraw(); return true;
  }
  return false;
}
static void toneLeave() {
  toneOn = false;
  toneTaskRun = false;
  uint32_t t0 = millis();
  while (!toneTaskDone && millis() - t0 < 500) delay(5);
  if (i2sOk) i2s.end();
  i2sOk = false;
  Serial.println("[tone] stopped");
}

// ---------------------------------------------------------------- Battery
static uint32_t batT = 0;
static void batEnter() {
  clearBody(); header("Battery");
  footer("Updates twice a second", "A: back");
  batT = 0;
}
static bool batUpdate(Ev e) {
  if (millis() - batT < 500) return false;
  batT = millis();
  uint32_t sum = 0, mv = 0;
  for (int i = 0; i < 16; i++) { sum += analogRead(BAT_ADC); mv += analogReadMilliVolts(BAT_ADC); }
  float raw = sum / 16.0f;
  float vFormula = raw * 3.3f / 4096.0f * 3.0f;  // the formula from the board's docs
  float vCal = mv / 16.0f / 1000.0f * 3.0f;       // using the chip's factory ADC calibration
  int pct = constrain((int)((vCal - 3.3f) / (4.2f - 3.3f) * 100.0f), 0, 100);
  row(0, C_WHITE, "ADC raw:  %6.0f", raw);
  row(1, C_WHITE, "Formula:  %5.2f V", vFormula);
  row(2, C_CYAN, "Calib.:   %5.2f V", vCal);
  row(3, C_WHITE, "Rough:    %3d %%", pct);
  gfx->fillRect(0, 36 + 4 * 20 + 2, 240, 12, C_DARK);
  gfx->fillRect(0, 36 + 4 * 20 + 2, pct * 240 / 100, 12, pct < 20 ? C_RED : C_GREEN);
  row(6, C_GREY, "On USB with no");
  row(7, C_GREY, "battery this shows");
  row(8, C_GREY, "the charger's ~4.2V");
  row(9, C_GREY, "or jumps around.");
  Serial.printf("[bat] raw %.0f  formula %.2f V  calibrated %.2f V  ~%d%%\n", raw, vFormula, vCal, pct);
  return false;
}

// ---------------------------------------------------------------- Sleep
static void sleepEnter() {
  clearBody(); header("Light sleep");
  row(0, C_WHITE, "Click to sleep.");
  row(1, C_WHITE, "Screen goes dark.");
  row(3, C_WHITE, "Wake it with A, B");
  row(4, C_WHITE, "or the encoder push.");
  row(6, C_GREY, "USB serial may drop");
  row(7, C_GREY, "while asleep; that");
  row(8, C_GREY, "is normal.");
  footer("Click: sleep now", "A: back");
}
static void doSleep() {
  row(10, C_ORANGE, "Let go of the knob..");
  uint32_t t0 = millis();
  while (millis() - t0 < 5000 &&
         (digitalRead(BTN_A) == LOW || digitalRead(BTN_B) == LOW || digitalRead(ENC_SW) == LOW)) delay(5);
  delay(50);
  Serial.println("[sleep] entering light sleep; press A, B or the encoder to wake");
  Serial.flush();
  delay(30);

  ledcWrite(LCD_BL, 0);
  gfx->displayOff();
  const gpio_num_t pins[] = {(gpio_num_t)BTN_A, (gpio_num_t)BTN_B, (gpio_num_t)ENC_SW};
  for (gpio_num_t p : pins) {
    gpio_sleep_sel_dis(p);  // keep the normal pull-up during sleep
    gpio_wakeup_enable(p, GPIO_INTR_LOW_LEVEL);
  }
  esp_sleep_enable_gpio_wakeup();

  int64_t t = esp_timer_get_time();
  esp_light_sleep_start();  // ---- the chip stops here until a button goes low ----
  float slept = (esp_timer_get_time() - t) / 1e6f;

  const char *who = digitalRead(BTN_A) == LOW ? "A" : digitalRead(BTN_B) == LOW ? "B" : digitalRead(ENC_SW) == LOW ? "Push" : "?";
  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  for (gpio_num_t p : pins) gpio_wakeup_disable(p);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);

  gfx->displayOn();
  setBacklight(backlight);
  delay(200);  // give USB a moment to come back before printing
  Serial.printf("[sleep] woke after %.1f s, cause %d (%s), button %s\n", slept, (int)cause,
                cause == ESP_SLEEP_WAKEUP_GPIO ? "GPIO" : "other", who);
  row(10, C_GREEN, "Woke after %.1f s", slept);
  row(11, C_GREEN, "Woken by: %s", who);
  swallowButtons();
}
static bool sleepUpdate(Ev e) {
  if (e == EV_CLICK) { doSleep(); return true; }
  return false;
}

// ---------------------------------------------------------------- page table + menu
static Page pages[] = {
  {"Display", dispEnter, dispUpdate, noLeave},
  {"Encoder", encEnter, encUpdate, noLeave},
  {"Buttons", btnEnter, btnUpdate, noLeave},
  {"SD card", sdEnter, sdUpdate, noLeave},
  {"IMU", imuEnter, imuUpdate, noLeave},
  {"Clock (RTC)", rtcEnter, rtcUpdate, noLeave},
  {"Tone 1 kHz", toneEnter, toneUpdate, toneLeave},
  {"Battery", batEnter, batUpdate, noLeave},
  {"Sleep", sleepEnter, sleepUpdate, noLeave},
};
static const int NPAGES = sizeof pages / sizeof pages[0];
static int curPage = -1;  // -1 = menu
static int menuSel = 0;

static void drawMenuItem(int i) {
  bool sel = i == menuSel;
  int y = 36 + i * 28;
  gfx->fillRect(0, y, 240, 26, sel ? C_CYAN : C_BLACK);
  gfx->setTextSize(2); gfx->setTextColor(sel ? C_BLACK : C_WHITE, sel ? C_CYAN : C_BLACK);
  gfx->setCursor(10, y + 5); gfx->printf("%d  %s", i + 1, pages[i].name);
}
static void drawMenu() {
  gfx->fillScreen(C_BLACK);
  header("Tama bring-up");
  for (int i = 0; i < NPAGES; i++) drawMenuItem(i);
  footer("Turn: move  Click: open  B: last test", "A: back   Serial 115200: type help");
}
static int lastPage = -1;  // for the B shortcut
static void goMenu() {
  if (curPage >= 0) {
    pages[curPage].leave();
    Serial.printf("[menu] left %s\n", pages[curPage].name);
  }
  curPage = -1;
  drawMenu();
}
static void openPage(int i) {
  if (curPage >= 0) pages[curPage].leave();
  curPage = lastPage = i;
  Serial.printf("[menu] open %d: %s\n", i + 1, pages[i].name);
  gfx->fillScreen(C_BLACK);
  pages[i].enter();
}
static void dispatch(Ev e) {
  if (curPage < 0) {
    if (e == EV_CW || e == EV_CCW) {
      int old = menuSel;
      menuSel = (menuSel + (e == EV_CCW ? NPAGES - 1 : 1)) % NPAGES;
      drawMenuItem(old); drawMenuItem(menuSel);
      Serial.printf("[menu] -> %s\n", pages[menuSel].name);
    } else if (e == EV_CLICK) {
      openPage(menuSel);
    } else if (e == EV_B && lastPage >= 0) {  // B = shortcut: reopen the last test
      openPage(lastPage);
    }
    return;
  }
  bool used = pages[curPage].update(e);
  if (!used && (e == EV_A || e == EV_A_LONG)) goMenu();
}

// ---------------------------------------------------------------- serial commands
static String cmdBuf;
static void help() {
  Serial.println(F("Commands:\n"
                   "  help                          this list\n"
                   "  time YYYY-MM-DD HH:MM:SS      set the DS3231 (24-hour)\n"
                   "  rtc                           print the DS3231 time\n"
                   "  i2c                           list I2C devices\n"
                   "  page N                        open test page N (1-9)\n"
                   "  menu                          back to the menu\n"
                   "  bl N | blhigh | bllow | lcd   screen tests (backlight, refill colours)\n"
                   "  sdformat                      make FAT32 on a card with no FAT (asks first)\n"
                   "  audiowatch                    (on Tone page) are the I2S pins toggling?\n"
                   "  audiopins | audioohms         (from menu) I2S lines: shorts / resistance to GND\n"
                   "  audiohigh | audiolow          (from menu) hold BCK, LCK, DIN high/low to measure\n"
                   "  cw | ccw | click | a | b      pretend to turn/press"));
}
static void handleCmd(String s) {
  s.trim();
  if (!s.length()) return;
  Serial.printf("> %s\n", s.c_str());
  if (s == "help") help();
  else if (s == "i2c") i2cScan();
  else if (s == "enc") {
    uint8_t p = ENC_PINS();
    Serial.printf("[enc] pin A(4)=%d B(2)=%d push(18)=%d  raw steps=%ld\n", (p >> 1) & 1, p & 1,
                  digitalRead(ENC_SW), (long)encRaw);
  }
  else if (s == "rtc") {
    DT t;
    if (rtcRead(t)) Serial.printf("[rtc] %04d-%02d-%02d %02d:%02d:%02d%s\n", t.y, t.mo, t.d, t.h, t.mi, t.s, rtcLostPower() ? " (LOST POWER)" : "");
    else Serial.println("[rtc] not found");
  } else if (s.startsWith("time ")) {
    DT t;
    if (sscanf(s.c_str() + 5, "%d-%d-%d %d:%d:%d", &t.y, &t.mo, &t.d, &t.h, &t.mi, &t.s) == 6 && validDT(t)) {
      if (!rtcWrite(t)) Serial.println("[rtc] write failed (is the DS3231 connected?)");
    } else Serial.println("[rtc] format: time 2026-12-06 14:30:00");
  } else if (s.startsWith("page ")) {
    int n = s.substring(5).toInt();
    if (n >= 1 && n <= NPAGES) openPage(n - 1); else Serial.println("pages are 1-9");
  } else if (s.startsWith("bl ")) {
    int v = constrain(s.substring(3).toInt(), 0, 255);
    setBacklight(v);  // 0 is allowed here, for testing
    Serial.printf("[lcd] backlight %d/255\n", v);
  } else if (s == "blhigh" || s == "bllow") {
    setBacklight(s == "blhigh" ? 255 : 0);
    Serial.printf("[lcd] backlight pin %d driven %s\n", LCD_BL, s == "blhigh" ? "HIGH" : "LOW");
  } else if (s == "lcd") {
    // Don't call gfx->begin() again here: a second begin() hangs Arduino_ESP32SPI.
    Serial.println("[lcd] filling red, green, blue, white (1 s each)");
    const uint16_t c[] = {C_RED, C_GREEN, C_BLUE, C_WHITE};
    for (uint16_t col : c) { gfx->fillScreen(col); delay(1000); }
    if (curPage < 0) drawMenu(); else openPage(curPage);
  } else if (s == "sdformat") {
    Serial.println("[sd] this makes a FAT32 file system on a card that has NONE (e.g. new exFAT cards).");
    Serial.println("[sd] It erases what is on such a card. A card that is already FAT is left alone.");
    Serial.println("[sd] Type: sdformat yes");
  } else if (s == "sdformat yes") {
    if (sdMounted) { SD.end(); sdMounted = false; }
    Serial.println("[sd] mounting; formatting as FAT32 if there is no FAT file system (can take a minute)...");
    uint32_t t0 = millis();
    sdMounted = SD.begin(SD_CS, SPI, 20000000, "/sd", 5, true);
    Serial.printf("[sd] %s after %lu s\n", sdMounted ? "card is FAT and mounted" : "FAILED", (unsigned long)((millis() - t0) / 1000));
    if (sdMounted) Serial.printf("[sd] size %llu MB\n", SD.totalBytes() / (1024ULL * 1024ULL));
  } else if (s == "audiowatch") {
    // While the Tone page runs: are the ESP32's I2S pins really toggling?
    if (!i2sOk) { Serial.println("[audio] open the Tone page first (page 7)"); return; }
    const int pins[3] = {I2S_BCK, I2S_LCK, I2S_DIN};
    const char *names[3] = {"BCK 13", "LCK 11", "DIN 12"};
    for (int p : pins) PIN_INPUT_ENABLE(GPIO_PIN_MUX_REG[p]);  // let us read the pad without changing what drives it
    uint32_t edges[3] = {0, 0, 0}, prev = REG_READ(GPIO_IN_REG);
    for (int i = 0; i < 200000; i++) {
      uint32_t v = REG_READ(GPIO_IN_REG), d = v ^ prev; prev = v;
      for (int k = 0; k < 3; k++) edges[k] += (d >> pins[k]) & 1;
    }
    for (int k = 0; k < 3; k++)
      Serial.printf("[audio] %s: %lu changes %s\n", names[k], (unsigned long)edges[k], edges[k] ? "(toggling, good)" : "(NOT toggling)");
  } else if (s == "audiopins") {
    // With I2S stopped: look for a pin stuck to GND or 3.3V (like GPIO 17 was).
    if (i2sOk) { Serial.println("[audio] leave the Tone page first (menu)"); return; }
    const int pins[3] = {I2S_BCK, I2S_LCK, I2S_DIN};
    const char *names[3] = {"BCK 13", "LCK 11", "DIN 12"};
    for (int k = 0; k < 3; k++) {
      int p = pins[k];
      pinMode(p, INPUT_PULLUP);   delay(5); int up = digitalRead(p);
      pinMode(p, INPUT_PULLDOWN); delay(5); int dn = digitalRead(p);
      pinMode(p, INPUT);
      const char *verdict = (up && !dn) ? "free (good)" : (!up && !dn) ? "STUCK TO GND" : (up && dn) ? "STUCK TO 3.3V" : "odd";
      Serial.printf("[audio] %s: pull-up reads %d, pull-down reads %d -> %s\n", names[k], up, dn, verdict);
    }
  } else if (s == "audioohms") {
    // Estimate what each I2S line sees to GND: internal pull-up (~45k) against the unknown load, read with the ADC.
    if (i2sOk) { Serial.println("[audio] leave the Tone page first (menu)"); return; }
    const int pins[3] = {I2S_BCK, I2S_LCK, I2S_DIN};
    const char *names[3] = {"BCK 13", "LCK 11", "DIN 12"};
    for (int k = 0; k < 3; k++) {
      int p = pins[k];
      analogReadMilliVolts(p);                       // puts the pin on the ADC
      gpio_pullup_en((gpio_num_t)p); gpio_pulldown_dis((gpio_num_t)p);
      delay(5);
      uint32_t mv = 0; for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(p); mv /= 16;
      gpio_pullup_dis((gpio_num_t)p);
      float r = mv >= 3200 ? -1 : 45.0f * mv / (3300.0f - mv);  // kOhm, rough
      if (r < 0) Serial.printf("[audio] %s: %lu mV with pull-up -> nothing to GND\n", names[k], (unsigned long)mv);
      else Serial.printf("[audio] %s: %lu mV with pull-up -> roughly %.1f kOhm to GND\n", names[k], (unsigned long)mv, r);
      pinMode(p, INPUT);
    }
  } else if (s == "audiohigh" || s == "audiolow") {
    // Hold BCK, LCK and DIN steady so they can be measured at the module with a multimeter.
    if (i2sOk) { Serial.println("[audio] leave the Tone page first (menu)"); return; }
    int lvl = s == "audiohigh" ? HIGH : LOW;
    for (int p : {I2S_BCK, I2S_LCK, I2S_DIN}) { pinMode(p, OUTPUT); digitalWrite(p, lvl); }
    Serial.printf("[audio] BCK, LCK, DIN held %s (about %s at the module pins)\n", lvl ? "HIGH" : "LOW", lvl ? "3.3 V" : "0 V");
  } else if (s == "menu") goMenu();
  else if (s == "cw") pushEv(EV_CW);
  else if (s == "ccw") pushEv(EV_CCW);
  else if (s == "click") pushEv(EV_CLICK);
  else if (s == "a") pushEv(EV_A);
  else if (s == "b") pushEv(EV_B);
  else Serial.println("unknown command; type help");
}
static void pollSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') { handleCmd(cmdBuf); cmdBuf = ""; }
    else if (cmdBuf.length() < 80) cmdBuf += c;
  }
}

// ================================================================ setup / loop
void setup() {
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 1500) delay(10);  // give the USB port a moment
  Serial.println("\n\n=== Ber's ESP32 Tama: hardware bring-up ===");
  Serial.printf("chip %s rev %d, %d MHz, flash %lu MB, PSRAM %lu KB (free %lu KB)\n", ESP.getChipModel(),
                ESP.getChipRevision(), ESP.getCpuFreqMHz(), (unsigned long)(ESP.getFlashChipSize() >> 20),
                (unsigned long)(ESP.getPsramSize() >> 10), (unsigned long)(ESP.getFreePsram() >> 10));
  Serial.printf("built %s %s\n", __DATE__, __TIME__);

  // inputs
  for (int p : {ENC_A, ENC_B, ENC_SW, BTN_A, BTN_B}) pinMode(p, INPUT_PULLUP);
  encPrev = ENC_PINS();
  attachInterrupt(ENC_A, encISR, CHANGE);
  attachInterrupt(ENC_B, encISR, CHANGE);

  // display (keep the SD card deselected while the LCD starts)
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);
  // Backlight off while the LCD starts. Write the pin directly: calling setBacklight(0)
  // here would also overwrite the saved brightness, and the screen would never come on.
  ledcAttach(LCD_BL, 5000, 10);
  ledcWrite(LCD_BL, 0);
  if (!gfx->begin(40000000)) Serial.println("[lcd] gfx->begin FAILED");
  else Serial.println("[lcd] ST7789 started");
  setBacklight(backlight);
  for (uint16_t col : {C_RED, C_GREEN, C_BLUE}) { gfx->fillScreen(col); delay(500); }  // start-up colour check
  gfx->fillScreen(C_BLACK);
  SPI.begin(LCD_SCLK, LCD_MISO, LCD_MOSI, -1);  // the SD card's side of the shared bus (as in the Waveshare demo)

  // I2C, battery ADC
  Wire.begin(I2C_SDA, I2C_SCL, 400000);
  i2cScan();
  analogSetPinAttenuation(BAT_ADC, ADC_11db);

  drawMenu();
  help();
}

void loop() {
  pollButtons();
  pollEncoder();
  pollSerial();
  Ev e;
  do {
    e = popEv();
    dispatch(e);  // also called once with EV_NONE so pages can refresh
  } while (e != EV_NONE);
  delay(2);
}
