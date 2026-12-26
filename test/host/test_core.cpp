// Host tests, run by test/run.sh
#include "sync_core.h"
#include <string>
#include <vector>
using namespace core;
static int bad = 0, n = 0;
#define CHECK(x) do { n++; if (!(x)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
typedef std::vector<uint8_t> V;

static void ie(V &f, uint8_t id, V d) { f.push_back(id); f.push_back(d.size()); f.insert(f.end(), d.begin(), d.end()); }
static V str(const char *s) { return V(s, s + strlen(s)); }
static V beacon(uint8_t last, const char *ssid, bool open = true, uint64_t tsf = 0) {
  V f(24, 0);
  f[0] = 0x80;
  uint8_t mac[] = {0x3c, 0x37, 0x86, 1, 2, last};
  memcpy(&f[16], mac, 6);
  for (int i = 0; i < 8; i++) f.push_back(tsf >> (8 * i));
  f.push_back(100); f.push_back(0);
  f.push_back(open ? 0x01 : 0x11); f.push_back(0);
  ie(f, 0, str(ssid));
  ie(f, 3, {6});
  return f;
}
// Byte layout copied from hostapd's hostapd_update_time_adv()
static V timeAdv(int y, int mo, int d, int h, int mi, int s) {
  return {2, (uint8_t)y, (uint8_t)(y >> 8), (uint8_t)mo, (uint8_t)d, (uint8_t)h, (uint8_t)mi, (uint8_t)s, 0, 0, 0, 0, 0, 0, 0, 0, 7};
}
static Beacon parse(const V &f) { Beacon b; CHECK(parseBeacon(f.data(), f.size(), b)); return b; }
static ApList area(int first, int count) {
  ApList l;
  for (int i = 0; i < count; i++) { Beacon b = parse(beacon(first + i, "net")); b.rssi = -40 - i; l.add(b); }
  return l;
}

int main() {
  const int64_t T = 1800000000; // 2027-01-15 08:00:00 UTC
  // calendar
  CHECK(toEpoch(2027, 1, 15, 8, 0, 0) == T);
  CHECK(toEpoch(2024, 2, 29, 0, 0, 0) == 1709164800);
  CHECK(toEpoch(2026, 12, 25, 0, 0, 0) == EARLIEST);
  CHECK(toEpoch(2099, 1, 1, 0, 0, 0) == LATEST);
  CHECK(!toEpoch(2027, 13, 1, 0, 0, 0));
  CHECK(!plausible(1000000000));
  // HTTP date
  CHECK(parseHttpDate("Fri, 15 Jan 2027 08:00:00 GMT") == T);
  CHECK(!parseHttpDate("")); CHECK(!parseHttpDate(nullptr)); CHECK(!parseHttpDate("nonsense, x"));
  // time zones, both sides of daylight saving
  long o = 1;
  CHECK(posixTzOffset("PST8PDT,M3.2.0,M11.1.0", T, o) && o == -28800);
  CHECK(posixTzOffset("PST8PDT,M3.2.0,M11.1.0", T + 180 * 86400, o) && o == -25200);
  CHECK(posixTzOffset("IST-5:30", T, o) && o == 19800);
  CHECK(!posixTzOffset("", T, o)); CHECK(!posixTzOffset("Etc/UTC", T, o));
  CHECK(!getenv("TZ"));

  // beacons
  V f = beacon(9, "Cafe", true, 5000000);
  ie(f, 7, {'U', 'S', ' ', 1, 11, 30});
  ie(f, 69, timeAdv(2027, 1, 15, 8, 0, 0));
  ie(f, 98, str("PST8PDT,M3.2.0,M11.1.0"));
  Beacon b = parse(f);
  CHECK(!strcmp(b.ssid, "Cafe") && b.open && b.channel == 6);
  CHECK(!strcmp(b.country, "US") && b.advUtc == T && !strcmp(b.tz, "PST8PDT,M3.2.0,M11.1.0"));
  CHECK(!parse(beacon(1, "x", false)).open);
  // an access point up 10 days: "now" and "time at zero" readings differ
  b.tsfUs = 864000ull * 1000000;
  CHECK(beaconUtc(b, 0) == T);
  CHECK(beaconUtc(b, T + 60) == T);
  CHECK(beaconUtc(b, T + 864000 - 60) == T + 864000);
  // phone and laptop frames (probe requests, data) are refused
  for (int t : {0x40, 0x08, 0xD0, 0x00}) { V g = f; g[0] = t; Beacon q; CHECK(!parseBeacon(g.data(), g.size(), q)); }
  // every truncation and lots of corruption must be safe (run with ASan)
  for (size_t k = 0; k <= f.size(); k++) { V g(f.begin(), f.begin() + k); Beacon q; parseBeacon(g.data(), g.size(), q); }
  srand(1);
  for (int k = 0; k < 200000; k++) { V g = f; for (int j = 0; j < 4; j++) g[24 + rand() % (g.size() - 24)] = rand(); g.resize(24 + rand() % (g.size() - 23)); Beacon q; parseBeacon(g.data(), g.size(), q); }

  // who may be used for positioning
  CHECK(usableForLocation(parse(beacon(1, "home"))));
  CHECK(!usableForLocation(parse(beacon(1, "home_nomap"))));
  CHECK(!usableForLocation(parse(beacon(1, ""))));
  V r = beacon(1, "hotspot"); r[16] |= 2; CHECK(!usableForLocation(parse(r)));

  // list keeps the strongest and merges repeats
  ApList l;
  for (int i = 0; i < 60; i++) { Beacon x = parse(beacon(i, "n")); x.rssi = -90 + i; l.add(x); }
  CHECK(l.count == MAX_APS);
  l.sortByStrength();
  CHECK(l.ap[0].rssi == -31 && l.ap[MAX_APS - 1].rssi == -70);
  Beacon again = parse(beacon(59, "n")); again.rssi = -20; l.add(again);
  CHECK(l.count == MAX_APS && l.ap[0].rssi == -20);
  // country vote
  ApList c; char cc[3] = "";
  CHECK(!c.country(cc));
  for (int i = 0; i < 3; i++) { Beacon x = parse(beacon(i, "n")); strcpy(x.country, i ? "DE" : "US"); c.add(x); }
  CHECK(c.country(cc) && !strcmp(cc, "DE"));

  // Bluetooth broadcasts
  BleTime t;
  V cts = {2, 1, 6, 13, 0x16, 0x05, 0x18, 0xEB, 0x07, 1, 15, 8, 0, 0, 5, 0, 0};
  CHECK(parseBleAdvert(cts.data(), cts.size(), t) && t.t == T && t.isLocal);
  V bt = {2, 1, 6, 14, 0x16, 0xD2, 0xFC, 0x40, 0x01, 0x64, 0x02, 0xCA, 0x09, 0x50, 0x00, 0xD2, 0x49, 0x6B};
  CHECK(parseBleAdvert(bt.data(), bt.size(), t) && t.t == T && !t.isLocal);
  bt[7] |= 1; CHECK(!parseBleAdvert(bt.data(), bt.size(), t)); // encrypted
  for (int k = 0; k < 200000; k++) { V g = (k & 1) ? cts : bt; for (int j = 0; j < 3; j++) g[rand() % g.size()] = rand(); g.resize(rand() % (g.size() + 1)); parseBleAdvert(g.data(), g.size(), t); }
  CHECK(!parseCurrentTime(cts.data(), 3));

  // phone replies, in the companion app's own format
  const char *cfg = "{ \"hassUrl\": \"http://a/}\", \"hassTkn\": \"k\\\"}\", \"entities\": [{\"name\":\"time\",\"key\":\"x\"}], \"totp\": [{\"name\":\"a\",\"token\":\"b\"}], \"owmUnit\": \"metric\", \"tz\": -480, \"time\": 1800000000123}";
  CHECK(jsonComplete(cfg, strlen(cfg)));
  for (size_t k = 0; k < strlen(cfg); k++) CHECK(!jsonComplete(cfg, k));
  double d;
  CHECK(jsonNumber(cfg, "tz", d) && d == -480);
  CHECK(jsonNumber(cfg, "time", d) && (int64_t)(d / 1000) == T);
  const char *pos = "{ \"lat\": 45.52, \"lon\": -122.68, \"city\": \"Portland\"}"; char city[24];
  CHECK(jsonNumber(pos, "lat", d) && fabs(d - 45.52) < 1e-9);
  CHECK(jsonString(pos, "city", city, sizeof city) && !strcmp(city, "Portland"));
  CHECK(!jsonNumber("{ \"lat\": , }", "lat", d)); CHECK(!jsonNumber(pos, "alt", d));

  // remembered places
  CHECK(fabs(distanceKm(45.52f, -122.68f, 47.61f, -122.33f) - 234) < 3);
  PlaceBook pb; pb.clear();
  ApList home = area(0, 10), work = area(50, 10), faint = area(0, 1), none;
  CHECK(pb.find(home) == -1 && !pb.learn(none, 1, 1, "") && !pb.learn(faint, 1, 1, ""));
  CHECK(pb.learn(home, 45.5f, -122.6f, "Home") && pb.learn(work, 45.6f, -122.7f, "Work"));
  int h = pb.find(home), w = pb.find(work);
  CHECK(h >= 0 && w >= 0 && h != w && !strcmp(pb.p[h].name, "Home"));
  CHECK(pb.find(area(6, 4)) == h);   // only two of the remembered APs in range
  CHECK(pb.find(faint) == -1);       // one is not enough
  pb.learn(home, 45.501f, -122.6f, "Home2");
  CHECK(pb.find(home) == h && !strcmp(pb.p[h].name, "Home2"));
  pb.learn(home, 10, 10, "Moved"); // house move replaces the entry
  CHECK(fabs(pb.p[pb.find(home)].lat - 10) < 0.01);
  for (int i = 0; i < 40; i++) { ApList z; for (int j = 0; j < 4; j++) { V g = beacon(j, "z"); g[19] = 100 + i; z.add(parse(g)); } CHECK(pb.learn(z, 20, 20, "z") && pb.find(z) >= 0); }
  CHECK(pb.find(home) == -1);        // oldest was dropped once full

  // which times may replace ours
  CHECK(shouldApply(Trust::Good, T, T - 999999, T));
  CHECK(!shouldApply(Trust::None, T, 0, 0));
  CHECK(!shouldApply(Trust::Good, 5, 0, 0));
  CHECK(!shouldApply(Trust::Weak, T, T + 500, T - 86400));     // ours is fresher
  CHECK(shouldApply(Trust::Weak, T, T + 500, T - 31 * 86400)); // stale
  CHECK(shouldApply(Trust::Weak, T, 0, T - 86400));            // clock was reset
  printf("%d checks, %d failed\n", n, bad);
  return bad != 0;
}
