// Books (text files in flash) and login codes.
#pragma once
#include "app_core.h"
#include <Arduino.h>

namespace books {
constexpr int MAX = 40;
struct Info { char name[48]; uint32_t size; };
bool ready(); // mounts the file system
int list(Info *out, int max);
size_t read(const char *name, uint32_t from, char *buf, size_t n);
uint32_t size(const char *name);
uint32_t loadPosition(const char *name);
void savePosition(const char *name, uint32_t pos);
} // namespace books

namespace codes {
int load(core::CodeEntry *out); // room for core::MAX_CODES
bool save(const core::CodeEntry *in, int n);
} // namespace codes
