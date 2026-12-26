#pragma once
#include "Arduino.h"
#include <map>
extern std::map<std::string, std::string> simFlash;
struct Preferences {
  std::string ns;
  void begin(const char *n, bool) { ns = std::string(n) + "/"; }
  void end() {}
  size_t getBytes(const char *k, void *p, size_t n) {
    auto i = simFlash.find(ns + k);
    if (i == simFlash.end() || i->second.size() > n) return 0;
    memcpy(p, i->second.data(), i->second.size());
    return i->second.size();
  }
  size_t putBytes(const char *k, const void *p, size_t n) { simFlash[ns + k] = std::string((const char *)p, n); return n; }
  uint32_t getUInt(const char *k, uint32_t d) { uint32_t v = d; getBytes(k, &v, sizeof v); return v; }
  void putUInt(const char *k, uint32_t v) { putBytes(k, &v, sizeof v); }
  bool remove(const char *k) { return simFlash.erase(ns + k); }
};
