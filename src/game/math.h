#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

// Turns a box-local direction into world space: roll (around Z), then pitch
// (around X), then yaw (around Y). With pitch and roll at zero this is the same
// as the plain yaw rotation the renderer always used.
inline void rotateBoxVector(float x, float y, float z, float yaw, float pitch, float roll,
                            float& ox, float& oy, float& oz) {
  float cr = std::cos(roll), sr = std::sin(roll);
  float x1 = x * cr - y * sr;
  float y1 = x * sr + y * cr;
  float z1 = z;
  float cp = std::cos(pitch), sp = std::sin(pitch);
  float y2 = y1 * cp - z1 * sp;
  float z2 = y1 * sp + z1 * cp;
  float x2 = x1;
  float cy = std::cos(yaw), sy = std::sin(yaw);
  ox = x2 * cy + z2 * sy;
  oy = y2;
  oz = -x2 * sy + z2 * cy;
}

// On-foot hop. Gravity brings the figure back to the ground.
constexpr float HOP_SPEED = 6.5f;      // m/s at take-off, about 1.2 m high
constexpr float HOP_GRAVITY = 18.0f;   // m/s^2
inline void stepHop(float& height, float& vel, bool jumpRequested, float dt) {
  if (jumpRequested && height <= 0.0f) vel = HOP_SPEED;
  if (height > 0.0f || vel > 0.0f) {
    vel -= HOP_GRAVITY * dt;
    height += vel * dt;
    if (height <= 0.0f) {
      height = 0.0f;
      vel = 0.0f;
    }
  }
}

// One step of a damped spring pulling x toward target (used for body roll and dive).
inline void stepSpring(float& x, float& v, float target, float dt, float k, float c) {
  v += (k * (target - x) - c * v) * dt;
  x += v * dt;
}

// Tyre grip, in m/s^2 of sideways force. The handbrake cuts it so the rear can slide.
constexpr float CAR_GRIP = 22.0f;
constexpr float BIKE_GRIP = 18.0f;
constexpr float HANDBRAKE_GRIP = 0.55f;

// Tyres have a limited sideways grip. A turn that needs more than that is cut back.
inline float understeerScale(float latDemand, float grip) {
  return latDemand > grip ? grip / latDemand : 1.0f;
}

// Sideways speed. Handbrake steering pushes the car out of the turn; the tyres then
// pull it straight again, so the slide fades when the handbrake is let go.
inline float stepLateral(float lat, float speed, float steer, bool handbrake, float grip, float dt) {
  if (handbrake && std::abs(speed) > 8.0f) lat += steer * speed * 0.35f * dt;
  lat *= std::exp(-grip * 0.12f * dt);
  return lat;
}

// A bike wipes out only when it is near top speed AND the rider has nearly full
// steering lock AND the turn is hard enough to be over about 2 g.
constexpr float BIKE_WIPEOUT_FULL = 0.90f;       // fraction of top speed
constexpr float BIKE_WIPEOUT_STEER = 0.95f;      // nearly full lock
constexpr float BIKE_WIPEOUT_LATERAL = 20.0f;    // m/s^2
inline bool bikeWipeout(bool bike, float speed, float vMax, float steerInput, float yawRate) {
  return bike && std::abs(speed) >= BIKE_WIPEOUT_FULL * vMax &&
         std::abs(steerInput) >= BIKE_WIPEOUT_STEER &&
         std::abs(speed) * std::abs(yawRate) >= BIKE_WIPEOUT_LATERAL;
}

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
// Android and other sandboxed platforms have no HOME or APPDATA, so the platform
// layer sets the folder once at startup. Desktop builds never call this.
void setConfigDirOverride(const std::string& dir);
bool ensureDir(const std::string& path);
std::string joinPath(const std::string& a, const std::string& b);
uint64_t unixMillis();
uint64_t unixSeconds();
std::string localIPv4();

// Small UTF-8-ish helpers (the game only needs ASCII input).
std::string toLowerAscii(const std::string& s);
std::string trimAscii(const std::string& s);

}  // namespace g6
