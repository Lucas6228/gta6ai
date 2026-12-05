#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "game/math.h"
#include "game/net.h"
#include "game/stats.h"
#include "game/world.h"

namespace g6 {

constexpr float FOV = 55.0f * PI / 180.0f;
constexpr float PLAYER_R = 0.55f;
constexpr int VEH_COUNT = 18;
constexpr int WEAPON_COUNT = 8;

// Occupant ids are network player ids. The host (and single-player) is 0,
// guests get 1..7. NO_OCCUPANT means "seat empty".
constexpr uint32_t NO_OCCUPANT = 0xFFFFFFFFu;
constexpr int CAR_SEATS = 2;

struct VehicleDef {
  const char* id;
  const char* label;
  float max, rev, accel, accelFall;
  float steer, steerFall;
  float r, w, h, len;
  float cabW, cabH, cabLen;
  float spdMin, spdMax;
  int weight;
  bool bike;
  Col fixedColor;
  bool fixed;
  Col swatch;  // representative colour, used by menus
};

extern const VehicleDef VEHICLES[VEH_COUNT];

int vehicleIndex(const char* id);

// Radial weapon wheel order: melee first so the default slot is fists.
enum WeaponId {
  WEAPON_FISTS = 0,
  WEAPON_BAT,
  WEAPON_KNIFE,
  WEAPON_PISTOL,
  WEAPON_SMG,
  WEAPON_SHOTGUN,
  WEAPON_RIFLE,
  WEAPON_MINIGUN,
};

struct WeaponDef {
  const char* id;
  const char* label;
  bool melee;
  float range;      // metres, melee only
  float cooldown;   // seconds between shots/swings
  int pellets;      // bullets per trigger pull
  float spread;     // radians
  float bulletSpeed;
  int magSize;
  float reloadTime;
  bool automatic;
  Col swatch;
};

extern const WeaponDef WEAPONS[WEAPON_COUNT];

struct Cam {
  float yaw = 0.0f;
  float pitch = 0.42f;
  float dist = 22.0f;
  float aspect = 16.0f / 9.0f;
  float lookIdle = 0.0f;
  bool firstPerson = false;  // experimental: camera at eye height
  Vec3 eye;
  Vec3 fwd;
  Vec3 right;
  Vec3 up;
};

struct Player {
  float x = 0.0f, z = 0.0f;
  float angle = 0.0f;
  float hp = 100.0f;
  float walk = 0.0f;
  float r = PLAYER_R;
  float jumpY = 0.0f, jumpVel = 0.0f;  // height above the ground during a hop
};

struct PlayerCar {
  float x = 0.0f, z = 0.0f;
  float angle = 0.0f;
  float speed = 0.0f;
  float r = 1.85f;
  float hp = 100.0f;
  float steer = 0.0f;
  Col color{0.8f, 0.8f, 0.8f};
  int veh = 1;
  // Stable identity of this car across the network, and who is inside.
  uint32_t id = 0;
  uint32_t driver = NO_OCCUPANT;
  uint32_t passenger = NO_OCCUPANT;
  // Suspension: the body leans in corners and dips under braking.
  float bodyPitch = 0.0f, bodyRoll = 0.0f;
  float pitchVel = 0.0f, rollVel = 0.0f;
  float prevSpeed = 0.0f, prevAngle = 0.0f;
  float lat = 0.0f;  // sideways speed (slide), m/s
  float wheelSpin = 0.0f;  // radians, for the spokes
};

struct Traffic {
  uint32_t id = 0;
  bool net = false;
  int i = 0, j = 0, ni = 0, nj = 0;
  float t = 0.0f;
  float spd = 0.0f;
  float spdNow = 0.0f;  // smoothed speed, so lights and traffic do not teleport
  float stun = 0.0f;
  float hp = 100.0f;
  int veh = 1;
  Col color{0.7f, 0.7f, 0.7f};
  float wx = 0.0f, wz = 0.0f, wyaw = 0.0f;
  float tx = 0.0f, tz = 0.0f, tyaw = 0.0f;
  int miss = 0;
};

struct Parked {
  uint32_t id = 0;
  float x = 0.0f, z = 0.0f, yaw = 0.0f;
  Col color{0.8f, 0.8f, 0.8f};
  int veh = 1;
  float hp = 100.0f;
  uint32_t driver = NO_OCCUPANT;
  uint32_t passenger = NO_OCCUPANT;
  bool net = false;  // mirrored from the host
  int miss = 0;      // host snapshots without this car
};

struct Ped {
  float x = 0.0f, z = 0.0f;
  float dir = 0.0f, timer = 0.0f, speed = 0.0f, walk = 0.0f;
  Col shirt{0.8f, 0.4f, 0.3f};
  Col skin{0.85f, 0.66f, 0.5f};
  bool dead = false;
};

struct Cop {
  uint32_t id = 0;
  int veh = 1;  // which police vehicle this cop drives
  bool net = false;
  float x = 0.0f, z = 0.0f, angle = 0.0f, speed = 0.0f, r = 1.9f;
  float flash = 0.0f;
  float tx = 0.0f, tz = 0.0f;
  float lx = 0.0f, lz = 0.0f;
  bool seen = false;
  float searchT = 0.0f, wanderT = 0.0f;
  bool leaving = false;
  float leaveT = 0.0f;
  uint32_t target = 0;
  float tangle = 0.0f;
  int miss = 0;
};

struct Bullet {
  float x = 0.0f, y = 1.15f, z = 0.0f;
  float vx = 0.0f, vz = 0.0f;
  float life = 0.0f;
  bool ghost = false;
};

struct Particle {
  float x = 0.0f, y = 0.0f, z = 0.0f;
  float vx = 0.0f, vy = 0.0f, vz = 0.0f;
  float life = 0.0f, max = 1.0f, size = 0.2f;
  Col col{1.0f, 0.5f, 0.2f};
};

struct Stain {
  float x = 0.0f, z = 0.0f, r = 1.0f, a = 0.0f;
};

struct RagdollPart {
  float x = 0.0f, y = 0.0f, z = 0.0f;
  float w = 0.3f, h = 0.3f, d = 0.3f;
  float vx = 0.0f, vy = 0.0f, vz = 0.0f;
  float yaw = 0.0f, spin = 0.0f;
  Col col{0.8f, 0.8f, 0.8f};
};

struct Ragdoll {
  float life = 3.0f;
  RagdollPart parts[6];
};

struct ChatLine {
  std::string name;
  std::string text;
  Col color{0.9f, 0.9f, 0.9f};
  float t = 0.0f;
};

struct RemotePlayer {
  uint32_t id = 0;
  std::string name = "PLAYER";
  Col color{0.3f, 0.85f, 1.0f};
  float x = 0.0f, z = 0.0f, angle = 0.0f, carAngle = 0.0f;
  bool inCar = false;
  int carType = 1;
  Col carColor{0.7f, 0.7f, 0.7f};
  bool hasCarColor = false;
  uint32_t carId = 0;     // car this player occupies (0 when on foot)
  uint8_t seat = 255;      // 255 on foot, 0 driver, 1 passenger
  uint32_t passengerId = NO_OCCUPANT;  // host bookkeeping when this player drives
  float hp = 100.0f;
  int wanted = 0;
  bool busted = false;
  float tx = 0.0f, tz = 0.0f, tAngle = 0.0f, tCarAngle = 0.0f;
  float idle = 0.0f;
};

struct GameState {
  float t = 0.0f;
  Player player;
  PlayerCar car;
  bool inCar = false;
  std::vector<Traffic> cars;
  std::vector<Parked> parked;
  std::vector<Ped> peds;
  std::vector<Cop> cops;
  std::vector<Bullet> bullets;
  std::vector<Particle> parts;
  std::vector<Stain> stains;
  std::vector<Ragdoll> ragdolls;
  std::deque<ChatLine> chat;
  int wanted = 0;
  float heat = 0.0f;
  bool seen = false;
  float busted = 0.0f;
  std::string bustedText = "BUSTED";
  double score = 0.0;
  std::string msg;
  float msgT = 0.0f;
  float hintT = 0.0f;
  float copCooldown = 0.0f;
  float copRemoveTimer = 0.0f;
  float shootCooldown = 0.0f;
  float crashCooldown = 0.0f;
  float carHitCooldown = 0.0f;
  float copCrimeCooldown = 0.0f;
  bool moving = false;
  uint32_t copFocus = 0;

  // Weapons: infinite reserve, finite magazines, radial wheel.
  int weapon = WEAPON_FISTS;
  int mag[WEAPON_COUNT] = {0, 0, 0, 0, 0, 0, 0, 0};
  float reloadT = 0.0f;
  bool wheelOpen = false;
  int wheelHover = WEAPON_FISTS;
};

struct AntiState {
  bool wasOnline = false;
  float lastX = 0.0f, lastZ = 0.0f;
  long long lastScore = 0;
  int lastWanted = 0;
  uint64_t ignoreUntil = 0;
  bool detected = false;
  std::string reason;
  std::deque<std::pair<uint64_t, double>> moneyLog;
};

class Game {
 public:
  Game();

  void resetWorld();
  void update(float dt);
  void netPoll();
  void saveNow();

  // input (the app merges keyboard, mouse, controller and touch before this)
  void setMove(float x, float z);
  void setShoot(bool held);
  void setSprint(bool held);
  void setHandbrake(bool held);
  void addLook(float dx, float dy);
  void toggleCar();
  void shoot();
  void cycleRadio();
  void setAspect(float aspect);

  // weapons
  void setWeapon(int index);
  void cycleWeapon(int dir);
  void requestReload();
  void setWeaponWheel(bool open);
  void wheelAim(float dx, float dy);
  bool weaponWheelOpen() const { return s.wheelOpen; }

  // chat / names
  void chatAdd(const std::string& name, const std::string& text, Col color);
  void chatSend(const std::string& text);
  void setPlayerName(const std::string& name);

  // online
  bool startHost();
  bool joinRoom(const std::string& roomCode);
  void leaveNet();
  bool blockRemainingMs(uint64_t& out) const;
  std::string blockText() const;
  std::string onlineStatus() const;
  const char* radioStationName() const;

  // stats
  void resetStats();

  // rendering data
  void buildBoxes(std::vector<VisBox>& out) const;
  void buildCarBoxes(std::vector<VisBox>& out, float x, float z, float yaw, Col col,
                     bool isCop, float t, float hp, float steer, int veh, float bodyPitch = 0.0f, float bodyRoll = 0.0f, float spin = 0.0f) const;

  float randf(float a, float b);
  int randi(int a, int b);

  World world;
  GameState s;
  Cam cam;
  Stats stats;
  Settings settings;
  Net net;
  std::vector<RemotePlayer> remotes;
  AntiState anti;

  std::string playerName;
  Col playerColor{0.30f, 0.85f, 1.00f};
  std::string netStatus = "single-player";
  bool netWorldReady = false;
  bool lobbyRequested = false;
  bool closeLobbyRequested = false;
  bool antiJustBanned = false;
  bool connecting = false;
  uint32_t localMapSeed = 0;  // our own map seed, restored when we leave a room
  bool netAccepted = false;   // guest: the host has accepted our game version
  bool netHelloSent = false;  // guest: our version message is waiting for an answer
  float netHelloAge = 0.0f;
  std::map<uint32_t, float> netPendingAge;  // host: connected peers without a version yet
  uint32_t selfId = 0;
  int radioStation = 0;

  // input state
  float moveX = 0.0f, moveZ = 0.0f;
  bool sprintHeld = false, shootHeld = false, handbrakeHeld = false;
  bool shootPressed = false;  // one-frame trigger edge (semi-automatic weapons)
  bool jumpRequested = false;
  float bikeCalm = 0.0f;  // seconds since the last crash: no wipeout while this runs
  float wipeLock = 0.0f;  // seconds of full-lock, near-top-speed turning
  void requestJump() { jumpRequested = true; }
  void toggleFirstPerson();
  // Every vehicle is a two-seater: seat 0 is the driver, seat 1 the passenger.
  int seatCount(int veh) const;
  bool inCarAsDriver() const;
  bool inCarAsPassenger() const;
  uint32_t localOccId() const { return selfId; }
  // Closest vehicle the local player could use, for the HUD prompt.
  bool nearbyVehicle(int& veh, bool& occupied) const;
  // Host-side traffic signal used by the simulation and by tests.
  static bool trafficLightGreen(int i, int j, int di, int dj, float t);

  struct NetSend {
    float sendAccum = 0.0f;
    float worldAccum = 0.0f;
    uint32_t worldSeq = 0;
  } netSend;

  double statsSaveAccum = 0.0;
  uint32_t nextEntId = 1;

 private:
  void updateCamera(float dt);
  void updatePlayer(float dt);
  void fireWeapon();
  void meleeAttack(const WeaponDef& w, float sx, float sz, float dirx, float dirz);
  void startReload();
  void updateTraffic(float dt);
  void updatePeds(float dt);
  void updateCops(float dt);
  void updateBullets(float dt);
  void updateParts(float dt);
  void updateRagdolls(float dt);
  void updateWanted(float dt);

  void crime(int n);
  void spawnCop(const RemotePlayer* target, bool hasTarget, uint32_t targetId);
  void spawnRagdoll(float x, float z, float yaw, Col shirt, Col skin, float force);
  void addParts(float x, float y, float z, float r, float g, float b, int n, float spd, float life);
  void addBlood(float x, float z);
  void killPed(Ped& p);
  void busted();
  void wasted();
  void respawnPlayer();
  void destroyTrafficCar(size_t index, bool byPlayer);
  void damageTrafficCar(size_t index, float amount, bool byPlayer);
  void explodeCar(float x, float z);
  void flash(const std::string& msg);
  void admitPeer(uint32_t peer);
  void rejectJoin(const std::string& message);

  void updateNet(float dt);
  void handleNetEvent(const NetEvent& e);
  void handleNetMessage(uint32_t peer, const std::vector<uint8_t>& packet);

  void sendState();
  void sendWorld(uint32_t onlyPeer);
  void relayState(uint32_t peer, const std::vector<uint8_t>& packet);
  void applyWorld(ByteReader& r);
  void applyGuestWorldTick(float dt);
  void guestCops(float dt);
  void netExitWorld();

  void antiSync();
  void antiIgnore(uint64_t ms);
  bool antiCanPlayOnline();
  bool antiBan(const std::string& reason);
  void antiTick(float dt);

  bool moveCircle(float& x, float& z, float dx, float dz, float r);
  bool lineOfSight(float ax, float az, float bx, float bz) const;
  bool copCanSee(const Cop& c, float tx, float tz, int wanted) const;
  void trafficPos(const Traffic& c, float& x, float& z, float& yaw) const;
  void nearestCar(float x, float z, float maxD, bool& found, bool& isTraffic,
                  size_t& index, float& ox, float& oz, float& yaw, Col& color, int& veh,
                  uint32_t& carId, uint32_t& driverId, bool& passengerSeatFree) const;
  void pushCircleOut(float& x, float& z, float r, float ox, float oz, float orad, bool& hit);
  float collideCarWithObstacle(float ox, float oz, float orad, float ovx, float ovz);
  bool collideFootWithObstacle(float ox, float oz, float orad, float carVx, float carVz, bool canHurt);
  void spawnPointNear(float minD, float maxD, float& outX, float& outZ);
  void makePed(Ped& p);
  void makeTrafficCar(Traffic& c, float ox, float oz);
  void applyVehicleColor(int veh, Col& out);
  int pickVehicle();
  RemotePlayer* findRemote(uint32_t id);
  const RemotePlayer* findRemote(uint32_t id) const;
  Traffic* findNetCar(uint32_t id);
  Cop* findNetCop(uint32_t id);
  Parked* findParked(uint32_t id);
  void netSelfApplyShot(float x, float z, float dx, float dz);
  void netWallBetween(float ax, float az, float bx, float bz, bool& out) const;
  void rebuildGuestWorld();
  const VehicleDef& defFor(int veh) const;

  // Occupancy and parked-car networking.
  void enterVehicle(const PlayerCar& car, uint32_t driverId, uint32_t passengerId);
  void adoptVehicle(uint32_t carId, uint32_t driverId, uint32_t passengerId, float x, float z,
                    float yaw, int veh, Col color, float hp);
  void parkCar(uint32_t carId, float x, float z, float yaw, int veh, Col color, float hp);
  void broadcastOccupancy(uint32_t carId, uint32_t driver, uint32_t passenger, float x, float z,
                          float yaw, int veh, Col color, float hp);
  void sendOccupancyTo(uint32_t peer, uint32_t carId, uint32_t driver, uint32_t passenger,
                       float x, float z, float yaw, int veh, Col color, float hp);
  void handleEnterRequest(uint32_t peer, ByteReader& r);
  void handleExitRequest(uint32_t peer, ByteReader& r);
  void handleOccupancy(ByteReader& r);
  void handlePeerLeft(uint32_t peer);
  void applyParkedSnapshot(ByteReader& r);
  void updatePassenger(float dt);

  std::mt19937 rng_;
  float netGuestCopTick_ = 0.0f;
};

const char* speedUnitLabel(const Settings& settings);
std::string speedTextFor(const Settings& settings, float units);

}  // namespace g6
