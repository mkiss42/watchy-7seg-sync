// Everything the watch remembers.
#pragma once
#include "app_core.h"
#include <stdint.h>

// Survives deep sleep (RTC memory) and a flat battery (flash).
struct FaceState {
  uint32_t magic;
  bool light;            // inverted display
  bool hasFix;
  bool hasOffset;        // `gmt` is known, not just the default
  bool quietNights;
  bool h12;
  bool smallText;        // in the book reader
  uint8_t face;
  uint8_t chime;         // core::ChimeMode
  float lat, lon;
  char city[24];
  long gmt;              // seconds east of UTC
  int64_t lastGood;      // UTC time of the last trustworthy sync, 0 if none
  int64_t lastSeen;      // local time at the last hourly save
  core::Drift drift;
  core::Steps steps;
  core::Alarm alarms[core::MAX_ALARMS];
};
extern FaceState faceState;
void loadFaceState(); // cheap: reads flash only after a reset
void saveFaceState();

// Survives deep sleep only.
struct RunState {
  core::Timer timer;
  core::Stopwatch stopwatch;
  int64_t lastMinute;    // last local minute that was dealt with
  int64_t snoozeAt;      // local minute, 0 if none
  uint8_t unanswered;    // times the alarm rang with nobody there
  bool reading;          // asleep with a book page on screen
  char book[48];
  uint32_t bookPos;
  uint8_t pageTurns;
  bool haveWeather;
  int16_t temperature, weatherCode;
  int64_t weatherTry;    // local minute of the last attempt
};
extern RunState runState;
