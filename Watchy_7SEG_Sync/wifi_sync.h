// Wi-Fi side of the sync: a passive survey of nearby access points, then
// positioning, time and weather over any connection we can get.
#pragma once
#include "sync_core.h"
#include <Arduino.h>

struct OnlineData {
  bool online = false;       // reached the real internet
  bool captive = false;      // hit a login page instead
  char via[33] = "";
  core::Trust trust = core::Trust::None;
  int64_t utc = 0;
  uint32_t at = 0;           // millis() when utc was true
  bool haveFix = false, fromIp = false;
  float lat = 0, lon = 0, accuracy = 0;
  bool haveWeather = false;
  float temperature = 0;
  int condition = 0;         // WMO weather code
  long offset = 0;           // valid when haveWeather
};

namespace wifisync {
typedef void (*Progress)(const char *);
void survey(core::ApList &out);
bool haveSavedNetwork();
// `haveFix`/`lat`/`lon` in `out` may be pre-filled from a phone.
bool viaSaved(const core::ApList &aps, const char *ntp,
              OnlineData &out, Progress say);
bool viaOpen(const core::ApList &aps, const char *ntp,
             OnlineData &out, Progress say);
void off();
} // namespace wifisync
