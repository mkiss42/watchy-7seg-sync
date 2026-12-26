#include "wifi_sync.h"
#include "options.h"
#include <Arduino_JSON.h>
#include <HTTPClient.h>
#include <NTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <WiFiUdp.h>
#include <esp_wifi.h>

#define USER_AGENT "watchy-7seg-sync/0.2 (+https://github.com/mkiss42/watchy-7seg-sync)"
#define GEOLOCATE_URL "https://api.beacondb.net/v1/geolocate"
#define PROBE_URL "http://connectivitycheck.gstatic.com/generate_204"

// Root certificates that ship inside the ESP32 core.
extern const uint8_t bundleStart[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t bundleEnd[] asm("_binary_x509_crt_bundle_end");

namespace wifisync {

static core::ApList *sink;
static core::Beacon scratch; // too big for the Wi-Fi task's stack

static void onFrame(void *buf, wifi_promiscuous_pkt_type_t type) {
  if (type != WIFI_PKT_MGMT || !sink) return;
  auto *p = (const wifi_promiscuous_pkt_t *)buf;
  int len = p->rx_ctrl.sig_len - 4; // drop the checksum
  // parseBeacon keeps access point announcements only. Frames from phones and
  // laptops are discarded unread.
  if (len <= 0 || !core::parseBeacon(p->payload, len, scratch)) return;
  scratch.rssi = p->rx_ctrl.rssi;
  if (!scratch.channel) scratch.channel = p->rx_ctrl.channel;
  sink->add(scratch);
}

void survey(core::ApList &out) {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  esp_wifi_disconnect();
  sink = &out;
  wifi_promiscuous_filter_t f = {.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT};
  esp_wifi_set_promiscuous_filter(&f);
  esp_wifi_set_promiscuous_rx_cb(onFrame);
  esp_wifi_set_promiscuous(true);
  for (int ch = 1; ch <= 13; ch++) {
    if (esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE) != ESP_OK) continue;
    delay(230); // two beacon intervals
  }
  esp_wifi_set_promiscuous(false);
  delay(20);
  sink = nullptr;
  out.sortByStrength();
}

bool haveSavedNetwork() {
  WiFi.mode(WIFI_STA); // the saved network can only be read with the radio up
  wifi_config_t c = {};
  return esp_wifi_get_config(WIFI_IF_STA, &c) == ESP_OK && c.sta.ssid[0];
}

static bool waitConnected(uint32_t ms) {
  uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    if (WiFi.status() == WL_CONNECTED) return true;
    delay(50);
  }
  return false;
}

static void takeDate(HTTPClient &h, core::Trust trust, OnlineData &out) {
  int64_t t = core::parseHttpDate(h.header("Date").c_str());
  if (trust > out.trust && core::plausible(t)) {
    out.utc = t;
    out.at = millis();
    out.trust = trust;
  }
}

static bool probe(OnlineData &out) {
  HTTPClient h;
  h.setConnectTimeout(3000);
  h.setTimeout(3000);
  h.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  const char *want[] = {"Date"};
  h.collectHeaders(want, 1);
  if (!h.begin(PROBE_URL)) return false;
  int code = h.GET();
  if (code == 204) {
    out.online = true;
  } else if (code > 0) {
    // A login page. We don't touch it, but its reply carries the date.
    out.captive = true;
    takeDate(h, core::Trust::Weak, out);
  }
  h.end();
  return out.online;
}

static void askNtp(const char *host, OnlineData &out) {
  String gateway = WiFi.gatewayIP().toString();
  const char *hosts[] = {host, "time.google.com", gateway.c_str()};
  for (const char *n : hosts) {
    WiFiUDP udp;
    NTPClient c(udp, n, 0);
    c.begin();
    bool ok = c.forceUpdate();
    int64_t t = ok ? (int64_t)c.getEpochTime() : 0;
    c.end();
    if (core::plausible(t)) {
      out.utc = t;
      out.at = millis();
      out.trust = core::Trust::Good;
      return;
    }
  }
}

static void useBundle(WiFiClientSecure &tls) {
  tls.setCACertBundle(bundleStart, bundleEnd - bundleStart);
  tls.setHandshakeTimeout(10);
}

static void geolocate(const core::ApList &aps, OnlineData &out) {
  String body = "{\"considerIp\":true,\"wifiAccessPoints\":[";
  int n = 0;
  for (int i = 0; i < aps.count && n < 25; i++) {
    const core::Beacon &b = aps.ap[i];
    if (!core::usableForLocation(b)) continue;
    char e[112];
    snprintf(e, sizeof e,
             "%s{\"macAddress\":\"%02x:%02x:%02x:%02x:%02x:%02x\","
             "\"signalStrength\":%d,\"channel\":%d}",
             n ? "," : "", b.bssid[0], b.bssid[1], b.bssid[2], b.bssid[3],
             b.bssid[4], b.bssid[5], b.rssi, b.channel);
    body += e;
    n++;
  }
  body += "]}";

  WiFiClientSecure tls;
  useBundle(tls);
  HTTPClient h;
  h.setConnectTimeout(6000);
  h.setTimeout(6000);
  h.setUserAgent(USER_AGENT);
  const char *want[] = {"Date"};
  h.collectHeaders(want, 1);
  if (!h.begin(tls, GEOLOCATE_URL)) return;
  h.addHeader("Content-Type", "application/json");
  int code = h.POST(body);
  // Covers networks that block NTP. The certificate check vouches for it.
  if (code > 0) takeDate(h, core::Trust::Good, out);
  if (code == 200) {
    JSONVar r = JSON.parse(h.getString());
    if (JSON.typeof(r) == "object" && r.hasOwnProperty("location")) {
      double lat = (double)r["location"]["lat"], lon = (double)r["location"]["lng"];
      if (core::validFix(lat, lon)) {
        out.lat = lat;
        out.lon = lon;
        out.accuracy = r.hasOwnProperty("accuracy") ? (double)r["accuracy"] : 0;
        out.fromIp = r.hasOwnProperty("fallback");
        out.haveFix = true;
      }
    }
  }
  h.end();
}

// Weather also gives the UTC offset, with daylight saving.
static void weather(OnlineData &out) {
  char url[240];
  snprintf(url, sizeof url, // position to about 1 km, plenty for weather
           "https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"
           "&current=temperature_2m,weather_code&timezone=auto&temperature_unit=%s",
           out.lat, out.lon, WEATHER_FAHRENHEIT ? "fahrenheit" : "celsius");
  WiFiClientSecure tls;
  useBundle(tls);
  HTTPClient h;
  h.setConnectTimeout(6000);
  h.setTimeout(6000);
  h.setUserAgent(USER_AGENT);
  if (!h.begin(tls, url)) return;
  if (h.GET() == 200) {
    JSONVar r = JSON.parse(h.getString());
    if (JSON.typeof(r) == "object" && r.hasOwnProperty("current") &&
        r.hasOwnProperty("utc_offset_seconds")) {
      out.temperature = (double)r["current"]["temperature_2m"];
      out.condition = (int)r["current"]["weather_code"];
      out.offset = (long)r["utc_offset_seconds"];
      out.haveWeather = true;
    }
  }
  h.end();
}

static bool session(const core::ApList &aps, const char *ntp, OnlineData &out, Progress say) {
  if (!probe(out)) return false;
  say("Getting time");
  askNtp(ntp, out);
  if (!out.haveFix) {
    say("Finding position");
    geolocate(aps, out);
  }
  if (out.haveFix) {
    say("Getting weather");
    weather(out);
  }
  return true;
}

bool viaSaved(const core::ApList &aps, const char *ntp,
              OnlineData &out, Progress say) {
  if (!haveSavedNetwork()) return false;
  say("Trying your Wi-Fi");
  WiFi.begin();
  bool ok = false;
  if (waitConnected(9000)) {
    snprintf(out.via, sizeof out.via, "%s", WiFi.SSID().c_str());
    ok = session(aps, ntp, out, say);
  }
  WiFi.disconnect();
  return ok;
}

bool viaOpen(const core::ApList &aps, const char *ntp,
             OnlineData &out, Progress say) {
  WiFi.mode(WIFI_STA);
  // Keep these networks out of flash, or they would replace your saved one.
  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  char tried[3][33] = {};
  int n = 0;
  for (int i = 0; i < aps.count && n < 3; i++) {
    const core::Beacon &b = aps.ap[i];
    if (!b.open || !b.ssid[0] || b.rssi < -82) continue;
    if (!strncmp(b.ssid, "DIRECT-", 7)) continue; // printers and TVs
    bool dup = false;
    for (int k = 0; k < n; k++) dup |= !strcmp(tried[k], b.ssid);
    if (dup) continue;
    strcpy(tried[n++], b.ssid);
    char line[48];
    snprintf(line, sizeof line, "Open: %.16s", b.ssid);
    say(line);
    WiFi.begin(b.ssid, nullptr, b.channel, b.bssid);
    bool ok = false;
    if (waitConnected(7000)) {
      snprintf(out.via, sizeof out.via, "%s", b.ssid);
      ok = session(aps, ntp, out, say);
    }
    WiFi.disconnect();
    delay(100);
    if (ok) return true;
  }
  return false;
}

void off() {
  WiFi.disconnect();
  WiFi.mode(WIFI_OFF);
}

} // namespace wifisync
