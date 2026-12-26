#include "storage.h"
#include <Preferences.h>
#include <LittleFS.h>

static bool mounted() {
  static bool ok = LittleFS.begin(true); // formats the space on first use
  return ok;
}

namespace books {

bool ready() { return mounted(); }

static String path(const char *name) { return String("/") + name; }

int list(Info *out, int max) {
  if (!mounted()) return 0;
  File root = LittleFS.open("/");
  int n = 0;
  for (File f = root.openNextFile(); f && n < max; f = root.openNextFile()) {
    if (f.isDirectory() || f.name()[0] == '.') continue; // .upload is unfinished
    snprintf(out[n].name, sizeof out[n].name, "%s", f.name());
    out[n++].size = f.size();
  }
  std::sort(out, out + n, [](const Info &a, const Info &b) { return strcasecmp(a.name, b.name) < 0; });
  return n;
}

size_t read(const char *name, uint32_t from, char *buf, size_t n) {
  if (!mounted()) return 0;
  File f = LittleFS.open(path(name));
  if (!f || !f.seek(from)) return 0;
  return f.read((uint8_t *)buf, n);
}

uint32_t size(const char *name) {
  if (!mounted()) return 0;
  File f = LittleFS.open(path(name));
  return f ? f.size() : 0;
}

static String key(const char *name) {
  uint32_t h = 2166136261u;
  for (; *name; name++) h = (h ^ (uint8_t)*name) * 16777619u;
  return String(h, HEX);
}

uint32_t loadPosition(const char *name) {
  Preferences p;
  p.begin("pos", true);
  uint32_t v = p.getUInt(key(name).c_str(), 0);
  p.end();
  return v;
}

void savePosition(const char *name, uint32_t pos) {
  Preferences p;
  p.begin("pos", false);
  if (p.getUInt(key(name).c_str(), 0) != pos) p.putUInt(key(name).c_str(), pos);
  p.end();
}

} // namespace books

namespace codes {

int load(core::CodeEntry *out) {
  Preferences p;
  p.begin("codes", true);
  size_t n = p.getBytes("list", out, sizeof(core::CodeEntry) * core::MAX_CODES);
  p.end();
  return n % sizeof(core::CodeEntry) ? 0 : n / sizeof(core::CodeEntry);
}

bool save(const core::CodeEntry *in, int n) {
  Preferences p;
  p.begin("codes", false);
  size_t want = sizeof(core::CodeEntry) * n;
  bool ok = n ? p.putBytes("list", in, want) == want : (p.remove("list"), true);
  p.end();
  return ok;
}

} // namespace codes
