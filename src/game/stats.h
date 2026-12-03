#pragma once

#include <cstdint>
#include <string>

namespace g6 {

constexpr int STATS_VERSION = 2;
constexpr int MAP_VERSION = 1;
constexpr uint32_t ANTI_BLOCK_MS = 5u * 60u * 1000u;

struct Stats {
  int v = STATS_VERSION;
  double playtime = 0.0;
  double money = 0.0;
  double best = 0.0;
  uint64_t createdAt = 0;
  uint64_t updatedAt = 0;
  bool reset = false;
};

struct Settings {
  std::string units = "kmh";  // "kmh" or "mph"
};

Stats loadStats();
// The map seed, created once on first run and kept in map.cfg.
uint32_t loadMapSeed();
void saveStats(Stats& stats, double score);
void statsTick(Stats& stats, float dt);

Settings loadSettings();
void saveSettings(const Settings& settings);

std::string loadPlayerName();
void savePlayerName(const std::string& name);

uint64_t loadBlockedUntil();
void saveBlockedUntil(uint64_t ms);
uint64_t blockedRemainingMs();

std::string formatPlaytime(double sec);

}  // namespace g6
