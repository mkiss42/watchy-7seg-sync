// A small real HTTP server with the same interface as the ESP32 one, so the
// dashboard can be used from a browser on this computer (port 8080).
#pragma once
#include "Arduino.h"
#include "LittleFS.h"
#include <functional>
#include <map>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>
enum HTTPMethod { HTTP_GET, HTTP_POST };
enum { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };
struct HTTPUpload { int status; String filename; size_t currentSize; uint8_t buf[1436]; };
struct WebServer {
  typedef std::function<void()> Fn;
  struct R { std::string p; int m; Fn f, u; };
  std::vector<R> r; Fn nf; std::map<std::string, String> a; HTTPUpload up; int ls = -1, c = -1;
  WebServer(int) {}
  void on(const char *p, HTTPMethod m, Fn f, Fn u = nullptr) { r.push_back({p, m, f, u}); }
  void onNotFound(Fn f) { nf = f; }
  void begin() { ls = socket(AF_INET, SOCK_STREAM, 0); int o = 1; setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &o, sizeof o); sockaddr_in s = {}; s.sin_family = AF_INET; s.sin_port = htons(8080); s.sin_addr.s_addr = htonl(INADDR_LOOPBACK); if (bind(ls, (sockaddr *)&s, sizeof s)) perror("bind"); listen(ls, 9); }
  void stop() { ::close(ls); }
  String arg(const char *k) { return a[k]; }
  HTTPUpload &upload() { return up; }
  void send(int code, const char *t, const String &b) { std::string h = "HTTP/1.1 " + std::to_string(code) + " x\r\nContent-Type: " + t + "\r\nContent-Length: " + std::to_string(b.size()) + "\r\nConnection: close\r\n\r\n" + b; for (size_t i = 0; i < h.size();) { ssize_t n = ::send(c, h.data() + i, h.size() - i, MSG_NOSIGNAL); if (n <= 0) break; i += n; } }
  void send_P(int code, const char *t, const char *b) { send(code, t, b); }
  void streamFile(File &f, const char *t) { String s; s.resize(f.size()); f.read((uint8_t *)&s[0], s.size()); send(200, t, s); }
  static String dec(const std::string &s) { String o; for (size_t i = 0; i < s.size(); i++) if (s[i] == '%') { o += (char)strtol(s.substr(i + 1, 2).c_str(), 0, 16); i += 2; } else o += s[i] == '+' ? ' ' : s[i]; return o; }
  void form(const std::string &q) { for (size_t i = 0; i < q.size();) { size_t e = q.find('&', i); if (e == q.npos) e = q.size(); std::string kv = q.substr(i, e - i); size_t k = kv.find('='); if (k != kv.npos) a[dec(kv.substr(0, k))] = dec(kv.substr(k + 1)); i = e + 1; } }
  void handleClient() {
    pollfd p = {ls, POLLIN, 0}; if (poll(&p, 1, 2) <= 0) return;
    c = accept(ls, 0, 0); std::string d; char b[65536]; size_t he; a.clear();
    timeval tv = {1, 0}; setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    while ((he = d.find("\r\n\r\n")) == d.npos) { ssize_t n = recv(c, b, sizeof b, 0); if (n <= 0) { ::close(c); return; } d.append(b, n); }
    std::string low = d.substr(0, he); for (auto &x : low) x = tolower(x);
    size_t cl = low.find("content-length:"), len = cl == low.npos ? 0 : atol(low.c_str() + cl + 15);
    while (d.size() < he + 4 + len) { ssize_t n = recv(c, b, sizeof b, 0); if (n <= 0) break; d.append(b, n); }
    std::string body = d.substr(he + 4), path = d.substr(d.find(' ') + 1); path = path.substr(0, path.find(' ')); int m = d[0] == 'P';
    size_t q = path.find('?'); if (q != path.npos) { form(path.substr(q + 1)); path = path.substr(0, q); }
    for (auto &x : r) if (x.p == path && x.m == m) {
      if (x.u) { size_t fn = body.find("filename=\""); std::string bd = body.substr(0, body.find("\r\n")); size_t s = body.find("\r\n\r\n") + 4, e = body.rfind("\r\n" + bd); fn += 10; up.filename = body.substr(fn, body.find('"', fn) - fn); up.status = UPLOAD_FILE_START; x.u(); up.status = UPLOAD_FILE_WRITE; for (; s < e; s += up.currentSize) { up.currentSize = std::min<size_t>(1436, e - s); memcpy(up.buf, &body[s], up.currentSize); x.u(); } up.status = UPLOAD_FILE_END; x.u(); }
      else if (m) form(body);
      x.f(); ::close(c); return; }
    nf(); ::close(c);
  }
};
