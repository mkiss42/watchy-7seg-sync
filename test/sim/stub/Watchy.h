#pragma once
#include "Arduino.h"
#include <Adafruit_GFX.h>
#include <Fonts/FreeMonoBold9pt7b.h>
#include <TimeLib.h>
#include "DSEG7_Classic_Bold_53.h"
#define GxEPD_BLACK 0
#define GxEPD_WHITE 1
#define HOUR_12_24 24
#define WATCHFACE_STATE -1
#define MAIN_MENU_STATE 0
#define MENU_BTN_PIN 26
#define BACK_BTN_PIN 25
#define DOWN_BTN_PIN 4
#define UP_BTN_PIN 35
#define VIB_MOTOR_PIN 13
#define MENU_BTN_MASK (1ULL << 26)
#define BACK_BTN_MASK (1ULL << 25)
#define DOWN_BTN_MASK (1ULL << 4)
#define UP_BTN_MASK (1ULL << 35)
struct WatchyDisplay { static void busyCallback(const void *) {} void setBusyCallback(void (*)(const void *)) {} void setBusyCallback(int) {} void initWatchy() {} };
struct SimDisplay : GFXcanvas1 {
  WatchyDisplay epd2;
  SimDisplay() : GFXcanvas1(200, 200) {}
  void setFullWindow() {}
  void display(bool partial);
};
struct SimRtc { int64_t base = 0; void init() {} void read(tmElements_t &t); void set(tmElements_t t); };
struct SimSensor { uint32_t n = 6204; void resetStepCounter() { n = 0; } uint32_t getCounter() { return n; } float readTemperature() { return 21; } };
struct watchySettings { String cityID, lat, lon, weatherAPIKey, weatherURL, weatherUnit, weatherLang; int8_t weatherUpdateInterval; String ntpServer; int gmtOffset; bool vibrateOClock; };
struct Watchy {
  static SimRtc RTC;
  static SimDisplay display;
  tmElements_t currentTime;
  watchySettings settings;
  explicit Watchy(const watchySettings &s) : settings(s) {}
  virtual ~Watchy() {}
  float getBatteryVoltage();
    virtual void drawWatchFace() {}
  void showWatchFace(bool partial);
  void init();
  void deepSleep();
  void setupWifi();
  void showAbout();
  void vibMotor(int, int);
};
extern int guiState;
extern SimSensor sensor;
extern bool WIFI_CONFIGURED, BLE_CONFIGURED, USB_PLUGGED_IN;
