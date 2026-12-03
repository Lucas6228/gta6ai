#include "game/math.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace g6 {

uint32_t Rng::nextU32() {
  s += 0x6D2B79F5u;
  uint32_t a = s;
  uint32_t t = (a ^ (a >> 15)) * (1u | a);
  t = (t + (t ^ (t >> 7)) * (61u | t)) ^ t;
  return t ^ (t >> 14);
}

float Rng::next() { return (float)(nextU32() / 4294967296.0); }

uint32_t hashSeed(int cx, int cz) {
  uint32_t x = (uint32_t)cx * 73856093u;
  uint32_t z = (uint32_t)cz * 19349663u;
  return (x ^ z ^ 0x9E3779B9u);
}

std::string joinPath(const std::string& a, const std::string& b) {
  if (a.empty()) return b;
  char last = a[a.size() - 1];
  if (last == '/' || last == '\\') return a + b;
  return a + "/" + b;
}

bool ensureDir(const std::string& path) {
  std::error_code ec;
  std::filesystem::create_directories(path, ec);
  return !ec;
}

static std::string g_configDirOverride;

void setConfigDirOverride(const std::string& dir) {
  g_configDirOverride = dir;
}

std::string configDir() {
  if (!g_configDirOverride.empty()) return g_configDirOverride;
  const char* overrideDir = std::getenv("GTA6_CONFIG_DIR");
  if (overrideDir && *overrideDir) return overrideDir;
#if defined(_WIN32)
  const char* appdata = std::getenv("APPDATA");
  if (appdata && *appdata) return joinPath(appdata, "GTA6AI");
  const char* profile = std::getenv("USERPROFILE");
  if (profile && *profile) return joinPath(profile, "GTA6AI");
  return "GTA6AI";
#elif defined(__APPLE__)
  const char* home = std::getenv("HOME");
  if (home && *home) return joinPath(home, "Library/Application Support/GTA6AI");
  return "GTA6AI";
#else
  const char* xdg = std::getenv("XDG_DATA_HOME");
  if (xdg && *xdg) return joinPath(xdg, "gta6ai");
  const char* home = std::getenv("HOME");
  if (home && *home) return joinPath(home, ".local/share/gta6ai");
  return "gta6ai";
#endif
}

uint64_t unixMillis() {
  using namespace std::chrono;
  return (uint64_t)duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

uint64_t unixSeconds() {
  using namespace std::chrono;
  return (uint64_t)duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

std::string localIPv4() {
#if defined(_WIN32)
  static bool wsa = false;
  if (!wsa) {
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
    wsa = true;
  }
#endif
  char host[256] = {0};
  if (gethostname(host, sizeof(host) - 1) != 0) return "127.0.0.1";
  struct addrinfo hints;
  std::memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo* res = nullptr;
  if (getaddrinfo(host, nullptr, &hints, &res) != 0) return "127.0.0.1";
  std::string best = "127.0.0.1";
  for (struct addrinfo* p = res; p; p = p->ai_next) {
    char buf[INET_ADDRSTRLEN] = {0};
    auto* sa = (struct sockaddr_in*)p->ai_addr;
    if (inet_ntop(AF_INET, &sa->sin_addr, buf, sizeof(buf))) {
      std::string ip(buf);
      if (ip.rfind("127.", 0) != 0 && ip != "0.0.0.0") {
        best = ip;
        break;
      }
    }
  }
  freeaddrinfo(res);
  return best;
}

std::string toLowerAscii(const std::string& s) {
  std::string out = s;
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
  }
  return out;
}

std::string trimAscii(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
  return s.substr(a, b - a);
}

}  // namespace g6
