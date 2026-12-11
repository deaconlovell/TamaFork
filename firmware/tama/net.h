// Wi-Fi, the clock from the internet, and the weather (spec 20.1, 20.2). Pure C++ behind hal.h:
// tested on the desktop with pretend networks.
//
// Wi-Fi is off unless a sync runs. A sync joins the saved network, asks ip-api.com roughly where
// it is (city, latitude and longitude, and the time zone's offset: Ber picked "guess from the
// internet"), sets the clock from SNTP (UTC + that offset), fetches the weather from Open-Meteo
// in °F, and turns Wi-Fi off again. Syncs run every 3 hours with the screen off (they take a few
// seconds and would freeze the screen), and when Ber asks in Settings > Wi-Fi.
#pragma once
#include <stdint.h>
#include "clock.h"

enum WeatherKind : uint8_t {
  WX_NONE, WX_CLEAR, WX_PARTLY, WX_CLOUDY, WX_FOG, WX_DRIZZLE, WX_RAIN, WX_SNOW, WX_STORM, WX_COUNT
};

struct NetState {
  uint8_t version;
  uint8_t haveLocation, haveWeather;
  uint8_t wxKind;            // WeatherKind
  uint8_t wxCode;            // the WMO code Open-Meteo gave
  uint8_t isDay;
  int16_t tempF10;           // °F x 10
  int32_t tzOffset;          // seconds east of UTC, from the location
  float lat, lon;
  uint32_t lastTry, lastSync;   // dtSecs() (local) of the last attempt and the last success, 0 = never
  uint32_t wxAt;             // dtSecs() when the weather was fetched
  uint16_t sunriseMin, sunsetMin;   // minutes after midnight, local; 0 = unknown
  char city[24];
};

enum SyncResult : uint8_t { SYNC_OK, SYNC_NOT_SET, SYNC_NO_JOIN, SYNC_NO_INTERNET, SYNC_NO_WEATHER };

void netBegin();                            // load what was saved
bool netHasWifi();                          // a network is saved
const char *netSsid();                      // "" if none
void netSetWifi(const char *ssid, const char *pass);
void netForget();                           // forget the network (and keep the last weather)
const NetState &netState();

// Join, locate, set the clock, fetch the weather, Wi-Fi off. Blocks for a few seconds.
// clockSet: the clock was changed (the app should re-read it).
SyncResult netSync(const DateTime &now, bool timeOk, bool &clockSet);
// Join the saved network and leave Wi-Fi on (the music sync); the caller turns it off.
bool netJoin();
// Just try joining (Settings, after the password is typed); Wi-Fi goes off again.
bool netTryJoin(const char *ssid, const char *pass);
// Time for an automatic sync: a network is saved and 3 hours have passed since the last try
// (30 minutes, while the clock isn't set).
bool netDue(const DateTime &now, bool timeOk, uint32_t ms);
const char *syncResultText(SyncResult r);
// The weather now: WX_NONE when there's none, or it's more than 12 hours old.
WeatherKind netWeather(const DateTime &now, bool timeOk);
WeatherKind weatherKindOf(int wmoCode);
const char *weatherName(WeatherKind k);    // "Clear", "Rain" ...
