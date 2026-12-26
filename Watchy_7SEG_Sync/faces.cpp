// Extra watch faces. Top left button on the main screen goes to the next one.
#include "Watchy_7_SEG.h"
#include "face_state.h"
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>

static int hour12or24(int h) { return faceState.h12 ? (h + 11) % 12 + 1 : h; }

// One row: next alarm or running timer, steps, battery.
void Watchy7SEG::drawStatus(int y) {
  char s[24];
  display.setFont(&FreeMonoBold9pt7b);
  int64_t next = core::nextAlarm(faceState.alarms, core::MAX_ALARMS, localMinute());
  if (runState.timer.running()) snprintf(s, sizeof s, "timer");
  else if (next && next - localMinute() < 1440)
    snprintf(s, sizeof s, "%02d:%02d", (int)(next / 60 % 24), (int)(next % 60));
  else s[0] = 0;
  if (s[0]) {
    display.drawCircle(9, y - 5, 5, ink()); // little alarm clock
    display.drawLine(9, y - 5, 9, y - 8, ink());
    display.drawLine(9, y - 5, 11, y - 5, ink());
    display.setCursor(18, y);
    display.print(s);
  }
  snprintf(s, sizeof s, "%u", (unsigned)stepsToday());
  int w = 11 * strlen(s);
  display.setCursor(162 - w, y);
  display.print(s);
  float v = getBatteryVoltage();
  int fill = v > 4.0 ? 20 : v > 3.8 ? 14 : v > 3.6 ? 8 : 3;
  display.drawRect(169, y - 11, 25, 12, ink());
  display.fillRect(194, y - 8, 3, 6, ink());
  display.fillRect(171, y - 9, fill + 1, 8, ink());
}

void Watchy7SEG::drawBig() {
  char s[24];
  display.setFont(&DSEG7_Classic_Regular_39);
  display.setTextSize(2);
  snprintf(s, sizeof s, "%02d", hour12or24(currentTime.Hour));
  centered(s, 84);
  snprintf(s, sizeof s, "%02d", currentTime.Minute);
  centered(s, 172);
  display.setTextSize(1);
  drawStatus(195);
}

void Watchy7SEG::drawWords() {
  char w[3][12];
  core::wordsForMinute(currentTime.Hour, currentTime.Minute, w);
  display.setFont(&FreeSansBold18pt7b);
  for (int i = 0; i < 3; i++) {
    display.setCursor(6, 38 + i * 38);
    display.print(w[i]);
  }
  char s[32];
  display.setFont(&FreeSansBold9pt7b);
  snprintf(s, sizeof s, "%s %d ", dayShortStr(currentTime.Wday), currentTime.Day);
  strcat(s, monthShortStr(currentTime.Month)); // both calls share one buffer
  display.setCursor(6, 156);
  display.print(s);
  drawStatus(190);
}

void Watchy7SEG::drawAnalog() {
  const int cx = 100, cy = 88, r = 84;
  auto at = [&](float turn, float len, int &x, int &y) {
    x = cx + lroundf(sinf(turn * 2 * M_PI) * len);
    y = cy - lroundf(cosf(turn * 2 * M_PI) * len);
  };
  for (int i = 0; i < 60; i++) {
    int x, y, x2, y2;
    at(i / 60.0f, r, x, y);
    if (i % 5) { display.drawPixel(x, y, ink()); continue; }
    at(i / 60.0f, i % 15 ? r - 8 : r - 14, x2, y2);
    for (int k = -1; k <= 1; k++) {
      display.drawLine(x + k, y, x2 + k, y2, ink());
      display.drawLine(x, y + k, x2, y2 + k, ink());
    }
  }
  char s[16];
  display.setFont(&FreeSansBold9pt7b);
  snprintf(s, sizeof s, "%s %d", dayShortStr(currentTime.Wday), currentTime.Day);
  centered(s, 130);
  auto hand = [&](float turn, float len, float half) {
    int x, y, ax, ay, bx, by, tx, ty;
    at(turn, len, x, y);
    at(turn + 0.25f, half, ax, ay);
    at(turn - 0.25f, half, bx, by);
    at(turn + 0.5f, 14, tx, ty);
    display.fillTriangle(x, y, ax, ay, bx, by, ink());
    display.fillTriangle(tx, ty, ax, ay, bx, by, ink());
  };
  float m = currentTime.Minute / 60.0f;
  hand(((currentTime.Hour % 12) + m) / 12, 48, 6);
  hand(m, 74, 4);
  display.fillCircle(cx, cy, 5, ink());
  display.fillCircle(cx, cy, 2, paper());
  drawStatus(196);
}
