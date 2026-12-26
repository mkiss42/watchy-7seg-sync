// Waking up, the minute tick, the main screen's buttons, and syncing.
//   bottom left (Menu)       apps
//   bottom right (Down)      invert the display
//   top left (Back)          next watch face
//   top right (Up)           sync time and location; held for 2 s, pair a phone
#include "Watchy_7_SEG.h"
#include "face_state.h"
#include "hal.h"
#include "options.h"
#include "phone_link.h"
#include "sync_core.h"
#include "wifi_sync.h"
#include <Preferences.h>

// Defined by the Watchy library, but not declared in its headers.
extern long gmtOffset;

// ------------------------------------------------------------ saved state

static const uint32_t MAGIC = 0x7E650002;
RTC_DATA_ATTR FaceState faceState;
RTC_DATA_ATTR RunState runState;

void loadFaceState() {
  if (faceState.magic == MAGIC) return;
  Preferences p;
  p.begin("face", true);
  size_t n = p.getBytes("state", &faceState, sizeof faceState);
  p.end();
  if (n != sizeof faceState || faceState.magic != MAGIC) {
    memset(&faceState, 0, sizeof faceState);
    faceState.magic = MAGIC;
    faceState.chime = core::CHIME_QUARTER;
    for (auto &a : faceState.alarms) a.hour = 7;
  }
}

void saveFaceState() {
  FaceState copy = faceState;
  // The step sensor restarts from zero after a reset, so fold its count in.
  copy.steps.base = faceState.steps.today(sensor.getCounter());
  Preferences p;
  p.begin("face", false);
  p.putBytes("state", &copy, sizeof copy);
  p.end();
}

static core::PlaceBook places; // 1.4 KB, so not on the stack
static core::ApList aps;

static void loadPlaces() {
  Preferences p;
  p.begin("face", true);
  if (p.getBytes("places", &places, sizeof places) != sizeof places)
    places.clear();
  p.end();
}

static void savePlaces() {
  Preferences p;
  p.begin("face", false);
  p.putBytes("places", &places, sizeof places);
  p.end();
}

// ------------------------------------------------------------------- time

static int64_t epochOf(const tmElements_t &t) {
  return core::toEpoch(tmYearToCalendar(t.Year), t.Month, t.Day, t.Hour,
                       t.Minute, t.Second);
}

int64_t Watchy7SEG::localMinute() {
  RTC.read(currentTime);
  return epochOf(currentTime) / 60;
}

int64_t Watchy7SEG::clockUtc() {
  RTC.read(currentTime);
  int64_t local = epochOf(currentTime);
  return local ? local - gmtOffset : 0;
}

// The clock chip holds local time, so a new offset means moving it too, unless
// the time was only ever set by hand and we can't know which zone was meant.
void Watchy7SEG::setOffset(long seconds) {
  if (seconds != gmtOffset && faceState.lastGood) {
    RTC.read(currentTime);
    tmElements_t tm;
    breakTime((time_t)(epochOf(currentTime) + seconds - gmtOffset), tm);
    RTC.set(tm);
  }
  gmtOffset = seconds;
  faceState.gmt = seconds;
  faceState.hasOffset = true;
}

// `utc` was right when millis() read `at`.
void Watchy7SEG::setClock(int64_t utc, uint32_t at, bool trusted) {
  if (trusted) {
    int64_t truth = utc + (millis() - at + 500) / 1000;
    faceState.drift.learn(clockUtc(), truth, faceState.lastGood);
    faceState.lastGood = truth;
  }
  tmElements_t tm;
  breakTime((time_t)(utc + (millis() - at + 500) / 1000 + gmtOffset), tm);
  RTC.set(tm);
  RTC.read(currentTime);
}

// After a flat battery the clock starts decades ago. Carry on from the last
// time we saved instead: wrong, but closer, and the date is usually right.
void Watchy7SEG::guessClock() {
  if (tmYearToCalendar(currentTime.Year) >= 2025 &&
      tmYearToCalendar(currentTime.Year) < 2099) return;
  faceState.lastGood = 0; // so the codes screen warns, and any source may fix it
  int64_t t = core::plausible(faceState.lastSeen) ? faceState.lastSeen : core::EARLIEST;
  breakTime((time_t)t, currentTime);
  RTC.set(currentTime);
}

uint32_t Watchy7SEG::stepsToday() {
  return faceState.steps.today(sensor.getCounter());
}

// ----------------------------------------------------------------- waking

void Watchy7SEG::run() {
  loadFaceState();
  if (faceState.hasOffset) settings.gmtOffset = faceState.gmt;
  esp_sleep_wakeup_cause_t why = esp_sleep_get_wakeup_cause();
#ifdef ARDUINO_ESP32S3_DEV
  const esp_sleep_wakeup_cause_t TICK = ESP_SLEEP_WAKEUP_TIMER;
#else
  const esp_sleep_wakeup_cause_t TICK = ESP_SLEEP_WAKEUP_EXT0;
#endif
  // Resets and USB events: the library sets up the hardware, draws and sleeps.
  if (why != TICK && why != ESP_SLEEP_WAKEUP_EXT1) init();

#ifdef ARDUINO_ESP32S3_DEV
  Wire.begin(WATCHY_V3_SDA, WATCHY_V3_SCL);
#else
  Wire.begin(SDA, SCL);
#endif
  RTC.init();
  display.epd2.initWatchy();
  RTC.read(currentTime);
  if (why == TICK) {
    tick();
  } else {
    uint64_t pins = esp_sleep_get_ext1_wakeup_status();
    Btn b = (pins & (MENU_BTN_MASK))   ? Btn::Menu
            : (pins & (BACK_BTN_MASK)) ? Btn::Back
            : (pins & (UP_BTN_MASK))   ? Btn::Up
                                       : Btn::Down;
    alreadyDown(b);
    handleButton(b);
  }
  // Sleeping with a button still down would wake us again at once.
  for (Btn b = pressedNow(); b != Btn::None; b = pressedNow()) delay(20);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
  deepSleep();
}

void Watchy7SEG::showFace(bool partial) {
  RTC.read(currentTime);
  showWatchFace(partial);
}

void Watchy7SEG::tick() {
  bool taken = service();
  if (runState.reading) {
    if (taken) drawPage();
  } else {
    showFace(!taken);
    updateWeather();
  }
  waitOutTimer();
}

// Deep sleep only wakes once a minute. For the end of a countdown, stay in
// light sleep for the last stretch.
void Watchy7SEG::waitOutTimer() {
  while (runState.timer.running() && runState.timer.left(monoMs()) < 62000) {
    int64_t minute = localMinute();
    Btn b = waitButton(1000);
    if (b == Btn::Redraw) runState.reading ? drawPage() : showFace();
    else if (b != Btn::None) { handleButton(b); return; }
    else if (localMinute() != minute && !runState.reading) showFace(true);
  }
}

// Everything that has to happen on time, whatever is on screen.
bool Watchy7SEG::service() {
  if (runState.timer.running() && !runState.timer.left(monoMs())) {
    runState.timer.reset();
    ring("Timer done", false);
    return true;
  }
  int64_t now = localMinute(), from = runState.lastMinute;
  if (now == from || !now) return false;
  runState.lastMinute = now;
  // Catch up on minutes spent syncing, but not after the clock was changed.
  if (now < from || now - from > 5) from = now - 1;

  int fix = faceState.drift.advance((now - from) * 60);
  if (fix) {
    tmElements_t tm;
    breakTime((time_t)(epochOf(currentTime) + fix), tm);
    RTC.set(tm);
    RTC.read(currentTime);
  }
  if (faceState.steps.roll(now / 1440, sensor.getCounter())) {
    sensor.resetStepCounter();
    saveFaceState();
  }
  if (now % 60 == 0) {
    faceState.lastSeen = now * 60;
    saveFaceState();
  }

  bool due = false, snoozed = false;
  for (int64_t t = from + 1; t <= now; t++) {
    snoozed |= t == runState.snoozeAt;
    for (auto &a : faceState.alarms)
      if (core::alarmAt(a, t)) {
        due = true;
        if (!a.days) { a.on = false; saveFaceState(); }
      }
  }
  if (due) runState.unanswered = 0;
  if (due || snoozed) {
    runState.snoozeAt = 0;
    ring("Alarm", true);
    return true;
  }
  for (int64_t t = now; t > from; t--) {
    core::Chime c = core::chimeAt(t, faceState.chime, faceState.quietNights);
    if (c == core::Chime::None) continue;
    pinMode(VIB_MOTOR_PIN, OUTPUT);
    digitalWrite(VIB_MOTOR_PIN, HIGH);
    delay(c == core::Chime::Long ? 900 : 180);
    digitalWrite(VIB_MOTOR_PIN, LOW);
    break;
  }
  return false;
}

void Watchy7SEG::ring(const char *what, bool canSnooze) {
  RTC.read(currentTime);
  titleBar(what);
  char s[8];
  snprintf(s, sizeof s, "%02d:%02d", currentTime.Hour, currentTime.Minute);
  display.setFont(&DSEG7_Classic_Bold_53);
  centered(s, 110);
  display.setFont(&FreeMonoBold9pt7b);
  if (canSnooze) centered("Top right: snooze", 155);
  centered(canSnooze ? "Others: stop" : "Any button: stop", 178);
  display.display(true);
  pinMode(VIB_MOTOR_PIN, OUTPUT);
  Btn b = Btn::None;
  uint32_t t0 = millis();
  while (b == Btn::None && millis() - t0 < 60000) {
    uint32_t t = (millis() - t0) % 1600; // buzz, buzz, pause
    digitalWrite(VIB_MOTOR_PIN, t < 300 || (t >= 500 && t < 800));
    b = pressedNow();
    delay(20);
  }
  digitalWrite(VIB_MOTOR_PIN, LOW);
  alreadyDown(b);
  if (!canSnooze) return;
  // Nobody there: try again later, but not all day.
  runState.unanswered = b == Btn::None ? runState.unanswered + 1 : 0;
  if (b == Btn::Up || (b == Btn::None && runState.unanswered <= 3))
    runState.snoozeAt = localMinute() + 9;
}

// ---------------------------------------------------------------- buttons

void Watchy7SEG::handleButton(Btn b) {
  loadFaceState();
  uiIdle = false;
  if (runState.reading) {
    readBook(b);
    if (runState.reading) return; // asleep with the page showing
    showFace();
  } else if (b == Btn::Menu) {
    mainMenu();
    if (runState.reading) return;
    showFace();
  } else if (b == Btn::Back) {
    faceState.face = (faceState.face + 1) % 4;
    saveFaceState();
    showFace();
  } else if (b == Btn::Up) {
    if (heldFor(UP_BTN_PIN, 1800) >= 1800) pairPhone();
    else syncNow();
    showFace();
  } else if (b == Btn::Down) {
    invert();
  }
  waitOutTimer();
}

void Watchy7SEG::invert() {
  faceState.light = !faceState.light;
  saveFaceState();
  showFace(); // a full refresh leaves no ghost of the old colours
}

static void quiet(const char *) {}

static void keepWeather(const OnlineData &net) {
  runState.haveWeather = true;
  runState.temperature = lround(net.temperature);
  runState.weatherCode = net.condition;
}

// Every half hour over saved Wi-Fi, if there is any.
void Watchy7SEG::updateWeather() {
#if UPDATE_EVERY_MIN > 0
  int64_t now = localMinute();
  int64_t since = now - runState.weatherTry;
  if (runState.weatherTry && since >= 0 && since < UPDATE_EVERY_MIN) return;
  runState.weatherTry = now;
  if (since >= 120) runState.haveWeather = false; // too old to show
  if (!wifisync::haveSavedNetwork() || getBatteryVoltage() < 3.5) {
    wifisync::off();
    return;
  }
  display.epd2.setBusyCallback(0);
  OnlineData net;
  net.haveFix = faceState.hasFix;
  net.lat = faceState.lat;
  net.lon = faceState.lon;
  aps.count = 0;
  if (!net.haveFix) wifisync::survey(aps);
  bool ok = wifisync::viaSaved(aps, settings.ntpServer.c_str(), net, quiet);
  wifisync::off();
  WIFI_CONFIGURED = ok;
  if (net.haveWeather) { keepWeather(net); setOffset(net.offset); }
  if (net.trust == core::Trust::Good) setClock(net.utc, net.at, true);
  if (net.haveFix && !faceState.hasFix) {
    faceState.hasFix = true;
    faceState.lat = net.lat;
    faceState.lon = net.lon;
  }
  runState.weatherTry = localMinute(); // the clock may just have moved
  display.epd2.setBusyCallback(WatchyDisplay::busyCallback);
  if (ok) { saveFaceState(); showFace(true); }
#endif
}

// ------------------------------------------------------------------- sync

void Watchy7SEG::pairPhone() {
  display.epd2.setBusyCallback(0);
  titleBar("PAIR PHONE");
  line("Android:");
  line(" MiteOS companion");
  line("iPhone:");
  line(" LightBlue app");
  line("Connect to \"7SEG\"");
  line("then accept.");
  display.display(false);
  bool ok = phone::pair(60000);
  phone::off();
  progress(ok ? "Paired!" : "No phone paired");
  display.epd2.setBusyCallback(WatchyDisplay::busyCallback);
  waitButton(4000);
}

void Watchy7SEG::syncNow() {
  titleBar("SYNC");
  if (getBatteryVoltage() < 3.4) { // radios can brown out an empty cell
    line("Battery too low");
    display.display(false);
    waitButton(4000);
    return;
  }
  // The library naps while the screen updates, which would drop connections.
  display.epd2.setBusyCallback(0);
  display.display(false);

  const int64_t mine = clockUtc(); // before anything changes the offset
  int64_t newUtc = 0;
  uint32_t at = 0;
  core::Trust trust = core::Trust::None;
  const char *timeFrom = "", *placeFrom = "";
  bool haveFix = false;
  float lat = 0, lon = 0;
  char city[24] = "";
  auto offerTime = [&](core::Trust t, int64_t utc, uint32_t when, const char *src) {
    if (t <= trust || !core::plausible(utc)) return;
    trust = t; newUtc = utc; at = when; timeFrom = src;
  };

  // 1. A paired phone knows everything we want, with no Wi-Fi around.
  if (phone::bonds() > 0) {
    progress("Calling phone");
    PhoneData ph;
    phone::sync(ph, 8000);
    if (ph.haveOffset) setOffset(ph.offset);
    if (ph.haveTime) offerTime(core::Trust::Good, ph.utc, ph.at, "phone");
    if (ph.haveFix) {
      haveFix = true;
      lat = ph.lat;
      lon = ph.lon;
      snprintf(city, sizeof city, "%s", ph.city);
      placeFrom = "phone";
    }
  }
  phone::off();

  // 2. See which access points are around. Receives only.
  progress("Listening: Wi-Fi");
  aps.count = 0;
  wifisync::survey(aps);

  // 3. Your own Wi-Fi, then any open network.
  OnlineData net;
  if (trust != core::Trust::Good || !haveFix) {
    net.haveFix = haveFix;
    net.lat = lat;
    net.lon = lon;
    bool ok = wifisync::viaSaved(aps, settings.ntpServer.c_str(), net, progress);
#if SYNC_USE_OPEN_WIFI
    if (!ok) ok = wifisync::viaOpen(aps, settings.ntpServer.c_str(), net, progress);
#endif
    if (net.haveFix && !haveFix) {
      haveFix = true;
      lat = net.lat;
      lon = net.lon;
      placeFrom = net.fromIp ? "internet" : "Wi-Fi map";
    }
    if (net.haveWeather) {
      setOffset(net.offset);
      keepWeather(net);
      runState.weatherTry = localMinute();
    }
    if (ok) WIFI_CONFIGURED = true;
    offerTime(net.trust, net.utc, net.at, net.captive && !ok ? "login page" : "internet");
  }
  wifisync::off();

  // 4. Nobody to ask: work from what is in the air.
  loadPlaces();
  bool learned = haveFix;
  if (!haveFix) {
    int i = places.find(aps);
    if (i >= 0) {
      haveFix = true;
      lat = places.p[i].lat;
      lon = places.p[i].lon;
      snprintf(city, sizeof city, "%s", places.p[i].name);
      placeFrom = "memory";
    }
  }
  if (trust != core::Trust::Good) {
    for (int i = 0; i < aps.count; i++) {
      int64_t t = core::beaconUtc(aps.ap[i], mine);
      if (!t) continue;
      long off;
      if (core::posixTzOffset(aps.ap[i].tz, t, off)) setOffset(off);
      offerTime(core::Trust::Weak, t, millis(), "router");
      break;
    }
  }
  if (trust == core::Trust::None) {
    progress("Listening: BLE");
    BroadcastTime b;
    if (phone::listenForTime(b, 6000))
      offerTime(core::Trust::Weak, b.isLocal ? b.t - gmtOffset : b.t, b.at, "BLE device");
    phone::off();
  }

  bool applied = core::shouldApply(trust, newUtc, mine, faceState.lastGood);
  if (applied) {
    setClock(newUtc, at, trust == core::Trust::Good);
  }
  if (haveFix) {
    faceState.hasFix = true;
    faceState.lat = lat;
    faceState.lon = lon;
    memcpy(faceState.city, city, sizeof faceState.city);
    if (learned && !net.fromIp && net.accuracy <= 500 && places.learn(aps, lat, lon, city))
      savePlaces();
  }
  saveFaceState();

  // Report.
  char s[40];
  titleBar("SYNC DONE");
  line(applied ? "Time: updated" : "Time: unchanged");
  if (applied) snprintf(s, sizeof s, " from %s", timeFrom);
  else if (trust == core::Trust::Weak) snprintf(s, sizeof s, " ours is better");
  else snprintf(s, sizeof s, " no source found");
  line(s);
  if (haveFix) {
    snprintf(s, sizeof s, "%s", city[0] ? city : "Position:");
    line(s);
    snprintf(s, sizeof s, " %.3f,%.3f", lat, lon);
    line(s);
    snprintf(s, sizeof s, " from %s", placeFrom);
    line(s);
  } else {
    char cc[3] = "";
    line("Place: unknown");
    if (aps.country(cc)) {
      snprintf(s, sizeof s, " country: %s", cc);
      line(s);
    }
  }
  snprintf(s, sizeof s, "%d Wi-Fi APs seen", aps.count);
  line(s);
  display.display(false);
  display.epd2.setBusyCallback(WatchyDisplay::busyCallback);
  waitButton(8000);
}
