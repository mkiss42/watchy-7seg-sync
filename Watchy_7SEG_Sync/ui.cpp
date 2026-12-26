#include "ui.h"
#include "Watchy_7_SEG.h"
#include "face_state.h"
#include "hal.h"

#ifdef ARDUINO_ESP32S3_DEV
#define PRESSED LOW
#else
#define PRESSED HIGH
#endif

static auto &d = Watchy::display;
bool uiIdle;
static Btn down = Btn::None;
static uint32_t downSince;

uint16_t ink() { return faceState.light ? GxEPD_BLACK : GxEPD_WHITE; }
uint16_t paper() { return faceState.light ? GxEPD_WHITE : GxEPD_BLACK; }

void clearScreen() {
  d.setFullWindow();
  d.fillScreen(paper());
  d.setTextColor(ink());
  d.setTextWrap(false);
}

void titleBar(const char *title) {
  clearScreen();
  d.setFont(&FreeMonoBold9pt7b);
  d.setCursor(4, 18);
  d.print(title);
  d.fillRect(0, 26, 200, 2, ink());
  d.setCursor(4, 46);
}

void line(const char *s) {
  if (d.getCursorY() > 196) { // full: start again at the top
    d.fillRect(0, 30, 200, 170, paper());
    d.setCursor(4, 46);
  }
  char cut[18]; // 17 characters fit across the screen
  snprintf(cut, sizeof cut, "%s", s);
  d.setCursor(4, d.getCursorY());
  d.print(cut);
  d.setCursor(4, d.getCursorY() + 19);
}

void progress(const char *s) {
  line(s);
  d.display(true);
}

void centered(const char *s, int y) {
  int16_t x1, y1;
  uint16_t w, h;
  d.getTextBounds(s, 0, y, &x1, &y1, &w, &h);
  d.setCursor((200 - (int)w) / 2 - x1, y);
  d.print(s);
}

static int pinOf(Btn b) {
  switch (b) {
    case Btn::Menu: return MENU_BTN_PIN;
    case Btn::Back: return BACK_BTN_PIN;
    case Btn::Up: return UP_BTN_PIN;
    default: return DOWN_BTN_PIN;
  }
}

uint32_t heldFor(int pin, uint32_t max) {
  pinMode(pin, INPUT);
  uint32_t t0 = millis();
  while (digitalRead(pin) == PRESSED && millis() - t0 < max) delay(10);
  return millis() - t0;
}

Btn pressedNow() {
  for (Btn b : {Btn::Menu, Btn::Back, Btn::Up, Btn::Down}) {
    pinMode(pinOf(b), INPUT);
    if (digitalRead(pinOf(b)) == PRESSED) return b;
  }
  return Btn::None;
}

void alreadyDown(Btn b) {
  down = b;
  downSince = millis();
}

Btn waitButton(uint32_t ms, bool repeat) {
  uint32_t t0 = millis();
  do {
    Btn b = pressedNow();
    if (b == Btn::None) {
      down = Btn::None;
    } else if (b != down) {
      alreadyDown(b);
      return b;
    } else if (repeat && millis() - downSince > 600) {
      downSince = millis() - 450;
      return b;
    }
    if (theWatch->service()) return Btn::Redraw;
    nap(40);
  } while (millis() - t0 < ms);
  return Btn::None;
}

int pick(const char *title, int n, int start,
         const std::function<void(int, char *, size_t)> &label) {
  const int ROWS = 7;
  int at = start < n ? start : 0;
  while (true) {
    titleBar(title);
    int top = at < ROWS ? 0 : at - ROWS + 1;
    for (int r = 0; r < ROWS && top + r < n; r++) {
      char s[40] = "";
      label(top + r, s, sizeof s);
      s[17] = 0;
      bool sel = top + r == at;
      if (sel) d.fillRect(0, 31 + r * 24, 200, 23, ink());
      d.setTextColor(sel ? paper() : ink());
      d.setCursor(4, 48 + r * 24);
      d.print(s);
    }
    d.setTextColor(ink());
    if (top + ROWS < n) d.fillTriangle(184, 12, 196, 12, 190, 19, ink());
    if (top > 0) d.fillTriangle(168, 19, 180, 19, 174, 12, ink());
    d.display(true);
    switch (waitButton(30000, true)) {
      case Btn::Up: at = (at + n - 1) % n; break;
      case Btn::Down: at = (at + 1) % n; break;
      case Btn::Menu: return at;
      case Btn::Back: return -1;
      case Btn::None: uiIdle = true; return -1;
      case Btn::Redraw: break;
    }
  }
}

bool edit(const char *title, Field *f, int n) {
  int at = 0;
  while (true) {
    titleBar(title);
    for (int i = 0; i < n; i++) {
      char v[16];
      if (f[i].words) snprintf(v, sizeof v, "%s", f[i].words[f[i].value - f[i].min]);
      else if (f[i].format) f[i].format(f[i].value, v, sizeof v);
      else snprintf(v, sizeof v, "%02d", f[i].value);
      int y = 31 + i * 24;
      if (i == at) d.fillRect(0, y, 200, 23, ink());
      d.setTextColor(i == at ? paper() : ink());
      d.setCursor(4, y + 17);
      d.print(f[i].name);
      d.setCursor(196 - 11 * (int)strlen(v), y + 17);
      d.print(v);
    }
    d.setTextColor(ink());
    d.display(true);
    int span = f[at].max - f[at].min + 1;
    switch (waitButton(60000, true)) {
      case Btn::Up: f[at].value = f[at].min + (f[at].value - f[at].min + 1) % span; break;
      case Btn::Down: f[at].value = f[at].min + (f[at].value - f[at].min + span - 1) % span; break;
      case Btn::Menu: if (++at == n) return true; break;
      case Btn::Back: if (--at < 0) return false; break;
      case Btn::None: uiIdle = true; return false;
      case Btn::Redraw: break;
    }
  }
}
