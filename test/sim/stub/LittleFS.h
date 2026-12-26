// Files live in the folder "simfs". The space is 200 KB, to test running out.
#pragma once
#include "Arduino.h"
#include <filesystem>
#include <memory>
namespace fs_ = std::filesystem;
struct File {
  std::shared_ptr<FILE> f; std::string n; std::shared_ptr<fs_::directory_iterator> it;
  operator bool() const { return f || it; }
  bool isDirectory() { return false; }
  const char *name() { return n.c_str(); }
  size_t size() { long p = ftell(f.get()); fseek(f.get(), 0, SEEK_END); long s = ftell(f.get()); fseek(f.get(), p, SEEK_SET); return s; }
  bool seek(uint32_t p) { return !fseek(f.get(), p, SEEK_SET); }
  size_t read(uint8_t *b, size_t k) { return fread(b, 1, k, f.get()); }
  size_t write(const uint8_t *b, size_t k) { size_t r = fwrite(b, 1, k, f.get()); fflush(f.get()); return r; }
  void close() { f.reset(); it.reset(); }
  File openNextFile();
};
struct SimFS {
  std::string root = "simfs";
  bool begin(bool) { fs_::create_directories(root); return true; }
  File open(const String &p, const char *m = "r") {
    File r; std::string q = root + p;
    if (p == "/") { r.it = std::make_shared<fs_::directory_iterator>(root); return r; }
    if (FILE *f = fopen(q.c_str(), *m == 'w' ? "wb" : "rb")) { r.f.reset(f, fclose); r.n = q.substr(q.rfind('/') + 1); }
    return r;
  }
  bool remove(const String &p) { return !::remove((root + p).c_str()); }
  bool rename(const String &a, const String &b) { return !::rename((root + a).c_str(), (root + b).c_str()); }
  size_t totalBytes() { return 200 * 1024; }
  size_t usedBytes() { size_t n = 0; for (auto &e : fs_::directory_iterator(root)) n += e.file_size(); return n; }
};
extern SimFS LittleFS;
inline File File::openNextFile() { if (*it == fs_::directory_iterator()) return File(); auto p = (*it)->path().filename().string(); ++*it; return LittleFS.open(String("/" + p)); }
