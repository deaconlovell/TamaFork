#include "net.h"
#include <stdio.h>
#include <string.h>
#include "hal.h"
#include "json.h"

static const uint8_t NET_VERSION = 1, WIFI_VERSION = 1;
static const char *NET_KEY = "net", *WIFI_KEY = "wifi";
static const uint32_t EVERY_S = 3 * 3600;        // automatic syncs (spec 20.2: about every 3 h)
static const uint32_t RETRY_UNSET_MS = 30 * 60000u;   // while the clock isn't set
static const uint32_t STALE_S = 12 * 3600;       // older weather isn't shown

struct WifiCreds {
  uint8_t version;
  char ssid[33];
  char pass[65];
};

static NetState st;
static WifiCreds cr;
static uint32_t lastTryMs = 0;
static bool triedThisBoot = false;

void netBegin() {
  memset(&st, 0, sizeof st);
  memset(&cr, 0, sizeof cr);
  NetState s;
  if (hal_load(NET_KEY, &s, sizeof s) == sizeof s && s.version == NET_VERSION) st = s;
  st.version = NET_VERSION;
  st.city[sizeof st.city - 1] = 0;
  WifiCreds c;
  if (hal_load(WIFI_KEY, &c, sizeof c) == sizeof c && c.version == WIFI_VERSION) cr = c;
  cr.version = WIFI_VERSION;
  cr.ssid[32] = 0;
  cr.pass[64] = 0;
  lastTryMs = 0;
  triedThisBoot = false;
}
static void saveState() { hal_save(NET_KEY, &st, sizeof st); }

bool netHasWifi() { return cr.ssid[0] != 0; }
const char *netSsid() { return cr.ssid; }
void netSetWifi(const char *ssid, const char *pass) {
  memset(&cr, 0, sizeof cr);
  cr.version = WIFI_VERSION;
  strncpy(cr.ssid, ssid, 32);
  strncpy(cr.pass, pass, 64);
  hal_save(WIFI_KEY, &cr, sizeof cr);
  st.lastTry = 0;   // a new network: sync at the next chance
  triedThisBoot = false;
  saveState();
  hal_log("[net] saved the network %s\n", cr.ssid);
}
void netForget() {
  memset(&cr, 0, sizeof cr);
  cr.version = WIFI_VERSION;
  hal_save(WIFI_KEY, &cr, sizeof cr);
  hal_log("[net] forgot the network\n");
}
const NetState &netState() { return st; }

WeatherKind weatherKindOf(int c) {
  if (c == 0 || c == 1) return WX_CLEAR;
  if (c == 2) return WX_PARTLY;
  if (c == 3) return WX_CLOUDY;
  if (c == 45 || c == 48) return WX_FOG;
  if (c >= 51 && c <= 57) return WX_DRIZZLE;
  if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) return WX_RAIN;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return WX_SNOW;
  if (c >= 95 && c <= 99) return WX_STORM;
  return WX_NONE;
}
const char *weatherName(WeatherKind k) {
  static const char *const N[WX_COUNT] = {"No weather", "Clear", "Partly cloudy", "Cloudy", "Fog",
                                          "Drizzle",    "Rain",  "Snow",          "Storm"};
  return k < WX_COUNT ? N[k] : "?";
}
const char *syncResultText(SyncResult r) {
  switch (r) {
    case SYNC_OK: return "All synced";
    case SYNC_NOT_SET: return "No network saved";
    case SYNC_NO_JOIN: return "Couldn't join the network";
    case SYNC_NO_INTERNET: return "Joined, but no internet";
    case SYNC_NO_WEATHER: return "Clock set; no weather";
  }
  return "?";
}

WeatherKind netWeather(const DateTime &now, bool timeOk) {
  if (!st.haveWeather || !timeOk) return WX_NONE;
  uint32_t t = dtSecs(now);
  if (t < st.wxAt || t - st.wxAt > STALE_S) return WX_NONE;
  return (WeatherKind)st.wxKind;
}

bool netDue(const DateTime &now, bool timeOk, uint32_t ms) {
  if (!netHasWifi()) return false;
  if (!timeOk) return !triedThisBoot || ms - lastTryMs >= RETRY_UNSET_MS;   // the internet can set the clock
  uint32_t t = dtSecs(now);
  return !st.lastTry || t < st.lastTry || t - st.lastTry >= EVERY_S;
}

bool netJoin() { return netHasWifi() && hal_wifi_connect(cr.ssid, cr.pass, 12000); }

bool netTryJoin(const char *ssid, const char *pass) {
  bool ok = hal_wifi_connect(ssid, pass, 12000);
  hal_wifi_off();
  return ok;
}

// "2026-12-10T07:43" -> minutes after midnight
static uint16_t minutesOf(const char *iso) {
  const char *t = iso ? strchr(iso, 'T') : nullptr;
  int h, m;
  if (!t || sscanf(t + 1, "%d:%d", &h, &m) != 2) return 0;
  return (uint16_t)(h * 60 + m);
}

SyncResult netSync(const DateTime &now, bool timeOk, bool &clockSet) {
  clockSet = false;
  triedThisBoot = true;
  lastTryMs = hal_millis();
  if (!netHasWifi()) return SYNC_NOT_SET;
  if (timeOk) st.lastTry = dtSecs(now);
  if (!hal_wifi_connect(cr.ssid, cr.pass, 12000)) {
    hal_wifi_off();
    saveState();
    return SYNC_NO_JOIN;
  }
  static char buf[2048];
  // where it is, and its time zone
  if (hal_http_get("http://ip-api.com/json/?fields=status,city,lat,lon,offset", buf, sizeof buf) > 0) {
    char status[16];
    jsonStr(jsonKey(buf, "status"), status, sizeof status);
    if (!strcmp(status, "success")) {
      st.lat = (float)jsonFloat(jsonKey(buf, "lat"));
      st.lon = (float)jsonFloat(jsonKey(buf, "lon"));
      st.tzOffset = (int32_t)jsonNum(jsonKey(buf, "offset"));
      jsonStr(jsonKey(buf, "city"), st.city, sizeof st.city);
      st.haveLocation = 1;
    }
  }
  // the clock: the internet's UTC, moved to the local time zone
  int64_t utc;
  bool gotTime = false;
  DateTime local = now;
  if (st.haveLocation && hal_ntp_utc(utc)) {
    int64_t l = utc + st.tzOffset;
    if (l > 0 && l < 0xFFFFFFFFLL) {
      gotTime = true;
      local = dtFromSecs((uint32_t)l);
      int64_t diff = timeOk ? l - (int64_t)dtSecs(now) : 1 << 30;
      if (diff > 2 || diff < -2) {
        hal_rtc_write(local);
        clockSet = true;
        hal_log("[net] clock set to %04d-%02d-%02d %02d:%02d:%02d (was %s by %lld s)\n", local.y, local.mo, local.d,
                local.h, local.mi, local.s, timeOk ? "off" : "unset", (long long)diff);
      }
    }
  }
  bool clockOk = gotTime || timeOk;
  // the weather
  bool gotWx = false;
  if (st.haveLocation) {
    char url[320];
    snprintf(url, sizeof url,
             "https://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f"
             "&current=temperature_2m,weather_code,is_day&daily=sunrise,sunset"
             "&temperature_unit=fahrenheit&timezone=auto&forecast_days=1",
             (double)st.lat, (double)st.lon);
    if (hal_http_get(url, buf, sizeof buf) > 0) {
      const char *cur = jsonKey(buf, "current");
      const char *code = jsonKey(cur, "weather_code"), *temp = jsonKey(cur, "temperature_2m");
      if (code && temp) {
        double f = jsonFloat(temp);
        st.tempF10 = (int16_t)(f * 10 + (f < 0 ? -0.5 : 0.5));
        st.wxCode = (uint8_t)jsonNum(code);
        st.wxKind = weatherKindOf(st.wxCode);
        st.isDay = (uint8_t)jsonNum(jsonKey(cur, "is_day"), 1);
        const char *daily = jsonKey(buf, "daily");
        char iso[24];
        if (jsonStr(jsonAt(jsonKey(daily, "sunrise"), 0), iso, sizeof iso)) st.sunriseMin = minutesOf(iso);
        if (jsonStr(jsonAt(jsonKey(daily, "sunset"), 0), iso, sizeof iso)) st.sunsetMin = minutesOf(iso);
        st.haveWeather = 1;
        st.wxAt = clockOk ? dtSecs(local) : 0;
        gotWx = clockOk;
        hal_log("[net] weather in %s: %s, %d.%d F\n", st.city, weatherName((WeatherKind)st.wxKind), st.tempF10 / 10,
                (st.tempF10 < 0 ? -st.tempF10 : st.tempF10) % 10);
      }
    }
  }
  hal_wifi_off();
  if (clockOk) {
    st.lastTry = dtSecs(local);
    if (gotWx) st.lastSync = st.lastTry;
  }
  saveState();
  if (!st.haveLocation || !clockOk) return SYNC_NO_INTERNET;
  return gotWx ? SYNC_OK : SYNC_NO_WEATHER;
}
