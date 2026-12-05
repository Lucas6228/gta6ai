#include "game/game.h"
#include "game/version.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "game/profanity.h"

namespace g6 {

namespace {

// Steering feel: lower rate and slower response make the wheel easier to hold.
constexpr float STEER_EASE = 0.62f;
constexpr float STEER_RESPONSE = 5.0f;

// Suspension: a damped spring pulls the body toward a lean set by the car's forces.
constexpr float SUSP_K = 60.0f;
constexpr float SUSP_C = 11.0f;
constexpr float SUSP_PITCH_PER_ACCEL = 0.004f;
constexpr float SUSP_ROLL_PER_ACCEL = 0.004f;

constexpr float SHADOW_HALF = 0.004f;

const Col CAR_COLORS[] = {
    {0.82f, 0.82f, 0.84f}, {0.72f, 0.18f, 0.16f}, {0.16f, 0.40f, 0.72f},
    {0.88f, 0.66f, 0.20f}, {0.20f, 0.23f, 0.27f}, {0.45f, 0.28f, 0.66f},
    {0.22f, 0.52f, 0.34f}, {0.62f, 0.62f, 0.62f}, {0.55f, 0.18f, 0.20f}};
constexpr int CAR_COLOR_COUNT = (int)(sizeof(CAR_COLORS) / sizeof(CAR_COLORS[0]));

const Col BIKE_COLORS[] = {
    {0.80f, 0.14f, 0.12f}, {0.14f, 0.42f, 0.82f}, {0.92f, 0.74f, 0.14f},
    {0.28f, 0.72f, 0.38f}, {0.78f, 0.78f, 0.80f}, {0.38f, 0.24f, 0.62f}};
constexpr int BIKE_COLOR_COUNT = (int)(sizeof(BIKE_COLORS) / sizeof(BIKE_COLORS[0]));

const Col SHIRTS[] = {
    {0.85f, 0.30f, 0.28f}, {0.28f, 0.48f, 0.85f}, {0.88f, 0.72f, 0.28f},
    {0.32f, 0.72f, 0.42f}, {0.70f, 0.38f, 0.80f}, {0.90f, 0.55f, 0.25f},
    {0.92f, 0.92f, 0.90f}, {0.24f, 0.68f, 0.68f}};
constexpr int SHIRT_COUNT = (int)(sizeof(SHIRTS) / sizeof(SHIRTS[0]));

const Col SKINS[] = {
    {0.82f, 0.62f, 0.45f}, {0.58f, 0.38f, 0.25f}, {0.93f, 0.76f, 0.60f},
    {0.44f, 0.29f, 0.19f}, {0.98f, 0.82f, 0.68f}};
constexpr int SKIN_COUNT = (int)(sizeof(SKINS) / sizeof(SKINS[0]));

const Col NET_COLORS[] = {
    {0.30f, 0.85f, 1.00f}, {1.00f, 0.58f, 0.28f}, {0.45f, 1.00f, 0.52f},
    {1.00f, 0.45f, 0.78f}, {1.00f, 0.90f, 0.32f}, {0.72f, 0.62f, 1.00f},
    {0.30f, 1.00f, 0.90f}, {1.00f, 0.38f, 0.38f}};
constexpr int NET_COLOR_COUNT = (int)(sizeof(NET_COLORS) / sizeof(NET_COLORS[0]));

const char* RADIO_NAMES[] = {"OFF", "SYNTH", "ROCK", "CHILL"};

// Ground shadows are thin boxes. Shadows used to share one height, so any two
// that overlapped had the same top face and flickered. Each shadow now sits at
// one of 12 small heights chosen from its position, so neighbours nearly always
// differ. Every shadow stays above the road markings (top at 0.05).
float shadowCenterY(float x, float z) {
  uint32_t a = (uint32_t)(int)std::floor(x * 4.0f);
  uint32_t b = (uint32_t)(int)std::floor(z * 4.0f);
  uint32_t h = a * 73856093u ^ b * 19349663u;
  h ^= h >> 13;
  int layer = (int)(h % 12u);
  return 0.06f + layer * 0.009f + SHADOW_HALF;
}

float dist2f(float ax, float az, float bx, float bz) {
  float dx = ax - bx, dz = az - bz;
  return dx * dx + dz * dz;
}

}  // namespace

const VehicleDef VEHICLES[VEH_COUNT] = {
    {"van", "BOX VAN", 30.0f, 9.0f, 16.0f, 36.0f, 1.9f, 46.0f, 2.05f, 2.15f, 0.95f, 4.6f,
     1.90f, 0.72f, 1.60f, 6.0f, 10.0f, 21, false, {}, false, {0.70f, 0.62f, 0.30f}},
    {"sedan", "SEDAN", 40.0f, 14.0f, 22.0f, 50.0f, 2.4f, 64.0f, 1.85f, 2.00f, 0.78f, 4.2f,
     1.72f, 0.66f, 2.10f, 9.0f, 15.0f, 40, false, {}, false, {0.70f, 0.22f, 0.20f}},
    {"sport", "SPORTS CAR", 68.0f, 14.0f, 34.0f, 80.0f, 2.9f, 84.0f, 1.80f, 2.02f, 0.62f, 4.3f,
     1.60f, 0.50f, 1.90f, 14.0f, 22.0f, 21, false, {}, false, {0.20f, 0.48f, 0.80f}},
    {"super", "SUPERCAR", 96.0f, 15.0f, 46.0f, 112.0f, 3.2f, 100.0f, 1.75f, 2.00f, 0.55f, 4.4f,
     1.55f, 0.44f, 1.70f, 18.0f, 28.0f, 7, false, {}, false, {0.92f, 0.74f, 0.18f}},
    {"hatch", "HATCHBACK", 36.0f, 12.0f, 20.0f, 46.0f, 2.5f, 66.0f, 1.80f, 1.85f, 0.72f, 3.8f,
     1.60f, 0.62f, 1.85f, 9.0f, 15.0f, 36, false, {}, false, {0.55f, 0.80f, 0.35f}},
    {"pickup", "PICKUP", 34.0f, 10.0f, 15.0f, 40.0f, 2.1f, 52.0f, 2.25f, 2.05f, 0.90f, 5.4f,
     1.80f, 0.80f, 1.90f, 8.0f, 13.0f, 18, false, {}, false, {0.45f, 0.36f, 0.25f}},
    {"suv", "SUV", 42.0f, 12.0f, 18.0f, 44.0f, 2.2f, 58.0f, 2.10f, 1.95f, 0.95f, 4.9f,
     1.75f, 0.80f, 2.40f, 9.0f, 14.0f, 24, false, {}, false, {0.20f, 0.25f, 0.30f}},
    {"taxi", "TAXI", 39.0f, 13.0f, 21.0f, 48.0f, 2.4f, 62.0f, 1.85f, 2.00f, 0.78f, 4.4f,
     1.72f, 0.66f, 2.15f, 9.0f, 15.0f, 22, false, {0.95f, 0.75f, 0.10f}, true, {0.95f, 0.75f, 0.10f}},
    {"bike", "STREET BIKE", 72.0f, 8.0f, 42.0f, 86.0f, 3.3f, 74.0f, 0.80f, 0.50f, 0.70f, 2.6f,
     0.0f, 0.0f, 0.0f, 16.0f, 26.0f, 6, true, {}, false, {0.80f, 0.20f, 0.16f}},
    {"blackbird", "BLACKBIRD", 134.1f, 8.0f, 64.0f, 150.0f, 3.6f, 92.0f, 0.75f, 0.50f, 0.68f, 2.7f,
     0.0f, 0.0f, 0.0f, 26.0f, 36.0f, 2, true, {0.015f, 0.015f, 0.02f}, true, {0.03f, 0.03f, 0.04f}},
    {"coupe", "COUPE", 40.0f, 14.0f, 22.0f, 50.0f, 2.4f, 64.0f, 1.85f, 2.00f, 0.78f, 4.2f,
     1.72f, 0.66f, 2.10f, 9.0f, 15.0f, 14, false, {}, false, {0.75f, 0.10f, 0.12f}},
    {"muscle", "MUSCLE", 68.0f, 14.0f, 34.0f, 80.0f, 2.9f, 84.0f, 1.80f, 2.02f, 0.62f, 4.3f,
     1.60f, 0.50f, 1.90f, 14.0f, 22.0f, 10, false, {}, false, {0.12f, 0.14f, 0.18f}},
    {"dirtbike", "DIRT BIKE", 72.0f, 8.0f, 42.0f, 86.0f, 3.3f, 74.0f, 0.80f, 0.50f, 0.70f, 2.6f,
     0.0f, 0.0f, 0.0f, 16.0f, 26.0f, 9, true, {}, false, {0.45f, 0.36f, 0.25f}},
    {"police", "POLICE CRUISER", 40.0f, 14.0f, 22.0f, 50.0f, 2.4f, 64.0f, 1.85f, 2.00f, 0.78f, 4.2f,
     1.72f, 0.66f, 2.10f, 9.0f, 15.0f, 0, false, {0.92f, 0.93f, 0.95f}, true, {0.20f, 0.30f, 0.60f}},
    {"police_suv", "POLICE SUV", 42.0f, 12.0f, 18.0f, 44.0f, 2.2f, 58.0f, 2.10f, 1.95f, 0.95f, 4.9f,
     1.75f, 0.80f, 2.40f, 9.0f, 14.0f, 0, false, {0.92f, 0.93f, 0.95f}, true, {0.20f, 0.30f, 0.60f}},
    {"police_bike", "POLICE BIKE", 72.0f, 8.0f, 42.0f, 86.0f, 3.3f, 74.0f, 0.80f, 0.50f, 0.70f, 2.6f,
     0.0f, 0.0f, 0.0f, 16.0f, 26.0f, 0, true, {0.92f, 0.93f, 0.95f}, true, {0.20f, 0.30f, 0.60f}},
    {"police_interceptor", "POLICE INTERCEPTOR", 78.0f, 14.0f, 38.0f, 88.0f, 3.0f, 88.0f, 1.80f, 2.02f, 0.62f, 4.3f,
     1.60f, 0.50f, 1.90f, 16.0f, 24.0f, 0, false, {0.94f, 0.95f, 0.97f}, true, {0.12f, 0.18f, 0.42f}},
    {"police_truck", "POLICE RIOT", 40.0f, 10.0f, 16.0f, 40.0f, 2.0f, 48.0f, 2.35f, 2.20f, 1.20f, 5.8f,
     1.90f, 0.95f, 2.20f, 8.0f, 13.0f, 0, false, {0.92f, 0.93f, 0.95f}, true, {0.16f, 0.22f, 0.48f}},
};

const WeaponDef WEAPONS[WEAPON_COUNT] = {
    {"fists", "FISTS", true, 2.4f, 0.42f, 0, 0.0f, 0.0f, 0, 0.0f, false, {0.92f, 0.74f, 0.52f}},
    {"bat", "BAT", true, 3.1f, 0.55f, 0, 0.0f, 0.0f, 0, 0.0f, false, {0.62f, 0.40f, 0.20f}},
    {"knife", "KNIFE", true, 2.1f, 0.36f, 0, 0.0f, 0.0f, 0, 0.0f, false, {0.78f, 0.82f, 0.88f}},
    {"pistol", "PISTOL", false, 0.0f, 0.27f, 1, 0.012f, 150.0f, 12, 1.15f, false, {0.72f, 0.74f, 0.78f}},
    {"smg", "SMG", false, 0.0f, 0.075f, 1, 0.045f, 160.0f, 30, 1.45f, true, {0.28f, 0.30f, 0.34f}},
    {"shotgun", "SHOTGUN", false, 0.0f, 0.82f, 8, 0.16f, 130.0f, 6, 1.75f, false, {0.48f, 0.30f, 0.18f}},
    {"rifle", "RIFLE", false, 0.0f, 0.42f, 1, 0.008f, 230.0f, 10, 1.55f, false, {0.24f, 0.34f, 0.22f}},
    {"minigun", "MINIGUN", false, 0.0f, 0.045f, 1, 0.085f, 175.0f, 120, 2.40f, true, {0.34f, 0.36f, 0.40f}},
};

int vehicleIndex(const char* id) {
  for (int i = 0; i < VEH_COUNT; i++) {
    if (std::strcmp(VEHICLES[i].id, id) == 0) return i;
  }
  return 1;
}

const VehicleDef& Game::defFor(int veh) const {
  return VEHICLES[clampi(veh, 0, VEH_COUNT - 1)];
}

float Game::randf(float a, float b) {
  std::uniform_real_distribution<float> d(a, b);
  return d(rng_);
}

int Game::randi(int a, int b) {
  if (b <= a) return a;
  std::uniform_int_distribution<int> d(a, b);
  return d(rng_);
}

Game::Game() : rng_(std::random_device{}()) {
  stats = loadStats();
  localMapSeed = loadMapSeed();
  world.setSeed(localMapSeed);
  settings = loadSettings();
  std::string loaded = loadPlayerName();
  if (loaded.empty()) {
    loaded = "PLAYER" + std::to_string(randi(10, 98));
    savePlayerName(loaded);
  }
  playerName = sanitizeName(loaded, "PLAYER");
  playerColor = NET_COLORS[randi(0, NET_COLOR_COUNT - 1)];
  resetWorld();
  // Carry saved money into this session. Without this, the first save writes
  // this session's score (starting at 0) over the saved money.
  s.score = clampd(stats.money, 0.0, 1e9);
  anti.lastScore = (long long)std::llround(s.score);
}

void Game::resetWorld() {
  s = GameState{};
  s.player = Player{};
  s.car = PlayerCar{};
  s.bustedText = "BUSTED";
  s.weapon = WEAPON_FISTS;
  s.wheelHover = WEAPON_FISTS;
  for (int i = 0; i < WEAPON_COUNT; i++) s.mag[i] = WEAPONS[i].magSize;
  cam.yaw = 0.0f;
  cam.pitch = 0.42f;
  cam.dist = 22.0f;
  cam.lookIdle = 0.0f;
  world.forceChunksNow(0.0f, 0.0f);

  s.cars.reserve(64);
  s.peds.reserve(90);
  for (int i = 0; i < 26; i++) {
    Traffic c;
    makeTrafficCar(c, 0.0f, 0.0f);
    s.cars.push_back(c);
  }
  for (int i = 0; i < 70; i++) {
    Ped p;
    makePed(p);
    s.peds.push_back(p);
  }

  float bx = 1.8f, bz = 5.0f;
  if (world.hitsBuilding(bx, bz, 1.0f)) spawnPointNear(6.0f, 11.0f, bx, bz);
  Parked bb;
  bb.id = nextEntId++;
  bb.x = bx;
  bb.z = bz;
  bb.yaw = 0.0f;
  bb.veh = vehicleIndex("blackbird");
  bb.color = VEHICLES[bb.veh].fixedColor;
  s.parked.push_back(bb);

  antiSync();
}

void Game::setMove(float x, float z) {
  moveX = clampf(x, -1.0f, 1.0f);
  moveZ = clampf(z, -1.0f, 1.0f);
}
void Game::setShoot(bool held) {
  if (held && !shootHeld) shootPressed = true;
  shootHeld = held;
}
void Game::setSprint(bool held) { sprintHeld = held; }

void Game::setWeapon(int index) {
  if (index < 0 || index >= WEAPON_COUNT) return;
  int before = s.weapon;
  s.weapon = index;
  s.wheelHover = index;
  s.reloadT = 0.0f;
  s.shootCooldown = std::max(s.shootCooldown, 0.05f);
  if (before != index) flash(WEAPONS[index].label);
}

void Game::cycleWeapon(int dir) {
  if (dir == 0) return;
  int next = (s.weapon + (dir > 0 ? 1 : -1)) % WEAPON_COUNT;
  if (next < 0) next += WEAPON_COUNT;
  setWeapon(next);
}

void Game::startReload() {
  const WeaponDef& w = WEAPONS[clampi(s.weapon, 0, WEAPON_COUNT - 1)];
  if (w.melee || s.reloadT > 0.0f) return;
  if (s.mag[s.weapon] >= w.magSize) return;
  s.reloadT = w.reloadTime;
  flash(std::string("RELOADING ") + w.label);
}

void Game::requestReload() { startReload(); }

void Game::setWeaponWheel(bool open) {
  if (open == s.wheelOpen) return;
  s.wheelOpen = open;
  if (open) {
    s.wheelHover = s.weapon;
    shootPressed = false;
  } else {
    setWeapon(s.wheelHover);
  }
}

void Game::wheelAim(float dx, float dy) {
  if (!s.wheelOpen) return;
  if (std::abs(dx) < 12.0f && std::abs(dy) < 12.0f) return;
  float angle = std::atan2(dy, dx);  // screen space: +y is down
  float slice = TAU / (float)WEAPON_COUNT;
  int idx = (int)std::lround((angle + PI * 0.5f) / slice);
  idx = ((idx % WEAPON_COUNT) + WEAPON_COUNT) % WEAPON_COUNT;
  s.wheelHover = idx;
}
void Game::setHandbrake(bool held) { handbrakeHeld = held; }
void Game::setAspect(float aspect) {
  if (aspect > 0.01f && std::isfinite(aspect)) cam.aspect = aspect;
}

void Game::addLook(float dx, float dy) {
  if (!std::isfinite(dx) || !std::isfinite(dy)) return;
  cam.yaw = angNorm(cam.yaw - dx * 0.0032f);
  cam.pitch = clampf(cam.pitch + dy * 0.0022f, 0.05f, 1.35f);
  cam.lookIdle = 0.0f;
}

int Game::seatCount(int veh) const {
  (void)veh;
  // v1.4.0: every vehicle is a two-seater. The first player in is the driver.
  return CAR_SEATS;
}

bool Game::inCarAsDriver() const {
  return s.inCar && (s.car.driver == localOccId() || s.car.driver == NO_OCCUPANT);
}

bool Game::inCarAsPassenger() const {
  return s.inCar && s.car.driver != localOccId() && s.car.driver != NO_OCCUPANT &&
         s.car.passenger == localOccId();
}

void Game::toggleFirstPerson() {
  cam.firstPerson = !cam.firstPerson;
  cam.lookIdle = 0.0f;
}

void Game::updateCamera(float dt) {
  const Player& P = s.player;
  float px = s.inCar ? s.car.x : P.x;
  float pz = s.inCar ? s.car.z : P.z;

  cam.lookIdle += dt;
  // The camera swings round behind the car, or the player on foot, unless you are
  // turning it yourself. On foot it swings sooner and faster.
  const float followAngle = s.inCar ? s.car.angle : P.angle;
  if (cam.lookIdle > (s.inCar ? 1.5f : 0.6f)) {
    float rateK = s.inCar ? 2.2f : 3.2f;
    cam.yaw = angNorm(cam.yaw + angNorm(followAngle - cam.yaw) * (1.0f - std::exp(-rateK * dt)));
  }

  if (cam.firstPerson) {
    // Eye height: about 1.6 m on foot (plus any hop), about 1.15 m in a car.
    float ffx = std::sin(cam.yaw), ffz = std::cos(cam.yaw);
    float fcp = std::cos(cam.pitch), fsp = std::sin(cam.pitch);
    float gy = World::groundHeight(px, pz);
    float eyeH = s.inCar ? 1.15f : 1.6f + P.jumpY;
    cam.eye = {px + ffx * 0.15f, gy + eyeH, pz + ffz * 0.15f};
    cam.fwd = {ffx * fcp, -fsp, ffz * fcp};
    cam.right = {-cam.fwd.z, 0.0f, cam.fwd.x};
    cam.up = {-cam.fwd.x * cam.fwd.y, 1.0f - cam.fwd.y * cam.fwd.y, -cam.fwd.z * cam.fwd.y};
    return;
  }

  float fx = std::sin(cam.yaw), fz = std::cos(cam.yaw);
  float cp = std::cos(cam.pitch), sp = std::sin(cam.pitch);
  float lookAhead = s.inCar ? std::min(13.0f, 4.0f + std::abs(s.car.speed) * 0.35f) : 3.0f;

  float focusX = px + fx * lookAhead;
  float focusZ = pz + fz * lookAhead;

  float ex = focusX - fx * cam.dist * cp;
  float ez = focusZ - fz * cam.dist * cp;
  float ey = cam.dist * sp + 2.4f;

  cam.eye = {ex, ey, ez};

  float tx = focusX - ex, ty = 1.3f - ey, tz = focusZ - ez;
  float l = len3(tx, ty, tz);
  if (l < 0.0001f) l = 1.0f;
  tx /= l;
  ty /= l;
  tz /= l;
  cam.fwd = {tx, ty, tz};
  cam.right = {-tz, 0.0f, tx};
  cam.up = {-tx * ty, 1.0f - ty * ty, -tz * ty};
}

void Game::update(float dt) {
  if (dt <= 0.0f) return;
  if (dt > 0.1f) dt = 0.1f;

  s.t += dt;
  statsTick(stats, dt);
  statsSaveAccum += dt;
  if (statsSaveAccum >= 5.0) {
    saveStats(stats, s.score);
    statsSaveAccum = 0.0;
  }

  if (s.busted > 0.0f) {
    s.busted -= dt;
    if (s.busted <= 0.0f) respawnPlayer();
  }

  s.shootCooldown = std::max(0.0f, s.shootCooldown - dt);
  s.crashCooldown = std::max(0.0f, s.crashCooldown - dt);
  s.carHitCooldown = std::max(0.0f, s.carHitCooldown - dt);
  s.copCrimeCooldown = std::max(0.0f, s.copCrimeCooldown - dt);
  s.msgT = std::max(0.0f, s.msgT - dt);
  s.hintT += dt;

  if (s.reloadT > 0.0f) {
    s.reloadT -= dt;
    if (s.reloadT <= 0.0f) {
      s.reloadT = 0.0f;
      s.mag[s.weapon] = WEAPONS[clampi(s.weapon, 0, WEAPON_COUNT - 1)].magSize;
    }
  }
  if (!s.wheelOpen) {
    const WeaponDef& w = WEAPONS[clampi(s.weapon, 0, WEAPON_COUNT - 1)];
    bool want = w.automatic ? shootHeld : shootPressed;
    if (want) shoot();
  }
  shootPressed = false;

  bool syncedWorld = net.guest() && netWorldReady;
  if (syncedWorld) {
    applyGuestWorldTick(dt);
    guestCops(dt);
  } else {
    updateTraffic(dt);
    if (!net.guest()) updateCops(dt);
  }

  updatePlayer(dt);
  updatePeds(dt);
  updateBullets(dt);
  updateParts(dt);
  updateRagdolls(dt);
  updateWanted(dt);
  updateNet(dt);
  antiTick(dt);

  updateCamera(dt);

  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;
  world.updateChunks(px, pz);

  // Walking or driving off the map edge drowns you.
  if (!World::inMap(px, pz) && s.busted <= 0.0f) {
    wasted();
    if (s.busted > 0.0f) s.bustedText = "DROWNED";
  }
}

void Game::saveNow() {
  saveStats(stats, s.score);
  saveSettings(settings);
  savePlayerName(playerName);
  statsSaveAccum = 0.0;
}

void Game::flash(const std::string& msg) {
  s.msg = msg;
  s.msgT = 1.6f;
}

void Game::setPlayerName(const std::string& name) {
  playerName = sanitizeName(name, "PLAYER");
  savePlayerName(playerName);
}

void Game::resetStats() {
  stats = Stats{};
  stats.createdAt = unixMillis();
  stats.updatedAt = stats.createdAt;
  s.score = 0.0;
  saveStats(stats, 0.0);
  flash("STATS RESET");
}

void Game::enterVehicle(const PlayerCar& car, uint32_t driverId, uint32_t passengerId) {
  s.car = car;
  s.car.driver = driverId;
  s.car.passenger = passengerId;
  s.car.speed = 0.0f;
  s.car.steer = 0.0f;
  s.car.lat = 0.0f;
  s.car.bodyPitch = s.car.bodyRoll = 0.0f;
  s.car.pitchVel = s.car.rollVel = 0.0f;
  s.car.prevSpeed = s.car.prevAngle = 0.0f;
  s.car.wheelSpin = 0.0f;
  s.inCar = true;
  s.player.x = car.x;
  s.player.z = car.z;
  s.player.angle = car.angle;
}

void Game::parkCar(uint32_t carId, float x, float z, float yaw, int veh, Col color, float hp) {
  if (carId == 0) carId = nextEntId++;
  for (Parked& pk : s.parked) {
    if (pk.id != carId) continue;
    pk.x = x;
    pk.z = z;
    pk.yaw = yaw;
    pk.veh = veh;
    pk.color = color;
    pk.hp = hp;
    pk.driver = NO_OCCUPANT;
    pk.passenger = NO_OCCUPANT;
    return;
  }
  Parked pk;
  pk.id = carId;
  pk.x = x;
  pk.z = z;
  pk.yaw = yaw;
  pk.veh = veh;
  pk.color = color;
  pk.hp = hp;
  s.parked.push_back(pk);
  // Cars now stay around for other players. Keep a generous cap so a very long
  // session cannot grow the list without bound.
  while (s.parked.size() > 64) s.parked.erase(s.parked.begin());
}

Parked* Game::findParked(uint32_t id) {
  for (Parked& pk : s.parked) {
    if (pk.id == id) return &pk;
  }
  return nullptr;
}

void Game::toggleCar() {
  if (s.busted > 0.0f) return;
  const uint32_t me = localOccId();

  if (s.inCar) {
    const PlayerCar C = s.car;
    const bool wasDriver = (C.driver == me || C.driver == NO_OCCUPANT);
    const float offs[4] = {PI * 0.5f, -PI * 0.5f, PI, 0.0f};
    bool placed = false;
    for (float off : offs) {
      float a = C.angle + off;
      float x = C.x + std::sin(a) * 3.2f;
      float z = C.z + std::cos(a) * 3.2f;
      if (!world.hitsBuilding(x, z, s.player.r)) {
        s.player.x = x;
        s.player.z = z;
        placed = true;
        break;
      }
    }
    if (!placed) {
      s.player.x = C.x;
      s.player.z = C.z;
    }
    s.inCar = false;
    s.car.speed = 0.0f;
    s.car.driver = NO_OCCUPANT;
    s.car.passenger = NO_OCCUPANT;

    if (!net.online()) {
      if (wasDriver) parkCar(C.id, C.x, C.z, C.angle, C.veh, C.color, C.hp);
      flash("ON FOOT");
      return;
    }

    if (net.hosting()) {
      if (wasDriver) {
        RemotePlayer* pass = (C.passenger != NO_OCCUPANT && C.passenger != me)
                                 ? findRemote(C.passenger)
                                 : nullptr;
        if (pass) {
          // The passenger takes the wheel without anyone leaving the car.
          pass->carId = C.id;
          pass->seat = 0;
          pass->inCar = true;
          pass->passengerId = NO_OCCUPANT;
          broadcastOccupancy(C.id, pass->id, NO_OCCUPANT, C.x, C.z, C.angle, C.veh, C.color, C.hp);
          flash("PASSENGER IS NOW DRIVING");
        } else {
          parkCar(C.id, C.x, C.z, C.angle, C.veh, C.color, C.hp);
          broadcastOccupancy(C.id, NO_OCCUPANT, NO_OCCUPANT, C.x, C.z, C.angle, C.veh, C.color,
                             C.hp);
          flash("ON FOOT");
        }
      } else {
        // The host was the passenger; clear the seat for the remote driver.
        RemotePlayer* driver = findRemote(C.driver);
        if (driver && driver->carId == C.id) driver->passengerId = NO_OCCUPANT;
        broadcastOccupancy(C.id, C.driver, NO_OCCUPANT, C.x, C.z, C.angle, C.veh, C.color, C.hp);
        flash("ON FOOT");
      }
    } else {
      // The host decides whether this car is parked or handed to a passenger.
      ByteWriter w;
      w.u8('x');
      w.u32(0);
      w.u32(C.id);
      w.u8(wasDriver ? 0 : 1);
      net.sendToHost(w.data().data(), w.size());
      flash(wasDriver ? "LEFT THE VEHICLE" : "ON FOOT");
    }
    return;
  }

  bool found = false, isTraffic = false, seatFree = false;
  size_t index = 0;
  float fx = 0, fz = 0, fyaw = 0;
  Col fcol{};
  int fveh = 1;
  uint32_t carId = 0, driverId = NO_OCCUPANT;
  nearestCar(s.player.x, s.player.z, 5.5f, found, isTraffic, index, fx, fz, fyaw, fcol, fveh,
             carId, driverId, seatFree);
  if (!found) {
    flash("NO CAR NEARBY");
    return;
  }

  const VehicleDef& def = defFor(fveh);

  if (driverId == NO_OCCUPANT) {
    // Empty car: the local player becomes the driver. Jacking an AI car keeps
    // its current damage; entering a parked car keeps the damage it had.
    float hp = 100.0f;
    if (isTraffic && index < s.cars.size()) {
      Traffic& tc = s.cars[index];
      carId = tc.id;
      hp = tc.hp;
      if (tc.net && net.guest()) {
        ByteWriter w;
        w.u8('j');
        w.u32(0);
        w.u32(tc.id);
        net.sendToHost(w.data().data(), w.size());
      }
      s.cars.erase(s.cars.begin() + (long)index);
    } else if (!isTraffic && index < s.parked.size()) {
      carId = s.parked[index].id;
      hp = s.parked[index].hp;
      s.parked.erase(s.parked.begin() + (long)index);
    }
    if (carId == 0) carId = nextEntId++;

    PlayerCar C;
    C.id = carId;
    C.x = fx;
    C.z = fz;
    C.angle = fyaw;
    C.r = def.r;
    C.hp = clampf(hp, 1.0f, 100.0f);
    C.color = fcol;
    C.veh = fveh;
    enterVehicle(C, me, NO_OCCUPANT);

    if (net.guest()) {
      ByteWriter w;
      w.u8('e');
      w.u32(0);
      w.u32(carId);
      w.u8(0);
      net.sendToHost(w.data().data(), w.size());
    } else if (net.hosting()) {
      broadcastOccupancy(carId, me, NO_OCCUPANT, C.x, C.z, C.angle, C.veh, C.color, C.hp);
    }
    s.score += 25.0;
    flash(def.id == std::string("blackbird") ? "BLACKBIRD - 300 MPH"
                                             : std::string("JACKED - ") + def.label);
    return;
  }

  // The car already has a driver. Take the free passenger seat.
  if (!seatFree) {
    flash("VEHICLE FULL");
    return;
  }
  PlayerCar C;
  C.id = carId;
  C.x = fx;
  C.z = fz;
  C.angle = fyaw;
  C.r = def.r;
  C.hp = 100.0f;
  C.color = fcol;
  C.veh = fveh;
  enterVehicle(C, driverId, me);

  if (net.guest()) {
    ByteWriter w;
    w.u8('e');
    w.u32(0);
    w.u32(carId);
    w.u8(1);
    net.sendToHost(w.data().data(), w.size());
  } else if (net.hosting()) {
    RemotePlayer* driver = findRemote(driverId);
    if (driver) driver->passengerId = me;
    broadcastOccupancy(carId, driverId, me, C.x, C.z, C.angle, C.veh, C.color, C.hp);
  }
  flash("PASSENGER SEAT");
}

void Game::shoot() {
  if (s.busted > 0.0f || s.wheelOpen) return;
  if (s.reloadT > 0.0f) return;  // weapon busy
  if (s.shootCooldown > 0.0f) return;

  const WeaponDef& w = WEAPONS[clampi(s.weapon, 0, WEAPON_COUNT - 1)];

  float sx = s.inCar ? s.car.x : s.player.x;
  float sz = s.inCar ? s.car.z : s.player.z;
  float ax = cam.eye.x, ay = cam.eye.y, az = cam.eye.z;
  float dx = cam.fwd.x, dy = cam.fwd.y, dz = cam.fwd.z;
  float t = (1.1f - ay) / (std::abs(dy) < 1e-5f ? 1e-5f : dy);
  float px, pz;
  if (!std::isfinite(t) || t < 0.0f || t > 900.0f) {
    px = ax + dx * 120.0f;
    pz = az + dz * 120.0f;
  } else {
    px = ax + dx * t;
    pz = az + dz * t;
  }
  float dirx = px - sx, dirz = pz - sz;
  float l = std::sqrt(dirx * dirx + dirz * dirz);
  if (l < 0.0001f) l = 1.0f;
  dirx /= l;
  dirz /= l;

  if (w.melee) {
    s.shootCooldown = w.cooldown;
    meleeAttack(w, sx, sz, dirx, dirz);
    return;
  }

  if (s.mag[s.weapon] <= 0) {
    startReload();
    return;
  }

  s.shootCooldown = w.cooldown;
  s.mag[s.weapon]--;

  float ox = sx + dirx * 1.6f;
  float oz = sz + dirz * 1.6f;
  for (int pellet = 0; pellet < std::max(1, w.pellets); pellet++) {
    float spread = w.spread * (w.pellets > 1 ? randf(-1.0f, 1.0f) : randf(-0.35f, 0.35f));
    float ca = std::cos(spread), sa = std::sin(spread);
    float bx = dirx * ca - dirz * sa;
    float bz = dirx * sa + dirz * ca;
    Bullet b;
    b.x = ox;
    b.y = 1.15f;
    b.z = oz;
    b.vx = bx * w.bulletSpeed;
    b.vz = bz * w.bulletSpeed;
    b.life = 0.9f;
    s.bullets.push_back(b);
  }
  addParts(ox, 1.15f, oz, 1.0f, 0.85f, 0.45f, w.melee ? 2 : 3, 12.0f, 0.2f);

  if (s.mag[s.weapon] <= 0) startReload();

  if (net.online()) {
    ByteWriter msg;
    msg.u8('f');
    msg.u32(0);
    msg.f32(ox);
    msg.f32(oz);
    msg.f32(dirx);
    msg.f32(dirz);
    if (net.hosting()) net.broadcast(msg.data().data(), msg.size());
    else net.sendToHost(msg.data().data(), msg.size());
  }
}

void Game::meleeAttack(const WeaponDef& w, float sx, float sz, float dirx, float dirz) {
  float reach = w.range;
  float best = reach * reach;
  Ped* hitPed = nullptr;
  size_t hitCop = (size_t)-1;
  for (Ped& p : s.peds) {
    if (p.dead) continue;
    float dx = p.x - sx, dz = p.z - sz;
    float d2 = dx * dx + dz * dz;
    if (d2 > best) continue;
    float len = std::sqrt(d2);
    if (len > 0.35f && (dx * dirx + dz * dirz) / len < 0.10f) continue;
    best = d2;
    hitPed = &p;
  }
  for (size_t i = 0; i < s.cops.size(); i++) {
    const Cop& c = s.cops[i];
    float dx = c.x - sx, dz = c.z - sz;
    float d2 = dx * dx + dz * dz;
    if (d2 > best) continue;
    float len = std::sqrt(d2);
    if (len > 0.35f && (dx * dirx + dz * dirz) / len < 0.10f) continue;
    best = d2;
    hitPed = nullptr;
    hitCop = i;
  }

  if (hitPed) {
    // Fists knock a ped down; blades and the bat finish the job.
    if (w.id[0] == 'f') {
      hitPed->dead = true;
      spawnRagdoll(hitPed->x, hitPed->z, hitPed->dir, hitPed->shirt, hitPed->skin, 5.0f);
      addBlood(hitPed->x, hitPed->z);
      addParts(hitPed->x, 1.05f, hitPed->z, 0.95f, 0.85f, 0.75f, 7, 7.0f, 0.35f);
      crime(1);
      s.score += 5.0;
    } else {
      killPed(*hitPed);
      s.score += 15.0;
    }
    return;
  }
  if (hitCop != (size_t)-1) {
    Cop& c = s.cops[hitCop];
    const float cx = c.x, cz = c.z;
    if (c.net && net.guest()) {
      ByteWriter msg;
      msg.u8('k');
      msg.u32(0);
      msg.u32(c.id);
      net.sendToHost(msg.data().data(), msg.size());
    }
    s.cops.erase(s.cops.begin() + (long)hitCop);
    addParts(cx, 1.1f, cz, 1.0f, 0.45f, 0.15f, 10, 10.0f, 0.45f);
    crime(2);
    s.score += 120.0;
    return;
  }

  // Whiff: a little dust at arm's length so the swing reads on screen.
  addParts(sx + dirx * reach * 0.7f, 1.0f, sz + dirz * reach * 0.7f,
           0.82f, 0.80f, 0.74f, 2, 4.0f, 0.18f);
}

void Game::cycleRadio() {
  radioStation = (radioStation + 1) % 4;
  flash(radioStation == 0 ? "RADIO OFF" : std::string("RADIO: ") + radioStationName());
}

const char* Game::radioStationName() const {
  return RADIO_NAMES[clampi(radioStation, 0, 3)];
}

bool Game::moveCircle(float& x, float& z, float dx, float dz, float r) {
  bool hit = false;
  if (dx != 0.0f) {
    if (!world.hitsBuilding(x + dx, z, r)) x += dx;
    else hit = true;
  }
  if (dz != 0.0f) {
    if (!world.hitsBuilding(x, z + dz, r)) z += dz;
    else hit = true;
  }
  return hit;
}

bool Game::lineOfSight(float ax, float az, float bx, float bz) const {
  float dx = bx - ax, dz = bz - az;
  float d = std::sqrt(dx * dx + dz * dz);
  if (d < 0.001f) return true;
  int steps = std::max(1, (int)std::ceil(d / 6.0f));
  for (int sIdx = 1; sIdx < steps; sIdx++) {
    float t = (float)sIdx / (float)steps;
    if (world.hitsBuilding(ax + dx * t, az + dz * t, 0.15f)) return false;
  }
  return true;
}

void Game::pushCircleOut(float& x, float& z, float r, float ox, float oz, float orad, bool& hit) {
  hit = false;
  float dx = x - ox, dz = z - oz;
  float rs = r + orad;
  float d2 = dx * dx + dz * dz;
  if (d2 >= rs * rs) return;
  float d = std::sqrt(d2);
  float nx, nz;
  if (d < 0.0001f) {
    nx = 1.0f;
    nz = 0.0f;
    d = 0.0001f;
  } else {
    nx = dx / d;
    nz = dz / d;
  }
  float push = rs - d + 0.02f;
  x += nx * push;
  z += nz * push;
  hit = true;
}

float Game::collideCarWithObstacle(float ox, float oz, float orad, float ovx, float ovz) {
  if (!s.inCar || s.busted > 0.0f) return -1.0f;
  PlayerCar& C = s.car;
  float dx = C.x - ox, dz = C.z - oz;
  float rs = C.r + orad;
  float d2 = dx * dx + dz * dz;
  if (d2 >= rs * rs) return -1.0f;
  float d = std::sqrt(d2);
  float nx, nz;
  if (d < 0.0001f) {
    nx = 1.0f;
    nz = 0.0f;
    d = 0.0001f;
  } else {
    nx = dx / d;
    nz = dz / d;
  }
  float push = rs - d + 0.02f;
  float rx = C.x + nx * push;
  float rz = C.z + nz * push;
  if (!world.hitsBuilding(rx, C.z, C.r)) C.x = rx;
  if (!world.hitsBuilding(C.x, rz, C.r)) C.z = rz;
  s.player.x = C.x;
  s.player.z = C.z;

  float vx = std::sin(C.angle) * C.speed;
  float vz = std::cos(C.angle) * C.speed;
  float impact = -((vx - ovx) * nx + (vz - ovz) * nz);
  if (impact > 0.0f) {
    if (impact > 13.0f && s.crashCooldown <= 0.0f) {
      s.crashCooldown = 0.55f;
      float dmg = std::min(28.0f, (impact - 10.0f) * 0.55f);
      if (dmg > 0.0f) {
        s.player.hp -= dmg;
        C.hp = std::max(0.0f, C.hp - dmg * 1.15f);
        addParts(C.x, 1.0f, C.z, 1.0f, 0.78f, 0.32f, 8, 12.0f, 0.45f);
        bikeCalm = 1.5f;
        flash("CRASH  -" + std::to_string((int)std::round(dmg)));
        if (C.hp <= 0.0f) {
          explodeCar(C.x, C.z);
          flash("CAR WRECKED");
          wasted();
          return impact;
        }
        if (s.player.hp <= 0.0f) {
          s.player.hp = 0.0f;
          wasted();
          return impact;
        }
      }
    }
    C.speed *= impact > 5.0f ? -0.12f : 0.45f;
  }
  return impact;
}

bool Game::collideFootWithObstacle(float ox, float oz, float orad, float carVx, float carVz, bool canHurt) {
  if (s.inCar || s.busted > 0.0f) return false;
  Player& P = s.player;
  float x = P.x, z = P.z;
  bool hit = false;
  pushCircleOut(x, z, P.r, ox, oz, orad, hit);
  if (!hit) return false;
  float nx = x - P.x, nz = z - P.z;
  float nl = std::sqrt(nx * nx + nz * nz);
  if (nl > 0.0001f) {
    nx /= nl;
    nz /= nl;
  }
  if (!world.hitsBuilding(x, P.z, P.r)) P.x = x;
  if (!world.hitsBuilding(P.x, z, P.r)) P.z = z;
  if (canHurt && s.carHitCooldown <= 0.0f) {
    float closing = carVx * nx + carVz * nz;
    if (closing > 5.0f) {
      s.carHitCooldown = 0.9f;
      float dmg = std::min(20.0f, closing * 0.6f);
      P.hp -= dmg;
      addParts(P.x, 1.0f, P.z, 0.85f, 0.2f, 0.16f, 7, 9.0f, 0.45f);
      bikeCalm = 1.5f;
      flash("HIT BY CAR  -" + std::to_string((int)std::round(dmg)));
      if (P.hp <= 0.0f) {
        P.hp = 0.0f;
        wasted();
      }
    }
  }
  return true;
}

void Game::updatePlayer(float dt) {
  Player& P = s.player;
  if (s.busted > 0.0f) {
    jumpRequested = false;
    return;
  }

  // Jump is on foot only. In a car, Space is the handbrake.
  stepHop(P.jumpY, P.jumpVel, jumpRequested && !s.inCar, dt);
  jumpRequested = false;

  P.hp = std::min(100.0f, P.hp + 0.55f * dt);
  s.moving = false;

  if (s.inCar) {
    if (inCarAsPassenger()) {
      updatePassenger(dt);
      return;
    }
    PlayerCar& C = s.car;
    if (!std::isfinite(C.hp)) C.hp = 100.0f;
    float throttle = moveZ;
    float steer = moveX;
    bool handbrake = handbrakeHeld;

    const VehicleDef& def = defFor(C.veh);
    float vMax = def.max, vRev = def.rev, vAccel = def.accel, vAccelFall = def.accelFall;
    float vSteer = def.steer, vSteerFall = def.steerFall;

    if (throttle > 0.08f) {
      float accel = vAccel * (1.0f - clampf(std::abs(C.speed) / vAccelFall, 0.0f, 0.82f));
      C.speed += accel * throttle * dt;
    } else if (throttle < -0.08f) {
      if (C.speed > 1.5f) C.speed += 34.0f * throttle * dt;
      else C.speed += std::max(12.0f, vRev) * throttle * dt;
    } else {
      C.speed *= std::exp(-0.55f * dt);
    }

    if (std::abs(C.speed) > 0.02f) {
      C.speed -= (C.speed > 0 ? 1.0f : -1.0f) * (0.9f + std::abs(C.speed) * 0.035f) * dt;
    } else {
      C.speed = 0.0f;
    }
    if (handbrake) C.speed *= std::exp(-3.4f * dt);
    C.speed = clampf(C.speed, -vRev, vMax);

    // How hard the tyres can grip right now. The handbrake cuts it.
    bikeCalm = std::max(0.0f, bikeCalm - dt);
    const float tyreGrip = (def.bike ? BIKE_GRIP : CAR_GRIP) * (handbrake ? HANDBRAKE_GRIP : 1.0f);
    if (std::abs(C.speed) > 0.3f) {
      float sgn = C.speed > 0 ? 1.0f : -1.0f;
      float grip = clampf(std::abs(C.speed) / 6.0f, 0.0f, 1.0f);
      float rate = STEER_EASE * vSteer * grip * (1.0f - clampf(std::abs(C.speed) / vSteerFall, 0.0f, 0.42f));
      if (handbrake) rate *= 1.5f;
      wipeLock = (std::abs(steer) >= 0.95f && std::abs(C.speed) >= 0.9f * vMax) ? wipeLock + dt : 0.0f;
      if (bikeWipeout(def.bike, C.speed, vMax, steer, rate) && wipeLock > 0.4f && bikeCalm <= 0.0f &&
          s.busted <= 0.0f) {
        wasted();
        if (s.busted > 0.0f) s.bustedText = "WIPED OUT";
      }
      // Past the tyres' grip the car turns less than the wheel asks for.
      rate *= understeerScale(std::abs(C.speed * steer * rate), tyreGrip);
      C.angle -= steer * rate * dt * sgn;
    }
    C.steer = lerpf(C.steer, steer, std::min(1.0f, dt * STEER_RESPONSE));

    // Body roll and dive from the forces on the car.
    float safeDt = std::max(dt, 1e-4f);
    float aLong = (C.speed - C.prevSpeed) / safeDt;
    float aLat = C.speed * ((C.angle - C.prevAngle) / safeDt);
    C.prevSpeed = C.speed;
    C.prevAngle = C.angle;
    // The ground under the car tilts it too, so it sits on a slope instead of floating.
    float sfx = std::sin(C.angle), sfz = std::cos(C.angle);
    float srx = std::cos(C.angle), srz = -std::sin(C.angle);
    float slopeFwd = (World::groundHeight(C.x + sfx * 2.0f, C.z + sfz * 2.0f) -
                      World::groundHeight(C.x - sfx * 2.0f, C.z - sfz * 2.0f)) / 4.0f;
    float slopeSide = (World::groundHeight(C.x + srx, C.z + srz) -
                       World::groundHeight(C.x - srx, C.z - srz)) / 2.0f;
    float targetPitch = clampf(-aLong * SUSP_PITCH_PER_ACCEL - std::atan(slopeFwd), -0.25f, 0.25f);
    float targetRoll = clampf(-aLat * SUSP_ROLL_PER_ACCEL + std::atan(slopeSide), -0.25f, 0.25f);
    stepSpring(C.bodyPitch, C.pitchVel, targetPitch, dt, SUSP_K, SUSP_C);
    stepSpring(C.bodyRoll, C.rollVel, targetRoll, dt, SUSP_K, SUSP_C);
    C.lat = stepLateral(C.lat, C.speed, steer, handbrake, tyreGrip, dt);
    C.wheelSpin = std::fmod(C.wheelSpin + C.speed / 0.28f * dt, 6.2831853f);

    // Moving forward along the heading, and sideways for any slide.
    float nx = C.x + (std::sin(C.angle) * C.speed + std::cos(C.angle) * C.lat) * dt;
    float nz = C.z + (std::cos(C.angle) * C.speed - std::sin(C.angle) * C.lat) * dt;
    bool crashed = false;
    if (!world.hitsBuilding(nx, C.z, C.r)) C.x = nx;
    else crashed = true;
    if (!world.hitsBuilding(C.x, nz, C.r)) C.z = nz;
    else crashed = true;

    if (crashed) {
      bikeCalm = 1.5f;
      float pw = std::abs(C.speed);
      if (pw > 12.0f) {
        addParts(C.x, 0.9f, C.z, 0.75f, 0.75f, 0.75f, 6, 9.0f, 0.45f);
        P.hp -= pw * 0.45f;
        C.hp = std::max(0.0f, C.hp - pw * 0.85f);
        if (C.hp <= 0.0f) {
          addParts(C.x, 1.0f, C.z, 1.0f, 0.45f, 0.12f, 18, 16.0f, 0.8f);
          flash("CAR WRECKED");
          wasted();
          return;
        }
        if (P.hp <= 0.0f) {
          wasted();
          return;
        }
      }
      C.speed *= -0.24f;
    }

    P.x = C.x;
    P.z = C.z;
    s.moving = std::abs(C.speed) > 1.2f;

    for (size_t ti = 0; ti < s.cars.size(); ti++) {
      Traffic& tc = s.cars[ti];
      float tx, tz, tyaw;
      trafficPos(tc, tx, tz, tyaw);
      float tvx = tc.stun > 0.0f ? 0.0f : std::sin(tyaw) * tc.spd;
      float tvz = tc.stun > 0.0f ? 0.0f : std::cos(tyaw) * tc.spd;
      float timp = collideCarWithObstacle(tx, tz, 1.75f, tvx, tvz);
      if (timp > 2.5f) {
        if (tc.stun <= 0.0f && timp > 9.0f) {
          size_t before = s.cars.size();
          damageTrafficCar(ti, (timp - 8.0f) * 2.4f, true);
          if (s.cars.size() != before) break;
        }
        tc.stun = std::max(tc.stun, 0.65f);
      }
      if (s.busted > 0.0f) return;
    }

    for (const Parked& pk : s.parked) collideCarWithObstacle(pk.x, pk.z, 1.7f, 0.0f, 0.0f);
    for (size_t ci = 0; ci < s.cops.size(); ci++) {
      Cop& cp = s.cops[ci];
      float cimp = collideCarWithObstacle(cp.x, cp.z, cp.r,
                                         std::sin(cp.angle) * cp.speed,
                                         std::cos(cp.angle) * cp.speed);
      if (cimp > 3.0f) cp.speed *= 0.3f;
      if (cimp > 9.0f && s.copCrimeCooldown <= 0.0f) {
        s.copCrimeCooldown = 2.5f;
        crime(1);
      }
    }
    for (const RemotePlayer& rc : remotes) {
      if (rc.busted) continue;
      collideCarWithObstacle(rc.x, rc.z, rc.inCar ? 1.8f : 0.9f, 0.0f, 0.0f);
    }
    if (s.busted > 0.0f) return;

    for (Ped& pd : s.peds) {
      if (!pd.dead && dist2f(pd.x, pd.z, C.x, C.z) < 3.1f * 3.1f && std::abs(C.speed) > 5.0f) {
        killPed(pd);
      }
    }
  } else {
    float ix = moveX, iz = moveZ;
    if (ix != 0.0f || iz != 0.0f) {
      float cy = cam.yaw;
      float fX = std::sin(cy), fZ = std::cos(cy);
      float rX = -std::cos(cy), rZ = std::sin(cy);
      float mx = fX * iz + rX * ix;
      float mz = fZ * iz + rZ * ix;
      float ml = std::sqrt(mx * mx + mz * mz);
      if (ml < 0.0001f) ml = 1.0f;
      mx /= ml;
      mz /= ml;

      float sp = sprintHeld ? 8.6f : 4.6f;
      float want = std::atan2(mx, mz);
      P.angle = angNorm(P.angle + angNorm(want - P.angle) * std::min(1.0f, dt * 15.0f));
      moveCircle(P.x, P.z, mx * sp * dt, mz * sp * dt, P.r);
      P.walk += sp * dt;
      s.moving = true;
    }
  }

  if (!s.inCar && s.busted <= 0.0f) {
    for (Traffic& tc : s.cars) {
      float tx, tz, tyaw;
      trafficPos(tc, tx, tz, tyaw);
      float tvx = tc.stun > 0.0f ? 0.0f : std::sin(tyaw) * tc.spd;
      float tvz = tc.stun > 0.0f ? 0.0f : std::cos(tyaw) * tc.spd;
      if (collideFootWithObstacle(tx, tz, 1.75f, tvx, tvz, true) && tc.stun <= 0.0f) {
        tc.stun = 0.5f;
      }
    }
    for (const Parked& pk : s.parked) collideFootWithObstacle(pk.x, pk.z, 1.7f, 0.0f, 0.0f, false);
    for (const Cop& cp : s.cops) {
      collideFootWithObstacle(cp.x, cp.z, cp.r, std::sin(cp.angle) * cp.speed,
                              std::cos(cp.angle) * cp.speed, true);
    }
    for (const RemotePlayer& rc : remotes) {
      if (rc.busted) continue;
      collideFootWithObstacle(rc.x, rc.z, rc.inCar ? 1.8f : 0.7f, 0.0f, 0.0f, false);
    }
  }
}

void Game::updatePassenger(float dt) {
  Player& P = s.player;
  RemotePlayer* driver = findRemote(s.car.driver);
  if (driver && driver->inCar && driver->carId == s.car.id) {
    // Follow the driver's replicated car. Interpolating here keeps the ride
    // smooth even though the driver only sends state 15 times a second.
    float k = 1.0f - std::exp(-14.0f * dt);
    float dx = driver->x - s.car.x;
    float dz = driver->z - s.car.z;
    s.car.x += dx * k;
    s.car.z += dz * k;
    s.car.angle = angNorm(s.car.angle + angNorm(driver->carAngle - s.car.angle) * k);
    s.car.veh = clampi(driver->carType, 0, VEH_COUNT - 1);
    if (driver->hasCarColor) s.car.color = driver->carColor;
    s.car.speed = std::min(60.0f, std::sqrt(dx * dx + dz * dz) / std::max(dt, 1e-4f));
    s.car.bodyPitch = s.car.bodyRoll = 0.0f;
    P.x = s.car.x;
    P.z = s.car.z;
    P.angle = s.car.angle;
    return;
  }

  // The driver disappeared (left or disconnected). Take the wheel locally.
  s.car.driver = localOccId();
  s.car.passenger = NO_OCCUPANT;
  s.car.speed = 0.0f;
  P.x = s.car.x;
  P.z = s.car.z;
  if (net.guest()) {
    ByteWriter w;
    w.u8('e');
    w.u32(0);
    w.u32(s.car.id);
    w.u8(0);
    net.sendToHost(w.data().data(), w.size());
  } else if (net.hosting()) {
    broadcastOccupancy(s.car.id, localOccId(), NO_OCCUPANT, s.car.x, s.car.z, s.car.angle,
                       s.car.veh, s.car.color, s.car.hp);
  }
  flash("YOU ARE NOW DRIVING");
}

void Game::applyVehicleColor(int veh, Col& out) {
  const VehicleDef& def = defFor(veh);
  if (def.fixed) {
    out = def.fixedColor;
    return;
  }
  if (def.bike) out = BIKE_COLORS[randi(0, BIKE_COLOR_COUNT - 1)];
  else out = CAR_COLORS[randi(0, CAR_COLOR_COUNT - 1)];
}

int Game::pickVehicle() {
  int total = 0;
  for (int i = 0; i < VEH_COUNT; i++) total += VEHICLES[i].weight;
  if (total <= 0) return 1;
  int r = randi(1, total);
  for (int i = 0; i < VEH_COUNT; i++) {
    r -= VEHICLES[i].weight;
    if (r <= 0) return i;
  }
  return 1;
}

void Game::makeTrafficCar(Traffic& c, float ox, float oz) {
  c = Traffic{};
  int i = 0, j = 0;
  for (int n = 0; n < 40; n++) {
    i = (int)std::round((ox + randf(-380.0f, 380.0f)) / CELL);
    j = (int)std::round((oz + randf(-380.0f, 380.0f)) / CELL);
    float d = dist2f(i * CELL, j * CELL, ox, oz);
    if (d > 120.0f * 120.0f && d < 420.0f * 420.0f) break;
  }
  static const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
  int d2 = randi(0, 3);
  int vt = pickVehicle();
  c.id = nextEntId++;
  if (nextEntId == 0) nextEntId = 1;
  c.i = i;
  c.j = j;
  c.ni = i + dirs[d2][0];
  c.nj = j + dirs[d2][1];
  c.t = randf(0.0f, 1.0f);
  c.spd = randf(VEHICLES[vt].spdMin, VEHICLES[vt].spdMax);
  c.spdNow = c.spd;
  c.stun = 0.0f;
  c.hp = 100.0f;
  c.veh = vt;
  applyVehicleColor(vt, c.color);
}

void Game::trafficPos(const Traffic& c, float& x, float& z, float& yaw) const {
  if (c.net && std::isfinite(c.wx) && std::isfinite(c.wz)) {
    x = c.wx;
    z = c.wz;
    yaw = std::isfinite(c.wyaw) ? c.wyaw : 0.0f;
    return;
  }
  float ax = c.i * CELL, az = c.j * CELL;
  float bx = c.ni * CELL, bz = c.nj * CELL;
  float dx = bx - ax, dz = bz - az;
  float l = std::sqrt(dx * dx + dz * dz);
  if (l < 0.0001f) l = 1.0f;
  float nx = dx / l, nz = dz / l;
  float rx = nz, rz = -nx;
  float m = smoothstep01(std::min(c.t, 1.0f - c.t) / 0.16f);
  float off = LANE * m;
  x = ax + dx * c.t + rx * off;
  z = az + dz * c.t + rz * off;
  yaw = std::atan2(dx, dz);
}

bool Game::trafficLightGreen(int i, int j, int di, int dj, float t) {
  (void)i;
  (void)j;
  // Sixteen second cycle shared by every crossing. North-south gets green
  // first, then east-west, with an all-red gap between phases.
  float phase = std::fmod(t, 16.0f);
  if (phase < 0.0f) phase += 16.0f;
  bool northSouth = (di == 0 && dj != 0);
  bool eastWest = (dj == 0 && di != 0);
  if (northSouth) return phase < 6.0f;
  if (eastWest) return phase >= 8.0f && phase < 14.0f;
  return false;
}

void Game::spawnPointNear(float minD, float maxD, float& outX, float& outZ) {
  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;
  for (int i = 0; i < 20; i++) {
    float a = randf(0.0f, TAU), d = randf(minD, maxD);
    float x = px + std::cos(a) * d;
    float z = pz + std::sin(a) * d;
    if (World::inMap(x, z) && World::edgeDist(x, z) >= BEACH_W + 2.0f && !world.hitsBuilding(x, z, 1.2f)) {
      outX = x;
      outZ = z;
      return;
    }
  }
  const float edge = MAP_HALF_SIZE - BEACH_W - 12.0f;
  outX = clampf(px + randf(-40.0f, 40.0f), -edge, edge);
  outZ = clampf(pz + randf(-40.0f, 40.0f), -edge, edge);
}

void Game::makePed(Ped& p) {
  float x = 0.0f, z = 0.0f;
  spawnPointNear(24.0f, 190.0f, x, z);
  p = Ped{};
  p.x = x;
  p.z = z;
  p.dir = randf(0.0f, TAU);
  p.timer = randf(0.4f, 2.0f);
  p.speed = randf(1.1f, 2.4f);
  p.walk = randf(0.0f, 10.0f);
  p.shirt = SHIRTS[randi(0, SHIRT_COUNT - 1)];
  p.skin = SKINS[randi(0, SKIN_COUNT - 1)];
}

void Game::updateTraffic(float dt) {
  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;

  std::vector<Vec2> anchors;
  anchors.push_back({px, pz});
  if (net.hosting()) {
    for (const RemotePlayer& r : remotes) {
      if (!r.busted) anchors.push_back({r.x, r.z});
    }
  }

  auto anchorDist2 = [&](float x, float z) {
    float best = std::numeric_limits<float>::infinity();
    for (const Vec2& a : anchors) {
      float d = dist2f(x, z, a.x, a.z);
      if (d < best) best = d;
    }
    return best;
  };

  for (size_t n = s.cars.size(); n-- > 0;) {
    Traffic& c = s.cars[n];
    if (c.stun > 0.0f) {
      c.stun = std::max(0.0f, c.stun - dt);
    } else {
      float x0, z0, yaw0;
      trafficPos(c, x0, z0, yaw0);
      float fx = std::sin(yaw0), fz = std::cos(yaw0);
      float rx = fz, rz = -fx;

      // Desired speed starts at the road's limit, then traffic lights and the
      // car in front pull it down. spdNow smooths the change so cars brake and
      // pull away instead of snapping between speeds.
      float want = c.spd;
      bool redAhead = false;
      if (c.t > 0.60f) {
        int di = c.ni - c.i, dj = c.nj - c.j;
        if (!trafficLightGreen(c.ni, c.nj, di, dj, s.t)) {
          want = 0.0f;
          redAhead = true;
        }
      }

      float gap = std::numeric_limits<float>::infinity();
      auto consider = [&](float ox, float oz) {
        float dx = ox - x0, dz = oz - z0;
        float fwd = dx * fx + dz * fz;
        float lat = std::abs(dx * rx + dz * rz);
        if (fwd > 0.5f && fwd < gap && lat < 2.4f) gap = fwd;
      };
      for (const Traffic& o : s.cars) {
        if (&o == &c) continue;
        float ox, oz, oyaw;
        trafficPos(o, ox, oz, oyaw);
        consider(ox, oz);
      }
      if (s.inCar) consider(s.car.x, s.car.z);
      if (gap < 13.0f) want = std::min(want, std::max(0.0f, (gap - 3.5f) * 2.2f));

      c.spdNow = lerpf(c.spdNow, want, 1.0f - std::exp(-4.5f * dt));
      float nextT = c.t + (c.spdNow * dt) / CELL;
      // Stop at the line rather than creeping through a red light.
      if (redAhead && c.t <= 0.72f && nextT > 0.72f) {
        nextT = 0.72f;
        c.spdNow = 0.0f;
      }
      c.t = nextT;
      if (c.t >= 1.0f) {
        c.t -= 1.0f;
        int odi = c.ni - c.i, odj = c.nj - c.j;
        c.i = c.ni;
        c.j = c.nj;
        static const int dirs2[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        int opts[4][2];
        int oc = 0;
        for (int d = 0; d < 4; d++) {
          if (dirs2[d][0] == -odi && dirs2[d][1] == -odj) continue;
          opts[oc][0] = dirs2[d][0];
          opts[oc][1] = dirs2[d][1];
          oc++;
        }
        // Most drivers carry straight on through an intersection; only some
        // take a turn. This keeps the roads looking like through-traffic.
        int straight = -1;
        for (int k = 0; k < oc; k++) {
          if (opts[k][0] == odi && opts[k][1] == odj) straight = k;
        }
        int nd = (straight >= 0 && randf(0.0f, 1.0f) < 0.62f) ? straight : randi(0, oc - 1);
        c.ni = c.i + opts[nd][0];
        c.nj = c.j + opts[nd][1];
        c.t = clampf(c.t, 0.0f, 0.99f);
      }
    }
    float x, z, yaw;
    trafficPos(c, x, z, yaw);
    if (anchorDist2(x, z) > 470.0f * 470.0f || !World::inMap(x, z) ||
        World::edgeDist(x, z) < BEACH_W + 4.0f) {
      s.cars.erase(s.cars.begin() + (long)n);
    }
  }

  int target = 26;
  if (net.hosting() && net.clientCount() > 0) {
    target = std::min(46, 26 + net.clientCount() * 8);
  }
  for (int tries = 0; (int)s.cars.size() < target && tries < 200; tries++) {
    const Vec2& a = anchors[randi(0, (int)anchors.size() - 1)];
    Traffic c;
    makeTrafficCar(c, a.x, a.z);
    float x, z, yaw;
    trafficPos(c, x, z, yaw);
    if (!World::inMap(x, z) || World::edgeDist(x, z) < BEACH_W + 6.0f) continue;
    // Keep new cars apart so they do not spawn into each other's bumpers.
    bool crowded = false;
    for (const Traffic& o : s.cars) {
      float ox, oz, oyaw;
      trafficPos(o, ox, oz, oyaw);
      if (dist2f(x, z, ox, oz) < 26.0f * 26.0f) {
        crowded = true;
        break;
      }
    }
    if (crowded) continue;
    s.cars.push_back(c);
  }
}

void Game::updatePeds(float dt) {
  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;

  for (size_t i = s.peds.size(); i-- > 0;) {
    Ped& p = s.peds[i];
    if (p.dead || !World::inMap(p.x, p.z)) {
      s.peds.erase(s.peds.begin() + (long)i);
      continue;
    }
    p.timer -= dt;
    if (p.timer <= 0.0f) {
      p.timer = randf(0.8f, 2.6f);
      p.dir += randf(-1.1f, 1.1f);
    }
    if (s.wanted > 0 && dist2f(p.x, p.z, px, pz) < 26.0f * 26.0f) {
      p.dir = std::atan2(p.x - px, p.z - pz) + randf(-0.3f, 0.3f);
      p.speed = 4.8f;
      p.timer = 0.25f;
    } else if (p.speed > 3.0f) {
      p.speed = randf(1.1f, 2.4f);
    }

    float ox = p.x, oz = p.z;
    moveCircle(p.x, p.z, std::sin(p.dir) * p.speed * dt, std::cos(p.dir) * p.speed * dt, 0.5f);
    if (std::abs(p.x - ox) + std::abs(p.z - oz) < 0.0006f) {
      p.dir += randf(1.7f, 3.0f) * (randf(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f);
    }
    p.walk += p.speed * dt * 2.4f;

    if (dist2f(p.x, p.z, px, pz) > 300.0f * 300.0f) s.peds.erase(s.peds.begin() + (long)i);
  }

  while (s.peds.size() < 70) {
    Ped p;
    makePed(p);
    s.peds.push_back(p);
  }
}

bool Game::copCanSee(const Cop& c, float tx, float tz, int wanted) const {
  float dx = tx - c.x, dz = tz - c.z;
  float d2 = dx * dx + dz * dz;
  float range = 155.0f + wanted * 12.0f;
  if (d2 > range * range) return false;
  float d = std::sqrt(d2);
  if (d < 0.0001f) d = 1.0f;
  if (d > 7.0f) {
    float fx = std::sin(c.angle), fz = std::cos(c.angle);
    if ((dx * fx + dz * fz) / d < 0.22f) return false;
  }
  return lineOfSight(c.x, c.z, tx, tz);
}

void Game::updateCops(float dt) {
  s.seen = false;
  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;

  for (size_t i = s.cops.size(); i-- > 0;) {
    Cop& c = s.cops[i];
    const RemotePlayer* target = nullptr;
    if (c.target != 0) {
      target = findRemote(c.target);
      if (target && (target->busted || target->wanted <= 0)) {
        c.target = 0;
        target = nullptr;
      }
    }
    float tx = target ? target->x : px;
    float tz = target ? target->z : pz;
    int w = target ? target->wanted : s.wanted;
    float maxS = 21.0f + w * 2.6f;
    c.flash += dt;

    if (c.leaving) {
      c.leaveT += dt;
      float away = std::atan2(c.x - tx, c.z - tz);
      c.angle = angNorm(c.angle + clampf(angNorm(away - c.angle), -1.8f * dt, 1.8f * dt));
      c.speed = lerpf(c.speed, 17.0f, 1.0f - std::exp(-1.5f * dt));
      moveCircle(c.x, c.z, std::sin(c.angle) * c.speed * dt, std::cos(c.angle) * c.speed * dt, c.r);
      if (c.leaveT > 9.0f || dist2f(c.x, c.z, tx, tz) > 700.0f * 700.0f) {
        s.cops.erase(s.cops.begin() + (long)i);
      }
      continue;
    }

    bool canSee = copCanSee(c, tx, tz, w);
    c.seen = canSee && !target;
    if (canSee) {
      if (!target) s.seen = true;
      c.tx = tx;
      c.tz = tz;
      c.lx = tx;
      c.lz = tz;
      c.searchT = 0.0f;
      c.wanderT = 0.0f;
    } else {
      c.searchT += dt;
      if (dist2f(c.x, c.z, c.tx, c.tz) < 14.0f * 14.0f) {
        c.wanderT -= dt;
        if (c.wanderT <= 0.0f) {
          c.wanderT = 2.2f + randf(0.0f, 2.2f);
          float sa = randf(0.0f, TAU), sr = 25.0f + randf(0.0f, 70.0f);
          c.tx = c.lx + std::cos(sa) * sr;
          c.tz = c.lz + std::sin(sa) * sr;
        }
      }
    }

    float want = std::atan2(c.tx - c.x, c.tz - c.z);
    c.angle = angNorm(c.angle + clampf(angNorm(want - c.angle), -2.6f * dt, 2.6f * dt));
    float d = std::sqrt(dist2f(c.x, c.z, tx, tz));
    float targetS = canSee ? (d > 45.0f ? maxS : maxS * 0.72f) : maxS * 0.8f;
    c.speed = lerpf(c.speed, targetS, 1.0f - std::exp(-1.9f * dt));

    bool blocked = moveCircle(c.x, c.z, std::sin(c.angle) * c.speed * dt,
                              std::cos(c.angle) * c.speed * dt, c.r);
    if (blocked) {
      c.angle += randf(0.4f, 1.2f) * (randf(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f);
      c.speed *= 0.35f;
      c.tx = c.lx + randf(-40.0f, 40.0f);
      c.tz = c.lz + randf(-40.0f, 40.0f);
    }

    if (!target && s.busted <= 0.0f && dist2f(c.x, c.z, tx, tz) < 4.0f * 4.0f &&
        lineOfSight(c.x, c.z, tx, tz)) {
      busted();
    }
    if (d > 950.0f) s.cops.erase(s.cops.begin() + (long)i);
  }
}

void Game::spawnCop(const RemotePlayer* target, bool hasTarget, uint32_t targetId) {
  float px = hasTarget ? target->x : (s.inCar ? s.car.x : s.player.x);
  float pz = hasTarget ? target->z : (s.inCar ? s.car.z : s.player.z);
  int w = hasTarget ? target->wanted : s.wanted;
  float minR = w >= 4 ? 110.0f : 170.0f;
  float maxR = w >= 4 ? 320.0f : 430.0f;
  float bx = 0.0f, bz = 0.0f;
  bool found = false;
  for (int n = 0; n < 60; n++) {
    int i = (int)std::round((px + randf(-430.0f, 430.0f)) / CELL);
    int j = (int)std::round((pz + randf(-430.0f, 430.0f)) / CELL);
    float wi = i * CELL, wj = j * CELL;
    float d = dist2f(wi, wj, px, pz);
    if (d > minR * minR && d < maxR * maxR && !world.hitsBuilding(wi, wj, 2.4f)) {
      bx = wi;
      bz = wj;
      found = true;
      break;
    }
  }
  if (!found) {
    float a = randf(0.0f, TAU), rr = randf(minR, maxR);
    bx = std::round((px + std::cos(a) * rr) / CELL) * CELL;
    bz = std::round((pz + std::sin(a) * rr) / CELL) * CELL;
  }
  Cop c;
  int roll = randi(0, 99);
  const char* copVehicle = "police";
  if (roll < 18) copVehicle = "police_suv";
  else if (roll < 34) copVehicle = "police_bike";
  else if (roll < 52) copVehicle = "police_interceptor";
  else if (roll < 62) copVehicle = "police_truck";
  c.veh = vehicleIndex(copVehicle);
  c.id = nextEntId++;
  if (nextEntId == 0) nextEntId = 1;
  c.target = targetId;
  c.x = bx;
  c.z = bz;
  c.angle = std::atan2(px - bx, pz - bz);
  c.speed = 0.0f;
  c.r = 1.9f;
  c.flash = 0.0f;
  c.tx = px;
  c.tz = pz;
  c.lx = px;
  c.lz = pz;
  c.seen = false;
  c.searchT = 0.0f;
  c.wanderT = randf(0.0f, 2.0f);
  c.leaving = false;
  c.leaveT = 0.0f;
  s.cops.push_back(c);
}

void Game::updateBullets(float dt) {
  for (size_t i = s.bullets.size(); i-- > 0;) {
    Bullet& b = s.bullets[i];
    b.life -= dt;
    float ox = b.x, oz = b.z;
    b.x += b.vx * dt;
    b.z += b.vz * dt;
    if (b.life <= 0.0f) {
      s.bullets.erase(s.bullets.begin() + (long)i);
      continue;
    }

    float segLen = std::sqrt((b.x - ox) * (b.x - ox) + (b.z - oz) * (b.z - oz));
    int steps = std::max(1, (int)std::ceil(segLen / 0.5f));
    bool hitWall = false;
    for (int sIdx = 1; sIdx <= steps; sIdx++) {
      float fx = ox + (b.x - ox) * ((float)sIdx / (float)steps);
      float fz = oz + (b.z - oz) * ((float)sIdx / (float)steps);
      if (world.hitsBuilding(fx, fz, 0.06f)) {
        addParts(fx, 1.15f, fz, 0.8f, 0.8f, 0.78f, 4, 8.0f, 0.3f);
        hitWall = true;
        break;
      }
    }
    if (hitWall) {
      s.bullets.erase(s.bullets.begin() + (long)i);
      continue;
    }
    if (b.ghost) continue;

    bool hit = false;
    for (size_t ci = 0; ci < s.cars.size(); ci++) {
      Traffic& bc = s.cars[ci];
      float bx, bz, byaw;
      trafficPos(bc, bx, bz, byaw);
      if (segDist2(ox, oz, b.x, b.z, bx, bz) < 2.0f * 2.0f) {
        addParts(bx, 0.9f, bz, 1.0f, 0.55f, 0.18f, 7, 10.0f, 0.4f);
        damageTrafficCar(ci, 50.0f, true);
        hit = true;
        break;
      }
    }
    if (hit) {
      s.bullets.erase(s.bullets.begin() + (long)i);
      continue;
    }

    for (Ped& pd : s.peds) {
      if (!pd.dead && segDist2(ox, oz, b.x, b.z, pd.x, pd.z) < 0.85f * 0.85f) {
        killPed(pd);
        hit = true;
        break;
      }
    }
    if (hit) {
      s.bullets.erase(s.bullets.begin() + (long)i);
      continue;
    }

    for (size_t ci = 0; ci < s.cops.size(); ci++) {
      Cop& cp = s.cops[ci];
      if (segDist2(ox, oz, b.x, b.z, cp.x, cp.z) < 2.2f * 2.2f) {
        addParts(cp.x, 1.1f, cp.z, 1.0f, 0.45f, 0.15f, 14, 14.0f, 0.6f);
        if (cp.net && net.guest()) {
          ByteWriter w;
          w.u8('k');
          w.u32(0);
          w.u32(cp.id);
          net.sendToHost(w.data().data(), w.size());
          s.cops.erase(s.cops.begin() + (long)ci);
        } else {
          s.cops.erase(s.cops.begin() + (long)ci);
        }
        crime(2);
        s.score += 250.0;
        hit = true;
        break;
      }
    }
    if (hit) s.bullets.erase(s.bullets.begin() + (long)i);
  }
}

void Game::updateParts(float dt) {
  for (size_t i = s.parts.size(); i-- > 0;) {
    Particle& p = s.parts[i];
    p.life -= dt;
    if (p.life <= 0.0f) {
      s.parts.erase(s.parts.begin() + (long)i);
      continue;
    }
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    p.z += p.vz * dt;
    p.vy -= 24.0f * dt;
    if (p.y < 0.12f) {
      p.y = 0.12f;
      p.vy *= -0.35f;
      p.vx *= 0.6f;
      p.vz *= 0.6f;
    }
  }
}

void Game::updateRagdolls(float dt) {
  for (size_t i = s.ragdolls.size(); i-- > 0;) {
    Ragdoll& rg = s.ragdolls[i];
    rg.life -= dt;
    if (rg.life <= 0.0f) {
      s.ragdolls.erase(s.ragdolls.begin() + (long)i);
      continue;
    }
    for (RagdollPart& q : rg.parts) {
      q.vy -= 23.0f * dt;
      q.x += q.vx * dt;
      q.y += q.vy * dt;
      q.z += q.vz * dt;
      q.yaw += q.spin * dt;
      if (q.y < 0.08f) {
        q.y = 0.08f;
        q.vy *= -0.28f;
        q.vx *= 0.62f;
        q.vz *= 0.62f;
        q.spin *= 0.62f;
      }
    }
  }
}

void Game::crime(int n) {
  if (s.busted > 0.0f) return;
  int before = s.wanted;
  s.wanted = clampi(s.wanted + n, 0, 5);
  auto heatFor = [](int w) { return 9.0f + w * 2.4f; };
  s.heat = std::max(s.heat, heatFor(s.wanted));
  for (Cop& c : s.cops) c.leaving = false;
  if (net.guest()) {
    ByteWriter w;
    w.u8('c');
    w.u32(0);
    w.u8((uint8_t)s.wanted);
    net.sendToHost(w.data().data(), w.size());
  }
  if (s.wanted > before) flash(s.wanted >= 3 ? "WANTED LEVEL UP" : "WANTED");
  else if (s.wanted > 0) flash("COPS ALERTED");
}

void Game::updateWanted(float dt) {
  if (s.busted > 0.0f) return;
  auto heatFor = [](int w) { return 9.0f + w * 2.4f; };

  if (s.wanted > 0) {
    if (s.seen) {
      s.heat = std::max(s.heat, heatFor(s.wanted));
    } else {
      s.heat -= dt;
      if (s.heat <= 0.0f) {
        s.wanted--;
        s.heat = s.wanted > 0 ? heatFor(s.wanted) : 0.0f;
        s.copRemoveTimer = 0.8f;
        flash(s.wanted == 0 ? "YOU LOST THE COPS" : "COPS LOSING TRACK");
      }
    }
  } else {
    s.heat = 0.0f;
  }

  if (net.guest()) return;

  struct Demand {
    uint32_t id;
    int wanted;
    float x, z;
  };
  std::vector<Demand> demand;
  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;
  if (s.wanted > 0 && s.busted <= 0.0f) demand.push_back({0, s.wanted, px, pz});
  for (const RemotePlayer& r : remotes) {
    if (!r.busted && r.wanted > 0) demand.push_back({r.id, std::min(5, r.wanted), r.x, r.z});
  }

  int maxW = 0;
  const Demand* focus = nullptr;
  for (const Demand& d : demand) {
    if (d.wanted > maxW) {
      maxW = d.wanted;
      focus = &d;
    }
  }
  if (s.copFocus != 0) {
    for (const Demand& d : demand) {
      if (d.id == s.copFocus) {
        focus = &d;
        break;
      }
    }
  }
  s.copFocus = focus ? focus->id : 0;

  int active = 0;
  for (const Cop& c : s.cops) {
    if (!c.leaving) active++;
  }

  const int copCap = maxW > 0 ? maxW + 2 : 0;
  s.copCooldown -= dt;
  if (active < copCap && s.copCooldown <= 0.0f) {
    const RemotePlayer* target = (focus && focus->id != 0) ? findRemote(focus->id) : nullptr;
    spawnCop(target, focus && focus->id != 0, focus ? focus->id : 0);
    s.copCooldown = std::max(0.55f, 1.8f - maxW * 0.2f);
  }

  if (active > copCap) {
    s.copRemoveTimer -= dt;
    if (s.copRemoveTimer <= 0.0f) {
      s.copRemoveTimer = 1.2f;
      long idx = -1;
      float far = -1.0f;
      float fx = focus ? focus->x : px;
      float fz = focus ? focus->z : pz;
      for (size_t j = 0; j < s.cops.size(); j++) {
        if (s.cops[j].leaving) continue;
        float dc = dist2f(s.cops[j].x, s.cops[j].z, fx, fz);
        if (dc > far) {
          far = dc;
          idx = (long)j;
        }
      }
      if (idx >= 0) s.cops[(size_t)idx].leaving = true;
    }
  }
}

void Game::killPed(Ped& p) {
  if (p.dead) return;
  p.dead = true;
  spawnRagdoll(p.x, p.z, p.dir, p.shirt, p.skin, 4.0f + randf(0.0f, 5.0f));
  addBlood(p.x, p.z);
  addParts(p.x, 1.0f, p.z, 0.6f, 0.06f, 0.06f, 8, 8.0f, 0.5f);
  crime(1);
  s.score += 10.0;
}

void Game::addBlood(float x, float z) {
  if (s.stains.size() > 70) s.stains.erase(s.stains.begin());
  Stain st;
  st.x = x;
  st.z = z;
  st.r = randf(0.9f, 2.2f);
  st.a = randf(0.0f, TAU);
  s.stains.push_back(st);
}

void Game::busted() {
  if (s.busted > 0.0f) return;
  s.busted = 2.4f;
  s.bustedText = "BUSTED";
  flash("BUSTED");
}

void Game::wasted() {
  if (s.busted > 0.0f) return;
  s.busted = 2.6f;
  s.bustedText = "WASTED";
  s.player.hp = 0.0f;
  spawnRagdoll(s.inCar ? s.car.x : s.player.x, s.inCar ? s.car.z : s.player.z,
               s.inCar ? s.car.angle : s.player.angle, {0.96f, 0.96f, 0.96f},
               {0.85f, 0.66f, 0.5f}, 7.0f);
  flash("WASTED");
}

void Game::respawnPlayer() {
  float oldX = s.player.x, oldZ = s.player.z;
  if (s.inCar) {
    oldX = s.car.x;
    oldZ = s.car.z;
  }
  Player P;
  float a = randf(0.0f, TAU), d = randf(60.0f, 260.0f);
  P.x = std::round((oldX + std::cos(a) * d) / CELL) * CELL;
  P.z = std::round((oldZ + std::sin(a) * d) / CELL) * CELL;
  s.player = P;
  s.car = PlayerCar{};
  s.inCar = false;
  if (!net.guest()) s.cops.clear();
  s.bullets.clear();
  s.parts.clear();
  s.ragdolls.clear();
  s.wanted = 0;
  s.heat = 0.0f;
  s.busted = 0.0f;
  if (net.guest()) {
    ByteWriter w;
    w.u8('c');
    w.u32(0);
    w.u8(0);
    net.sendToHost(w.data().data(), w.size());
  }
  world.forceChunksNow(P.x, P.z);
  antiIgnore(1500);
  cam.yaw = randf(0.0f, TAU);
  flash("BACK ON THE STREETS");
}

void Game::destroyTrafficCar(size_t index, bool byPlayer) {
  if (index >= s.cars.size()) return;
  float x, z, yaw;
  trafficPos(s.cars[index], x, z, yaw);
  s.cars.erase(s.cars.begin() + (long)index);
  explodeCar(x, z);
  if (byPlayer) s.score += 25.0;
}

void Game::damageTrafficCar(size_t index, float amount, bool byPlayer) {
  if (index >= s.cars.size()) return;
  float dmg = clampf(amount, 0.0f, 200.0f);
  if (dmg <= 0.0f) return;
  uint32_t id = s.cars[index].id;
  float hp = std::isfinite(s.cars[index].hp) ? s.cars[index].hp : 100.0f;
  s.cars[index].hp = clampf(hp - dmg, 0.0f, 100.0f);

  if (s.cars[index].net && net.guest()) {
    ByteWriter w;
    w.u8('d');
    w.u32(0);
    w.u32(id);
    w.u8((uint8_t)clampi((int)std::round(dmg), 1, 60));
    net.sendToHost(w.data().data(), w.size());
    if (s.cars[index].hp <= 0.0f) {
      float x, z, yaw;
      trafficPos(s.cars[index], x, z, yaw);
      s.cars.erase(s.cars.begin() + (long)index);
      explodeCar(x, z);
      if (byPlayer) s.score += 25.0;
    }
    return;
  }

  if (s.cars[index].hp <= 0.0f) {
    for (size_t i = 0; i < s.cars.size(); i++) {
      if (s.cars[i].id == id) {
        destroyTrafficCar(i, byPlayer);
        break;
      }
    }
  }
}

void Game::explodeCar(float x, float z) {
  if (!std::isfinite(x) || !std::isfinite(z)) return;
  addParts(x, 1.0f, z, 1.0f, 0.48f, 0.12f, 22, 18.0f, 0.8f);
  addParts(x, 1.2f, z, 0.35f, 0.35f, 0.36f, 14, 10.0f, 1.1f);
  addParts(x, 1.0f, z, 1.0f, 0.85f, 0.35f, 10, 22.0f, 0.4f);
}

void Game::addParts(float x, float y, float z, float r, float g, float b, int n, float spd, float life) {
  for (int i = 0; i < n; i++) {
    float a = randf(0.0f, TAU), e = randf(0.1f, 1.2f), sp = randf(spd * 0.3f, spd);
    Particle p;
    p.x = x;
    p.y = y;
    p.z = z;
    p.vx = std::cos(a) * sp;
    p.vy = e * sp;
    p.vz = std::sin(a) * sp;
    p.max = std::max(0.05f, life);
    p.life = randf(life * 0.6f, life);
    p.col = {r, g, b};
    p.size = randf(0.1f, 0.28f);
    s.parts.push_back(p);
  }
}

void Game::spawnRagdoll(float x, float z, float yaw, Col shirt, Col skin, float force) {
  if (s.ragdolls.size() > 24) s.ragdolls.erase(s.ragdolls.begin());
  float fx = std::sin(yaw), fz = std::cos(yaw);
  float push = std::max(0.0f, force);
  Ragdoll rg;
  rg.life = 2.8f;
  auto part = [&](float px, float py, float pz, float w, float h, float d, Col col, float boost, int idx) {
    RagdollPart& q = rg.parts[idx];
    q.x = x + px;
    q.y = py;
    q.z = z + pz;
    q.w = w;
    q.h = h;
    q.d = d;
    q.col = col;
    q.vx = fx * push * boost + randf(-2.2f, 2.2f);
    q.vy = randf(2.5f, 7.5f) * boost;
    q.vz = fz * push * boost + randf(-2.2f, 2.2f);
    q.yaw = yaw;
    q.spin = randf(-7.0f, 7.0f);
  };
  part(0.0f, 0.85f, 0.0f, 0.62f, 0.78f, 0.38f, shirt, 1.0f, 0);
  part(0.0f, 1.55f, 0.0f, 0.42f, 0.42f, 0.42f, skin, 1.2f, 1);
  part(-0.42f, 0.92f, 0.0f, 0.22f, 0.62f, 0.22f, shirt, 1.4f, 2);
  part(0.42f, 0.92f, 0.0f, 0.22f, 0.62f, 0.22f, shirt, 1.4f, 3);
  part(-0.20f, 0.28f, 0.0f, 0.24f, 0.58f, 0.24f, skin, 0.8f, 4);
  part(0.20f, 0.28f, 0.0f, 0.24f, 0.58f, 0.24f, skin, 0.8f, 5);
  s.ragdolls.push_back(rg);
}

void Game::nearestCar(float x, float z, float maxD, bool& found, bool& isTraffic, size_t& index,
                      float& ox, float& oz, float& yaw, Col& color, int& veh,
                      uint32_t& carId, uint32_t& driverId, bool& passengerSeatFree) const {
  found = false;
  isTraffic = false;
  index = 0;
  carId = 0;
  driverId = NO_OCCUPANT;
  passengerSeatFree = false;
  float bd = maxD * maxD;

  for (size_t i = 0; i < s.cars.size(); i++) {
    float px, pz, pyaw;
    trafficPos(s.cars[i], px, pz, pyaw);
    float d = dist2f(px, pz, x, z);
    if (d < bd) {
      bd = d;
      found = true;
      isTraffic = true;
      index = i;
      ox = px;
      oz = pz;
      yaw = pyaw;
      color = s.cars[i].color;
      veh = s.cars[i].veh;
      carId = s.cars[i].id;
      driverId = NO_OCCUPANT;
      passengerSeatFree = true;
    }
  }

  for (size_t i = 0; i < s.parked.size(); i++) {
    const Parked& pk = s.parked[i];
    // A parked car that already carries two people is not enterable.
    if (pk.driver != NO_OCCUPANT && pk.passenger != NO_OCCUPANT) continue;
    float d = dist2f(pk.x, pk.z, x, z);
    if (d < bd) {
      bd = d;
      found = true;
      isTraffic = false;
      index = i;
      ox = pk.x;
      oz = pk.z;
      yaw = pk.yaw;
      color = pk.color;
      veh = pk.veh;
      carId = pk.id;
      driverId = pk.driver;
      passengerSeatFree = (pk.driver != NO_OCCUPANT && pk.passenger == NO_OCCUPANT);
    }
  }

  // Cars currently driven by other players are not traffic or parked entries;
  // they exist as remote player state. Their passenger seat can be taken.
  for (const RemotePlayer& r : remotes) {
    if (r.busted || !r.inCar || r.seat != 0) continue;
    float d = dist2f(r.x, r.z, x, z);
    if (d < bd) {
      bd = d;
      found = true;
      isTraffic = false;
      index = 0;
      ox = r.x;
      oz = r.z;
      yaw = r.carAngle;
      color = r.hasCarColor ? r.carColor : r.color;
      veh = clampi(r.carType, 0, VEH_COUNT - 1);
      carId = r.carId;
      driverId = r.id;
      passengerSeatFree = (r.passengerId == NO_OCCUPANT);
    }
  }
}

bool Game::nearbyVehicle(int& veh, bool& occupied) const {
  float x = s.player.x, z = s.player.z;
  float bd = 5.5f * 5.5f;
  bool found = false;
  veh = -1;
  occupied = false;

  for (const Parked& pk : s.parked) {
    if (pk.driver != NO_OCCUPANT && pk.passenger != NO_OCCUPANT) continue;
    float d = dist2f(pk.x, pk.z, x, z);
    if (d < bd) {
      bd = d;
      found = true;
      veh = pk.veh;
      occupied = pk.driver != NO_OCCUPANT;
    }
  }
  for (const Traffic& tc : s.cars) {
    float px, pz, pyaw;
    trafficPos(tc, px, pz, pyaw);
    float d = dist2f(px, pz, x, z);
    if (d < bd) {
      bd = d;
      found = true;
      veh = tc.veh;
      occupied = false;
    }
  }
  for (const RemotePlayer& r : remotes) {
    if (r.busted || !r.inCar || r.seat != 0) continue;
    float d = dist2f(r.x, r.z, x, z);
    if (d < bd) {
      bd = d;
      found = true;
      veh = clampi(r.carType, 0, VEH_COUNT - 1);
      occupied = true;
    }
  }
  return found;
}

void Game::updateNet(float dt) {
  if (!net.online()) {
    netSend.sendAccum = 0.0f;
    netSend.worldAccum = 0.0f;
    netPendingAge.clear();
    netAccepted = false;
    netHelloSent = false;
    netHelloAge = 0.0f;
    return;
  }

  // Version handshake timeouts. A peer that never sends a version message is an
  // older build and is removed. A guest whose host never answers is told why.
  if (net.hosting()) {
    for (auto it = netPendingAge.begin(); it != netPendingAge.end();) {
      it->second += dt;
      if (it->second > NET_HANDSHAKE_TIMEOUT) {
        uint32_t id = it->first;
        it = netPendingAge.erase(it);
        flash("PLAYER REMOVED: OUTDATED GAME");
        net.disconnect(id);
      } else {
        ++it;
      }
    }
  }
  if (net.guest() && netHelloSent) {
    netHelloAge += dt;
    if (netHelloAge > NET_HANDSHAKE_TIMEOUT) {
      rejectJoin("Host did not answer. Both players need v" + std::string(GAME_VERSION) + ".");
      return;
    }
  }
  // A guest sends nothing and applies nothing until the host has accepted it.
  if (net.guest() && !netAccepted) return;

  netSend.sendAccum += dt;
  if (netSend.sendAccum >= 1.0f / NET_HZ) {
    netSend.sendAccum = 0.0f;
    sendState();
  }

  if (net.hosting() && net.clientCount() > 0) {
    netSend.worldAccum += dt;
    if (netSend.worldAccum >= 1.0f / NET_WORLD_HZ) {
      netSend.worldAccum = 0.0f;
      sendWorld(0xFFFFFFFFu);
    }
  }

  float k = 1.0f - std::exp(-13.0f * dt);
  for (size_t i = remotes.size(); i-- > 0;) {
    RemotePlayer& c = remotes[i];
    c.idle += dt;
    if (c.idle > 6.0f) {
      if (net.hosting()) handlePeerLeft(c.id);
      remotes.erase(remotes.begin() + (long)i);
      continue;
    }
    float dx = c.tx - c.x, dz = c.tz - c.z;
    if (dx * dx + dz * dz > 90.0f * 90.0f) {
      c.x = c.tx;
      c.z = c.tz;
      c.angle = c.tAngle;
      c.carAngle = c.tCarAngle;
    } else {
      c.x += dx * k;
      c.z += dz * k;
      c.angle = angNorm(c.angle + angNorm(c.tAngle - c.angle) * k);
      c.carAngle = angNorm(c.carAngle + angNorm(c.tCarAngle - c.carAngle) * k);
    }
  }
}

void Game::sendState() {
  if (!net.online()) return;
  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;
  float a = s.inCar ? s.car.angle : s.player.angle;

  ByteWriter w;
  w.u8('s');
  w.u32(0);
  w.str(playerName);
  w.color(playerColor.r, playerColor.g, playerColor.b);
  w.f32(px);
  w.f32(pz);
  w.f32(a);
  w.u8(s.inCar ? 1 : 0);
  w.f32(s.car.angle);
  w.u8((uint8_t)clampi(s.car.veh, 0, VEH_COUNT - 1));
  w.color(s.car.color.r, s.car.color.g, s.car.color.b);
  w.u8((uint8_t)clampi((int)std::round(s.player.hp), 0, 100));
  w.u8((uint8_t)clampi(s.wanted, 0, 5));
  w.u8(s.busted > 0.0f ? 1 : 0);
  w.u32(s.inCar ? s.car.id : 0);
  w.u8(s.inCar ? (uint8_t)(inCarAsDriver() ? 0 : 1) : 255);
  // The driver's passenger id lets every client see whether seat 1 is free,
  // even if they joined after the car was already occupied.
  w.u32((s.inCar && inCarAsDriver()) ? s.car.passenger : NO_OCCUPANT);

  if (net.hosting()) net.broadcast(w.data().data(), w.size());
  else net.sendToHost(w.data().data(), w.size());
}

void Game::relayState(uint32_t peer, const std::vector<uint8_t>& packet) {
  if (!net.hosting()) return;
  std::vector<uint8_t> copy = packet;
  if (copy.size() >= 5) writeU32At(copy, 1, peer);
  net.broadcastExcept(peer, copy.data(), copy.size());
}

void Game::sendWorld(uint32_t onlyPeer) {
  if (!net.hosting()) return;

  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;
  std::vector<Vec2> anchors;
  anchors.push_back({px, pz});
  for (const RemotePlayer& r : remotes) {
    if (!r.busted) anchors.push_back({r.x, r.z});
  }
  auto anchorDist2 = [&](float x, float z) {
    float best = std::numeric_limits<float>::infinity();
    for (const Vec2& a : anchors) {
      float d = dist2f(x, z, a.x, a.z);
      if (d < best) best = d;
    }
    return best;
  };

  struct CarEntry {
    uint32_t id;
    float x, z, yaw;
    uint8_t r, g, b, hp, veh;
  };
  struct CopEntry {
    uint32_t id;
    float x, z, angle;
    uint8_t leaving;
    uint8_t veh;
  };
  struct ParkedEntry {
    uint32_t id;
    float x, z, yaw;
    uint8_t r, g, b, hp, veh;
  };
  std::vector<CarEntry> cars;
  std::vector<CopEntry> cops;
  std::vector<ParkedEntry> parked;

  for (const Traffic& c : s.cars) {
    float x, z, yaw;
    trafficPos(c, x, z, yaw);
    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(yaw)) continue;
    if (anchorDist2(x, z) > NET_WORLD_RANGE * NET_WORLD_RANGE) continue;
    auto to255 = [](float v) -> uint8_t { return (uint8_t)clampi((int)std::round(clampf(v, 0.0f, 1.0f) * 255.0f), 0, 255); };
    cars.push_back({c.id, x, z, yaw, to255(c.color.r), to255(c.color.g), to255(c.color.b),
                    (uint8_t)clampi((int)std::round(c.hp), 0, 100),
                    (uint8_t)clampi(c.veh, 0, VEH_COUNT - 1)});
    if (cars.size() >= 46) break;
  }
  for (const Cop& c : s.cops) {
    if (!std::isfinite(c.x) || !std::isfinite(c.z) || !std::isfinite(c.angle)) continue;
    if (anchorDist2(c.x, c.z) > NET_COP_RANGE * NET_COP_RANGE) continue;
    cops.push_back({c.id, c.x, c.z, c.angle, (uint8_t)(c.leaving ? 1 : 0),
                    (uint8_t)clampi(c.veh, 0, VEH_COUNT - 1)});
    if (cops.size() >= 20) break;
  }
  auto to255p = [](float v) -> uint8_t {
    return (uint8_t)clampi((int)std::round(clampf(v, 0.0f, 1.0f) * 255.0f), 0, 255);
  };
  for (const Parked& p : s.parked) {
    if (!std::isfinite(p.x) || !std::isfinite(p.z) || !std::isfinite(p.yaw)) continue;
    if (anchorDist2(p.x, p.z) > NET_WORLD_RANGE * NET_WORLD_RANGE) continue;
    parked.push_back({p.id, p.x, p.z, p.yaw, to255p(p.color.r), to255p(p.color.g),
                      to255p(p.color.b), (uint8_t)clampi((int)std::round(p.hp), 0, 100),
                      (uint8_t)clampi(p.veh, 0, VEH_COUNT - 1)});
    if (parked.size() >= 64) break;
  }

  ByteWriter w;
  w.u8('w');
  w.u32(++netSend.worldSeq);
  w.u8((uint8_t)cars.size());
  for (const CarEntry& c : cars) {
    w.u32(c.id);
    w.f32(c.x);
    w.f32(c.z);
    w.f32(c.yaw);
    w.u8(c.r);
    w.u8(c.g);
    w.u8(c.b);
    w.u8(c.hp);
    w.u8(c.veh);
  }
  w.u8((uint8_t)cops.size());
  for (const CopEntry& c : cops) {
    w.u32(c.id);
    w.f32(c.x);
    w.f32(c.z);
    w.f32(c.angle);
    w.u8(c.leaving);
    w.u8(c.veh);
  }
  w.u8((uint8_t)parked.size());
  for (const ParkedEntry& p : parked) {
    w.u32(p.id);
    w.f32(p.x);
    w.f32(p.z);
    w.f32(p.yaw);
    w.u8(p.veh);
    w.u8(p.r);
    w.u8(p.g);
    w.u8(p.b);
    w.u8(p.hp);
  }

  if (onlyPeer != 0xFFFFFFFFu) net.sendTo(onlyPeer, w.data().data(), w.size());
  else net.broadcast(w.data().data(), w.size());
}

void Game::applyWorld(ByteReader& r) {
  if (!net.guest()) return;
  uint32_t seq = r.u32();
  (void)seq;
  if (!r.ok()) return;

  if (!netWorldReady) {
    netWorldReady = true;
    // The host owns the shared world. Drop the guest's local traffic, cops,
    // bullets and parked spawn cars so only the host's copies remain.
    s.cars.clear();
    s.cops.clear();
    s.bullets.clear();
    s.parked.clear();
    if (s.wanted > 0) {
      ByteWriter w;
      w.u8('c');
      w.u32(0);
      w.u8((uint8_t)clampi(s.wanted, 0, 5));
      net.sendToHost(w.data().data(), w.size());
    }
  }

  std::vector<uint32_t> seenCars, seenCops;
  uint8_t carCount = r.u8();
  for (int i = 0; i < (int)carCount; i++) {
    uint32_t id = r.u32();
    float x = r.f32(), z = r.f32(), yaw = r.f32();
    uint8_t cr = r.u8(), cg = r.u8(), cb = r.u8();
    uint8_t hp = r.u8(), veh = r.u8();
    if (!r.ok()) break;
    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(yaw)) continue;
    // A snapshot prepared before we entered can still list the car we are
    // driving. Do not mirror it as traffic or it would drive alongside us.
    if (s.inCar && s.car.id == id) {
      for (size_t k = s.cars.size(); k-- > 0;) {
        if (s.cars[k].id == id) s.cars.erase(s.cars.begin() + (long)k);
      }
      continue;
    }
    seenCars.push_back(id);
    size_t idx = s.cars.size();
    for (size_t k = 0; k < s.cars.size(); k++) {
      if (s.cars[k].net && s.cars[k].id == id) {
        idx = k;
        break;
      }
    }
    if (idx == s.cars.size()) {
      Traffic t;
      t.id = id;
      t.net = true;
      t.wx = t.tx = x;
      t.wz = t.tz = z;
      t.wyaw = t.tyaw = yaw;
      s.cars.push_back(t);
    }
    Traffic& car = s.cars[idx];
    car.net = true;
    car.tx = x;
    car.tz = z;
    car.tyaw = yaw;
    car.miss = 0;
    car.color = {cr / 255.0f, cg / 255.0f, cb / 255.0f};
    car.hp = (float)hp;
    car.veh = clampi((int)veh, 0, VEH_COUNT - 1);
  }

  for (size_t i = s.cars.size(); i-- > 0;) {
    Traffic& c = s.cars[i];
    if (!c.net) continue;
    if (std::find(seenCars.begin(), seenCars.end(), c.id) != seenCars.end()) continue;
    c.miss++;
    if (c.miss > 3) s.cars.erase(s.cars.begin() + (long)i);
  }

  uint8_t copCount = r.u8();
  for (int i = 0; i < (int)copCount; i++) {
    uint32_t id = r.u32();
    float x = r.f32(), z = r.f32(), angle = r.f32();
    uint8_t leaving = r.u8();
    uint8_t copVeh = r.u8();
    if (!r.ok()) break;
    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(angle)) continue;
    seenCops.push_back(id);
    size_t idx = s.cops.size();
    for (size_t k = 0; k < s.cops.size(); k++) {
      if (s.cops[k].net && s.cops[k].id == id) {
        idx = k;
        break;
      }
    }
    if (idx == s.cops.size()) {
      Cop c;
      c.id = id;
      c.net = true;
      c.x = c.tx = x;
      c.z = c.tz = z;
      c.angle = c.tangle = angle;
      c.flash = randf(0.0f, 9.0f);
      s.cops.push_back(c);
    }
    Cop& c = s.cops[idx];
    c.net = true;
    c.tx = x;
    c.tz = z;
    c.tangle = angle;
    c.leaving = leaving != 0;
    c.veh = clampi((int)copVeh, 0, VEH_COUNT - 1);
    c.miss = 0;
  }

  for (size_t i = s.cops.size(); i-- > 0;) {
    Cop& c = s.cops[i];
    if (!c.net) continue;
    if (std::find(seenCops.begin(), seenCops.end(), c.id) != seenCops.end()) continue;
    c.miss++;
    if (c.miss > 3) s.cops.erase(s.cops.begin() + (long)i);
  }

  if (r.ok()) applyParkedSnapshot(r);
}

void Game::applyParkedSnapshot(ByteReader& r) {
  if (!net.guest()) return;
  std::vector<uint32_t> seen;
  uint8_t count = r.u8();
  for (int i = 0; i < (int)count; i++) {
    uint32_t id = r.u32();
    float x = r.f32(), z = r.f32(), yaw = r.f32();
    uint8_t veh = r.u8();
    uint8_t cr = r.u8(), cg = r.u8(), cb = r.u8();
    uint8_t hp = r.u8();
    if (!r.ok()) break;
    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(yaw)) continue;
    // Never keep a parked ghost of the car we are currently sitting in; a
    // snapshot prepared just before we entered can still list it.
    if (s.inCar && s.car.id == id) {
      for (size_t k = s.parked.size(); k-- > 0;) {
        if (s.parked[k].id == id) s.parked.erase(s.parked.begin() + (long)k);
      }
      continue;
    }
    seen.push_back(id);
    Parked* pk = findParked(id);
    if (!pk) {
      Parked np;
      np.id = id;
      np.net = true;
      s.parked.push_back(np);
      pk = &s.parked.back();
    }
    pk->net = true;
    pk->x = x;
    pk->z = z;
    pk->yaw = yaw;
    pk->veh = clampi((int)veh, 0, VEH_COUNT - 1);
    pk->color = {cr / 255.0f, cg / 255.0f, cb / 255.0f};
    pk->hp = (float)hp;
    pk->driver = NO_OCCUPANT;
    pk->passenger = NO_OCCUPANT;
    pk->miss = 0;
  }
  for (size_t i = s.parked.size(); i-- > 0;) {
    Parked& pk = s.parked[i];
    if (!pk.net) continue;
    if (std::find(seen.begin(), seen.end(), pk.id) != seen.end()) continue;
    pk.miss++;
    if (pk.miss > 3) s.parked.erase(s.parked.begin() + (long)i);
  }
}

void Game::broadcastOccupancy(uint32_t carId, uint32_t driver, uint32_t passenger, float x, float z,
                              float yaw, int veh, Col color, float hp) {
  if (!net.hosting()) return;
  ByteWriter w;
  w.u8('o');
  w.u32(carId);
  w.u32(driver);
  w.u32(passenger);
  w.f32(x);
  w.f32(z);
  w.f32(yaw);
  w.u8((uint8_t)clampi(veh, 0, VEH_COUNT - 1));
  w.color(color.r, color.g, color.b);
  w.u8((uint8_t)clampi((int)std::round(hp), 0, 100));
  net.broadcast(w.data().data(), w.size());
}

void Game::sendOccupancyTo(uint32_t peer, uint32_t carId, uint32_t driver, uint32_t passenger,
                           float x, float z, float yaw, int veh, Col color, float hp) {
  if (!net.hosting()) return;
  ByteWriter w;
  w.u8('o');
  w.u32(carId);
  w.u32(driver);
  w.u32(passenger);
  w.f32(x);
  w.f32(z);
  w.f32(yaw);
  w.u8((uint8_t)clampi(veh, 0, VEH_COUNT - 1));
  w.color(color.r, color.g, color.b);
  w.u8((uint8_t)clampi((int)std::round(hp), 0, 100));
  net.sendTo(peer, w.data().data(), w.size());
}

void Game::adoptVehicle(uint32_t carId, uint32_t driver, uint32_t passenger, float x, float z,
                        float yaw, int veh, Col color, float hp) {
  veh = clampi(veh, 0, VEH_COUNT - 1);
  if (s.inCar && s.car.id == carId) {
    // We already know this car: only update the seats so driving does not reset.
    s.car.driver = driver;
    s.car.passenger = passenger;
    s.car.veh = veh;
    s.car.color = color;
    s.car.hp = clampf(hp, 1.0f, 100.0f);
    if (driver != localOccId()) {
      s.car.x = x;
      s.car.z = z;
      s.car.angle = yaw;
      s.car.speed = 0.0f;
      s.player.x = x;
      s.player.z = z;
    }
    return;
  }
  PlayerCar C;
  C.id = carId;
  C.x = x;
  C.z = z;
  C.angle = yaw;
  C.r = defFor(veh).r;
  C.hp = clampf(hp, 1.0f, 100.0f);
  C.color = color;
  C.veh = veh;
  enterVehicle(C, driver, passenger);
}

void Game::handleEnterRequest(uint32_t peer, ByteReader& r) {
  if (!net.hosting()) return;
  (void)r.u32();  // sender field, unused
  uint32_t carId = r.u32();
  uint8_t seat = r.u8();
  if (!r.ok()) return;
  RemotePlayer* who = findRemote(peer);

  if (seat == 0) {
    // A guest is taking a parked car (traffic jacks are also announced with 'j').
    for (size_t i = 0; i < s.parked.size(); i++) {
      Parked& pk = s.parked[i];
      if (pk.id != carId) continue;
      float x = pk.x, z = pk.z, yaw = pk.yaw, hp = pk.hp;
      int veh = pk.veh;
      Col col = pk.color;
      s.parked.erase(s.parked.begin() + (long)i);
      if (who) {
        who->carId = carId;
        who->seat = 0;
        who->inCar = true;
        who->passengerId = NO_OCCUPANT;
      }
      broadcastOccupancy(carId, peer, NO_OCCUPANT, x, z, yaw, veh, col, hp);
      return;
    }
    // No parked record: the guest jacked a traffic car. Remember the driver and
    // acknowledge the seat so other clients can drop their stale copy.
    if (who) {
      who->carId = carId;
      who->seat = 0;
      who->inCar = true;
      who->passengerId = NO_OCCUPANT;
      broadcastOccupancy(carId, peer, NO_OCCUPANT, who->x, who->z, who->carAngle, who->carType,
                         who->hasCarColor ? who->carColor : who->color, 100.0f);
    }
    return;
  }

  // Seat 1: join the driver of this car.
  if (s.car.id == carId && s.car.driver == localOccId()) {
    if (s.car.passenger == NO_OCCUPANT) {
      s.car.passenger = peer;
      if (who) {
        who->carId = carId;
        who->seat = 1;
        who->inCar = true;
      }
      broadcastOccupancy(carId, localOccId(), peer, s.car.x, s.car.z, s.car.angle, s.car.veh,
                         s.car.color, s.car.hp);
    } else {
      // Tell the optimistic guest the seat is taken so it drops out of the car.
      sendOccupancyTo(peer, carId, localOccId(), s.car.passenger, s.car.x, s.car.z, s.car.angle,
                      s.car.veh, s.car.color, s.car.hp);
    }
    return;
  }
  for (RemotePlayer& d : remotes) {
    if (d.id == peer || !d.inCar || d.seat != 0 || d.carId != carId) continue;
    if (d.passengerId != NO_OCCUPANT) {
      sendOccupancyTo(peer, carId, d.id, d.passengerId, d.x, d.z, d.carAngle, d.carType,
                      d.hasCarColor ? d.carColor : d.color, 100.0f);
      return;
    }
    d.passengerId = peer;
    if (who) {
      who->carId = carId;
      who->seat = 1;
      who->inCar = true;
    }
    broadcastOccupancy(carId, d.id, peer, d.x, d.z, d.carAngle, d.carType,
                       d.hasCarColor ? d.carColor : d.color, 100.0f);
    return;
  }
  for (Parked& pk : s.parked) {
    if (pk.id != carId || pk.driver == NO_OCCUPANT) continue;
    if (pk.passenger != NO_OCCUPANT) {
      sendOccupancyTo(peer, carId, pk.driver, pk.passenger, pk.x, pk.z, pk.yaw, pk.veh,
                      pk.color, pk.hp);
      return;
    }
    pk.passenger = peer;
    if (who) {
      who->carId = carId;
      who->seat = 1;
      who->inCar = true;
    }
    broadcastOccupancy(carId, pk.driver, peer, pk.x, pk.z, pk.yaw, pk.veh, pk.color, pk.hp);
    return;
  }
}

void Game::handleExitRequest(uint32_t peer, ByteReader& r) {
  if (!net.hosting()) return;
  (void)r.u32();  // sender field, unused
  uint32_t carId = r.u32();
  uint8_t seat = r.u8();
  if (!r.ok()) return;
  RemotePlayer* who = findRemote(peer);

  // The host itself was the passenger of the car this guest was driving.
  if (s.car.id == carId && s.car.driver == peer) {
    s.car.driver = localOccId();
    s.car.passenger = NO_OCCUPANT;
    if (who) {
      who->carId = 0;
      who->seat = 255;
      who->inCar = false;
      who->passengerId = NO_OCCUPANT;
    }
    broadcastOccupancy(carId, localOccId(), NO_OCCUPANT, s.car.x, s.car.z, s.car.angle, s.car.veh,
                       s.car.color, s.car.hp);
    flash("YOU ARE NOW DRIVING");
    return;
  }
  // The host is driving and this guest was the passenger.
  if (s.car.id == carId && seat == 1 && s.car.passenger == peer) {
    s.car.passenger = NO_OCCUPANT;
    if (who) {
      who->carId = 0;
      who->seat = 255;
      who->inCar = false;
    }
    broadcastOccupancy(carId, localOccId(), NO_OCCUPANT, s.car.x, s.car.z, s.car.angle, s.car.veh,
                       s.car.color, s.car.hp);
    return;
  }
  if (!who) return;

  if (seat == 0) {
    // Promote the other seat, otherwise leave the car parked where it stopped.
    RemotePlayer* pass = nullptr;
    if (who->passengerId != NO_OCCUPANT) pass = findRemote(who->passengerId);
    if (!pass) {
      for (RemotePlayer& q : remotes) {
        if (q.id == peer || !q.inCar || q.carId != carId || q.seat != 1) continue;
        pass = &q;
        break;
      }
    }
    if (pass) {
      pass->carId = carId;
      pass->seat = 0;
      pass->inCar = true;
      pass->passengerId = NO_OCCUPANT;
      broadcastOccupancy(carId, pass->id, NO_OCCUPANT, who->x, who->z, who->carAngle, who->carType,
                         who->hasCarColor ? who->carColor : who->color, 100.0f);
      flash("PASSENGER IS NOW DRIVING");
    } else {
      Col col = who->hasCarColor ? who->carColor : who->color;
      parkCar(carId, who->x, who->z, who->carAngle, who->carType, col, 100.0f);
      broadcastOccupancy(carId, NO_OCCUPANT, NO_OCCUPANT, who->x, who->z, who->carAngle,
                         who->carType, col, 100.0f);
    }
    who->carId = 0;
    who->seat = 255;
    who->inCar = false;
    who->passengerId = NO_OCCUPANT;
    return;
  }

  // Passenger leaving: free the seat on whichever player drives that car.
  if (who->carId == carId) {
    who->carId = 0;
    who->seat = 255;
    who->inCar = false;
  }
  for (RemotePlayer& d : remotes) {
    if (d.id == peer || d.carId != carId || d.seat != 0 || d.passengerId != peer) continue;
    d.passengerId = NO_OCCUPANT;
    broadcastOccupancy(carId, d.id, NO_OCCUPANT, d.x, d.z, d.carAngle, d.carType,
                       d.hasCarColor ? d.carColor : d.color, 100.0f);
    break;
  }
}

void Game::handleOccupancy(ByteReader& r) {
  if (!net.guest()) return;
  uint32_t carId = r.u32();
  uint32_t driver = r.u32();
  uint32_t passenger = r.u32();
  float x = r.f32(), z = r.f32(), yaw = r.f32();
  uint8_t veh = r.u8();
  float cr, cg, cb;
  r.rgb(cr, cg, cb);
  uint8_t hp = r.u8();
  if (!r.ok()) return;
  if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(yaw)) return;
  Col col{clampf(cr, 0.0f, 1.0f), clampf(cg, 0.0f, 1.0f), clampf(cb, 0.0f, 1.0f)};
  veh = clampi((int)veh, 0, VEH_COUNT - 1);

  const uint32_t me = localOccId();
  const bool alreadyDriver = s.inCar && s.car.id == carId && s.car.driver == me;
  const bool alreadyPassenger = s.inCar && s.car.id == carId && s.car.passenger == me;
  if (driver == me || passenger == me) {
    adoptVehicle(carId, driver, passenger, x, z, yaw, veh, col, (float)hp);
    antiIgnore(1500);
    // Only announce a seat we just took; a passenger joining or leaving must not
    // make the driver think the handoff happened again.
    if (driver == me && !alreadyDriver) flash("YOU ARE NOW DRIVING");
    else if (passenger == me && !alreadyPassenger) flash("PASSENGER SEAT");
  } else if (s.inCar && s.car.id == carId) {
    // We were removed from this car (driver left, etc).
    s.inCar = false;
    s.car.id = 0;
    s.car.driver = NO_OCCUPANT;
    s.car.passenger = NO_OCCUPANT;
    s.car.speed = 0.0f;
    s.player.x = x + 3.2f;
    s.player.z = z;
    flash("REMOVED FROM VEHICLE");
  }

  if (driver == NO_OCCUPANT && passenger == NO_OCCUPANT) {
    parkCar(carId, x, z, yaw, veh, col, (float)hp);
    Parked* pk = findParked(carId);
    if (pk) {
      pk->net = true;
      pk->driver = NO_OCCUPANT;
      pk->passenger = NO_OCCUPANT;
      pk->miss = 0;
    }
  } else {
    // The car now has occupants; it is drawn from the occupants' state, so the
    // mirrored parked copy must go or it would render twice.
    for (size_t i = 0; i < s.parked.size(); i++) {
      if (s.parked[i].id == carId) {
        s.parked.erase(s.parked.begin() + (long)i);
        break;
      }
    }
  }

  RemotePlayer* d = findRemote(driver);
  if (d) {
    d->carId = carId;
    d->seat = 0;
    d->inCar = true;
    d->passengerId = passenger;
  }
  RemotePlayer* p = findRemote(passenger);
  if (p) {
    p->carId = carId;
    p->seat = 1;
    p->inCar = true;
  }
}

void Game::handlePeerLeft(uint32_t peer) {
  if (!net.hosting()) return;
  if (s.car.id != 0 && s.car.driver == peer) {
    // The host was riding with this driver. Take the wheel locally; do not fall
    // through to the remote-record branch, which would park the car the host is
    // now driving.
    s.car.driver = localOccId();
    s.car.passenger = NO_OCCUPANT;
    broadcastOccupancy(s.car.id, localOccId(), NO_OCCUPANT, s.car.x, s.car.z, s.car.angle,
                       s.car.veh, s.car.color, s.car.hp);
    flash("YOU ARE NOW DRIVING");
    return;
  } else if (s.car.passenger == peer) {
    s.car.passenger = NO_OCCUPANT;
    broadcastOccupancy(s.car.id, s.car.driver, NO_OCCUPANT, s.car.x, s.car.z, s.car.angle,
                       s.car.veh, s.car.color, s.car.hp);
    return;
  }

  RemotePlayer* who = findRemote(peer);
  if (!who || who->carId == 0) return;
  if (who->seat == 0) {
    RemotePlayer* pass = who->passengerId != NO_OCCUPANT ? findRemote(who->passengerId) : nullptr;
    if (pass) {
      pass->carId = who->carId;
      pass->seat = 0;
      pass->inCar = true;
      pass->passengerId = NO_OCCUPANT;
      broadcastOccupancy(who->carId, pass->id, NO_OCCUPANT, who->x, who->z, who->carAngle,
                         who->carType, who->hasCarColor ? who->carColor : who->color, 100.0f);
    } else {
      Col col = who->hasCarColor ? who->carColor : who->color;
      parkCar(who->carId, who->x, who->z, who->carAngle, who->carType, col, 100.0f);
      broadcastOccupancy(who->carId, NO_OCCUPANT, NO_OCCUPANT, who->x, who->z, who->carAngle,
                         who->carType, col, 100.0f);
    }
  } else if (who->seat == 1) {
    for (RemotePlayer& d : remotes) {
      if (d.id == peer || d.carId != who->carId || d.seat != 0) continue;
      d.passengerId = NO_OCCUPANT;
      broadcastOccupancy(who->carId, d.id, NO_OCCUPANT, d.x, d.z, d.carAngle, d.carType,
                         d.hasCarColor ? d.carColor : d.color, 100.0f);
      break;
    }
  }
}


void Game::applyGuestWorldTick(float dt) {
  if (!net.guest()) return;
  float k = 1.0f - std::exp(-11.0f * dt);
  for (Traffic& c : s.cars) {
    if (!c.net) continue;
    if (c.stun > 0.0f) c.stun = std::max(0.0f, c.stun - dt);
    float dx = c.tx - c.wx, dz = c.tz - c.wz;
    float d2 = dx * dx + dz * dz;
    if (d2 > 70.0f * 70.0f) {
      c.wx = c.tx;
      c.wz = c.tz;
      c.wyaw = c.tyaw;
      c.spd = 0.0f;
    } else {
      c.wx += dx * k;
      c.wz += dz * k;
      c.wyaw = angNorm(c.wyaw + angNorm(c.tyaw - c.wyaw) * k);
      c.spd = std::min(42.0f, std::sqrt(d2) / std::max(dt, 0.0001f));
    }
  }
  for (Cop& c : s.cops) {
    if (!c.net) continue;
    c.flash += dt;
    float dx = c.tx - c.x, dz = c.tz - c.z;
    float d2 = dx * dx + dz * dz;
    if (d2 > 80.0f * 80.0f) {
      c.x = c.tx;
      c.z = c.tz;
      c.angle = c.tangle;
      c.speed = 0.0f;
    } else {
      c.speed = std::min(42.0f, std::sqrt(d2) / std::max(dt, 0.0001f));
      c.x += dx * k;
      c.z += dz * k;
      c.angle = angNorm(c.angle + angNorm(c.tangle - c.angle) * k);
    }
  }
}

void Game::guestCops(float dt) {
  (void)dt;
  if (!net.guest() || s.busted > 0.0f) return;
  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;
  s.seen = false;
  for (Cop& c : s.cops) {
    if (!c.net || c.leaving) continue;
    bool sees = copCanSee(c, px, pz, s.wanted);
    c.seen = sees;
    if (sees) s.seen = true;
    if (dist2f(c.x, c.z, px, pz) < 4.2f * 4.2f && lineOfSight(c.x, c.z, px, pz)) {
      busted();
      break;
    }
  }
}

void Game::netExitWorld() {
  world.setSeed(localMapSeed);
  netWorldReady = false;
  netSend.worldAccum = 0.0f;
  netSend.sendAccum = 0.0f;
  for (size_t i = s.cars.size(); i-- > 0;) {
    if (s.cars[i].net) s.cars.erase(s.cars.begin() + (long)i);
  }
  for (size_t i = s.cops.size(); i-- > 0;) {
    if (s.cops[i].net) s.cops.erase(s.cops.begin() + (long)i);
  }
  for (size_t i = s.parked.size(); i-- > 0;) {
    if (s.parked[i].net) s.parked.erase(s.parked.begin() + (long)i);
  }
  s.bullets.clear();
}

void Game::admitPeer(uint32_t peer) {
  netStatus = "hosting - " + std::to_string(net.clientCount()) + " joined";
  flash("PLAYER JOINED");
  ByteWriter welcome;
  welcome.u8('i');
  welcome.u32(peer);
  welcome.u32(world.seed());
  net.sendTo(peer, welcome.data().data(), welcome.size());
  sendState();
  sendWorld(peer);

  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;
  float wx = px + 5.0f, wz = pz + 5.0f;
  for (int i = 0; i < 16; i++) {
    float a = i * 0.8f, rr = 5.0f + i * 0.9f;
    float x = px + std::cos(a) * rr, z = pz + std::sin(a) * rr;
    if (!world.hitsBuilding(x, z, 0.9f)) {
      wx = x;
      wz = z;
      break;
    }
  }
  ByteWriter warp;
  warp.u8('p');
  warp.f32(wx);
  warp.f32(wz);
  net.sendTo(peer, warp.data().data(), warp.size());
}

void Game::rejectJoin(const std::string& message) {
  net.stop();
  netExitWorld();
  remotes.clear();
  connecting = false;
  selfId = 0;
  netAccepted = false;
  netHelloSent = false;
  anti.wasOnline = false;
  netStatus = message;
  lobbyRequested = true;
  flash("JOIN REJECTED");
}

void Game::netPoll() {
  std::vector<NetEvent> events = net.poll();
  for (const NetEvent& e : events) handleNetEvent(e);
}

void Game::handleNetEvent(const NetEvent& e) {
  if (e.kind == NetEvent::Ready) {
    if (net.hosting()) {
      connecting = false;
      netStatus = "room " + net.roomCode() + " ready - invite friends";
    } else if (net.guest()) {
      netStatus = "signaling ready - joining room " + net.roomCode();
    }
  } else if (e.kind == NetEvent::Failed) {
    net.stop();
    netExitWorld();
    remotes.clear();
    connecting = false;
    selfId = 0;
    anti.wasOnline = false;
    netStatus = e.message.empty() ? "P2P connection failed" : e.message;
    lobbyRequested = true;
  } else if (e.kind == NetEvent::Connected) {
    if (net.hosting()) {
      // Nothing is sent to this peer until it proves its version (see 'V').
      netPendingAge[e.peer] = 0.0f;
      netStatus = "hosting - " + std::to_string(net.clientCount()) + " joined";
    } else if (net.guest()) {
      netHelloSent = true;
      netHelloAge = 0.0f;
      netStatus = "checking game version...";
      ByteWriter hello;
      hello.u8('V');
      hello.u8(NET_PROTOCOL_VERSION);
      hello.str(GAME_VERSION);
      net.sendToHost(hello.data().data(), hello.size());
    }
  } else if (e.kind == NetEvent::Disconnected) {
    if (net.hosting()) netPendingAge.erase(e.peer);
    // Hand the car over (or park it) before the player record disappears.
    if (net.hosting()) handlePeerLeft(e.peer);
    for (size_t i = remotes.size(); i-- > 0;) {
      if (remotes[i].id == e.peer) remotes.erase(remotes.begin() + (long)i);
    }
    if (net.hosting()) {
      netStatus = "hosting - " + std::to_string(net.clientCount()) + " joined";
      ByteWriter w;
      w.u8('b');
      w.u32(e.peer);
      net.broadcast(w.data().data(), w.size());
      flash("PLAYER LEFT");
    }
  } else if (e.kind == NetEvent::HostLost) {
    netExitWorld();
    remotes.clear();
    connecting = false;
    anti.wasOnline = false;
    netStatus = "host left the game";
    lobbyRequested = true;
    flash("HOST LEFT THE GAME");
  } else if (e.kind == NetEvent::Received) {
    handleNetMessage(e.peer, e.data);
  }
}

void Game::handleNetMessage(uint32_t peer, const std::vector<uint8_t>& packet) {
  if (packet.empty()) return;
  uint8_t type = packet[0];
  ByteReader r(packet.data() + 1, packet.size() - 1);

  // Version gate. Until the handshake passes, the host accepts only a version
  // message from a peer, and a guest accepts only the host's answer.
  if (net.hosting() && type != 'V' && !net.isVerified(peer)) return;
  if (net.guest() && !netAccepted && type != 'A' && type != 'X') return;

  if (type == 'V') {
    if (!net.hosting() || net.isVerified(peer)) return;
    uint8_t protocol = r.u8();
    std::string version = r.str();
    if (!r.ok()) return;
    netPendingAge.erase(peer);
    if (!netProtocolAccepted(protocol)) {
      ByteWriter no;
      no.u8('X');
      no.str("This room runs v" + std::string(GAME_VERSION) + ". You have v" +
             version.substr(0, 20) + ". Update to join.");
      net.sendTo(peer, no.data().data(), no.size());
      flash("PLAYER REJECTED: WRONG VERSION");
      net.disconnect(peer);
      return;
    }
    net.setVerified(peer);
    ByteWriter yes;
    yes.u8('A');
    yes.u8(NET_PROTOCOL_VERSION);
    yes.str(GAME_VERSION);
    net.sendTo(peer, yes.data().data(), yes.size());
    admitPeer(peer);
    return;
  }

  if (type == 'A') {
    if (!net.guest() || netAccepted) return;
    uint8_t protocol = r.u8();
    if (!r.ok() || !netProtocolAccepted(protocol)) {
      rejectJoin("Host runs a different game version. Both players need v" +
                 std::string(GAME_VERSION) + ".");
      return;
    }
    netAccepted = true;
    netHelloSent = false;
    connecting = false;
    closeLobbyRequested = true;
    netStatus = "connected";
    sendState();
    flash("JOINED ROOM");
    return;
  }

  if (type == 'X') {
    if (!net.guest()) return;
    std::string reason = r.str();
    rejectJoin(r.ok() && !reason.empty() ? reason : std::string("The host refused the connection."));
    return;
  }

  if (type == 's') {
    uint32_t wireFrom = r.u32();
    std::string nm = r.str();
    float cr, cg, cb;
    r.rgb(cr, cg, cb);
    float x = r.f32(), z = r.f32(), a = r.f32();
    uint8_t inCar = r.u8();
    float carAngle = r.f32();
    uint8_t carType = r.u8();
    float ccr, ccg, ccb;
    r.rgb(ccr, ccg, ccb);
    uint8_t hp = r.u8(), wanted = r.u8(), bustedFlag = r.u8();
    uint32_t carId = r.u32();
    uint8_t seat = r.u8();
    uint32_t passengerId = r.u32();
    if (!r.ok()) return;

    uint32_t from = net.hosting() ? peer : wireFrom;
    if (net.guest() && selfId != 0 && from == selfId) return;
    if (net.hosting() && from == 0) return;

    RemotePlayer* rp = findRemote(from);
    if (!rp) {
      RemotePlayer np;
      np.id = from;
      np.x = np.tx = x;
      np.z = np.tz = z;
      np.angle = np.tAngle = a;
      np.carAngle = np.tCarAngle = carAngle;
      remotes.push_back(np);
      rp = &remotes.back();
    }
    rp->name = sanitizeName(nm, "PLAYER");
    rp->color = {clampf(cr, 0.0f, 1.0f), clampf(cg, 0.0f, 1.0f), clampf(cb, 0.0f, 1.0f)};
    rp->tx = x;
    rp->tz = z;
    rp->tAngle = a;
    rp->tCarAngle = carAngle;
    bool wasDrivingSameCar = (rp->seat == 0 && rp->carId == carId);
    rp->inCar = inCar != 0 && seat != 255;
    rp->carId = carId;
    rp->seat = inCar != 0 ? seat : 255;
    if (rp->seat == 0) {
      // Guests trust the driver's replicated passenger id; the host keeps its
      // own authoritative copy and ignores this field.
      if (net.guest()) rp->passengerId = passengerId;
      else if (!wasDrivingSameCar) rp->passengerId = NO_OCCUPANT;
    } else if (net.guest()) {
      rp->passengerId = NO_OCCUPANT;
    }
    rp->carType = clampi((int)carType, 0, VEH_COUNT - 1);
    rp->carColor = {clampf(ccr, 0.0f, 1.0f), clampf(ccg, 0.0f, 1.0f), clampf(ccb, 0.0f, 1.0f)};
    rp->hasCarColor = true;
    rp->hp = (float)hp;
    rp->wanted = clampi((int)wanted, 0, 5);
    rp->busted = bustedFlag != 0;
    rp->idle = 0.0f;

    if (net.hosting()) relayState(peer, packet);
    return;
  }

  if (type == 'f') {
    uint32_t wireFrom = r.u32();
    float x = r.f32(), z = r.f32(), dx = r.f32(), dz = r.f32();
    if (!r.ok()) return;
    if (net.guest() && selfId != 0 && wireFrom == selfId) return;
    netSelfApplyShot(x, z, dx, dz);
    if (net.hosting()) {
      std::vector<uint8_t> copy = packet;
      if (copy.size() >= 5) writeU32At(copy, 1, peer);
      net.broadcastExcept(peer, copy.data(), copy.size());
    }
    return;
  }

  if (type == 'w') {
    if (net.guest()) applyWorld(r);
    return;
  }

  if (type == 'c') {
    if (!net.hosting()) return;
    (void)r.u32();
    uint8_t w = r.u8();
    if (!r.ok()) return;
    RemotePlayer* rp = findRemote(peer);
    if (!rp) return;
    rp->wanted = clampi((int)w, 0, 5);
    if (rp->wanted > 0) {
      s.copFocus = peer;
      s.copCooldown = 0.0f;
      for (Cop& c : s.cops) c.leaving = false;
    }
    return;
  }

  if (type == 'k') {
    if (!net.hosting()) return;
    (void)r.u32();
    uint32_t id = r.u32();
    if (!r.ok()) return;
    for (size_t i = 0; i < s.cops.size(); i++) {
      if (s.cops[i].id == id) {
        s.cops.erase(s.cops.begin() + (long)i);
        break;
      }
    }
    return;
  }

  if (type == 'j') {
    if (!net.hosting()) return;
    (void)r.u32();
    uint32_t id = r.u32();
    if (!r.ok()) return;
    RemotePlayer* rp = findRemote(peer);
    for (size_t i = 0; i < s.cars.size(); i++) {
      if (s.cars[i].id != id) continue;
      float x, z, yaw;
      trafficPos(s.cars[i], x, z, yaw);
      if (rp && dist2f(x, z, rp->x, rp->z) > 12.0f * 12.0f) break;
      // Keep the traffic car as an unoccupied parked entry so the guest's
      // follow-up 'e' can adopt the same id, colour, type and damage.
      Traffic& tc = s.cars[i];
      parkCar(tc.id, x, z, yaw, tc.veh, tc.color, tc.hp);
      s.cars.erase(s.cars.begin() + (long)i);
      break;
    }
    return;
  }

  if (type == 'd') {
    if (!net.hosting()) return;
    (void)r.u32();
    uint32_t id = r.u32();
    uint8_t dmg = r.u8();
    if (!r.ok()) return;
    for (size_t i = 0; i < s.cars.size(); i++) {
      if (s.cars[i].id == id) {
        damageTrafficCar(i, (float)clampi((int)dmg, 1, 60), false);
        break;
      }
    }
    return;
  }

  if (type == 'e') {
    handleEnterRequest(peer, r);
    return;
  }

  if (type == 'x') {
    handleExitRequest(peer, r);
    return;
  }

  if (type == 'o') {
    handleOccupancy(r);
    return;
  }

  if (type == 'h') {
    uint32_t wireFrom = r.u32();
    std::string nm = r.str();
    std::string text = r.str();
    if (!r.ok()) return;
    uint32_t from = net.hosting() ? peer : wireFrom;
    std::string cleanName = sanitizeName(nm, "PLAYER");
    std::string cleanText = sanitizeChat(text);
    if (cleanText.empty()) return;
    chatAdd(cleanName, cleanText, {0.92f, 0.92f, 0.92f});
    if (net.hosting()) {
      ByteWriter out;
      out.u8('h');
      out.u32(peer);
      out.str(cleanName);
      out.str(cleanText);
      net.broadcastExcept(peer, out.data().data(), out.size());
    }
    (void)from;
    return;
  }

  if (type == 'b') {
    if (!net.hosting()) return;
    uint32_t id = r.u32();
    if (!r.ok()) return;
    for (size_t i = remotes.size(); i-- > 0;) {
      if (remotes[i].id == id) remotes.erase(remotes.begin() + (long)i);
    }
    ByteWriter out;
    out.u8('b');
    out.u32(id);
    net.broadcastExcept(peer, out.data().data(), out.size());
    return;
  }

  if (type == 'p') {
    if (!net.guest()) return;
    float x = r.f32(), z = r.f32();
    if (!r.ok() || !std::isfinite(x) || !std::isfinite(z)) return;
    if (s.inCar) {
      s.car.x = x;
      s.car.z = z;
    }
    s.player.x = x;
    s.player.z = z;
    s.player.walk = 0.0f;
    s.busted = 0.0f;
    world.forceChunksNow(x, z);
    antiIgnore(1500);
    flash("SPAWNED NEAR HOST");
    return;
  }

  if (type == 'i') {
    if (net.guest()) {
      uint32_t id = r.u32();
      if (r.ok()) selfId = id;
      uint32_t mapSeed = r.u32();
      if (r.ok()) world.setSeed(mapSeed);
    }
    return;
  }
}

RemotePlayer* Game::findRemote(uint32_t id) {
  for (RemotePlayer& r : remotes) {
    if (r.id == id) return &r;
  }
  return nullptr;
}

const RemotePlayer* Game::findRemote(uint32_t id) const {
  for (const RemotePlayer& r : remotes) {
    if (r.id == id) return &r;
  }
  return nullptr;
}

Traffic* Game::findNetCar(uint32_t id) {
  for (Traffic& c : s.cars) {
    if (c.net && c.id == id) return &c;
  }
  return nullptr;
}

Cop* Game::findNetCop(uint32_t id) {
  for (Cop& c : s.cops) {
    if (c.net && c.id == id) return &c;
  }
  return nullptr;
}

void Game::rebuildGuestWorld() {}

void Game::netWallBetween(float ax, float az, float bx, float bz, bool& out) const {
  out = false;
  float d = std::sqrt(dist2f(ax, az, bx, bz));
  int steps = std::max(1, (int)std::ceil(d / 3.0f));
  for (int sIdx = 1; sIdx < steps; sIdx++) {
    float t = (float)sIdx / (float)steps;
    if (world.hitsBuilding(ax + (bx - ax) * t, az + (bz - az) * t, 0.1f)) {
      out = true;
      return;
    }
  }
}

void Game::netSelfApplyShot(float x, float z, float dx, float dz) {
  if (s.busted > 0.0f) return;
  if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(dx) || !std::isfinite(dz)) return;
  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;
  float ex = x + dx * 170.0f, ez = z + dz * 170.0f;
  float radius = s.inCar ? 1.9f : 1.15f;
  if (segDist2(x, z, ex, ez, px, pz) > radius * radius) return;
  bool wall = false;
  netWallBetween(x, z, px, pz, wall);
  if (wall) return;
  int dmg = 15 + randi(0, 6);
  s.player.hp -= (float)dmg;
  addParts(px, 1.15f, pz, 1.0f, 0.28f, 0.18f, 9, 11.0f, 0.5f);
  flash("HIT  -" + std::to_string(dmg));
  if (s.player.hp <= 0.0f) {
    s.player.hp = 0.0f;
    wasted();
  }
}

bool Game::startHost() {
  if (!antiCanPlayOnline()) return false;
  if (net.online()) leaveNet();
  if (!net.host()) {
    netStatus = net.lastError.empty() ? "could not host" : net.lastError;
    return false;
  }
  playerColor = NET_COLORS[randi(0, NET_COLOR_COUNT - 1)];
  anti.wasOnline = true;
  anti.moneyLog.clear();
  antiIgnore(1500);
  connecting = true;
  netSend.sendAccum = 0.0f;
  netSend.worldAccum = 0.0f;
  netWorldReady = false;
  netStatus = "connecting to P2P signaling";
  flash("OPENING P2P ROOM");
  return true;
}

bool Game::joinRoom(const std::string& roomCode) {
  if (!antiCanPlayOnline()) return false;
  if (net.online()) leaveNet();
  playerColor = NET_COLORS[randi(0, NET_COLOR_COUNT - 1)];
  anti.wasOnline = true;
  anti.moneyLog.clear();
  antiIgnore(1500);
  connecting = true;
  std::string code = normalizeRoomCode(roomCode);
  netStatus = "connecting to room " + code;
  s.cops.clear();
  s.bullets.clear();
  netWorldReady = false;
  netSend.sendAccum = 0.0f;
  netSend.worldAccum = 0.0f;
  if (!net.join(code)) {
    connecting = false;
    netStatus = net.lastError.empty() ? "connection failed" : net.lastError;
    anti.wasOnline = false;
    return false;
  }
  return true;
}

void Game::leaveNet() {
  bool wasGuest = net.guest();
  if (net.online()) {
    ByteWriter w;
    w.u8('b');
    w.u32(0);
    if (net.hosting()) net.broadcast(w.data().data(), w.size());
    else net.sendToHost(w.data().data(), w.size());
  }
  net.stop();
  netExitWorld();
  remotes.clear();
  connecting = false;
  selfId = 0;
  anti.wasOnline = false;
  netStatus = "single-player";
  if (wasGuest) {
    s.cops.clear();
    while (s.cars.size() < 26) {
      Traffic c;
      makeTrafficCar(c, s.player.x, s.player.z);
      s.cars.push_back(c);
    }
  }
  flash("OFFLINE - SINGLE PLAYER");
}

void Game::antiSync() {
  anti.lastX = s.inCar ? s.car.x : s.player.x;
  anti.lastZ = s.inCar ? s.car.z : s.player.z;
  anti.lastScore = (long long)std::llround(s.score);
  anti.lastWanted = s.wanted;
}

void Game::antiIgnore(uint64_t ms) {
  anti.ignoreUntil = unixMillis() + ms;
  antiSync();
}

bool Game::antiCanPlayOnline() {
  uint64_t rem = blockedRemainingMs();
  if (rem > 0) {
    netStatus = "ONLINE BLOCKED - " + blockText();
    lobbyRequested = true;
    return false;
  }
  return true;
}

bool Game::antiBan(const std::string& reason) {
  uint64_t now = unixMillis();
  saveBlockedUntil(now + ANTI_BLOCK_MS);
  anti.detected = true;
  anti.reason = reason;

  if (s.player.hp > 100.0f || s.player.hp < 0.0f || !std::isfinite(s.player.hp)) s.player.hp = 100.0f;
  s.score = clampd((double)anti.lastScore, 0.0, 1e9);
  s.wanted = clampi(anti.lastWanted, 0, 5);
  s.heat = s.wanted > 0 ? 9.0f + s.wanted * 2.4f : 0.0f;
  stats.money = s.score;
  saveStats(stats, s.score);

  if (net.online()) leaveNet();
  lobbyRequested = true;
  antiJustBanned = true;
  netStatus = "CHEAT DETECTED - ONLINE BLOCKED " + blockText();
  flash(netStatus);
  return false;
}

void Game::antiTick(float dt) {
  (void)dt;
  if (!net.online()) {
    anti.wasOnline = false;
    return;
  }
  if (!anti.wasOnline) {
    anti.wasOnline = true;
    anti.moneyLog.clear();
    antiIgnore(1500);
    return;
  }
  if (!std::isfinite(s.score) || !std::isfinite(s.player.hp)) {
    antiBan("invalid state");
    return;
  }
  if (s.player.hp > 100.5f || s.player.hp < -0.01f) {
    antiBan("invalid health");
    return;
  }

  uint64_t now = unixMillis();
  long long score = (long long)std::llround(s.score);
  long long gain = score - anti.lastScore;
  if (gain > 2000) {
    antiBan("cheated money");
    return;
  }
  if (gain > 0) {
    anti.moneyLog.push_back({now, (double)gain});
    while (!anti.moneyLog.empty() && now - anti.moneyLog.front().first > 5u * 60u * 1000u) {
      anti.moneyLog.pop_front();
    }
    double total = 0.0;
    for (const auto& m : anti.moneyLog) total += m.second;
    if (total > 100000.0) {
      antiBan("cheated money rate");
      return;
    }
  }
  anti.lastScore = score;

  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;
  if (!std::isfinite(px) || !std::isfinite(pz)) {
    antiBan("invalid position");
    return;
  }

  float speedCap = s.inCar ? defFor(s.car.veh).max : 48.0f;
  speedCap = std::max(48.0f, speedCap * 1.05f + 4.0f);
  if (s.inCar && (!std::isfinite(s.car.speed) || std::abs(s.car.speed) > speedCap)) {
    antiBan("impossible speed");
    return;
  }

  if (now >= anti.ignoreUntil && s.busted <= 0.0f) {
    float jump = std::sqrt(dist2f(px, pz, anti.lastX, anti.lastZ));
    if (jump > 12.0f) {
      antiBan("teleport detected");
      return;
    }
  }

  if (s.wanted > anti.lastWanted + 2) {
    antiBan("impossible wanted level");
    return;
  }
  if (anti.lastWanted >= 2 && s.wanted == 0 && s.busted <= 0.0f) {
    antiBan("police cleared");
    return;
  }

  anti.lastX = px;
  anti.lastZ = pz;
  anti.lastWanted = s.wanted;
}

bool Game::blockRemainingMs(uint64_t& out) const {
  out = blockedRemainingMs();
  return out > 0;
}

std::string Game::blockText() const {
  uint64_t rem = blockedRemainingMs();
  uint64_t total = (rem + 999u) / 1000u;
  uint64_t m = total / 60u;
  uint64_t sec = total % 60u;
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%llu:%02llu", (unsigned long long)m, (unsigned long long)sec);
  return std::string(buf);
}

std::string Game::onlineStatus() const {
  if (!net.online() && blockedRemainingMs() > 0) return "ONLINE BLOCKED - " + blockText();
  return netStatus;
}

void Game::chatAdd(const std::string& name, const std::string& text, Col color) {
  std::string cleanText = sanitizeChat(text);
  if (cleanText.empty()) return;
  ChatLine line;
  line.name = sanitizeName(name, "PLAYER");
  line.text = cleanText;
  line.color = color;
  line.t = s.t;
  s.chat.push_back(line);
  while (s.chat.size() > 7) s.chat.pop_front();
}

void Game::chatSend(const std::string& text) {
  std::string clean = sanitizeChat(text);
  if (clean.empty()) return;
  chatAdd(playerName, clean, playerColor);
  if (!net.online()) return;
  ByteWriter w;
  w.u8('h');
  w.u32(0);
  w.str(playerName);
  w.str(clean);
  if (net.hosting()) net.broadcast(w.data().data(), w.size());
  else net.sendToHost(w.data().data(), w.size());
}

const char* speedUnitLabel(const Settings& settings) {
  return settings.units == "mph" ? "MPH" : "KM/H";
}

std::string speedTextFor(const Settings& settings, float units) {
  int v = settings.units == "mph" ? (int)std::round(units * 2.23694f) : (int)std::round(units * 3.6f);
  return std::to_string(v) + " " + speedUnitLabel(settings);
}

void Game::buildCarBoxes(std::vector<VisBox>& out, float x, float z, float yaw, Col col,
                         bool isCop, float t, float hp, float steer, int veh,
                         float bodyPitch, float bodyRoll, float spin) const {
  const VehicleDef& def = defFor(veh);
  float fx = std::sin(yaw), fz = std::cos(yaw);
  float rx = std::cos(yaw), rz = -std::sin(yaw);

  // The car is built with its base on the ground at (x, z). The body parts tilt
  // around a pivot near the middle of the car; the wheels stay on the ground.
  const float gy = World::groundHeight(x, z);
  const float pivotY = gy + 0.65f;
  auto add = [&](float bx, float by, float bz, float w, float h, float d, Col c, float byaw) {
    VisBox b;
    float cyw = by + h * 0.5f + gy;
    float lx, ly, lz, tx, ty, tz, wx, wy, wz;
    rotateBoxVector(bx - x, cyw - pivotY, bz - z, -yaw, 0.0f, 0.0f, lx, ly, lz);
    rotateBoxVector(lx, ly, lz, 0.0f, bodyPitch, bodyRoll, tx, ty, tz);
    rotateBoxVector(tx, ty, tz, yaw, 0.0f, 0.0f, wx, wy, wz);
    b.center = {x + wx, pivotY + wy, z + wz};
    b.dims = {w, h, d};
    b.yaw = byaw;
    b.pitch = bodyPitch;
    b.roll = bodyRoll;
    b.color = c;
    out.push_back(b);
  };
  auto addWheel = [&](float bx, float by, float bz, float w, float h, float d, Col c, float byaw) {
    VisBox b;
    b.center = {bx, by + h * 0.5f + World::groundHeight(bx, bz), bz};
    b.dims = {w, h, d};
    b.yaw = byaw;
    b.style = WHEEL_STYLE;
    b.color = c;
    out.push_back(b);
  };
  auto shadow = [&](float w, float d) {
    VisBox b;
    b.center = {x, shadowCenterY(x, z) + gy, z};
    b.dims = {w, SHADOW_HALF * 2.0f, d};
    b.yaw = yaw;
    b.color = {0.05f, 0.05f, 0.06f};
    out.push_back(b);
  };

  if (def.bike) {
    shadow(1.35f, 3.3f);
    Col wheel{0.045f, 0.045f, 0.055f};
    addWheel(x + fx * 1.45f, 0.05f, z + fz * 1.45f, 0.20f, 0.62f, 0.62f, wheel, yaw + steer * 0.5f);
    addWheel(x - fx * 1.45f, 0.05f, z - fz * 1.45f, 0.20f, 0.62f, 0.62f, wheel, yaw);
    {
      // Spokes turn with the wheels so the spin shows, as on the car wheels.
      float brx = std::cos(yaw), brz = -std::sin(yaw);
      for (float along : {1.45f, -1.45f}) {
        VisBox sp;
        float px3 = x + fx * along, pz3 = z + fz * along;
        sp.center = {px3 + brx * 0.12f, World::groundHeight(px3, pz3) + 0.36f, pz3 + brz * 0.12f};
        sp.dims = {0.03f, 0.50f, 0.07f};
        sp.yaw = yaw;
        sp.pitch = spin;
        sp.color = {0.06f, 0.06f, 0.07f};
        out.push_back(sp);
      }
    }
    add(x, 0.40f, z, 0.20f, 0.26f, 2.05f, {0.05f, 0.05f, 0.06f}, yaw);
    add(x, 0.52f, z, 0.42f, 0.34f, 0.60f, {0.08f, 0.08f, 0.09f}, yaw);
    add(x + fx * 0.30f, 0.74f, z + fz * 0.30f, 0.52f, 0.38f, 0.95f, col, yaw);
    add(x - fx * 0.60f, 0.70f, z - fz * 0.60f, 0.40f, 0.16f, 0.90f, {0.03f, 0.03f, 0.04f}, yaw);
    add(x - fx * 1.28f, 0.70f, z - fz * 1.28f, 0.36f, 0.24f, 0.55f, col, yaw);
    add(x + fx * 1.30f, 0.48f, z + fz * 1.30f, 0.10f, 0.56f, 0.10f, {0.07f, 0.07f, 0.08f}, yaw);
    add(x + fx * 1.15f, 0.98f, z + fz * 1.15f, 0.92f, 0.07f, 0.10f, {0.05f, 0.05f, 0.06f}, yaw);
    add(x + fx * 1.52f, 0.82f, z + fz * 1.52f, 0.22f, 0.18f, 0.10f, {1.0f, 0.95f, 0.68f}, yaw);
    add(x - fx * 1.57f, 0.76f, z - fz * 1.57f, 0.18f, 0.12f, 0.06f, {0.9f, 0.08f, 0.06f}, yaw);
    add(x - fx * 0.95f - rx * 0.20f, 0.55f, z - fz * 0.95f - rz * 0.20f, 0.12f, 0.12f, 0.60f,
        {0.55f, 0.55f, 0.58f}, yaw);

    add(x - fx * 0.10f, 1.06f, z - fz * 0.10f, 0.48f, 0.55f, 0.40f, {0.07f, 0.07f, 0.09f}, yaw);
    add(x - fx * 0.05f, 1.62f, z - fz * 0.05f, 0.36f, 0.36f, 0.36f, {0.02f, 0.02f, 0.03f}, yaw);
    add(x + rx * 0.30f + fx * 0.10f, 0.45f, z + rz * 0.30f + fz * 0.10f, 0.16f, 0.50f, 0.30f,
        {0.05f, 0.05f, 0.06f}, yaw);
    add(x - rx * 0.30f + fx * 0.10f, 0.45f, z - rz * 0.30f + fz * 0.10f, 0.16f, 0.50f, 0.30f,
        {0.05f, 0.05f, 0.06f}, yaw);
    add(x + rx * 0.32f + fx * 0.55f, 1.18f, z + rz * 0.32f + fz * 0.55f, 0.12f, 0.28f, 0.55f,
        {0.07f, 0.07f, 0.09f}, yaw);
    add(x - rx * 0.32f + fx * 0.55f, 1.18f, z - rz * 0.32f + fz * 0.55f, 0.12f, 0.28f, 0.55f,
        {0.07f, 0.07f, 0.09f}, yaw);

    if (hp < 40.0f) {
      float puff = 0.42f + std::sin(s.t * 7.0f + x) * 0.10f;
      add(x + std::sin(s.t * 2.3f + z) * 0.22f, 1.45f + std::fmod(s.t * 0.6f, 1.0f),
          z + std::cos(s.t * 2.1f + x) * 0.22f, puff, puff, puff, {0.25f, 0.25f, 0.26f}, 0.0f);
      if (hp < 15.0f) {
        add(x, 0.8f, z, 0.55f, 0.45f, 0.55f,
            {0.95f, 0.38f + std::sin(s.t * 20.0f) * 0.12f, 0.08f}, 0.0f);
      }
    }
    return;
  }

  float w = def.w, h = def.h, len = def.len;
  float cw = def.cabW, ch = def.cabH, cl = def.cabLen;
  float bodyB = 0.32f, bodyTop = bodyB + h;
  float wf = len * 0.32f, wr = -len * 0.32f, ws = w * 0.47f;

  shadow(w + 1.1f, len + 1.2f);

  Col wheel{0.055f, 0.055f, 0.065f};
  addWheel(x + fx * wf + rx * ws, 0.02f, z + fz * wf + rz * ws, 0.36f, 0.56f, 0.56f, wheel, yaw + steer * 0.5f);
  addWheel(x + fx * wf - rx * ws, 0.02f, z + fz * wf - rz * ws, 0.36f, 0.56f, 0.56f, wheel, yaw + steer * 0.5f);
  addWheel(x + fx * wr + rx * ws, 0.02f, z + fz * wr + rz * ws, 0.36f, 0.56f, 0.56f, wheel, yaw);
  addWheel(x + fx * wr - rx * ws, 0.02f, z + fz * wr - rz * ws, 0.36f, 0.56f, 0.56f, wheel, yaw);

  add(x, bodyB, z, w, h, len, col, yaw);
  add(x, bodyTop, z, cw, ch, cl, {0.09f, 0.11f, 0.14f}, yaw);
  // Painted roof panel over the glass cabin. It sits 3 cm above the cabin top.
  add(x, bodyTop + ch - 0.02f, z, cw * 0.90f, 0.05f, cl * 0.92f, col, yaw);

  float hx = x + fx * (len * 0.5f + 0.03f), hz = z + fz * (len * 0.5f + 0.03f);
  add(hx + rx * 0.62f, 0.78f, hz + rz * 0.62f, 0.4f, 0.24f, 0.12f, {1.0f, 0.95f, 0.68f}, yaw);
  add(hx - rx * 0.62f, 0.78f, hz - rz * 0.62f, 0.4f, 0.24f, 0.12f, {1.0f, 0.95f, 0.68f}, yaw);

  float tx = x - fx * (len * 0.5f + 0.03f), tz = z - fz * (len * 0.5f + 0.03f);
  add(tx + rx * 0.66f, 0.78f, tz + rz * 0.66f, 0.34f, 0.22f, 0.1f, {0.85f, 0.08f, 0.08f}, yaw);
  add(tx - rx * 0.66f, 0.78f, tz - rz * 0.66f, 0.34f, 0.22f, 0.1f, {0.85f, 0.08f, 0.08f}, yaw);

  const Col trim{0.06f, 0.06f, 0.07f};
  // Dark lower bumper across the front.
  add(hx, bodyB - 0.02f, hz, w * 0.94f, 0.22f, 0.08f, trim, yaw);
  // Side mirrors on the front of the cabin, held 1 cm off the cabin side.
  for (int side = -1; side <= 1; side += 2) {
    float mx = cw * 0.5f + 0.09f;
    float mf = cl * 0.30f;
    add(x + fx * mf + rx * mx * side, bodyTop + ch * 0.55f, z + fz * mf + rz * mx * side,
        0.14f, 0.10f, 0.12f, trim, yaw);
  }
  // Hubcaps on the outer face of each wheel, 2 cm out from the tyre.
  const Col hub{0.78f, 0.78f, 0.82f};
  float wheelY = 0.02f + 0.28f - 0.15f;
  for (int side = -1; side <= 1; side += 2) {
    float hxo = (ws + 0.19f) * side;
    addWheel(x + fx * wf + rx * hxo, wheelY, z + fz * wf + rz * hxo, 0.02f, 0.30f, 0.30f, hub, yaw);
    addWheel(x + fx * wr + rx * hxo, wheelY, z + fz * wr + rz * hxo, 0.02f, 0.30f, 0.30f, hub, yaw);
    // A dark spoke on each outer face turns with the wheel, so the spin is visible.
    for (int side2 = -1; side2 <= 1; side2 += 2) {
      float so = (ws + 0.22f) * side2;
      for (float along : {wf, wr}) {
        VisBox sp;
        float px2 = x + fx * along, pz2 = z + fz * along;
        sp.center = {px2 + rx * so, World::groundHeight(px2, pz2) + 0.30f, pz2 + rz * so};
        sp.dims = {0.04f, 0.46f, 0.07f};
        sp.yaw = yaw;
        sp.pitch = spin;
        sp.color = trim;
        out.push_back(sp);
      }
    }
  }

  if (hp < 40.0f) {
    float flick = 0.18f + (hp < 15.0f ? 0.22f : 0.08f);
    float puff = 0.55f + std::sin(s.t * 7.0f + x) * 0.12f;
    add(x + std::sin(s.t * 2.3f + z) * 0.25f, 1.55f + std::fmod(s.t * 0.6f, 1.2f),
        z + std::cos(s.t * 2.1f + x) * 0.25f, puff, puff, puff, {0.25f, 0.25f, 0.26f}, 0.0f);
    if (hp < 15.0f) {
      add(x, 0.9f, z, 0.7f, 0.55f, 0.7f,
          {0.95f, 0.38f + std::sin(s.t * 20.0f) * 0.12f, 0.08f}, 0.0f);
    }
    add(x + std::sin(s.t * 5.0f) * 0.3f, 1.3f, z + std::cos(s.t * 4.0f) * 0.3f,
        0.38f + flick, 0.38f + flick, 0.38f + flick, {1.0f, 0.45f, 0.12f}, 0.0f);
  }

  if (isCop) {
    bool on = std::sin(t * 16.0f) > 0.0f;
    add(x, bodyTop + ch + 0.02f, z, 1.35f, 0.2f, 0.62f,
        {on ? 1.0f : 0.10f, 0.12f, on ? 0.10f : 1.0f}, yaw);
    add(x, 0.5f, z, w + 0.04f, 0.42f, len * 0.62f, {0.12f, 0.16f, 0.24f}, yaw);
  }
}

void Game::buildBoxes(std::vector<VisBox>& out) const {
  auto pedBoxes = [&](float x, float z, float yaw, Col shirt, Col skin, float walk) {
    float bob = std::sin(walk) * 0.07f;
    const float gy = World::groundHeight(x, z);
    VisBox sh;
    sh.center = {x, shadowCenterY(x, z) + gy, z};
    sh.dims = {1.0f, SHADOW_HALF * 2.0f, 1.0f};
    sh.yaw = yaw;
    sh.color = {0.05f, 0.05f, 0.06f};
    out.push_back(sh);
    VisBox b;
    b.center = {x, 0.12f + bob + 1.12f * 0.5f + gy, z};
    b.dims = {0.62f, 1.12f, 0.46f};
    b.yaw = yaw;
    b.color = shirt;
    out.push_back(b);
    VisBox hd;
    hd.center = {x, 1.24f + bob + 0.22f + gy, z};
    hd.dims = {0.44f, 0.44f, 0.44f};
    hd.yaw = yaw;
    hd.color = skin;
    out.push_back(hd);
  };

  // A stick figure: thin limbs that swing with the walk, lifted by any hop.
  auto stickBoxes = [&](float x, float z, float yaw, Col shirt, Col skin, float walk, float lift) {
    float fx = std::sin(yaw), fz = std::cos(yaw);
    float rx = std::cos(yaw), rz = -std::sin(yaw);
    const float gy = World::groundHeight(x, z);
    float swing = std::sin(walk) * 0.18f;
    Col trousers{0.14f, 0.14f, 0.20f};
    // ox = sideways from the body, oz = forward, oy = height of the bottom face.
    auto piece = [&](float ox, float oy, float oz, float w, float h, float d, Col c) {
      VisBox b;
      b.center = {x + rx * ox + fx * oz, lift + gy + oy + h * 0.5f, z + rz * ox + fz * oz};
      b.dims = {w, h, d};
      b.yaw = yaw;
      b.color = c;
      out.push_back(b);
    };
    VisBox sh;
    sh.center = {x, shadowCenterY(x, z) + gy, z};
    sh.dims = {0.8f, SHADOW_HALF * 2.0f, 0.8f};
    sh.yaw = yaw;
    sh.color = {0.05f, 0.05f, 0.06f};
    out.push_back(sh);
    piece(-0.12f, 0.10f, swing, 0.10f, 0.80f, 0.10f, trousers);
    piece(0.12f, 0.10f, -swing, 0.10f, 0.80f, 0.10f, trousers);
    piece(0.0f, 0.90f, 0.0f, 0.12f, 0.60f, 0.12f, shirt);
    piece(-0.22f, 1.00f, -swing * 0.6f, 0.09f, 0.55f, 0.09f, shirt);
    piece(0.22f, 1.00f, swing * 0.6f, 0.09f, 0.55f, 0.09f, shirt);
    piece(0.0f, 1.52f, 0.0f, 0.32f, 0.32f, 0.32f, skin);
  };

  for (const Parked& p : s.parked) buildCarBoxes(out, p.x, p.z, p.yaw, p.color, false, 0.0f, 0.0f, 0.0f, p.veh);
  for (const Traffic& c : s.cars) {
    float x, z, yaw;
    trafficPos(c, x, z, yaw);
    buildCarBoxes(out, x, z, yaw, c.color, false, 0.0f, c.hp, 0.0f, c.veh);
  }
  for (const Cop& c : s.cops) {
    buildCarBoxes(out, c.x, c.z, c.angle, {0.92f, 0.92f, 0.94f}, true, c.flash, 0.0f, 0.0f, c.veh);
  }
  for (const Ped& p : s.peds) {
    if (!p.dead) pedBoxes(p.x, p.z, p.dir, p.shirt, p.skin, p.walk);
  }
  for (const Ragdoll& rg : s.ragdolls) {
    for (const RagdollPart& q : rg.parts) {
      VisBox b;
      b.center = {q.x, q.y, q.z};
      b.dims = {q.w, q.h, q.d};
      b.yaw = q.yaw;
      b.color = q.col;
      out.push_back(b);
    }
  }
  for (const RemotePlayer& rc : remotes) {
    if (rc.busted) continue;
    if (rc.inCar && rc.seat == 0) {
      buildCarBoxes(out, rc.x, rc.z, rc.carAngle, rc.hasCarColor ? rc.carColor : rc.color,
                    false, 0.0f, 0.0f, 0.0f, rc.carType);
    } else if (!rc.inCar) {
      stickBoxes(rc.x, rc.z, rc.angle, rc.color, {0.85f, 0.66f, 0.5f}, 0.0f, 0.0f);
    }
    // A passenger is inside the driver's car, so there is no separate body.
  }

  if (cam.firstPerson) {
    // First person: you do not see your own car or body.
  } else if (s.inCar) {
    // Only the driver draws the car; the passenger sees the driver's copy.
    if (inCarAsDriver()) {
      buildCarBoxes(out, s.car.x, s.car.z, s.car.angle, s.car.color, false, 0.0f, s.car.hp,
                    s.car.steer, s.car.veh, s.car.bodyPitch, s.car.bodyRoll, s.car.wheelSpin);
    }
  } else {
    stickBoxes(s.player.x, s.player.z, s.player.angle, {0.96f, 0.96f, 0.96f},
               {0.85f, 0.66f, 0.5f}, s.player.walk, s.player.jumpY);
  }

  for (const Bullet& b : s.bullets) {
    VisBox vb;
    vb.center = {b.x, 1.1f, b.z};
    vb.dims = {0.12f, 0.12f, 0.5f};
    vb.yaw = std::atan2(b.vx, b.vz);
    vb.color = {1.0f, 0.9f, 0.4f};
    out.push_back(vb);
  }
  for (const Particle& q : s.parts) {
    float k = clampf(q.life / q.max, 0.0f, 1.0f);
    VisBox vb;
    vb.center = {q.x, q.y, q.z};
    vb.dims = {q.size, q.size, q.size};
    vb.color = {q.col.r * k + 0.1f, q.col.g * k + 0.1f, q.col.b * k + 0.1f};
    out.push_back(vb);
  }

  float px = s.inCar ? s.car.x : s.player.x;
  float pz = s.inCar ? s.car.z : s.player.z;
  for (const Stain& st : s.stains) {
    if (dist2f(st.x, st.z, px, pz) > 320.0f * 320.0f) continue;
    VisBox vb;
    vb.center = {st.x, 0.215f, st.z};
    vb.dims = {st.r, 0.01f, st.r * 0.85f};
    vb.yaw = st.a;
    vb.color = {0.30f, 0.02f, 0.02f};
    out.push_back(vb);
  }
}

}  // namespace g6
