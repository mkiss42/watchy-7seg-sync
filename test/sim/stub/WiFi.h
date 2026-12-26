#pragma once
#include "Arduino.h"
#define WIFI_AP_STA 3
#define WIFI_OFF 0
#define WIFI_AUTH_OPEN 0
struct SimWiFi {
  void mode(int) {} void softAP(const char *, const char *p, int, int, int) { printf("password %zu digits\n", strlen(p)); fflush(stdout); } void softAPdisconnect(bool) {}
  int scanNetworks(bool, bool) { return 2; } String SSID(int i) { return i ? "Cafe \"Lux\" <b>" : "Home"; } int channel(int) { return 6; } int RSSI(int i) { return -50 - i * 20; } int encryptionType(int i) { return 3 - 3 * i; } void scanDelete() {}
};
extern SimWiFi WiFi;
