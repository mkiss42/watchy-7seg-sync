// Host tests, run by test/run.sh
#include "app_core.h"
#include "sync_core.h"
#include <string>
#include <vector>
using namespace core;
static int bad = 0, n = 0;
#define CHECK(x) do { n++; if (!(x)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static CodeEntry entry(const char *key, int algo, int digits) {
  CodeEntry e = {}; e.keyLen = strlen(key); memcpy(e.key, key, e.keyLen); e.algo = algo; e.digits = digits; e.period = 30; return e; }
static int w6(char) { return 6; }
static int wv(char c) { return c == 'i' || c == 'l' || c == ' ' ? 4 : c == 'm' || c == 'W' ? 14 : 9; }

int main() {
  // RFC 6238, appendix B: every published value
  CodeEntry a = entry("12345678901234567890", 1, 8), b = entry("12345678901234567890123456789012", 2, 8),
            c = entry("1234567890123456789012345678901234567890123456789012345678901234", 5, 8);
  struct { int64_t t; uint32_t v1, v2, v5; } rfc[] = {
      {59, 94287082, 46119246, 90693936}, {1111111109, 7081804, 68084774, 25091201}, {1111111111, 14050471, 67062674, 99943326},
      {1234567890, 89005924, 91819424, 93441116}, {2000000000, 69279037, 90698825, 38618901}, {20000000000, 65353130, 77737706, 47863826}};
  for (auto &r : rfc) CHECK(totp(a, r.t) == r.v1 && totp(b, r.t) == r.v2 && totp(c, r.t) == r.v5);
  // RFC 2202 / 4231: key longer than a block
  uint8_t key[131], h[64]; memset(key, 0xaa, sizeof key); const char *m = "Test Using Larger Than Block-Size Key - Hash Key First";
  hmac<Sha1>(key, 80, (const uint8_t *)m, strlen(m), h); CHECK(h[0] == 0xaa && h[1] == 0x4a && h[2] == 0xe5 && h[19] == 0x12);
  hmac<Sha256>(key, 131, (const uint8_t *)m, strlen(m), h); CHECK(h[0] == 0x60 && h[1] == 0xe4 && h[31] == 0x54);
  hmac<Sha512>(key, 131, (const uint8_t *)m, strlen(m), h); CHECK(h[0] == 0x80 && h[1] == 0xb2 && h[63] == 0x98);

  // adding codes
  CodeEntry e;
  CHECK(!parseCode("GEZD GNBV gy3t-qojq GEZDGNBVGY3TQOJQ", "Mail", e) && e.keyLen == 20 && !memcmp(e.key, a.key, 20) && !strcmp(e.name, "Mail"));
  CHECK(!parseCode("otpauth://totp/ACME%20Co:jo@x.org?secret=GEZDGNBVGY3TQOJQ&issuer=ACME%20Co&algorithm=SHA256&digits=8&period=60", "", e));
  CHECK(!strcmp(e.name, "ACME Co:jo@x.org") && e.algo == 2 && e.digits == 8 && e.period == 60 && e.keyLen == 10);
  CHECK(parseCode("otpauth://hotp/x?secret=GEZD&counter=1", "", e)); CHECK(parseCode("not a key!", "x", e)); CHECK(parseCode("", "x", e));
  CHECK(parseCode("GEZDGNBV", "", e)); CHECK(parseCode("otpauth://totp/x?secret=GEZD&period=0", "", e)); CHECK(parseCode("otpauth://totp/x?secret=GEZD&digits=99", "", e));
  CHECK(parseCode(std::string(500, 'A').c_str(), "x", e)); CHECK(!parseCode("GEZDGNBV", "a name that is far too long to fit", e) && strlen(e.name) == 24);

  // alarms: minute 0 was a Thursday
  const int64_t fri = (int64_t)20818 * 1440; // 2026-12-31 is a Thursday
  CHECK(weekday(0) == 4 && weekday(fri) == 4);
  Alarm al[2] = {{7, 30, 0x3E, true}, {9, 0, 0, false}}; // Mon-Fri
  CHECK(alarmAt(al[0], fri + 450)); CHECK(!alarmAt(al[0], fri + 451)); CHECK(!alarmAt(al[0], fri + 2 * 1440 + 450)); // Saturday
  CHECK(nextAlarm(al, 2, fri) == fri + 450);
  CHECK(nextAlarm(al, 2, fri + 1440 + 450) == fri + 4 * 1440 + 450); // Friday 7:30 -> Monday
  al[0].on = false; CHECK(!nextAlarm(al, 2, fri));
  al[0] = {7, 30, 1 << 4, true}; CHECK(nextAlarm(al, 2, fri + 450) == fri + 7 * 1440 + 450); // same day next week
  // chimes
  CHECK(chimeAt(fri + 720, CHIME_QUARTER, false) == Chime::Long); CHECK(chimeAt(fri + 735, CHIME_QUARTER, false) == Chime::Short);
  CHECK(chimeAt(fri + 736, CHIME_QUARTER, false) == Chime::None); CHECK(chimeAt(fri + 735, CHIME_HOUR, false) == Chime::None);
  CHECK(chimeAt(fri + 720, CHIME_OFF, false) == Chime::None);
  CHECK(chimeAt(fri + 180, CHIME_QUARTER, true) == Chime::None && chimeAt(fri + 180, CHIME_QUARTER, false) == Chime::Long && chimeAt(fri + 420, CHIME_QUARTER, true) == Chime::Long);

  // timer and stopwatch
  Timer t = {60000, 0, 0};
  t.start(1000); CHECK(t.running() && t.left(31000) == 30000); t.pause(31000); CHECK(!t.running() && t.left(99999) == 30000);
  t.start(100000); CHECK(t.left(120000) == 10000 && t.left(999999) == 0); t.reset(); CHECK(!t.running() && !t.left(0));
  Stopwatch s = {}; s.toggle(1000); CHECK(s.ms(3500) == 2500); s.toggle(4000); CHECK(s.ms(9999) == 3000); s.toggle(10000); CHECK(s.ms(10500) == 3500); s.reset(); CHECK(!s.ms(1));

  // steps
  Steps st = {}; CHECK(!st.roll(100, 0)); st.base = 500; CHECK(st.today(700) == 1200);
  CHECK(st.roll(101, 700) && st.past[0] == 1200 && st.today(0) == 0); CHECK(!st.roll(101, 50));
  CHECK(st.roll(104, 50) && st.past[0] == 0 && st.past[1] == 0 && st.past[2] == 50 && st.past[3] == 1200); // two days switched off
  CHECK(!st.roll(103, 5)); CHECK(st.roll(200, 5)); for (uint32_t x : st.past) CHECK(!x);

  // drift: a clock 100 s a day slow, corrected after the first measurement
  Drift d = {}; const int64_t T = 1800000000; d.learn(T + 86400 - 100, T + 86400, T); CHECK(fabs(d.ppm - 1157.4) < 1);
  int moved = 0; for (int i = 0; i < 1440; i++) moved += d.advance(60); CHECK(moved == 100 || moved == 99);
  d.learn(T + 2 * 86400, T + 2 * 86400, T + 86400); CHECK(fabs(d.ppm - 1157.4) < 1); // spot on: keep the correction
  d.learn(T, T + 3600, T); CHECK(fabs(d.ppm - 1157.4) < 1);  // too short to judge
  d.learn(5, T, 0); CHECK(fabs(d.ppm - 1157.4) < 1);

  // words
  char w[3][12]; wordsForMinute(0, 0, w); CHECK(!strcmp(w[0], "twelve") && !strcmp(w[1], "o'clock") && !w[2][0]);
  wordsForMinute(13, 5, w); CHECK(!strcmp(w[0], "one") && !strcmp(w[1], "oh") && !strcmp(w[2], "five"));
  wordsForMinute(23, 59, w); CHECK(!strcmp(w[0], "eleven") && !strcmp(w[1], "fifty") && !strcmp(w[2], "nine"));

  // reader: pages join up with no text lost, forwards and backwards
  std::string text; srand(3);
  for (int i = 0; i < 900; i++) { int k = 1 + rand() % 11; if (i % 97 == 5) k = 70; for (int j = 0; j < k; j++) text += "ilmWaeou"[rand() % 8]; text += i % 31 ? " " : "\n\n"; }
  auto flat = [](const std::string &x) { std::string o; for (char q : x) if (q != ' ' && q != '\n') o += q; return o; };
  for (auto width : {w6, wv}) for (int rows : {9, 18}) {
    std::vector<size_t> starts; std::string seen; size_t at = 0;
    while (at < text.size()) {
      starts.push_back(at);
      size_t used = layoutPage(text.data() + at, text.size() - at, 194, rows, width, [&](int r, const char *l) {
        CHECK(r < rows); int px = 0; for (const char *p = l; *p; p++) px += width(*p); CHECK(px <= 194); seen += l; });
      CHECK(used > 0); if (!used) break; at += used;
    }
    CHECK(at == text.size()); CHECK(flat(seen) == flat(text));
    for (size_t i = 1; i < starts.size(); i++) CHECK(previousPage(text.data(), starts[i], 194, rows, width) == starts[i - 1]);
  }
  std::string got; const char *u = "\xEF\xBB\xBF\xE2\x80\x9Cna\xC3\xAFve\xE2\x80\x9D \xE2\x80\x94 \xC5\x91\xE2\x80\xA6 \xF0\x9F\x98\x80 \xC3";
  layoutPage(u, strlen(u), 999, 1, w6, [&](int, const char *l) { got = l; }); CHECK(got == "\"naive\" -- o... ? ?");
  for (int i = 0; i < 100000; i++) { char r[40]; for (char &q : r) q = rand(); size_t used = layoutPage(r, 40, 30, 3, w6, [](int, const char *) {}); CHECK(used > 0 && used <= 40); if (bad) break; }
  printf("%d app checks, %d failed\n", n, bad);
  return bad != 0;
}
