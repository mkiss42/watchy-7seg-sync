// Just enough Arduino to run the face on a normal computer.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <type_traits>
#include <algorithm>
#ifndef ARDUINO
#define ARDUINO 10819
#endif
#define PGM_P const char *
#define strcpy_P strcpy
#define pgm_read_ptr(p) (*(const void *const *)(p))
#define radians(d) ((d) * 0.017453292519943295)
#define pgm_read_byte(p) (*(const uint8_t *)(p))
#define pgm_read_word(p) (*(const uint16_t *)(p))
#define HEX 16
#define PROGMEM
#define RTC_DATA_ATTR
#define INPUT 0
#define OUTPUT 1
#define LOW 0
#define HIGH 1
#define SDA 21
#define SCL 22
#define F(x) x
typedef bool boolean;
typedef uint8_t byte;
class __FlashStringHelper;
struct String : std::string {
  using std::string::string;
  String() {}
  String(const std::string &s) : std::string(s) {}
  String(char c) : std::string(1, c) {}
  template <class T, class = typename std::enable_if<std::is_integral<T>::value && !std::is_same<T, char>::value>::type>
  String(T v) : std::string(std::to_string(v)) {}
  String(uint32_t v, int base) { char b[16]; snprintf(b, 16, base == 16 ? "%x" : "%u", v); assign(b); }
  long toInt() const { return atol(c_str()); }
  String(float v, int d) { char b[32]; snprintf(b, 32, "%.*f", d, v); assign(b); }
};
struct Print {
  virtual ~Print() {}
  virtual size_t write(uint8_t) = 0;
  size_t print(const char *s) { size_t n = 0; while (*s) n += write(*s++); return n; }
  size_t print(const String &s) { return print(s.c_str()); }
  size_t print(int v) { return print(std::to_string(v).c_str()); }
  size_t print(unsigned v) { return print(std::to_string(v).c_str()); }
  template <class T> size_t println(T v) { return print(v) + print("\n"); }
};
inline String operator+(const String &a, const String &b) { return String((const std::string &)a + (const std::string &)b); }
inline String operator+(const String &a, const char *b) { return String((const std::string &)a + b); }
inline String operator+(const char *a, const String &b) { return String(a + (const std::string &)b); }
extern uint32_t simMs;
extern uint64_t simWake;
inline uint32_t millis() { return simMs; }
void delay(uint32_t n);
inline void yield() {}
inline void pinMode(int, int) {}
int digitalRead(int p); // scripted button presses, see sim.cpp
void digitalWrite(int p, int v);
inline uint64_t esp_sleep_get_ext1_wakeup_status() { return simWake; }
typedef int esp_sleep_wakeup_cause_t;
#define ESP_SLEEP_WAKEUP_EXT0 2
#define ESP_SLEEP_WAKEUP_EXT1 3
#define ESP_SLEEP_WAKEUP_TIMER 4
extern int simCause;
inline int esp_sleep_get_wakeup_cause() { return simCause; }
inline void esp_sleep_disable_wakeup_source(int) {}
struct SimWire { void begin(int, int) {} };
extern SimWire Wire;
