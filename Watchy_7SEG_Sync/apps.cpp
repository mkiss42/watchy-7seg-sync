// Apps in the menu. None of them needs a phone.
#include "Watchy_7_SEG.h"
#include "face_state.h"
#include "hal.h"
#include "options.h"
#include "storage.h"
#include "sync_core.h"
#include <Fonts/FreeSans9pt7b.h>

extern long gmtOffset;

void Watchy7SEG::mainMenu() {
  static const char *names[] = {"Login codes", "Timer", "Stopwatch", "Alarms", "Steps",
                                "Books", "Dashboard", "Sync now", "Settings"};
  int at = 0;
  while (!uiIdle) {
    at = pick("MENU", 9, at, [](int i, char *s, size_t n) { snprintf(s, n, "%s", names[i]); });
    switch (at) {
      case 0: codesApp(); break;
      case 1: timerApp(); break;
      case 2: stopwatchApp(); break;
      case 3: alarmsApp(); break;
      case 4: stepsApp(); break;
      case 5: booksApp(); if (runState.reading) return; break;
      case 6: portalApp(); break;
      case 7: syncNow(); return;
      case 8: settingsApp(); break;
      default: return;
    }
  }
}

static void notice(const char *title, const char *a, const char *b = "", const char *c = "") {
  titleBar(title);
  line(a); line(b); line(c);
  Watchy::display.display(true);
  if (waitButton(20000) == Btn::None) uiIdle = true;
}

// ------------------------------------------------------------- login codes

void Watchy7SEG::codesApp() {
  static core::CodeEntry list[core::MAX_CODES];
  int n = codes::load(list), at = 0;
  if (!n) return notice("LOGIN CODES", "None yet. Add", "them from the", "Dashboard.");
  while (!uiIdle) {
    at = pick("LOGIN CODES", n, at, [&](int i, char *s, size_t c) { snprintf(s, c, "%s", list[i].name); });
    if (at < 0) break;
    uint32_t opened = millis();
    while (true) {
      const core::CodeEntry &e = list[at];
      int64_t t = clockUtc();
      int left = e.period - t % e.period;
      char code[12], shown[14];
      snprintf(code, sizeof code, "%0*u", (int)e.digits, (unsigned)core::totp(e, t));
      int half = e.digits / 2;
      snprintf(shown, sizeof shown, "%.*s %s", half, code, code + half);
      titleBar(e.name);
      display.setFont(&DSEG7_Classic_Bold_25);
      centered(shown, 92);
      display.drawRect(10, 112, 180, 12, ink());
      display.fillRect(12, 114, 176 * left / e.period, 8, ink());
      display.setFont(&FreeMonoBold9pt7b);
      if (!faceState.lastGood) {
        centered("Clock not synced:", 156);
        centered("code may be wrong", 176);
      } else {
        char s[24];
        int days = (t - faceState.lastGood) / 86400;
        if (days < 1) snprintf(s, sizeof s, "Synced today");
        else snprintf(s, sizeof s, "Synced %dd ago", days);
        centered(s, 176);
      }
      display.display(true);
      Btn b = waitButton((left % 5 ? left % 5 : 5) * 1000);
      if (b == Btn::Up) at = (at + n - 1) % n;
      else if (b == Btn::Down) at = (at + 1) % n;
      else if (b == Btn::Back || b == Btn::Menu) break;
      if (b != Btn::None) opened = millis();
      if (millis() - opened > 60000) { uiIdle = true; break; }
    }
  }
  memset(list, 0, sizeof list);
}

// ----------------------------------------------------- timer and stopwatch

static void bigTime(uint64_t seconds) {
  char s[16];
  auto &d = Watchy::display;
  unsigned h = seconds / 3600, m = seconds / 60 % 60, c = seconds % 60;
  if (h) {
    snprintf(s, sizeof s, "%u:%02u:%02u", h, m, c);
    d.setFont(&DSEG7_Classic_Bold_25);
    centered(s, 98);
  } else {
    snprintf(s, sizeof s, "%02u:%02u", m, c);
    d.setFont(&DSEG7_Classic_Regular_39);
    centered(s, 104);
  }
  d.setFont(&FreeMonoBold9pt7b);
}

void Watchy7SEG::timerApp() {
  core::Timer &t = runState.timer;
  if (!t.setMs) t.setMs = 5 * 60000;
  uint32_t touched = millis();
  while (true) {
    uint32_t left = t.left(monoMs());
    bool fresh = !t.running() && !left;
    titleBar("TIMER");
    bigTime(((fresh ? t.setMs : left) + 999) / 1000);
    centered(t.running() ? "Menu: pause" : "Menu: start", 146);
    centered(fresh ? "Right: +/- time" : t.running() ? "Back: keep going" : "Low right: reset", 168);
    display.display(true);
    Btn b = waitButton(t.running() ? 1000 - (1000 - left % 1000) % 1000 : 30000, fresh);
    if (b != Btn::None) touched = millis();
    uint32_t step = t.setMs < 10 * 60000 ? 60000 : t.setMs < 3600000 ? 300000 : 900000;
    if (b == Btn::Menu) t.running() ? t.pause(monoMs()) : t.start(monoMs());
    else if (b == Btn::Up && fresh) t.setMs = t.setMs + step > 86400000 ? 60000 : t.setMs + step;
    else if (b == Btn::Down && fresh) {
      step = t.setMs <= 10 * 60000 ? 60000 : t.setMs <= 3600000 ? 300000 : 900000;
      if (t.setMs > step) t.setMs -= step;
    } else if (b == Btn::Down && !t.running()) t.reset();
    else if (b == Btn::Back) return;
    if (millis() - touched > 30000) { uiIdle = true; return; }
  }
}

void Watchy7SEG::stopwatchApp() {
  core::Stopwatch &w = runState.stopwatch;
  uint64_t lap = 0;
  uint32_t touched = millis();
  while (true) {
    uint64_t ms = w.ms(monoMs());
    char s[32];
    titleBar("STOPWATCH");
    bigTime(ms / 1000);
    if (!w.running() && ms) {
      snprintf(s, sizeof s, ".%02u", (unsigned)(ms % 1000 / 10));
      centered(s, 126);
    } else if (lap) {
      snprintf(s, sizeof s, "Lap %u:%02u.%02u", (unsigned)(lap / 60000), (unsigned)(lap / 1000 % 60), (unsigned)(lap % 1000 / 10));
      centered(s, 126);
    }
    centered(w.running() ? "Menu: stop" : "Menu: start", 154);
    centered(w.running() ? "Top right: lap" : ms ? "Low right: reset" : "", 176);
    display.display(true);
    Btn b = waitButton(w.running() ? 1000 : 30000);
    if (b != Btn::None) touched = millis();
    if (b == Btn::Menu) w.toggle(monoMs());
    else if (b == Btn::Up && w.running()) lap = w.ms(monoMs());
    else if (b == Btn::Down && !w.running()) { w.reset(); lap = 0; }
    else if (b == Btn::Back) return;
    if (millis() - touched > 60000) { uiIdle = true; return; } // keeps counting
  }
}

// ------------------------------------------------------------------ alarms

static const char *onOff[] = {"Off", "On"};
static const char *dayNames[] = {"Once", "Every day", "Mon-Fri", "Sat-Sun", "Sunday", "Monday",
                                 "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Custom"};
static const uint8_t dayMasks[] = {0, 0x7F, 0x3E, 0x41, 1, 2, 4, 8, 16, 32, 64};
static int dayChoice(uint8_t mask) {
  for (int i = 0; i < 11; i++) if (dayMasks[i] == mask) return i;
  return 11; // a mix of days, set from the dashboard
}

void Watchy7SEG::alarmsApp() {
  int at = 0;
  while (!uiIdle) {
    at = pick("ALARMS", core::MAX_ALARMS, at, [](int i, char *s, size_t n) {
      const core::Alarm &a = faceState.alarms[i];
      snprintf(s, n, "%02d:%02d %s", a.hour, a.minute, a.on ? dayNames[dayChoice(a.days)] : "off");
    });
    if (at < 0) return;
    core::Alarm &a = faceState.alarms[at];
    int was = dayChoice(a.days);
    Field f[] = {{"Alarm", 1, 0, 1, onOff, nullptr},
                 {"Hour", a.hour, 0, 23, nullptr, nullptr},
                 {"Minute", a.minute, 0, 59, nullptr, nullptr},
                 {"Days", was, 0, was == 11 ? 11 : 10, dayNames, nullptr}};
    if (!edit("ALARM", f, 4)) continue;
    a.on = f[0].value;
    a.hour = f[1].value;
    a.minute = f[2].value;
    if (f[3].value < 11) a.days = dayMasks[f[3].value];
    saveFaceState();
  }
}

// ------------------------------------------------------------------- steps

void Watchy7SEG::stepsApp() {
  uint32_t v[8] = {stepsToday()}, top = 1;
  memcpy(v + 1, faceState.steps.past, sizeof faceState.steps.past);
  for (uint32_t x : v) top = x > top ? x : top;
  char s[24];
  titleBar("STEPS");
  display.setFont(&DSEG7_Classic_Bold_25);
  snprintf(s, sizeof s, "%u", (unsigned)v[0]);
  centered(s, 66);
  display.setFont(nullptr);
  int today = core::weekday(localMinute());
  for (int i = 0; i < 8; i++) { // oldest on the left, today on the right
    int x = 6 + (7 - i) * 24, h = 80 * v[i] / top;
    if (i) display.drawRect(x, 180 - h, 20, h, ink());
    else display.fillRect(x, 180 - h, 20, h, ink());
    display.setCursor(x + 7, 186);
    display.print(String("SMTWTFS"[(today - i + 14) % 7]));
    if (v[i]) {
      if (v[i] < 1000) snprintf(s, sizeof s, "%u", (unsigned)v[i]);
      else snprintf(s, sizeof s, v[i] < 10000 ? "%.1fk" : "%.0fk", v[i] / 1000.0);
      display.setCursor(x + 10 - 3 * (int)strlen(s), 170 - h);
      display.print(s);
    }
  }
  display.display(true);
  if (waitButton(20000) == Btn::None) uiIdle = true;
}

// ------------------------------------------------------------------- books

static int charWidth(char c) {
  if (faceState.smallText) return 6;
  if (c < 0x20 || c > 0x7E) return 0;
  return pgm_read_byte(&FreeSans9pt7b.glyph[c - 0x20].xAdvance);
}
static int pageRows() { return faceState.smallText ? 18 : 9; }
static char pageText[2600];

static size_t layoutCurrent(bool show) {
  auto &d = Watchy::display;
  size_t n = books::read(runState.book, runState.bookPos, pageText, sizeof pageText);
  return core::layoutPage(pageText, n, 194, pageRows(), charWidth, [&](int row, const char *s) {
    if (!show) return;
    d.setCursor(3, faceState.smallText ? 2 + row * 10 : 15 + row * 20);
    d.print(s);
  });
}

void Watchy7SEG::drawPage() {
  uint32_t size = books::size(runState.book);
  clearScreen();
  display.setFont(faceState.smallText ? nullptr : &FreeSans9pt7b);
  size_t used = layoutCurrent(true);
  uint32_t end = runState.bookPos + used;
  display.setFont(nullptr);
  char s[40];
  RTC.read(currentTime);
  snprintf(s, sizeof s, "%u%%", size ? (unsigned)(end * 100ULL / size) : 0);
  display.setCursor(3, 191);
  display.print(s);
  snprintf(s, sizeof s, "%.20s", runState.book);
  display.setCursor(197 - 6 * (int)strlen(s), 191);
  display.print(s);
  display.drawFastHLine(0, 187, 200, ink());
  display.display(runState.pageTurns % 8 != 0); // full refresh clears ghosts
}

void Watchy7SEG::readBook(Btn first) {
  Btn b = first;
  runState.reading = true;
  while (true) {
    uint32_t size = books::size(runState.book);
    if (b == Btn::Down) {
      uint32_t next = runState.bookPos + layoutCurrent(false);
      if (next < size && next > runState.bookPos) runState.bookPos = next;
      runState.pageTurns++;
    } else if (b == Btn::Up && runState.bookPos) {
      uint32_t from = runState.bookPos > 1400 ? runState.bookPos - 1400 : 0;
      size_t n = books::read(runState.book, from, pageText, runState.bookPos - from), skip = 0;
      if (from) { // begin on a clean word, not inside one
        while (skip < n && pageText[skip] != '\n') skip++;
        if (skip > n / 2) for (skip = 0; skip < n && pageText[skip] != ' ';) skip++;
        if (skip < n) skip++;
      }
      runState.bookPos = from + skip + core::previousPage(pageText + skip, n - skip, 194, pageRows(), charWidth);
      runState.pageTurns++;
    } else if (b == Btn::Menu) {
      static const char *names[] = {"Keep reading", "Text size", "Jump to %", "Close book"};
      int c = pick("BOOK", 4, 0, [](int i, char *s, size_t n) { snprintf(s, n, "%s", names[i]); });
      if (c == 1) { faceState.smallText = !faceState.smallText; saveFaceState(); }
      if (c == 2) {
        Field f[] = {{"Percent", size ? (int)(runState.bookPos * 100ULL / size) : 0, 0, 99, nullptr, nullptr}};
        if (edit("JUMP", f, 1)) {
          runState.bookPos = (uint64_t)size * f[0].value / 100;
          size_t n = runState.bookPos ? books::read(runState.book, runState.bookPos, pageText, 200) : 0, k = 0;
          while (k < n && pageText[k] != ' ' && pageText[k] != '\n') k++;
          if (k < n) runState.bookPos += k + 1;
        }
      }
      if (c == 3) b = Btn::Back;
      uiIdle = false;
    }
    if (b == Btn::Back) {
      books::savePosition(runState.book, runState.bookPos);
      runState.reading = false;
      return;
    }
    drawPage();
    b = waitButton(15000);
    if (b == Btn::None) { // sleep with the page on screen
      books::savePosition(runState.book, runState.bookPos);
      return;
    }
  }
}

void Watchy7SEG::booksApp() {
  static books::Info list[books::MAX];
  int at = 0;
  while (!uiIdle) {
    int n = books::list(list, books::MAX);
    if (!n) return notice("BOOKS", "None yet. Add", "text files from", "the Dashboard.");
    at = pick("BOOKS", n, at, [&](int i, char *s, size_t c) { snprintf(s, c, "%s", list[i].name); });
    if (at < 0) return;
    snprintf(runState.book, sizeof runState.book, "%s", list[at].name);
    runState.bookPos = books::loadPosition(list[at].name);
    if (runState.bookPos >= list[at].size) runState.bookPos = 0;
    runState.pageTurns = 0;
    readBook(Btn::None);
    if (runState.reading) return;
  }
}

// ---------------------------------------------------------------- settings

static void offsetText(int q, char *s, size_t n) {
  snprintf(s, n, "%c%02d:%02d", q < 0 ? '-' : '+', abs(q) / 4, abs(q) % 4 * 15);
}

void Watchy7SEG::setTimeApp() {
  RTC.read(currentTime);
  Field f[] = {{"Hour", currentTime.Hour, 0, 23, nullptr, nullptr},
               {"Minute", currentTime.Minute, 0, 59, nullptr, nullptr},
               {"Day", currentTime.Day, 1, 31, nullptr, nullptr},
               {"Month", currentTime.Month, 1, 12, nullptr, nullptr},
               {"Year", tmYearToCalendar(currentTime.Year), 2025, 2098, nullptr, nullptr},
               {"UTC", (int)(gmtOffset / 900), -48, 56, nullptr, offsetText}};
  if (!edit("SET TIME", f, 6)) return;
  int64_t local = core::toEpoch(f[4].value, f[3].value, f[2].value, f[0].value, f[1].value, 0);
  setOffset(f[5].value * 900L);
  setClock(local - gmtOffset, millis(), false);
  faceState.lastGood = 0; // set by eye, so not exact enough to vouch for codes
  saveFaceState();
}

void Watchy7SEG::settingsApp() {
  static const char *chimes[] = {"off", "hourly", "15 min"};
  int at = 0;
  while (!uiIdle) {
    at = pick("SETTINGS", 7, at, [](int i, char *s, size_t n) {
      switch (i) {
        case 0: snprintf(s, n, "Chime: %s", chimes[faceState.chime]); break;
        case 1: snprintf(s, n, "Quiet 23-7: %s", onOff[faceState.quietNights]); break;
        case 2: snprintf(s, n, "Clock: %s", faceState.h12 ? "12 h" : "24 h"); break;
        case 3: snprintf(s, n, "Set time"); break;
        case 4: snprintf(s, n, "Set up Wi-Fi"); break;
        case 5: snprintf(s, n, "Pair a phone"); break;
        default: snprintf(s, n, "About"); break;
      }
    });
    switch (at) {
      case 0: faceState.chime = (faceState.chime + 1) % core::CHIME_MODES; break;
      case 1: faceState.quietNights = !faceState.quietNights; break;
      case 2: faceState.h12 = !faceState.h12; break;
      case 3: setTimeApp(); break;
      case 4: setupWifi(); guiState = WATCHFACE_STATE; runState.weatherTry = 0; waitButton(8000); break;
      case 5: pairPhone(); break;
      case 6: showAbout(); guiState = WATCHFACE_STATE; waitButton(20000); break;
      default: return;
    }
    if (at < 3) saveFaceState();
  }
}
