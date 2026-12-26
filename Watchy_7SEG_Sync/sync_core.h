// Pure logic for the sync engine: no Arduino or ESP-IDF calls, so it is unit
// tested on a normal computer (see test/host).
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace core {

// ---------------------------------------------------------------- calendar

// Days since 1970-01-01 for a proleptic Gregorian date.
inline int64_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + doe - 719468;
}

// Seconds since 1970, or 0 when any field is out of range.
inline int64_t toEpoch(int y, int mo, int d, int h, int mi, int s) {
  if (y < 1970 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 ||
      h > 23 || mi < 0 || mi > 59 || s < 0 || s > 60)
    return 0;
  return daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
}

// A time earlier than this cannot be right: this code did not exist yet.
constexpr int64_t EARLIEST = 1798156800; // 2026-12-25
constexpr int64_t LATEST = 4070908800;   // 2099-01-01
inline bool plausible(int64_t t) { return t >= EARLIEST && t < LATEST; }

// "Thu, 25 Dec 2026 23:59:00 GMT" (an HTTP Date header) -> epoch, 0 if bad.
inline int64_t parseHttpDate(const char *s) {
  const char *c = s ? strchr(s, ',') : nullptr;
  if (!c) return 0;
  int d, y, h, mi, sec;
  char mon[4] = "";
  if (sscanf(c + 1, "%d %3s %d %d:%d:%d", &d, mon, &y, &h, &mi, &sec) != 6)
    return 0;
  const char *all = "JanFebMarAprMayJunJulAugSepOctNovDec";
  const char *p = strstr(all, mon);
  if (strlen(mon) != 3 || !p || (p - all) % 3) return 0;
  return toEpoch(y, (int)(p - all) / 3 + 1, d, h, mi, sec);
}

// UTC offset in seconds at time t for a POSIX TZ string such as
// "PST8PDT,M3.2.0,M11.1.0". Leaves the process time zone unset (= UTC),
// which is what Watchy's v3 clock code relies on.
inline bool posixTzOffset(const char *tz, int64_t t, long &offset) {
  if (!tz || strlen(tz) < 4) return false;
  bool digit = false;
  for (const char *p = tz; *p; p++) digit |= (*p >= '0' && *p <= '9');
  if (!digit) return false;
  setenv("TZ", tz, 1);
  tzset();
  time_t tt = (time_t)t;
  struct tm lt;
  localtime_r(&tt, &lt);
  int64_t local = toEpoch(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
                          lt.tm_hour, lt.tm_min, lt.tm_sec);
  unsetenv("TZ");
  tzset();
  long o = (long)(local - t);
  if (!local || o < -12 * 3600 || o > 14 * 3600) return false;
  offset = o;
  return true;
}

// ------------------------------------------------------------ Wi-Fi beacons

struct Beacon {
  uint8_t bssid[6];
  int8_t rssi;
  uint8_t channel;
  bool open;
  char ssid[33];
  char country[3];   // from the Country element, "" if absent
  int64_t advUtc;    // from the Time Advertisement element, 0 if absent
  uint64_t tsfUs;    // access point uptime counter, in microseconds
  char tz[48];       // from the Time Zone element, "" if absent
};

inline uint64_t le(const uint8_t *p, int n) {
  uint64_t v = 0;
  for (int i = n - 1; i >= 0; i--) v = (v << 8) | p[i];
  return v;
}

// Parses an 802.11 beacon or probe response. `len` excludes the FCS.
inline bool parseBeacon(const uint8_t *f, size_t len, Beacon &b) {
  if (len < 36) return false;
  if (f[0] != 0x80 && f[0] != 0x50) return false;
  memset(&b, 0, sizeof b);
  memcpy(b.bssid, f + 16, 6);
  b.tsfUs = le(f + 24, 8);
  uint16_t cap = (uint16_t)le(f + 34, 2);
  if (!(cap & 1)) return false; // not an infrastructure access point
  b.open = !(cap & 0x10);
  size_t i = 36;
  while (i + 2 <= len) {
    uint8_t id = f[i], n = f[i + 1];
    const uint8_t *d = f + i + 2;
    if (i + 2 + n > len) break;
    if (id == 0 && n <= 32) {
      memcpy(b.ssid, d, n);
      b.ssid[n] = 0;
    } else if (id == 3 && n == 1) {
      b.channel = d[0];
    } else if (id == 7 && n >= 2) {
      if (d[0] >= 'A' && d[0] <= 'Z' && d[1] >= 'A' && d[1] <= 'Z' &&
          !(d[0] == 'X' && d[1] == 'X')) {
        b.country[0] = d[0];
        b.country[1] = d[1];
      }
    } else if (id == 69 && n >= 11 && d[0] == 2) {
      b.advUtc = toEpoch((int)le(d + 1, 2), d[3], d[4], d[5], d[6], d[7]);
    } else if (id == 98 && n > 0 && n < sizeof b.tz) {
      memcpy(b.tz, d, n);
      b.tz[n] = 0;
    }
    i += 2 + n;
  }
  return true;
}

// The standard says a Time Advertisement holds the UTC time at which the
// access point's TSF counter was zero. hostapd, which most routers use, puts
// the current time there instead. Pick whichever reading fits our own clock;
// if our clock is unset, assume hostapd.
inline int64_t beaconUtc(const Beacon &b, int64_t clockUtc) {
  int64_t asNow = plausible(b.advUtc) ? b.advUtc : 0;
  int64_t asZero = b.advUtc ? b.advUtc + (int64_t)(b.tsfUs / 1000000) : 0;
  if (!plausible(asZero)) asZero = 0;
  if (!asNow || !asZero) return asNow ? asNow : asZero;
  if (!plausible(clockUtc)) return asNow;
  return llabs(asZero - clockUtc) < llabs(asNow - clockUtc) ? asZero : asNow;
}

// Locally administered addresses are random or virtual, so no database has them.
inline bool globalMac(const uint8_t *m) { return !(m[0] & 0x03); }

// Networks whose owner opted out of location services, and hidden networks,
// must not be used for positioning.
inline bool usableForLocation(const Beacon &b) {
  size_t n = strlen(b.ssid);
  if (!n || !globalMac(b.bssid)) return false;
  if (n >= 6 && !strcmp(b.ssid + n - 6, "_nomap")) return false;
  return !strstr(b.ssid, "_optout");
}

constexpr int MAX_APS = 40;
struct ApList {
  Beacon ap[MAX_APS];
  int count = 0;

  void add(const Beacon &b) {
    int weakest = 0;
    for (int i = 0; i < count; i++) {
      if (!memcmp(ap[i].bssid, b.bssid, 6)) {
        Beacon &o = ap[i];
        if (b.rssi > o.rssi) o.rssi = b.rssi;
        if (!o.ssid[0]) memcpy(o.ssid, b.ssid, sizeof o.ssid);
        if (!o.country[0]) memcpy(o.country, b.country, sizeof o.country);
        if (b.advUtc) { o.advUtc = b.advUtc; o.tsfUs = b.tsfUs; }
        if (b.tz[0]) memcpy(o.tz, b.tz, sizeof o.tz);
        return;
      }
      if (ap[i].rssi < ap[weakest].rssi) weakest = i;
    }
    if (count < MAX_APS) ap[count++] = b;
    else if (b.rssi > ap[weakest].rssi) ap[weakest] = b;
  }

  void sortByStrength() {
    for (int i = 1; i < count; i++) {
      Beacon t = ap[i];
      int j = i;
      for (; j > 0 && ap[j - 1].rssi < t.rssi; j--) ap[j] = ap[j - 1];
      ap[j] = t;
    }
  }

  // Majority vote, because cheap routers often ship with the wrong country.
  bool country(char out[3]) const {
    int best = 0;
    for (int i = 0; i < count; i++) {
      if (!ap[i].country[0]) continue;
      int n = 0;
      for (int j = 0; j < count; j++) n += !strcmp(ap[i].country, ap[j].country);
      if (n > best) { best = n; memcpy(out, ap[i].country, 3); }
    }
    return best > 0;
  }
};

// --------------------------------------------------- Bluetooth broadcasts

struct BleTime {
  int64_t t = 0;
  bool isLocal = false; // the broadcast carries wall-clock time, not UTC
};

// Payload of the standard Current Time characteristic (7+ bytes used).
inline int64_t parseCurrentTime(const uint8_t *d, size_t n) {
  if (n < 7) return 0;
  return toEpoch((int)le(d, 2), d[2], d[3], d[4], d[5], d[6]);
}

// Size in bytes of BTHome v2 objects that can precede a timestamp (0x50).
inline int bthomeSize(uint8_t id) {
  static const struct { uint8_t from, to, size; } T[] = {
      {0x00, 0x01, 1}, {0x02, 0x03, 2}, {0x04, 0x05, 3}, {0x06, 0x08, 2},
      {0x09, 0x09, 1}, {0x0A, 0x0B, 3}, {0x0C, 0x0E, 2}, {0x0F, 0x11, 1},
      {0x12, 0x14, 2}, {0x15, 0x2F, 1}, {0x3A, 0x3A, 1}, {0x3C, 0x3D, 2},
      {0x3E, 0x3E, 4}, {0x3F, 0x41, 2}, {0x42, 0x42, 3}, {0x43, 0x45, 2},
      {0x46, 0x46, 1}, {0x47, 0x4A, 2}, {0x4B, 0x4B, 3}, {0x4C, 0x50, 4}};
  for (auto &e : T)
    if (id >= e.from && id <= e.to) return e.size;
  return 0;
}

// Looks for a time in a raw advertisement: Current Time Service data (0x1805)
// or an unencrypted BTHome v2 timestamp (0xFCD2).
inline bool parseBleAdvert(const uint8_t *p, size_t len, BleTime &out) {
  size_t i = 0;
  while (i + 1 < len) {
    uint8_t n = p[i];
    if (!n || i + 1 + n > len) break;
    if (p[i + 1] == 0x16 && n >= 4) {
      uint16_t uuid = (uint16_t)le(p + i + 2, 2);
      const uint8_t *d = p + i + 4;
      size_t dn = n - 3;
      if (uuid == 0x1805) {
        int64_t t = parseCurrentTime(d, dn);
        if (plausible(t)) { out.t = t; out.isLocal = true; return true; }
      } else if (uuid == 0xFCD2 && (d[0] >> 5) == 2 && !(d[0] & 1)) {
        size_t k = 1;
        while (k < dn) {
          uint8_t id = d[k++];
          int sz = bthomeSize(id);
          if (!sz || k + sz > dn) break;
          if (id == 0x50) {
            int64_t t = (int64_t)le(d + k, 4);
            if (plausible(t)) { out.t = t; out.isLocal = false; return true; }
          }
          k += sz;
        }
      }
    }
    i += 1 + n;
  }
  return false;
}

// ------------------------------------------------------------ phone replies

// True once `s` holds one complete JSON object. Phone replies arrive in
// pieces, and a piece may happen to end in "}".
inline bool jsonComplete(const char *s, size_t n) {
  int depth = 0;
  bool str = false, esc = false;
  for (size_t i = 0; i < n; i++) {
    char c = s[i];
    if (esc) { esc = false; continue; }
    if (str) {
      if (c == '\\') esc = true;
      else if (c == '"') str = false;
      continue;
    }
    if (c == '"') str = true;
    else if (c == '{') depth++;
    else if (c == '}' && --depth == 0) return true;
  }
  return false;
}

// Value of the LAST "key": number in the text. Searching from the end matters:
// the reply starts with settings we have no business reading.
inline bool jsonNumber(const char *s, const char *key, double &out) {
  char pat[24];
  snprintf(pat, sizeof pat, "\"%s\"", key);
  const char *hit = nullptr;
  for (const char *p = s; (p = strstr(p, pat)); p++) hit = p;
  if (!hit) return false;
  hit += strlen(pat);
  while (*hit == ' ' || *hit == ':') hit++;
  char *end;
  double v = strtod(hit, &end);
  if (end == hit) return false;
  out = v;
  return true;
}

inline bool jsonString(const char *s, const char *key, char *out, size_t cap) {
  char pat[24];
  snprintf(pat, sizeof pat, "\"%s\"", key);
  const char *p = strstr(s, pat);
  if (!p) return false;
  p += strlen(pat);
  while (*p == ' ' || *p == ':') p++;
  if (*p++ != '"') return false;
  size_t n = 0;
  while (*p && *p != '"' && n + 1 < cap) out[n++] = *p++;
  out[n] = 0;
  return n > 0;
}

// ---------------------------------------------------------------- location

inline bool validFix(double lat, double lon) {
  return fabs(lat) <= 90 && fabs(lon) <= 180 && !(lat == 0 && lon == 0);
}

inline float distanceKm(float la1, float lo1, float la2, float lo2) {
  const float r = 0.01745329f;
  float a = sinf((la2 - la1) * r / 2), b = sinf((lo2 - lo1) * r / 2);
  float h = a * a + cosf(la1 * r) * cosf(la2 * r) * b * b;
  return 12742.0f * asinf(sqrtf(h > 1 ? 1 : h));
}

// Offline memory: each online fix is stored with fingerprints of the access
// points seen there, so the watch can recognise the place later with no
// connection at all.
constexpr int PLACE_KEYS = 8, MAX_PLACES = 24, MATCH_KEYS = 2;
struct Place {
  float lat, lon;
  uint32_t used; // 0 = empty slot, otherwise larger = more recent
  uint32_t key[PLACE_KEYS];
  char name[16];
};

inline uint32_t macKey(const uint8_t *m) {
  uint32_t h = 2166136261u;
  for (int i = 0; i < 6; i++) h = (h ^ m[i]) * 16777619u;
  return h ? h : 1;
}

struct PlaceBook {
  Place p[MAX_PLACES];
  void clear() { memset(p, 0, sizeof p); }

  static int fingerprint(const ApList &l, uint32_t out[PLACE_KEYS]) {
    int n = 0;
    for (int i = 0; i < l.count && n < PLACE_KEYS; i++)
      if (usableForLocation(l.ap[i])) out[n++] = macKey(l.ap[i].bssid);
    return n;
  }

  // Index of the best match, or -1. Compares against every AP in range.
  int find(const ApList &l) const {
    int best = -1, bestN = MATCH_KEYS - 1;
    for (int i = 0; i < MAX_PLACES; i++) {
      if (!p[i].used) continue;
      int n = 0;
      for (int k = 0; k < PLACE_KEYS; k++) {
        if (!p[i].key[k]) continue;
        for (int a = 0; a < l.count; a++)
          if (usableForLocation(l.ap[a]) && macKey(l.ap[a].bssid) == p[i].key[k]) {
            n++;
            break;
          }
      }
      if (n > bestN) { bestN = n; best = i; }
    }
    return best;
  }

  // Expects a list sorted by strength. Returns false if too few APs to be useful.
  bool learn(const ApList &l, float lat, float lon, const char *name) {
    uint32_t keys[PLACE_KEYS] = {0};
    if (fingerprint(l, keys) < MATCH_KEYS) return false;
    int slot = find(l);
    if (slot >= 0 && distanceKm(lat, lon, p[slot].lat, p[slot].lon) > 1.0f)
      p[slot].used = 0; // those access points have moved house
    uint32_t newest = 0;
    int oldest = 0;
    for (int i = 0; i < MAX_PLACES; i++) {
      if (p[i].used > newest) newest = p[i].used;
      if (p[i].used < p[oldest].used) oldest = i;
    }
    if (slot < 0) slot = oldest;
    Place &q = p[slot];
    memset(&q, 0, sizeof q);
    q.lat = lat;
    q.lon = lon;
    q.used = newest + 1;
    memcpy(q.key, keys, sizeof keys);
    if (name) snprintf(q.name, sizeof q.name, "%s", name);
    return true;
  }
};

// --------------------------------------------------------- choosing a time

enum class Trust : uint8_t { None, Weak, Good };

// Weak times (broadcast by strangers' devices, or a login page's clock) may be
// wrong, so they only replace our clock if it has had no good sync in 30 days.
// Even a poor watch crystal drifts just a couple of minutes in that time.
inline bool shouldApply(Trust trust, int64_t newUtc, int64_t clockUtc,
                        int64_t lastGoodUtc) {
  if (trust == Trust::None || !plausible(newUtc)) return false;
  if (trust == Trust::Good) return true;
  bool ours = plausible(clockUtc) && plausible(lastGoodUtc) &&
              clockUtc >= lastGoodUtc && clockUtc - lastGoodUtc < 30 * 86400;
  return !ours;
}

} // namespace core
