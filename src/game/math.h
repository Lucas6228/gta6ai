#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

// raylib defines PI as a macro; the simulation uses a typed constant instead.
#ifdef PI
#undef PI
#endif

namespace g6 {

constexpr float PI = 3.14159265358979323846f;
constexpr float TAU = 6.28318530717958647692f;

inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline double clampd(double v, double a, double b) { return v < a ? a : (v > b ? b : v); }
inline int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float angNorm(float a) {
  while (a > PI) a -= TAU;
  while (a < -PI) a += TAU;
  return a;
}
inline float smoothstep01(float t) {
  t = clampf(t, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}
inline float dist2(float ax, float az, float bx, float bz) {
  float dx = ax - bx, dz = az - bz;
  return dx * dx + dz * dz;
}
inline float segDist2(float ax, float az, float bx, float bz, float px, float pz) {
  float dx = bx - ax, dz = bz - az;
  float l2 = dx * dx + dz * dz;
  float t = l2 > 1e-6f ? ((px - ax) * dx + (pz - az) * dz) / l2 : 0.0f;
  t = clampf(t, 0.0f, 1.0f);
  float qx = ax + dx * t, qz = az + dz * t;
  float ex = px - qx, ez = pz - qz;
  return ex * ex + ez * ez;
}
inline float len3(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

struct Vec2 {
  float x = 0.0f, z = 0.0f;
};

struct Vec3 {
  float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct Col {
  float r = 0.0f, g = 0.0f, b = 0.0f;
};

// Deterministic mulberry32, matching the browser game's chunk generator.
struct Rng {
  uint32_t s = 0;
  explicit Rng(uint32_t seed) : s(seed) {}
  uint32_t nextU32();
  float next();
  float range(float a, float b) { return a + next() * (b - a); }
  int rangeInt(int a, int b) { return a + (int)(next() * (float)(b - a + 1)); }
};

uint32_t hashSeed(int cx, int cz);

// Platform helpers (used by stats / anti-cheat persistence).
std::string configDir();
bool ensureDir(const std::string& path);
std::string joinPath(const std::string& a, const std::string& b);
uint64_t unixMillis();
uint64_t unixSeconds();
std::string localIPv4();

// Small UTF-8-ish helpers (the game only needs ASCII input).
std::string toLowerAscii(const std::string& s);
std::string trimAscii(const std::string& s);

}  // namespace g6
