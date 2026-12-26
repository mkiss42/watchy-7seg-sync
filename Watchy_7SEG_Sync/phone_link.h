// Bluetooth side of the sync: time and position from a paired phone, and
// listening for devices that broadcast the time.
// Kept apart from Watchy.h because that pulls in the ESP32 core's own BLE
// headers, whose class names clash with NimBLE's.
#pragma once
#include <stdint.h>

struct PhoneData {
  bool connected = false;
  bool haveTime = false;
  int64_t utc = 0;        // valid at the moment `at`
  uint32_t at = 0;        // millis()
  bool haveOffset = false;
  long offset = 0;        // seconds east of UTC, daylight saving included
  bool haveFix = false;
  float lat = 0, lon = 0;
  char city[24] = "";
};

struct BroadcastTime {
  bool found = false;
  int64_t t = 0;
  bool isLocal = false;
  uint32_t at = 0;
};

namespace phone {
int bonds();
// Waits for a new phone to pair. Returns true once one has.
bool pair(uint32_t timeoutMs);
// Lets an already paired phone connect, then asks it for time and position.
bool sync(PhoneData &out, uint32_t connectTimeoutMs);
// Passive: listens to advertisements, transmits nothing.
bool listenForTime(BroadcastTime &out, uint32_t ms);
void off();
} // namespace phone
