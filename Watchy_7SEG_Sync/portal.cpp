// The dashboard: the watch opens its own Wi-Fi network, protected by a new
// random password each time, and serves a web page on it.
#include "Watchy_7_SEG.h"
#include "dashboard_page.h"
#include "face_state.h"
#include "hal.h"
#include "options.h"
#include "storage.h"
#include "sync_core.h"
#include <LittleFS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_wifi.h>

extern long gmtOffset;

static WebServer *web;
static uint32_t lastUse;
static String message; // waiting to be shown
static File upload;
static String uploadName, uploadError;
static core::CodeEntry list[core::MAX_CODES];

static String quoted(const char *s) {
  String o = "\"";
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\';
    if ((uint8_t)*s >= 32) o += *s;
  }
  return o + "\"";
}

static void ok() { web->send(200, "text/plain", "OK"); }
static void fail(const char *why) { web->send(400, "text/plain", why); }

// Names may not escape the folder or hide.
static bool goodName(const String &n) {
  if (!n.length() || n.length() > 47 || n[0] == '.') return false;
  for (char c : n)
    if ((uint8_t)c < 32 || c == '/' || c == '\\') return false;
  return true;
}

static void sendState() {
  int64_t utc = theWatch->clockUtc();
  String j = "{\"now\":" + String((long long)utc) + ",\"offset\":" + String(gmtOffset) +
             ",\"synced\":" + String((long long)faceState.lastGood) +
             ",\"volts\":" + String(theWatch->getBatteryVoltage(), 2);
  j += ",\"set\":{\"face\":" + String(faceState.face) + ",\"chime\":" + String(faceState.chime) +
       ",\"quiet\":" + String((int)faceState.quietNights) + ",\"light\":" + String((int)faceState.light) +
       ",\"h12\":" + String((int)faceState.h12) + ",\"small\":" + String((int)faceState.smallText) + "}";
  j += ",\"steps\":[" + String(theWatch->stepsToday());
  for (uint32_t s : faceState.steps.past) j += "," + String(s);
  j += "],\"alarms\":[";
  char b[64];
  for (int i = 0; i < core::MAX_ALARMS; i++) {
    const core::Alarm &a = faceState.alarms[i];
    snprintf(b, sizeof b, "%s{\"on\":%s,\"t\":\"%02d:%02d\",\"d\":%d}", i ? "," : "",
             a.on ? "true" : "false", a.hour, a.minute, a.days);
    j += b;
  }
  j += "],\"codes\":["; // names only: keys never leave the watch
  int n = codes::load(list);
  for (int i = 0; i < n; i++) j += (i ? "," : "") + quoted(list[i].name);
  memset(list, 0, sizeof list);
  j += "],\"books\":[";
  static books::Info bk[books::MAX];
  n = books::list(bk, books::MAX);
  for (int i = 0; i < n; i++)
    j += String(i ? "," : "") + "{\"n\":" + quoted(bk[i].name) + ",\"s\":" + String(bk[i].size) + "}";
  j += "],\"total\":" + String(LittleFS.totalBytes()) +
       ",\"free\":" + String(LittleFS.totalBytes() - LittleFS.usedBytes());
  j += ",\"fix\":" + String(faceState.hasFix ? "true" : "false") + ",\"lat\":" + String(faceState.lat, 4) +
       ",\"lon\":" + String(faceState.lon, 4) + ",\"city\":" + quoted(faceState.city) + "}";
  web->send(200, "application/json", j);
}

static void doSet() {
  String k = web->arg("k");
  int v = web->arg("v").toInt();
  if (k == "face" && v >= 0 && v < 4) faceState.face = v;
  else if (k == "chime" && v >= 0 && v < core::CHIME_MODES) faceState.chime = v;
  else if (k == "quiet") faceState.quietNights = v;
  else if (k == "light") faceState.light = v;
  else if (k == "h12") faceState.h12 = v;
  else if (k == "small") faceState.smallText = v;
  else return fail("Unknown setting");
  saveFaceState();
  ok();
}

static void doTime() {
  uint32_t at = millis();
  int64_t ms = strtoll(web->arg("ms").c_str(), nullptr, 10);
  long tz = web->arg("tz").toInt();
  if (!core::plausible(ms / 1000) || tz < -720 || tz > 840) return fail("That time looks wrong");
  theWatch->setOffset(tz * 60);
  theWatch->setClock(ms / 1000, at - ms % 1000, true);
  saveFaceState();
  ok();
}

static void doAlarm() {
  int i = web->arg("i").toInt(), h = web->arg("h").toInt(), m = web->arg("m").toInt();
  if (i < 0 || i >= core::MAX_ALARMS || h < 0 || h > 23 || m < 0 || m > 59) return fail("Bad alarm");
  faceState.alarms[i] = {(uint8_t)h, (uint8_t)m, (uint8_t)(web->arg("d").toInt() & 0x7F), web->arg("on") == "1"};
  saveFaceState();
  ok();
}

static void doAddCode() {
  int n = codes::load(list);
  const char *bad = n >= core::MAX_CODES
                        ? "The watch holds 20 codes at most"
                        : core::parseCode(web->arg("text").c_str(), web->arg("name").c_str(), list[n]);
  if (!bad && !codes::save(list, n + 1)) bad = "No room to save it";
  memset(list, 0, sizeof list);
  bad ? fail(bad) : ok();
}

static void doDeleteCode() {
  int n = codes::load(list), i = web->arg("i").toInt();
  // The name must match too, in case the list changed since the page loaded.
  bool found = i >= 0 && i < n && web->arg("n") == list[i].name;
  if (found) {
    memmove(list + i, list + i + 1, (n - i - 1) * sizeof *list);
    found = codes::save(list, n - 1);
  }
  memset(list, 0, sizeof list);
  found ? ok() : fail("That code is no longer there");
}

// Goes to a hidden file first, so a broken upload never replaces a good book.
static void onUploadData() {
  HTTPUpload &u = web->upload();
  lastUse = millis();
  if (u.status == UPLOAD_FILE_START) {
    uploadError = "";
    uploadName = u.filename;
    if (!goodName(uploadName)) uploadError = "That file name won't work";
    else if (!(upload = LittleFS.open("/.upload", "w"))) uploadError = "Storage problem";
  } else if (u.status == UPLOAD_FILE_WRITE && !uploadError.length()) {
    if (LittleFS.totalBytes() - LittleFS.usedBytes() < u.currentSize + 16384 ||
        upload.write(u.buf, u.currentSize) != u.currentSize)
      uploadError = "Not enough room on the watch";
  } else if (u.status == UPLOAD_FILE_END || u.status == UPLOAD_FILE_ABORTED) {
    if (upload) upload.close();
    if (u.status == UPLOAD_FILE_ABORTED && !uploadError.length()) uploadError = "The upload was cut off";
    if (!uploadError.length() && !LittleFS.rename("/.upload", "/" + uploadName)) uploadError = "Could not save it";
    if (uploadError.length()) LittleFS.remove("/.upload");
    else books::savePosition(uploadName.c_str(), 0);
  }
}

static void doScan() {
  int n = WiFi.scanNetworks(false, true);
  String j = "[";
  for (int i = 0; i < n; i++)
    j += String(i ? "," : "") + "{\"n\":" + quoted(WiFi.SSID(i).c_str()) + ",\"c\":" + String(WiFi.channel(i)) +
         ",\"r\":" + String(WiFi.RSSI(i)) + ",\"o\":" + String(WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false") + "}";
  WiFi.scanDelete();
  web->send(200, "application/json", j + "]");
}

static void doForget() {
  faceState.hasFix = false;
  faceState.lat = faceState.lon = 0;
  memset(faceState.city, 0, sizeof faceState.city);
  runState.haveWeather = false;
  Preferences p;
  p.begin("face", false);
  p.remove("places");
  p.end();
  saveFaceState();
  ok();
}

static void routes() {
  auto on = [](const char *path, HTTPMethod m, void (*fn)()) {
    web->on(path, m, [fn]() { lastUse = millis(); fn(); });
  };
  on("/", HTTP_GET, [] { web->send_P(200, "text/html", DASHBOARD_HTML); });
  on("/api/state", HTTP_GET, sendState);
  on("/api/scan", HTTP_GET, doScan);
  on("/api/set", HTTP_POST, doSet);
  on("/api/time", HTTP_POST, doTime);
  on("/api/alarm", HTTP_POST, doAlarm);
  on("/api/code", HTTP_POST, doAddCode);
  on("/api/codedel", HTTP_POST, doDeleteCode);
  on("/api/forget", HTTP_POST, doForget);
  on("/api/message", HTTP_POST, [] { message = web->arg("m"); ok(); });
  on("/api/del", HTTP_POST, [] {
    goodName(web->arg("f")) && LittleFS.remove("/" + web->arg("f")) ? ok() : fail("Could not delete it");
  });
  on("/api/book", HTTP_GET, [] {
    if (!goodName(web->arg("f"))) return fail("No such file");
    File f = LittleFS.open("/" + web->arg("f"));
    if (!f) return fail("No such file");
    web->streamFile(f, "text/plain; charset=utf-8");
  });
  web->on("/api/upload", HTTP_POST, [] { uploadError.length() ? fail(uploadError.c_str()) : ok(); }, onUploadData);
  web->onNotFound([] { web->send(404, "text/plain", "Nothing here"); });
}

static void howTo(const char *pass) {
  titleBar("DASHBOARD");
  line("Join this Wi-Fi:");
  line(" Watchy-7SEG");
  line("Password:");
  line((String(" ") + pass).c_str());
  line("Then open:");
  line(" 192.168.4.1");
  line("Top left: finish");
  Watchy::display.display(true);
}

static void showMessage(const String &m) {
  titleBar("MESSAGE");
  auto &d = Watchy::display;
  core::layoutPage(m.c_str(), m.length(), 190, 7, [](char) { return 11; }, [&](int row, const char *s) {
    d.setCursor(4, 50 + row * 20);
    d.print(s);
  });
  d.display(true);
  theWatch->vibMotor(150, 4);
}

void Watchy7SEG::portalApp() {
  if (getBatteryVoltage() < 3.4) {
    titleBar("DASHBOARD");
    progress("Battery too low");
    waitButton(5000);
    return;
  }
  char pass[9];
  for (int i = 0; i < 8; i++) pass[i] = '0' + randomNumber(10);
  pass[8] = 0;
  display.epd2.setBusyCallback(0); // no light sleep while the radio is on
  books::ready();
  WiFi.mode(WIFI_AP_STA);          // station side only for the Wi-Fi scan
  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  WiFi.softAP("Watchy-7SEG", pass, 6, 0, 2);
  web = new WebServer(80);
  routes();
  web->begin();
  howTo(pass);
  lastUse = millis();
  uint32_t checked = 0;
  // Turns itself off after 10 minutes without use: the radio is hungry.
  while (millis() - lastUse < 600000) {
    web->handleClient();
    if (message.length()) {
      showMessage(message);
      message = "";
    }
    Btn b = pressedNow();
    if (b == Btn::Back) break;
    if (b != Btn::None) { howTo(pass); while (pressedNow() != Btn::None) delay(10); }
    if (millis() - checked > 500) {
      checked = millis();
      if (service()) howTo(pass);
    }
    delay(2);
  }
  alreadyDown(Btn::Back);
  web->stop();
  delete web;
  web = nullptr;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  memset(pass, 0, sizeof pass);
  display.epd2.setBusyCallback(WatchyDisplay::busyCallback);
}
