#include "phone_link.h"
#include "sync_core.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <string>
#include <vector>

// Android: speaks the protocol of the MiteOS companion app (Apache-2.0),
//   https://github.com/Adammantium/MiteOS-CompanionApp
// iPhone: reads Apple's built-in Current Time Service. No app involved, but
//   iOS offers no position that way.
#define NUS_SERVICE "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_RX      "6E400002-B5A3-F393-E0A9-E50E24DCCA9E" // phone -> watch
#define NUS_TX      "6E400003-B5A3-F393-E0A9-E50E24DCCA9E" // watch -> phone

static const char *DEVICE_NAME = "7SEG";
static const size_t MAX_REPLY = 8192;

static volatile bool linkUp, linkSecure, linkSubscribed, replyDone;
static volatile uint16_t linkHandle;
static bool pairing;
static std::vector<NimBLEAddress> known;
static std::string reply;
static NimBLEServer *server;
static NimBLECharacteristic *tx;

static bool isKnown(const NimBLEAddress &a) {
  for (auto &k : known)
    if (k == a) return true;
  return false;
}

class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *, NimBLEConnInfo &c) override {
    linkHandle = c.getConnHandle();
    linkUp = true;
    NimBLEDevice::startSecurity(linkHandle);
  }
  void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int) override {
    linkUp = false;
    linkSecure = false;
    linkSubscribed = false;
  }
  void onAuthenticationComplete(NimBLEConnInfo &c) override {
    // Strangers may only bond while the pairing screen is up.
    if (!c.isEncrypted() || !(pairing || isKnown(c.getIdAddress()))) {
      if (c.isBonded() && !isKnown(c.getIdAddress()))
        NimBLEDevice::deleteBond(c.getIdAddress());
      server->disconnect(c.getConnHandle());
      return;
    }
    linkSecure = true;
  }
};

class RxCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *ch, NimBLEConnInfo &) override {
    if (!linkSecure || replyDone) return;
    std::string v = ch->getValue();
    if (reply.size() + v.size() > MAX_REPLY) return;
    reply += v;
    if (core::jsonComplete(reply.data(), reply.size())) replyDone = true;
  }
};

class TxCb : public NimBLECharacteristicCallbacks {
  void onSubscribe(NimBLECharacteristic *, NimBLEConnInfo &, uint16_t v) override {
    linkSubscribed = v != 0;
  }
};

static ServerCb serverCb;
static RxCb rxCb;
static TxCb txCb;

static bool waitFor(volatile bool &flag, uint32_t ms) {
  uint32_t t0 = millis();
  while (!flag && millis() - t0 < ms) delay(20);
  return flag;
}

static void startServer() {
  linkUp = false;
  linkSecure = false;
  linkSubscribed = false;
  replyDone = false;
  NimBLEDevice::init(DEVICE_NAME);
  NimBLEDevice::setMTU(500);
  NimBLEDevice::setSecurityAuth(true, false, true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  known.clear();
  for (int i = 0; i < NimBLEDevice::getNumBonds(); i++)
    known.push_back(NimBLEDevice::getBondedAddress(i));

  server = NimBLEDevice::createServer();
  server->setCallbacks(&serverCb, false);
  server->advertiseOnDisconnect(true);
  NimBLEService *svc = server->createService(NUS_SERVICE);
  tx = svc->createCharacteristic(NUS_TX, NIMBLE_PROPERTY::NOTIFY |
                                             NIMBLE_PROPERTY::READ |
                                             NIMBLE_PROPERTY::READ_ENC);
  tx->setCallbacks(&txCb);
  NimBLECharacteristic *rx = svc->createCharacteristic(
      NUS_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR |
                  NIMBLE_PROPERTY::WRITE_ENC);
  rx->setCallbacks(&rxCb);
  svc->start();

  NimBLEAdvertisementData adv, scan;
  adv.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  // Soliciting Apple's notification service makes a paired iPhone reconnect
  // by itself. (128-bit UUID 7905F431-..., little-endian.)
  static const uint8_t ancs[] = {17,   0x15, 0xD0, 0x00, 0x2D, 0x12,
                                 0x1E, 0x4B, 0x0F, 0xA4, 0x99, 0x4E,
                                 0xCE, 0xB5, 0x31, 0xF4, 0x05, 0x79};
  adv.addData(ancs, sizeof ancs);
  adv.setName(DEVICE_NAME);
  scan.addServiceUUID(NUS_SERVICE);
  NimBLEAdvertising *a = NimBLEDevice::getAdvertising();
  a->setAdvertisementData(adv);
  a->setScanResponseData(scan);
  a->start();
}

// Sends a command and waits for one JSON object back.
static bool ask(const char *cmd, uint32_t ms) {
  replyDone = true; // ignore stragglers from the previous answer
  delay(50);
  reply.clear();
  replyDone = false;
  uint32_t t0 = millis(), last = 0;
  while (!replyDone && linkUp && millis() - t0 < ms) {
    // The app ignores repeats of a command it has already handled.
    if (!last || millis() - last > 1500) {
      tx->setValue((const uint8_t *)cmd, strlen(cmd));
      tx->notify();
      last = millis();
    }
    delay(20);
  }
  bool ok = replyDone;
  replyDone = true;
  return ok;
}

static bool askAndroid(PhoneData &out) {
  if (!waitFor(linkSubscribed, 5000)) return false;
  if (ask("GET_CONFIGURATION=", 7000)) {
    out.at = millis();
    double tz, ms;
    if (core::jsonNumber(reply.c_str(), "tz", tz) && fabs(tz) <= 14 * 60) {
      out.offset = lround(tz) * 60;
      out.haveOffset = true;
    }
    if (core::jsonNumber(reply.c_str(), "time", ms)) {
      out.utc = (int64_t)(ms / 1000);
      out.haveTime = core::plausible(out.utc);
    }
    // This reply also carries the app's Home Assistant token and one-time-code
    // secrets. We don't use them, so wipe them straight away.
    std::fill(reply.begin(), reply.end(), '\0');
    reply.clear();
  }
  if (linkUp && ask("GET_POS=", 7000)) {
    double lat, lon;
    if (core::jsonNumber(reply.c_str(), "lat", lat) &&
        core::jsonNumber(reply.c_str(), "lon", lon) && core::validFix(lat, lon)) {
      out.lat = lat;
      out.lon = lon;
      out.haveFix = true;
      core::jsonString(reply.c_str(), "city", out.city, sizeof out.city);
    }
  }
  return out.haveTime || out.haveFix;
}

static bool askIphone(PhoneData &out) {
  NimBLEClient *cl = server->getClient(linkHandle);
  NimBLERemoteService *svc = cl ? cl->getService(NimBLEUUID((uint16_t)0x1805)) : nullptr;
  if (!svc) return false;
  NimBLERemoteCharacteristic *now = svc->getCharacteristic(NimBLEUUID((uint16_t)0x2A2B));
  if (!now) return false;
  NimBLEAttValue v = now->readValue();
  int64_t local = core::parseCurrentTime(v.data(), v.size());
  out.at = millis();
  if (!core::plausible(local)) return false;

  // Without the time zone the clock face would be right but UTC unknown, so
  // only accept the pair together.
  NimBLERemoteCharacteristic *info = svc->getCharacteristic(NimBLEUUID((uint16_t)0x2A0F));
  if (!info) return false;
  NimBLEAttValue z = info->readValue();
  if (z.size() < 2) return false;
  int8_t zone = (int8_t)z.data()[0]; // quarter hours, -128 = unknown
  uint8_t dst = z.data()[1];         // quarter hours, 255 = unknown
  if (zone < -48 || zone > 56) return false;
  out.offset = (zone + (dst == 255 ? 0 : dst)) * 900L;
  out.haveOffset = true;
  out.utc = local - out.offset;
  out.haveTime = true;
  return true;
}

namespace phone {

int bonds() {
  NimBLEDevice::init(DEVICE_NAME);
  return NimBLEDevice::getNumBonds();
}

bool pair(uint32_t timeoutMs) {
  pairing = true;
  startServer();
  bool ok = waitFor(linkSecure, timeoutMs);
  if (ok) delay(1500); // let the phone finish storing its keys
  pairing = false;
  return ok;
}

bool sync(PhoneData &out, uint32_t connectTimeoutMs) {
  pairing = false;
  startServer();
  if (known.empty() || !waitFor(linkSecure, connectTimeoutMs)) return false;
  out.connected = true;
  bool ok = askIphone(out);
  if (!ok && linkUp) ok = askAndroid(out);
  return ok;
}

class TimeScan : public NimBLEScanCallbacks {
public:
  BroadcastTime *out;
  volatile bool hit = false;
  void onResult(const NimBLEAdvertisedDevice *d) override {
    if (hit) return;
    core::BleTime t;
    const auto &p = d->getPayload();
    if (core::parseBleAdvert(p.data(), p.size(), t)) {
      out->t = t.t;
      out->isLocal = t.isLocal;
      out->at = millis();
      out->found = true;
      hit = true;
    }
  }
};

bool listenForTime(BroadcastTime &out, uint32_t ms) {
  static TimeScan cb;
  cb.out = &out;
  cb.hit = false;
  NimBLEDevice::init(DEVICE_NAME);
  NimBLEScan *s = NimBLEDevice::getScan();
  s->setScanCallbacks(&cb, true);
  s->setActiveScan(false);
  s->setInterval(100);
  s->setWindow(95);
  s->setMaxResults(0); // report only, store nothing
  s->start(ms, false);
  waitFor(cb.hit, ms);
  s->stop();
  return out.found;
}

void off() {
  if (NimBLEDevice::isInitialized()) NimBLEDevice::deinit(true);
}

} // namespace phone
