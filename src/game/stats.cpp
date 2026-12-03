#include <random>
#include "game/stats.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "game/math.h"

namespace g6 {

namespace {

std::string filePath(const char* name) {
  static const std::string dir = [] {
    std::string d = configDir();
    ensureDir(d);
    return d;
  }();
  return joinPath(dir, name);
}

bool readTextFile(const std::string& path, std::string& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::ostringstream ss;
  ss << in.rdbuf();
  out = ss.str();
  return true;
}

bool writeTextFile(const std::string& path, const std::string& data) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  out << data;
  return (bool)out;
}

void removeFile(const std::string& path) {
  std::error_code ec;
  std::filesystem::remove(path, ec);
}

std::map<std::string, std::string> parseKeyValues(const std::string& raw) {
  std::map<std::string, std::string> kv;
  std::string line;
  std::istringstream in(raw);
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string key = trimAscii(line.substr(0, eq));
    std::string val = trimAscii(line.substr(eq + 1));
    if (!key.empty()) kv[key] = val;
  }
  return kv;
}

double kvNum(const std::map<std::string, std::string>& kv, const std::string& key, double def) {
  auto it = kv.find(key);
  if (it == kv.end()) return def;
  char* end = nullptr;
  double v = std::strtod(it->second.c_str(), &end);
  if (end == it->second.c_str()) return def;
  return v;
}

std::string serialiseStats(const Stats& s) {
  std::ostringstream out;
  out << "v=" << STATS_VERSION << "\n";
  out << "playtime=" << (long long)(s.playtime) << "\n";
  out << "money=" << (long long)(s.money) << "\n";
  out << "best=" << (long long)(s.best) << "\n";
  out << "created=" << s.createdAt << "\n";
  out << "updated=" << s.updatedAt << "\n";
  return out.str();
}

}  // namespace

Stats loadStats() {
  const std::string path = filePath("stats.cfg");
  std::string raw;
  bool haveRaw = readTextFile(path, raw);

  std::map<std::string, std::string> kv;
  if (haveRaw) kv = parseKeyValues(raw);

  double v = kvNum(kv, "v", 0);
  double playtime = kvNum(kv, "playtime", 0);
  bool valid = haveRaw && (int)v == STATS_VERSION && playtime > 0;

  Stats s;
  uint64_t now = unixMillis();
  s.createdAt = now;
  s.updatedAt = now;

  if (valid) {
    s.playtime = playtime;
    s.money = clampd(kvNum(kv, "money", 0), 0, 1e9);
    s.best = clampd(kvNum(kv, "best", s.money), 0, 1e9);
    s.createdAt = (uint64_t)kvNum(kv, "created", (double)now);
    s.updatedAt = (uint64_t)kvNum(kv, "updated", (double)now);
    s.reset = false;
  } else {
    // Legacy saves and saves with zero playtime are wiped, like the browser game.
    s.reset = haveRaw;
    s.playtime = 0;
    s.money = 0;
    s.best = 0;
    s.v = STATS_VERSION;
    writeTextFile(path, serialiseStats(s));
  }
  return s;
}

void saveStats(Stats& stats, double score) {
  stats.money = clampd(std::round(score), 0, 1e9);
  if (stats.money > stats.best) stats.best = stats.money;
  stats.v = STATS_VERSION;
  stats.updatedAt = unixMillis();
  writeTextFile(filePath("stats.cfg"), serialiseStats(stats));
}

void statsTick(Stats& stats, float dt) {
  stats.playtime += dt;
}

Settings loadSettings() {
  Settings s;
  std::string raw;
  if (readTextFile(filePath("settings.cfg"), raw)) {
    auto kv = parseKeyValues(raw);
    auto it = kv.find("units");
    if (it != kv.end() && (it->second == "mph" || it->second == "kmh")) s.units = it->second;
  }
  return s;
}

void saveSettings(const Settings& settings) {
  std::string units = (settings.units == "mph") ? "mph" : "kmh";
  writeTextFile(filePath("settings.cfg"), "units=" + units + "\n");
}

std::string loadPlayerName() {
  std::string raw;
  if (!readTextFile(filePath("name.txt"), raw)) return "";
  return trimAscii(raw);
}

void savePlayerName(const std::string& name) {
  writeTextFile(filePath("name.txt"), name + "\n");
}

uint64_t loadBlockedUntil() {
  const std::string path = filePath("online_block.cfg");
  std::string raw;
  if (!readTextFile(path, raw)) return 0;
  char* end = nullptr;
  unsigned long long v = std::strtoull(trimAscii(raw).c_str(), &end, 10);
  if (end == raw.c_str()) return 0;
  if ((uint64_t)v > unixMillis()) return (uint64_t)v;
  removeFile(path);
  return 0;
}

void saveBlockedUntil(uint64_t ms) {
  const std::string path = filePath("online_block.cfg");
  if (ms == 0) {
    removeFile(path);
    return;
  }
  writeTextFile(path, std::to_string(ms) + "\n");
}

uint64_t blockedRemainingMs() {
  uint64_t until = loadBlockedUntil();
  uint64_t now = unixMillis();
  return until > now ? until - now : 0;
}

uint32_t loadMapSeed() {
  const std::string path = filePath("map.cfg");
  std::string raw;
  if (readTextFile(path, raw)) {
    auto kv = parseKeyValues(raw);
    double v = kvNum(kv, "v", 0);
    double seed = kvNum(kv, "seed", -1);
    if ((int)v == MAP_VERSION && seed >= 0.0 && seed <= 4294967295.0) return (uint32_t)seed;
  }
  // First run, or a damaged file: choose a seed once and keep it, so every launch
  // builds the same city.
  std::random_device rd;
  uint32_t seed = rd();
  writeTextFile(path, "v=" + std::to_string(MAP_VERSION) + "\nseed=" + std::to_string(seed) + "\n");
  return seed;
}

std::string formatPlaytime(double sec) {
  long long total = (long long)std::floor(std::max(0.0, sec));
  long long h = total / 3600;
  long long m = (total % 3600) / 60;
  long long s = total % 60;
  char buf[64];
  if (h > 0) {
    std::snprintf(buf, sizeof(buf), "%lldH %lldM", h, m);
  } else if (m > 0) {
    std::snprintf(buf, sizeof(buf), "%lldM %lldS", m, s);
  } else {
    std::snprintf(buf, sizeof(buf), "%lldS", s);
  }
  return std::string(buf);
}

}  // namespace g6
