// Pure logic for the apps: no Arduino or ESP-IDF calls, so it is unit tested
// on a normal computer (see test/host).
#pragma once
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace core {

// ------------------------------------------------- login codes (RFC 6238)

inline uint32_t rol(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
inline uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
inline uint64_t ror64(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }

struct Sha1 {
  static constexpr int OUT = 20, BLOCK = 64;
  uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  void block(const uint8_t *p) {
    uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 16; i++)
      w[i] = (uint32_t)p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    for (int i = 0; i < 80; i++) {
      uint32_t f, k;
      if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
      else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
      else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
      else { f = b ^ c ^ d; k = 0xCA62C1D6; }
      uint32_t t = rol(a, 5) + f + e + k + w[i];
      e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
  }
  void out(uint8_t *o) const { for (int i = 0; i < OUT; i++) o[i] = h[i / 4] >> (24 - 8 * (i % 4)); }
};

struct Sha256 {
  static constexpr int OUT = 32, BLOCK = 64;
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  void block(const uint8_t *p) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64], v[8];
    for (int i = 0; i < 16; i++)
      w[i] = (uint32_t)p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++)
      w[i] = w[i - 16] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 7] +
             (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10));
    memcpy(v, h, sizeof v);
    for (int i = 0; i < 64; i++) {
      uint32_t t1 = v[7] + (ror(v[4], 6) ^ ror(v[4], 11) ^ ror(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
      uint32_t t2 = (ror(v[0], 2) ^ ror(v[0], 13) ^ ror(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
      memmove(v + 1, v, 28);
      v[4] += t1;
      v[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += v[i];
  }
  void out(uint8_t *o) const { for (int i = 0; i < OUT; i++) o[i] = h[i / 4] >> (24 - 8 * (i % 4)); }
};

struct Sha512 {
  static constexpr int OUT = 64, BLOCK = 128;
  uint64_t h[8] = {0x6a09e667f3bcc908, 0xbb67ae8584caa73b, 0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1, 0x510e527fade682d1, 0x9b05688c2b3e6c1f, 0x1f83d9abfb41bd6b, 0x5be0cd19137e2179};
  void block(const uint8_t *p) {
    static const uint64_t K[80] = {0x428a2f98d728ae22, 0x7137449123ef65cd, 0xb5c0fbcfec4d3b2f, 0xe9b5dba58189dbbc, 0x3956c25bf348b538, 0x59f111f1b605d019, 0x923f82a4af194f9b, 0xab1c5ed5da6d8118, 0xd807aa98a3030242, 0x12835b0145706fbe, 0x243185be4ee4b28c, 0x550c7dc3d5ffb4e2, 0x72be5d74f27b896f, 0x80deb1fe3b1696b1, 0x9bdc06a725c71235, 0xc19bf174cf692694, 0xe49b69c19ef14ad2, 0xefbe4786384f25e3, 0xfc19dc68b8cd5b5, 0x240ca1cc77ac9c65, 0x2de92c6f592b0275, 0x4a7484aa6ea6e483, 0x5cb0a9dcbd41fbd4, 0x76f988da831153b5, 0x983e5152ee66dfab, 0xa831c66d2db43210, 0xb00327c898fb213f, 0xbf597fc7beef0ee4, 0xc6e00bf33da88fc2, 0xd5a79147930aa725, 0x6ca6351e003826f, 0x142929670a0e6e70, 0x27b70a8546d22ffc, 0x2e1b21385c26c926, 0x4d2c6dfc5ac42aed, 0x53380d139d95b3df, 0x650a73548baf63de, 0x766a0abb3c77b2a8, 0x81c2c92e47edaee6, 0x92722c851482353b, 0xa2bfe8a14cf10364, 0xa81a664bbc423001, 0xc24b8b70d0f89791, 0xc76c51a30654be30, 0xd192e819d6ef5218, 0xd69906245565a910, 0xf40e35855771202a, 0x106aa07032bbd1b8, 0x19a4c116b8d2d0c8, 0x1e376c085141ab53, 0x2748774cdf8eeb99, 0x34b0bcb5e19b48a8, 0x391c0cb3c5c95a63, 0x4ed8aa4ae3418acb, 0x5b9cca4f7763e373, 0x682e6ff3d6b2b8a3, 0x748f82ee5defb2fc, 0x78a5636f43172f60, 0x84c87814a1f0ab72, 0x8cc702081a6439ec, 0x90befffa23631e28, 0xa4506cebde82bde9, 0xbef9a3f7b2c67915, 0xc67178f2e372532b, 0xca273eceea26619c, 0xd186b8c721c0c207, 0xeada7dd6cde0eb1e, 0xf57d4f7fee6ed178, 0x6f067aa72176fba, 0xa637dc5a2c898a6, 0x113f9804bef90dae, 0x1b710b35131c471b, 0x28db77f523047d84, 0x32caab7b40c72493, 0x3c9ebe0a15c9bebc, 0x431d67c49c100d4c, 0x4cc5d4becb3e42b6, 0x597f299cfc657e2a, 0x5fcb6fab3ad6faec, 0x6c44198c4a475817};
    uint64_t w[80], v[8];
    for (int i = 0; i < 16; i++) { w[i] = 0; for (int j = 0; j < 8; j++) w[i] = w[i] << 8 | p[8 * i + j]; }
    for (int i = 16; i < 80; i++)
      w[i] = w[i - 16] + (ror64(w[i - 15], 1) ^ ror64(w[i - 15], 8) ^ (w[i - 15] >> 7)) + w[i - 7] +
             (ror64(w[i - 2], 19) ^ ror64(w[i - 2], 61) ^ (w[i - 2] >> 6));
    memcpy(v, h, sizeof v);
    for (int i = 0; i < 80; i++) {
      uint64_t t1 = v[7] + (ror64(v[4], 14) ^ ror64(v[4], 18) ^ ror64(v[4], 41)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
      uint64_t t2 = (ror64(v[0], 28) ^ ror64(v[0], 34) ^ ror64(v[0], 39)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
      memmove(v + 1, v, 56);
      v[4] += t1;
      v[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += v[i];
  }
  void out(uint8_t *o) const { for (int i = 0; i < OUT; i++) o[i] = h[i / 8] >> (56 - 8 * (i % 8)); }
};

template <class H> void digest(const uint8_t *pre, const uint8_t *msg, size_t n, uint8_t *o) {
  // Hashes one full block `pre` followed by `msg` (or just msg if pre is null).
  H s;
  size_t total = n + (pre ? H::BLOCK : 0);
  if (pre) s.block(pre);
  while (n >= (size_t)H::BLOCK) { s.block(msg); msg += H::BLOCK; n -= H::BLOCK; }
  uint8_t b[H::BLOCK] = {0};
  memcpy(b, msg, n);
  b[n] = 0x80;
  if (n + 1 + H::BLOCK / 8 > (size_t)H::BLOCK) { s.block(b); memset(b, 0, sizeof b); }
  uint64_t bits = (uint64_t)total * 8;
  for (int i = 0; i < 8; i++) b[H::BLOCK - 1 - i] = bits >> (8 * i);
  s.block(b);
  s.out(o);
}

template <class H> void hmac(const uint8_t *key, size_t kn, const uint8_t *msg, size_t n, uint8_t *o) {
  uint8_t k[H::BLOCK] = {0}, in[H::OUT];
  if (kn > (size_t)H::BLOCK) digest<H>(nullptr, key, kn, k);
  else memcpy(k, key, kn);
  for (auto &c : k) c ^= 0x36;
  digest<H>(k, msg, n, in);
  for (auto &c : k) c ^= 0x36 ^ 0x5c;
  digest<H>(k, in, H::OUT, o);
}

constexpr int MAX_CODES = 20;
struct CodeEntry {
  char name[25];
  uint8_t key[64];
  uint8_t keyLen;
  uint8_t digits; // 6 to 8
  uint8_t algo;   // 1, 2 or 5 for SHA-1, SHA-256, SHA-512
  uint8_t period; // seconds
};

inline uint32_t totp(const CodeEntry &e, int64_t utc) {
  uint64_t c = (uint64_t)utc / e.period;
  uint8_t m[8], h[64];
  for (int i = 0; i < 8; i++) m[i] = c >> (56 - 8 * i);
  int len;
  if (e.algo == 5) { hmac<Sha512>(e.key, e.keyLen, m, 8, h); len = 64; }
  else if (e.algo == 2) { hmac<Sha256>(e.key, e.keyLen, m, 8, h); len = 32; }
  else { hmac<Sha1>(e.key, e.keyLen, m, 8, h); len = 20; }
  const uint8_t *p = h + (h[len - 1] & 15);
  uint32_t v = (p[0] & 0x7fu) << 24 | p[1] << 16 | p[2] << 8 | p[3], mod = 1;
  for (int i = 0; i < e.digits; i++) mod *= 10;
  return v % mod;
}

// Returns the number of bytes, or -1 if the text is not a valid key.
inline int base32(const char *s, uint8_t *out, int cap) {
  uint32_t acc = 0;
  int bits = 0, n = 0;
  for (; *s; s++) {
    int v, c = toupper((unsigned char)*s);
    if (c == ' ' || c == '-' || c == '=') continue;
    if (c >= 'A' && c <= 'Z') v = c - 'A';
    else if (c >= '2' && c <= '7') v = c - '2' + 26;
    else return -1;
    acc = acc << 5 | v;
    bits += 5;
    if (bits >= 8) {
      if (n == cap) return -1;
      bits -= 8;
      out[n++] = acc >> bits;
    }
  }
  return n;
}

// Printable ASCII, cut to fit. The watch fonts have nothing else.
inline void cleanName(const char *in, char *out, size_t cap) {
  size_t n = 0;
  for (; *in && n + 1 < cap; in++)
    if (*in >= 32 && *in < 127) out[n++] = *in;
  while (n && out[n - 1] == ' ') n--;
  out[n] = 0;
}

inline void urlDecode(const char *in, size_t len, char *out, size_t cap) {
  size_t n = 0;
  for (size_t i = 0; i < len && n + 1 < cap; i++) {
    if (in[i] == '%' && i + 2 < len && isxdigit((unsigned char)in[i + 1]) && isxdigit((unsigned char)in[i + 2])) {
      char h[3] = {in[i + 1], in[i + 2], 0};
      out[n++] = (char)strtol(h, nullptr, 16);
      i += 2;
    } else out[n++] = in[i];
  }
  out[n] = 0;
}

inline bool queryValue(const char *q, const char *key, char *out, size_t cap) {
  size_t k = strlen(key);
  while (q && *q) {
    const char *end = strchr(q, '&');
    size_t len = end ? (size_t)(end - q) : strlen(q);
    if (len > k && q[k] == '=' && !strncmp(q, key, k)) { urlDecode(q + k + 1, len - k - 1, out, cap); return true; }
    q = end ? end + 1 : nullptr;
  }
  return false;
}

// Accepts a bare setup key plus a name, or a full otpauth:// link (what the
// QR code contains). Returns nullptr on success, otherwise what is wrong.
inline const char *parseCode(const char *text, const char *name, CodeEntry &e) {
  memset(&e, 0, sizeof e);
  e.digits = 6; e.algo = 1; e.period = 30;
  while (*text == ' ') text++;
  char key[128] = "", label[96] = "", v[24];
  if (!strncmp(text, "otpauth://", 10)) {
    if (strncmp(text + 10, "totp/", 5)) return "Only time-based codes work";
    const char *l = text + 15, *q = strchr(l, '?');
    if (!q) return "The link has no key";
    urlDecode(l, q - l, label, sizeof label);
    q++;
    if (!queryValue(q, "secret", key, sizeof key)) return "The link has no key";
    if (queryValue(q, "digits", v, sizeof v)) e.digits = atoi(v);
    if (queryValue(q, "period", v, sizeof v)) { int p = atoi(v); e.period = p > 0 && p < 256 ? p : 0; }
    if (queryValue(q, "algorithm", v, sizeof v)) {
      if (!strcasecmp(v, "SHA1")) e.algo = 1;
      else if (!strcasecmp(v, "SHA256")) e.algo = 2;
      else if (!strcasecmp(v, "SHA512")) e.algo = 5;
      else return "Unknown algorithm";
    }
  } else {
    if (strlen(text) >= sizeof key) return "The key is too long";
    strcpy(key, text);
  }
  if (e.digits < 6 || e.digits > 8) return "Unsupported number of digits";
  if (e.period < 10) return "Unsupported period";
  int n = base32(key, e.key, sizeof e.key);
  memset(key, 0, sizeof key);
  if (n < 1) return "That is not a valid key";
  e.keyLen = n;
  cleanName(name && *name ? name : label, e.name, sizeof e.name);
  if (!e.name[0]) return "Give it a name";
  return nullptr;
}

// ------------------------------------------------------ alarms and chimes

constexpr int MAX_ALARMS = 5;
struct Alarm {
  uint8_t hour, minute;
  uint8_t days; // bit 0 = Sunday ... bit 6 = Saturday; 0 = once
  bool on;
};

// `minute` counts local minutes since 1970; that day was a Thursday.
inline int weekday(int64_t minute) { return (int)((minute / 1440 + 4) % 7); }

inline bool alarmAt(const Alarm &a, int64_t minute) {
  return a.on && minute % 1440 == a.hour * 60 + a.minute &&
         (!a.days || (a.days >> weekday(minute) & 1));
}

// Local minute of the next alarm after `now`, or 0 if none is on.
inline int64_t nextAlarm(const Alarm *a, int n, int64_t now) {
  int64_t best = 0;
  for (int i = 0; i < n; i++)
    for (int d = 0; a[i].on && d <= 7; d++) {
      int64_t t = (now / 1440 + d) * 1440 + a[i].hour * 60 + a[i].minute;
      if (t > now && alarmAt(a[i], t)) {
        if (!best || t < best) best = t;
        break;
      }
    }
  return best;
}

enum class Chime : uint8_t { None, Short, Long };
enum ChimeMode : uint8_t { CHIME_OFF, CHIME_HOUR, CHIME_QUARTER, CHIME_MODES };
inline Chime chimeAt(int64_t minute, uint8_t mode, bool quietNights) {
  int hour = (minute % 1440) / 60, m = minute % 60;
  if (mode == CHIME_OFF || (quietNights && (hour >= 23 || hour < 7))) return Chime::None;
  if (m == 0) return Chime::Long;
  return mode == CHIME_QUARTER && m % 15 == 0 ? Chime::Short : Chime::None;
}

// --------------------------------------------------- timer and stopwatch

// `now` is a millisecond counter that never jumps when the clock is set.
struct Timer {
  uint32_t setMs;
  int64_t endAt;    // 0 = not running
  uint32_t leftMs;  // while paused
  bool running() const { return endAt != 0; }
  uint32_t left(int64_t now) const { return !endAt ? leftMs : endAt > now ? (uint32_t)(endAt - now) : 0; }
  void start(int64_t now) { if (!endAt) endAt = now + (leftMs ? leftMs : setMs); }
  void pause(int64_t now) { if (endAt) { leftMs = left(now); endAt = 0; } }
  void reset() { endAt = 0; leftMs = 0; }
};

struct Stopwatch {
  int64_t startAt; // 0 = not running
  uint64_t before;
  bool running() const { return startAt != 0; }
  uint64_t ms(int64_t now) const { return before + (startAt ? now - startAt : 0); }
  void toggle(int64_t now) {
    if (startAt) { before = ms(now); startAt = 0; }
    else startAt = now ? now : 1;
  }
  void reset() { startAt = 0; before = 0; }
};

// ------------------------------------------------------------------ steps

struct Steps {
  uint32_t day;      // local days since 1970
  uint32_t base;     // counted today before the sensor was last reset
  uint32_t past[7];  // past[0] = yesterday
  uint32_t today(uint32_t sensor) const { return base + sensor; }
  // Returns true if the sensor must be reset because a new day started.
  bool roll(uint32_t now, uint32_t sensor) {
    if (now == day) return false;
    if (!day || now < day) { day = now; return false; } // first run, or clock set back
    uint32_t gap = now - day;
    for (int i = 6; i >= 0; i--)
      past[i] = i >= (int)gap ? past[i - gap] : 0;
    if (gap <= 7) past[gap - 1] = today(sensor);
    base = 0;
    day = now;
    return true;
  }
};

// ------------------------------------------------------------ clock drift

// The v3 clock has no quartz behind it, so measure how fast it runs between
// two good syncs and correct for that in between.
struct Drift {
  float ppm;    // positive = our clock runs slow
  float owed;   // seconds of correction not yet applied
  void learn(int64_t ourUtc, int64_t trueUtc, int64_t lastSync) {
    owed = 0;
    int64_t span = trueUtc - lastSync;
    if (lastSync <= 0 || span < 12 * 3600 || span > 90 * 86400LL) return;
    float seen = (float)(trueUtc - ourUtc) * 1e6f / span; // left over after correcting
    float sum = ppm + seen;
    if (sum > -30000 && sum < 30000) ppm = sum;
  }
  // Whole seconds to add to the clock after `seconds` more have passed.
  int advance(uint32_t seconds) {
    owed += seconds * ppm / 1e6f;
    int s = (int)owed;
    owed -= s;
    return s;
  }
};

// ----------------------------------------------------------------- words

inline void wordsForMinute(int hour, int minute, char out[3][12]) {
  static const char *ones[] = {"", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
  static const char *tens[] = {"", "", "twenty", "thirty", "forty", "fifty"};
  strcpy(out[0], ones[(hour + 11) % 12 + 1]);
  out[2][0] = 0;
  if (!minute) strcpy(out[1], "o'clock");
  else if (minute < 10) { strcpy(out[1], "oh"); strcpy(out[2], ones[minute]); }
  else if (minute < 20) strcpy(out[1], ones[minute]);
  else { strcpy(out[1], tens[minute / 10]); strcpy(out[2], ones[minute % 10]); }
}

// ------------------------------------------------------------ text reader

// Turns UTF-8 at s[i] into plain ASCII the fonts can show. Advances i.
inline const char *asciiAt(const char *s, size_t len, size_t &i) {
  static char one[2];
  unsigned char c = s[i];
  if (c < 0x80) { i++; one[0] = c == '\t' ? ' ' : c; one[1] = 0; return c < 32 && c != '\n' && c != '\t' ? "" : one; }
  int n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
  if (n == 1) { i++; return "?"; }
  uint32_t u = c & (0xFF >> (n + 1));
  for (int k = 1; k < n; k++) {
    if (i + k >= len || (s[i + k] & 0xC0) != 0x80) { i += k; return "?"; }
    u = u << 6 | (s[i + k] & 0x3F);
  }
  i += n;
  switch (u) {
    case 0x2018: case 0x2019: case 0x201A: case 0x2032: return "'";
    case 0x201C: case 0x201D: case 0x201E: case 0xAB: case 0xBB: return "\"";
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: return "-";
    case 0x2014: case 0x2015: return "--";
    case 0x2026: return "...";
    case 0x2022: case 0xB7: return "*";
    case 0xA0: case 0x2002: case 0x2003: case 0x2009: return " ";
    case 0xAD: case 0x200B: case 0x200C: case 0x200D: case 0xFEFF: return "";
    case 0xC6: return "AE"; case 0xE6: return "ae"; case 0xDF: return "ss";
    case 0x152: return "OE"; case 0x153: return "oe"; case 0x20AC: return "EUR";
    case 0x150: return "O"; case 0x151: return "o"; case 0x170: return "U"; case 0x171: return "u";
  }
  static const char latin[] = "AAAAAA?CEEEEIIIIDNOOOOOxOUUUUYTsaaaaaa?ceeeeiiiidnooooo/ouuuuyty";
  if (u >= 0xC0 && u <= 0xFF) { one[0] = latin[u - 0xC0]; one[1] = 0; return one; }
  return u >= 0x0300 && u <= 0x036F ? "" : "?";
}

// Lays out one page. `width(c)` gives a character's width in pixels. Lines are
// passed to `emit(row, text)`. Returns the number of bytes used.
template <class W, class E>
size_t layoutPage(const char *s, size_t len, int maxW, int rows, W width, E emit) {
  char ln[80];
  int n = 0, w = 0, row = 0;
  size_t i = 0, brk = 0; // brk: source position just after the last space
  int brkN = 0;          // characters in the line up to that space
  while (i < len && row < rows) {
    size_t at = i;
    const char *a = asciiAt(s, len, i);
    if (*a == '\n') {
      ln[n] = 0;
      emit(row++, ln);
      n = w = brkN = 0;
      continue;
    }
    int aw = 0, an = strlen(a);
    for (const char *p = a; *p; p++) aw += width(*p);
    if (*a == ' ') {
      if (n + 1 < (int)sizeof ln) { ln[n++] = ' '; w += aw; }
      brk = i;
      brkN = n;
      continue;
    }
    if (n && (w + aw > maxW || n + an >= (int)sizeof ln)) {
      if (brkN) { n = brkN; i = brk; } // move the unfinished word down
      else i = at;                     // a word longer than the line: split it
      while (n && ln[n - 1] == ' ') n--;
      ln[n] = 0;
      emit(row++, ln);
      n = w = brkN = 0;
      continue;
    }
    memcpy(ln + n, a, an);
    n += an;
    w += aw;
  }
  if (n && row < rows) { ln[n] = 0; emit(row, ln); }
  return i;
}

// Start of the page before `pos`. `s` holds the bytes leading up to pos, and
// begins at a line start or somewhere arbitrary. Returns an offset into s.
template <class W>
size_t previousPage(const char *s, size_t len, int maxW, int rows, W width) {
  size_t at = 0, prev = 0;
  auto none = [](int, const char *) {};
  // Walk forward a line at a time, keeping the last `rows` line starts.
  size_t starts[24];
  int n = 0;
  if (rows > 24) rows = 24;
  while (at < len) {
    if (n == rows) { memmove(starts, starts + 1, (n - 1) * sizeof *starts); n--; }
    starts[n++] = at;
    size_t used = layoutPage(s + at, len - at, maxW, 1, width, none);
    if (!used) break;
    at += used;
  }
  if (n) prev = starts[0];
  return prev;
}

} // namespace core
