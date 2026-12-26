// Screen and button helpers shared by all apps.
#pragma once
#include <functional>
#include <stddef.h>
#include <stdint.h>

enum class Btn : uint8_t { None, Menu, Back, Up, Down, Redraw };

uint16_t ink();
uint16_t paper();
void clearScreen();
void titleBar(const char *title);
void line(const char *s);         // next line of small text
void progress(const char *s);     // line() and show it
void centered(const char *s, int y); // in the current font

uint32_t heldFor(int pin, uint32_t max);
Btn pressedNow();
// Marks a button as already handled, so holding it does not count again.
void alreadyDown(Btn b);
// Waits for a press, sleeping between checks and keeping alarms, chimes and
// the timer going. Redraw means one of those took over the screen.
Btn waitButton(uint32_t ms, bool repeat = false);

// Set when an app was left alone for too long: unwind to the watch face.
extern bool uiIdle;

// Scrolling list. Returns the choice, or -1 for back or idle.
int pick(const char *title, int n, int start,
         const std::function<void(int, char *, size_t)> &label);

struct Field {
  const char *name;
  int value, min, max;
  const char *const *words;       // names for the values, or nullptr
  void (*format)(int, char *, size_t);
};
// Up/Down change, Menu goes on, Back goes back. False if cancelled.
bool edit(const char *title, Field *f, int n);
