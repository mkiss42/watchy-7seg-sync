// Runs the real watch code against pretend hardware and saves each screen as an
// image. Usage: sim <output folder>
#include "Watchy_7_SEG.h"
#include "face_state.h"
#include "hal.h"
#include "phone_link.h"
#include "storage.h"
#include "wifi_sync.h"
#include "settings.h"
#include <Preferences.h>
#include <deque>
uint32_t simMs; uint64_t simWake; int simCause; SimWire Wire;
std::map<std::string, std::string> simFlash;
int guiState = WATCHFACE_STATE; SimSensor sensor;
bool WIFI_CONFIGURED, BLE_CONFIGURED, USB_PLUGGED_IN;
long gmtOffset = -18000;
SimRtc Watchy::RTC; SimDisplay Watchy::display;
static float volts = 4.1; static int fails; static std::string out, name; static int shot;
static int64_t trueUtc0 = 1800000000; // 2027-01-15 08:00:00 UTC at simMs == 0
static int64_t nowUtc() { return trueUtc0 + simMs / 1000; }
#define CHECK(x) do { if (!(x)) { fails++; printf("FAIL %s line %d: %s\n", name.c_str(), __LINE__, #x); } } while (0)

static void save(const std::string &f) {
  FILE *o = fopen((out + "/" + f + ".pgm").c_str(), "wb"); fprintf(o, "P5 200 200 255\n");
  for (int y = 0; y < 200; y++) for (int x = 0; x < 200; x++) fputc(Watchy::display.getPixel(x, y) ? 255 : 0, o);
  fclose(o);
}
void SimDisplay::display(bool p) { if (shot < 40) save(name + "_" + std::to_string(shot)); shot++; delay(p ? 500 : 2600); }
void SimRtc::read(tmElements_t &t) { breakTime((time_t)(base + simMs / 1000), t); }
void SimRtc::set(tmElements_t t) { base = (int64_t)makeTime(t) - simMs / 1000; }
float Watchy::getBatteryVoltage() { return volts; }
void Watchy::showWatchFace(bool p) { drawWatchFace(); display.display(p); guiState = WATCHFACE_STATE; }
void Watchy::init() { RTC.read(currentTime); showWatchFace(false); throw 1; } // never returns on the watch
void Watchy::deepSleep() {}
void Watchy::setupWifi() {}
void Watchy::showAbout() {}
#ifdef WITH_PORTAL
#include <LittleFS.h>
#include <WiFi.h>
SimFS LittleFS; SimWiFi WiFi;
#else
void Watchy7SEG::portalApp() {}
#endif
void nap(uint32_t ms) { simMs += ms; }
int64_t monoMs() { return simMs + 1; }
uint32_t randomNumber(uint32_t n) { return rand() % n; }

#ifdef WITH_PORTAL
#include <chrono>
#include <thread>
void delay(uint32_t n) { // real time, as a real browser is waiting
  static auto t0 = std::chrono::steady_clock::now();
  std::this_thread::sleep_for(std::chrono::milliseconds(n));
  simMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
}
#else
void delay(uint32_t n) { simMs += n; }
#endif

// ---- the motor: remembers how long each buzz was
static std::vector<int> buzzes; static uint32_t buzzFrom; static bool buzzing;
void digitalWrite(int p, int v) {
  if (p != VIB_MOTOR_PIN || (v != 0) == buzzing) return;
  buzzing = v; if (v) buzzFrom = simMs; else buzzes.push_back(simMs - buzzFrom);
}
void Watchy::vibMotor(int, int) {}

// ---- fingers: M B U D press a button, "," waits 5 s, a number holds the next press that many ms
static std::deque<std::pair<int, int>> script; static int pin = -1; static uint32_t until, idleFrom;
int digitalRead(int p) {
  if (pin >= 0 && simMs >= until) { pin = -1; idleFrom = simMs; }
  if (pin < 0 && !script.empty() && simMs - idleFrom > 150) {
    pin = script.front().first; until = simMs + script.front().second; script.pop_front();
    if (!pin) { pin = 999; }
  }
  return p == pin;
}
static void keys(const char *s) {
  int hold = 120;
  for (; *s; s++) {
    if (isdigit(*s)) { hold = strtol(s, (char **)&s, 10); }
    int q = *s == 'M' ? MENU_BTN_PIN : *s == 'B' ? BACK_BTN_PIN : *s == 'U' ? UP_BTN_PIN : *s == 'D' ? DOWN_BTN_PIN : 0;
    if (*s == ' ') continue;
    script.push_back({q, q ? hold : 5000}); hold = 120;
  }
}

#ifndef WITH_PORTAL
// ---- files
static std::map<std::string, std::string> simBooks; static std::map<std::string, uint32_t> simPos; static std::vector<core::CodeEntry> simCodes;
namespace books {
int list(Info *o, int max) { int n = 0; for (auto &b : simBooks) if (n < max) { snprintf(o[n].name, 48, "%s", b.first.c_str()); o[n++].size = b.second.size(); } return n; }
size_t read(const char *f, uint32_t at, char *b, size_t n) { auto &t = simBooks[f]; if (at >= t.size()) return 0; n = std::min(n, t.size() - at); memcpy(b, t.data() + at, n); return n; }
uint32_t size(const char *f) { return simBooks[f].size(); }
uint32_t loadPosition(const char *f) { return simPos[f]; }
void savePosition(const char *f, uint32_t p) { simPos[f] = p; }
}
namespace codes { int load(core::CodeEntry *o) { std::copy(simCodes.begin(), simCodes.end(), o); return simCodes.size(); } bool save(const core::CodeEntry *, int) { return true; } }
#endif

// ---- pretend radios
static PhoneData simPhone; static int simBonds; static bool pairCalled;
static OnlineData simSaved, simOpen; static bool savedOk, openOk; static int joins;
static BroadcastTime simBle; static core::ApList simAir;
namespace phone {
int bonds() { return simBonds; }
bool pair(uint32_t) { pairCalled = true; simMs += 9000; return true; }
bool sync(PhoneData &o, uint32_t) { simMs += 3000; o = simPhone; o.at = millis(); o.utc = nowUtc(); return o.haveTime; }
bool listenForTime(BroadcastTime &o, uint32_t) { simMs += 6000; o = simBle; o.at = millis(); return o.found; }
void off() {}
}
namespace wifisync {
static void merge(const OnlineData &s, OnlineData &o) {
  bool f = o.haveFix; float a = o.lat, b = o.lon; if (s.utc || s.haveFix || s.haveWeather) o = s;
  if (f) { o.haveFix = true; o.lat = a; o.lon = b; } if (s.utc) { o.utc = nowUtc(); o.at = millis(); }
}
void survey(core::ApList &o) { simMs += 3000; o = simAir; o.sortByStrength(); }
bool haveSavedNetwork() { return true; }
bool viaSaved(const core::ApList &, const char *, OnlineData &o, Progress say) {
  joins++; say("Trying your Wi-Fi"); simMs += 4000; if (savedOk) { say("Getting time"); say("Finding position"); say("Getting weather"); merge(simSaved, o); } return savedOk; }
bool viaOpen(const core::ApList &, const char *, OnlineData &o, Progress say) {
  joins++; say("Open: CoffeeShopGuestWifi"); simMs += 4000; merge(simOpen, o); return openOk; }
void off() {}
}
static core::Beacon ap(int id, const char *cc = "US") {
  core::Beacon b = {}; b.bssid[0] = 0x3c; b.bssid[5] = id; b.rssi = -50 - id % 30; b.open = false; strcpy(b.ssid, "net"); strcpy(b.country, cc); return b; }

Watchy7SEG *theWatch;
static void begin(const char *n) { name = n; shot = 0; simBonds = joins = 0; savedOk = openOk = false; simPhone = {}; simSaved = simOpen = {}; simBle = {}; simAir.count = 0; buzzes.clear(); script.clear(); pin = -1; }
// Deep sleep loses everything but RTC memory, so build a fresh object each time.
static void wake(int cause) { delete theWatch; theWatch = new Watchy7SEG(settings); simCause = cause; try { theWatch->run(); } catch (int) {} CHECK(!buzzing); }
static void press(const char *s) {
  keys(s); auto f = script.front(); script.pop_front(); pin = f.first; until = simMs + f.second; simWake = 1ULL << pin; wake(ESP_SLEEP_WAKEUP_EXT1);
}
static int64_t localNow() { return Watchy::RTC.base + simMs / 1000; }
static void tickTo(int64_t local) { // sleep, waking each minute like the real thing
  while (localNow() < local) { simMs += 60000 - (localNow() * 1000 + simMs % 1000) % 60000; wake(ESP_SLEEP_WAKEUP_EXT0); }
}
static int64_t error() { return localNow() - gmtOffset - nowUtc(); }
static int64_t todayAt(int h, int m) { return localNow() / 86400 * 86400 + h * 3600 + m * 60; }

#ifdef WITH_PORTAL
int main(int, char **v) { // serve the dashboard on this computer: portal <folder>
  out = v[1]; name = "portal"; Watchy::RTC.base = time(nullptr) - 3600; faceState.lastGood = 0;
  theWatch = new Watchy7SEG(settings); loadFaceState();
  uint32_t p[] = {8123, 12045, 4300, 950, 0, 7600, 10210}; memcpy(faceState.steps.past, p, sizeof p);
  theWatch->service(); theWatch->portalApp(); printf("portal closed\n"); return 0;
}
#else
int main(int, char **v) {
  out = v[1]; runState.weatherTry = 1; // keep the automatic update quiet until wanted
  // Clock never set: starts in 2000, carries on from a sane date
  Watchy::RTC.base = 946684800;
  begin("01_reset"); wake(0);
  CHECK(localNow() >= core::EARLIEST); CHECK(shot == 1); CHECK(faceState.chime == core::CHIME_QUARTER);
  begin("02_nothing_around"); press("U"); CHECK(!faceState.hasFix); CHECK(joins == 2); CHECK(!faceState.lastGood);

  begin("03_first_weak_time"); for (int i = 0; i < 6; i++) simAir.add(ap(i));
  simBle.found = true; simBle.t = nowUtc() + 20; press("U"); CHECK(llabs(error()) < 40); CHECK(!faceState.lastGood);

  begin("04_own_wifi"); for (int i = 0; i < 9; i++) simAir.add(ap(i));
  savedOk = true; simSaved.online = true; simSaved.trust = core::Trust::Good; simSaved.utc = 1; simSaved.haveFix = true;
  simSaved.lat = 45.52; simSaved.lon = -122.68; simSaved.accuracy = 40; simSaved.haveWeather = true;
  simSaved.temperature = 7.6; simSaved.condition = 61; simSaved.offset = -28800;
  press("U"); CHECK(llabs(error()) <= 1); CHECK(gmtOffset == -28800); CHECK(faceState.hasFix); CHECK(runState.temperature == 8); CHECK(faceState.lastGood);

  begin("05_offline_remembered"); for (int i = 4; i < 14; i++) simAir.add(ap(i));
  faceState.lat = 0; simBle.found = true; simBle.t = nowUtc() + 90000; // a lying clock
  press("U"); CHECK(fabs(faceState.lat - 45.52) < 0.01); CHECK(llabs(error()) <= 1);

  begin("06_phone"); simBonds = 1; simPhone.haveTime = simPhone.haveFix = simPhone.haveOffset = true;
  simPhone.offset = 3600; simPhone.lat = 52.52; simPhone.lon = 13.405; strcpy(simPhone.city, "Berlin");
  Watchy::RTC.base += 777; press("U"); CHECK(joins == 0); CHECK(gmtOffset == 3600); CHECK(llabs(error()) <= 1);

  begin("07_new_zone_no_time"); savedOk = true; simSaved.haveFix = simSaved.haveWeather = true; simSaved.lat = 45.52; simSaved.lon = -122.68;
  simSaved.offset = -28800; simSaved.condition = 1; simSaved.temperature = 12; press("U"); CHECK(gmtOffset == -28800); CHECK(llabs(error()) <= 1);

  sensor.n = 500; begin("08_invert"); bool was = faceState.light; press("700D"); CHECK(faceState.light != was); CHECK(shot == 1);
  begin("09_reset_remembers"); faceState = {}; wake(0); CHECK(faceState.light != was); CHECK(faceState.hasFix); CHECK(settings.gmtOffset != 1); CHECK(theWatch->settings.gmtOffset == -28800);
  CHECK(faceState.steps.base >= 500); sensor.n = 0; // on the watch a reset clears the sensor
  press("D");
  begin("10_long_press_pairs"); press("3000U"); CHECK(pairCalled); CHECK(joins == 0);
  begin("11_low_battery"); volts = 3.2; press("U"); CHECK(joins == 0); volts = 4.1;

  begin("12_faces"); for (int i = 1; i <= 4; i++) { press("B"); CHECK(faceState.face == i % 4); }

  begin("13_menu"); press("MDDUB"); CHECK(shot == 5 + 0);
  begin("14_menu_idle"); press("M"); CHECK(uiIdle);

  // login codes
  begin("15_codes_empty"); press("MMB");
  core::CodeEntry e; CHECK(!core::parseCode("GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", "GitHub", e)); simCodes.push_back(e);
  CHECK(!core::parseCode("otpauth://totp/Bank?secret=JBSWY3DPEHPK3PXP&digits=8", "", e)); simCodes.push_back(e);
  begin("16_codes"); press("MMMDBB");
  begin("17_codes_unsynced"); { int64_t g = faceState.lastGood; faceState.lastGood = 0; press("MMMBBB"); faceState.lastGood = g; }

  // timer: set 7 min, start, leave, sleep, rings within a second of the end
  begin("18_timer"); { press("MDMUUM,BB"); CHECK(runState.timer.running()); CHECK(runState.timer.setMs == 420000);
    int64_t end = runState.timer.endAt; buzzes.clear(); faceState.chime = 0; script.clear(); keys("");
    while (runState.timer.running()) { tickTo(localNow() + 1); if (monoMs() > end + 300000) break; }
    CHECK(!runState.timer.running()); CHECK(buzzes.size() > 5); CHECK(buzzes.size() && buzzes[0] >= 280); }
  begin("19_timer_pause_reset"); press("MDMM,MDBB"); CHECK(!runState.timer.running() && !runState.timer.leftMs);
  begin("20_stopwatch"); press("MDDMM,U,MDBB"); CHECK(!runState.stopwatch.running() && !runState.stopwatch.before);
  begin("21_stopwatch_background"); press("MDDMMBB"); { uint64_t a = runState.stopwatch.ms(monoMs()); tickTo(localNow() + 600); CHECK(runState.stopwatch.ms(monoMs()) - a >= 600000 - 2000); runState.stopwatch.reset(); }

  // alarm: set on the watch for 7:31 on weekdays, snooze once, then stop
  begin("22_alarm_set"); press("MDDDMMMMUMUUMBB");
  { auto &a = faceState.alarms[0]; CHECK(a.on && a.hour == 7 && a.minute == 1 && a.days == 0x3E); }
  // nobody answers: it rings four times, then gives up until the next weekday
  buzzes.clear(); tickTo(todayAt(23, 59) + 60); CHECK(buzzes.size() >= 4 * 70 && buzzes.size() <= 4 * 80);
  { begin("23_alarm_rings"); int64_t t = todayAt(7, 1); int wd = core::weekday(t / 60); if (wd == 0 || wd == 6) t += (wd ? 2 : 1) * 86400;
    tickTo(t - 60); CHECK(buzzes.empty()); begin("23_alarm_rings"); keys(",U"); tickTo(t); CHECK(!buzzes.empty()); CHECK(runState.snoozeAt == t / 60 + 9);
    begin("24_snooze"); tickTo(t + 480); CHECK(buzzes.empty()); keys("M"); tickTo(t + 540); CHECK(!buzzes.empty()); CHECK(!runState.snoozeAt); CHECK(faceState.alarms[0].on); faceState.alarms[0].on = false; }

  // chimes over one hour: three short, one long
  begin("25_chimes"); { faceState.chime = core::CHIME_QUARTER; tickTo(todayAt(12, 1)); buzzes.clear(); tickTo(todayAt(13, 0));
    CHECK(buzzes.size() == 4); int lng = 0, shrt = 0; for (int b : buzzes) b > 500 ? lng++ : shrt++; CHECK(lng == 1 && shrt == 3); }

  // steps: roll over at midnight
  begin("26_steps"); { uint32_t p[] = {8123, 12045, 4300, 950, 0, 7600, 10210}; memcpy(faceState.steps.past, p, sizeof p); sensor.n = 6204; faceState.steps.base = 0;
    tickTo(todayAt(23, 59) + 60); CHECK(faceState.steps.past[0] == 6204 && faceState.steps.past[1] == 8123 && !theWatch->stepsToday()); sensor.n = 2310; press("MDDDDMBB"); }

  // books: read, turn back, sleep on a page through ticks, wake into the page, resume later
  begin("27_books_empty"); press("MDDDDDMBB");
  { std::string t = "THE LIGHTHOUSE\n\n"; for (int i = 0; i < 60; i++) t += "The keeper counted " + std::to_string(i + 1) + " ships before dawn \xE2\x80\x94 each one \xE2\x80\x9Cslower\xE2\x80\x9D than the last, or so it seemed from the gallery.\n\n"; simBooks["Lighthouse.txt"] = t; }
  begin("28_reading"); press("MDDDDDMMDDU"); CHECK(runState.reading); uint32_t at = runState.bookPos; CHECK(at > 100);
  { int before = shot; faceState.chime = 0; tickTo(localNow() + 180); CHECK(shot == before); CHECK(runState.reading); }
  begin("29_wake_to_page"); press("D"); CHECK(runState.reading && runState.bookPos > at); at = runState.bookPos;
  begin("30_small_text"); press("MDM,MDDDMB"); CHECK(!runState.reading); CHECK(faceState.smallText); CHECK(simPos["Lighthouse.txt"] == at);
  begin("31_resume"); press("MDDDDDMMUBBB"); CHECK(runState.bookPos < at); faceState.smallText = false;
  begin("32_book_end"); simPos["Lighthouse.txt"] = simBooks["Lighthouse.txt"].size() - 60; press("MDDDDDMMDDDBBB"); CHECK(simPos["Lighthouse.txt"] < simBooks["Lighthouse.txt"].size());

  // settings
  begin("33_settings"); press("MUM M D M D M BB"); CHECK(faceState.chime == 1 && faceState.quietNights && faceState.h12); faceState.h12 = false; faceState.quietNights = false;
  begin("34_set_time"); press("MUM DDD M UUM M M M M UUUUM BB"); CHECK(!faceState.lastGood); CHECK(gmtOffset == -28800 + 3600);
  begin("35_auto_update"); savedOk = true; simSaved = {}; simSaved.online = true; simSaved.trust = core::Trust::Good; simSaved.utc = 1; simSaved.haveWeather = true; simSaved.temperature = -4; simSaved.condition = 73; simSaved.offset = -28800;
  runState.weatherTry = localNow() / 60 - 31; simMs += 60000; wake(ESP_SLEEP_WAKEUP_EXT0); CHECK(joins == 1); CHECK(llabs(error()) <= 1); CHECK(runState.temperature == -4); tickTo(localNow() + 600); CHECK(joins == 1);
  printf("simulator: %d failed\n", fails); return fails != 0;
}
#endif
