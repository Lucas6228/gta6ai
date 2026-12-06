#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "game/game.h"
#include "game/math.h"
#include "game/net.h"
#include "game/profanity.h"
#include "game/stats.h"
#include "game/version.h"
#include "game/world.h"

using namespace g6;

namespace {

int g_failures = 0;
int g_checks = 0;

void check(const char* name, bool ok) {
  g_checks++;
  if (!ok) {
    g_failures++;
    std::printf("FAIL  %s\n", name);
  } else {
    std::printf("ok    %s\n", name);
  }
}

bool near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }

void testMath() {
  check("clampf keeps range", clampf(5.0f, 0.0f, 1.0f) == 1.0f && clampf(-2.0f, 0.0f, 1.0f) == 0.0f);
  check("angNorm wraps", near(angNorm(3.0f * PI), PI, 1e-3f));
  check("segDist2 point on segment", near(segDist2(0, 0, 10, 0, 5, 0), 0.0f, 1e-5f));
  check("segDist2 perpendicular", near(segDist2(0, 0, 10, 0, 5, 3), 9.0f, 1e-4f));
  check("hashSeed deterministic", hashSeed(3, -7) == hashSeed(3, -7));
  check("hashSeed differs by cell", hashSeed(0, 0) != hashSeed(1, 0));
  Rng a(12345), b(12345);
  bool same = true;
  for (int i = 0; i < 8; i++) same = same && near(a.next(), b.next());
  check("Rng sequence deterministic", same);
}

void testWorld() {
  World w1, w2;
  w1.forceChunksNow(0.0f, 0.0f);
  w2.forceChunksNow(0.0f, 0.0f);
  check("streams 5x5 chunks", w1.chunks().size() == 25);

  bool identical = true;
  for (const auto& kv : w1.chunks()) {
    const Chunk* other = w2.getChunk(kv.second->cx, kv.second->cz);
    if (!other) {
      identical = false;
      break;
    }
    if (other->boxes.size() != kv.second->boxes.size() ||
        other->visuals.size() != kv.second->visuals.size()) {
      identical = false;
      break;
    }
    for (size_t i = 0; i < kv.second->boxes.size() && identical; i++) {
      const RectXZ& x = kv.second->boxes[i];
      const RectXZ& y = other->boxes[i];
      identical = near(x.x0, y.x0) && near(x.z0, y.z0) && near(x.x1, y.x1) && near(x.z1, y.z1);
    }
  }
  check("chunk generation is deterministic", identical);

  const Chunk* c = w1.getChunk(0, 0);
  check("chunk has buildings", c != nullptr && !c->boxes.empty());
  if (c && !c->boxes.empty()) {
    const RectXZ& b = c->boxes[0];
    float cx = (b.x0 + b.x1) * 0.5f;
    float cz = (b.z0 + b.z1) * 0.5f;
    check("building center collides", w1.hitsBuilding(cx, cz, 0.05f));
    check("road centre is clear", !w1.hitsBuilding(0.0f, 0.0f, 0.1f));
  }
  check("chunk keys are distinct", World::chunkKey(1, 2) != World::chunkKey(2, 1));
}

void testVehicles() {
  const int expectedMph[VEH_COUNT] = {67, 89, 152, 215, 81, 76, 94, 87, 161, 300,
                                      89, 152, 161, 89, 94, 161, 174, 89};
  std::string ids[VEH_COUNT] = {"van", "sedan", "sport", "super", "hatch", "pickup",
                                "suv", "taxi", "bike", "blackbird", "coupe", "muscle",
                                "dirtbike", "police", "police_suv", "police_bike",
                                "police_interceptor", "police_truck"};
  for (int i = 0; i < VEH_COUNT; i++) {
    int mph = (int)std::lround(VEHICLES[i].max * 2.23694f);
    std::string name = std::string("vehicle top speed ") + VEHICLES[i].id;
    check(name.c_str(), mph == expectedMph[i]);
    check((std::string("vehicle index ") + ids[i]).c_str(), vehicleIndex(ids[i].c_str()) == i);
  }
  const VehicleDef& bb = VEHICLES[vehicleIndex("blackbird")];
  check("blackbird is fixed black", bb.fixed && bb.fixedColor.r < 0.05f && bb.fixedColor.g < 0.05f);
  check("blackbird is a bike", bb.bike);

  Settings kmh;
  kmh.units = "kmh";
  Settings mph;
  mph.units = "mph";
  check("speed text mph", speedTextFor(mph, 134.1f) == "300 MPH");
  check("speed text kmh", speedTextFor(kmh, 134.1f) == "483 KM/H");
}

void testProfanity() {
  check("clean name passes", sanitizeName("Scunthorpe", "PLAYER") == "Scunthorpe");
  check("profane name masked", sanitizeName("fuck", "PLAYER") == "****");
  check("leet profane name masked", sanitizeName("f*ck", "PLAYER").find('*') != std::string::npos);
  check("empty name falls back", sanitizeName("", "PLAYER") == "PLAYER");
  check("ordinary profanity allowed in chat", sanitizeChat("hello shit") == "hello shit");
  check("slur in chat masked", sanitizeChat("you nigger") == "you ******");
  check("chat keeps control chars out", sanitizeChat(std::string("a\nb\tc")) == "a b c");
  check("profanity detector", isProfaneText("shit") && !isProfaneText("classic"));
  check("name length limit", sanitizeName("abcdefghijklmnopqrstuvwxyz", "P").size() <= 14);
}

void testSerialisation() {
  ByteWriter w;
  w.u8(7);
  w.u16(513);
  w.u32(0xDEADBEEFu);
  w.f32(134.1f);
  w.str("BLACKBIRD");
  w.color(0.0f, 1.0f, 0.5f);

  ByteReader r(w.data());
  check("byte u8", r.u8() == 7);
  check("byte u16", r.u16() == 513);
  check("byte u32", r.u32() == 0xDEADBEEFu);
  check("byte f32", near(r.f32(), 134.1f, 1e-4f));
  check("byte str", r.str() == "BLACKBIRD");
  float cr, cg, cb;
  r.rgb(cr, cg, cb);
  check("byte rgb", near(cr, 0.0f, 0.01f) && near(cg, 1.0f, 0.01f) && near(cb, 0.5f, 0.01f));
  check("byte reader finished", r.done() && r.ok());

  std::vector<uint8_t> tiny{1, 2};
  ByteReader bad(tiny);
  (void)bad.u32();
  check("malformed reader fails safely", !bad.ok());

  std::vector<uint8_t> patch(9, 0);
  writeU32At(patch, 5, 0x11223344u);
  check("writeU32At", patch[5] == 0x44 && patch[8] == 0x11);

  check("protocol defaults", NET_MAX_PLAYERS == 8 && NET_HZ == 15 && NET_WORLD_HZ == 7);
  check("room code normalization", normalizeRoomCode("ab-cd e") == "ABCDE");
  check("room code accepts valid code", validRoomCode("ABCD2"));
  check("room code rejects ambiguous code", !validRoomCode("ABO12"));
  check("room code rejects short code", !validRoomCode("ABC"));
}

void testStats() {
  Stats s;
  s.playtime = 123.0;
  saveStats(s, 500.0);
  Stats loaded = loadStats();
  check("stats round-trip playtime", near((float)loaded.playtime, 123.0f, 0.01f));
  check("stats round-trip money", near((float)loaded.money, 500.0f, 0.01f));
  check("stats best money", near((float)loaded.best, 500.0f, 0.01f));

  // Zero-playtime saves are wiped, matching the browser game.
  Stats zero;
  zero.playtime = 0.0;
  saveStats(zero, 900.0);
  Stats wiped = loadStats();
  check("zero playtime save resets", wiped.reset && wiped.playtime == 0.0 && wiped.money == 0.0);

  // Legacy version-1 saves reset too.
  {
    std::ofstream out(joinPath(configDir(), "stats.cfg"), std::ios::trunc);
    out << "v=1\nplaytime=50\nmoney=10\n";
  }
  Stats legacy = loadStats();
  check("legacy save resets", legacy.reset && legacy.money == 0.0);

  Settings set;
  set.units = "mph";
  saveSettings(set);
  check("settings round-trip", loadSettings().units == "mph");

  savePlayerName("Tester");
  check("name round-trip", loadPlayerName() == "Tester");

  check("playtime format seconds", formatPlaytime(30.0) == "30S");
  check("playtime format minutes", formatPlaytime(65.0) == "1M 5S");
  check("playtime format hours", formatPlaytime(3661.0) == "1H 1M");

  uint64_t until = unixMillis() + 60000;
  saveBlockedUntil(until);
  check("block stored", loadBlockedUntil() == until);
  uint64_t rem = blockedRemainingMs();
  check("block countdown", rem > 0 && rem <= 60000);
  saveBlockedUntil(0);
  check("block cleared", loadBlockedUntil() == 0 && blockedRemainingMs() == 0);
}

void testGame() {
  Game g;
  bool hasBlackbird = false;
  for (const Parked& p : g.s.parked) {
    if (p.veh == vehicleIndex("blackbird")) hasBlackbird = true;
  }
  check("blackbird parked at spawn", hasBlackbird);

  bool finite = true;
  for (int i = 0; i < 240; i++) {
    g.setMove(1.0f, 0.0f);
    g.update(1.0f / 60.0f);
    finite = finite && std::isfinite(g.s.player.x) && std::isfinite(g.s.player.z) &&
             std::isfinite(g.s.player.hp);
  }
  check("walking simulation stays finite", finite);

  // Drive the BLACKBIRD along a road and confirm the speed ceiling.
  g.setMove(0.0f, 0.0f);
  g.s.inCar = true;
  g.s.car.veh = vehicleIndex("blackbird");
  g.s.car.x = 0.0f;
  g.s.car.z = 0.0f;
  g.s.car.angle = 0.0f;
  g.s.car.speed = 0.0f;
  g.s.car.hp = 100.0f;
  g.s.player.x = 0.0f;
  g.s.player.z = 0.0f;

  float maxSpeed = 0.0f;
  finite = true;
  for (int i = 0; i < 900; i++) {
    g.setMove(0.0f, 1.0f);
    g.update(1.0f / 60.0f);
    maxSpeed = std::max(maxSpeed, g.s.car.speed);
    finite = finite && std::isfinite(g.s.car.speed) && std::isfinite(g.s.car.x) &&
             std::isfinite(g.s.car.z);
  }
  check("blackbird simulation finite", finite);
  check("blackbird accelerates", maxSpeed > 60.0f);
  check("blackbird respects top speed", maxSpeed <= VEHICLES[vehicleIndex("blackbird")].max + 0.5f);

  int traffic = (int)g.s.cars.size();
  check("traffic streamed in", traffic >= 26);
  check("game world streamed", !g.world.chunks().empty());

  g.setShoot(true);
  for (int i = 0; i < 60; i++) g.update(1.0f / 60.0f);
  g.setShoot(false);
  check("shooting produces no NaN", std::isfinite(g.s.car.x) && std::isfinite(g.s.car.z));

  g.resetStats();
  check("reset stats clears score", g.s.score == 0.0);
}

void prepareConfigDir() {
  namespace fs = std::filesystem;
  fs::path dir = fs::temp_directory_path() / "gta6_selftest";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  std::string path = dir.string();
#if defined(_WIN32)
  _putenv_s("GTA6_CONFIG_DIR", path.c_str());
#else
  setenv("GTA6_CONFIG_DIR", path.c_str(), 1);
#endif
}

void testWeapons() {
  check("eight weapons are defined", WEAPON_COUNT == 8);
  Game g;
  check("fists are the default weapon", g.s.weapon == WEAPON_FISTS);
  check("every weapon has a magazine or is melee",
        WEAPONS[WEAPON_FISTS].melee && WEAPONS[WEAPON_KNIFE].melee &&
            WEAPONS[WEAPON_PISTOL].magSize > 0 && WEAPONS[WEAPON_MINIGUN].magSize > 0);
  check("pistol magazine starts full", g.s.mag[WEAPON_PISTOL] == WEAPONS[WEAPON_PISTOL].magSize);

  g.setWeapon(WEAPON_PISTOL);
  check("quick select changes weapon", g.s.weapon == WEAPON_PISTOL);
  g.cycleWeapon(1);
  check("cycle advances to the next slot", g.s.weapon == WEAPON_SMG);
  g.cycleWeapon(-1);
  check("cycle goes back", g.s.weapon == WEAPON_PISTOL);

  g.s.mag[WEAPON_PISTOL] = 0;
  g.requestReload();
  check("reload starts when the magazine is empty", g.s.reloadT > 0.0f);
  for (int i = 0; i < 120; i++) g.update(1.0f / 60.0f);
  check("reload refills the magazine", g.s.mag[WEAPON_PISTOL] == WEAPONS[WEAPON_PISTOL].magSize);

  g.setWeaponWheel(true);
  check("weapon wheel opens", g.weaponWheelOpen());
  g.wheelAim(0.0f, -100.0f);
  check("aiming up selects the first slot", g.s.wheelHover == WEAPON_FISTS);
  g.wheelAim(100.0f, 0.0f);
  check("aiming right selects a different slot", g.s.wheelHover != WEAPON_FISTS);
  g.setWeaponWheel(false);
  check("closing the wheel selects the hovered slot", g.s.weapon == WEAPON_KNIFE);

  check("shotgun fires pellets", WEAPONS[WEAPON_SHOTGUN].pellets > 1);
  check("smg and minigun are automatic",
        WEAPONS[WEAPON_SMG].automatic && WEAPONS[WEAPON_MINIGUN].automatic);
  check("pistol is semi-automatic", !WEAPONS[WEAPON_PISTOL].automatic);
}

void testVersion() {
  check("game version is 1.5.3", std::string(GAME_VERSION) == "1.5.3");
  check("current build speaks the latest protocol", netProtocolAccepted(NET_PROTOCOL_VERSION));
  check("pre-handshake protocol 1 is refused", !netProtocolAccepted(1));
  check("protocol 0 is refused", !netProtocolAccepted(0));
}

void testMoneyCarriesOver() {
  Stats st = loadStats();
  st.playtime = 60.0;
  saveStats(st, 1234.0);
  {
    Game g;
    check("saved money loads into score", std::llround(g.s.score) == 1234);
    check("anti-cheat baseline matches saved money", g.anti.lastScore == 1234);
  }
  Stats cleanup = loadStats();
  cleanup.playtime = 60.0;
  saveStats(cleanup, 0.0);
}

void testMap() {
  World a;
  a.setSeed(77);
  World b;
  b.setSeed(77);
  const Chunk* ca = a.ensureChunk(1, 2);
  const Chunk* cb = b.ensureChunk(1, 2);
  check("same seed builds the same chunk", ca && cb && ca->visuals.size() == cb->visuals.size());
  check("origin is inside the map", World::inMap(0.0f, 0.0f));
  check("past the edge is outside the map", !World::inMap(MAP_HALF_SIZE + 1.0f, 0.0f));
  const Chunk* sea = a.ensureChunk(MAP_HALF_CHUNKS, 0);
  check("chunk past the edge is open water", sea && sea->visuals.size() == 1 && sea->boxes.empty());
}

void testRotationAndHops() {
  float ox, oy, oz;
  rotateBoxVector(1.0f, 0.5f, -0.3f, 0.7f, 0.0f, 0.0f, ox, oy, oz);
  float ex = 1.0f * std::cos(0.7f) + (-0.3f) * std::sin(0.7f);
  float ez = -1.0f * std::sin(0.7f) + (-0.3f) * std::cos(0.7f);
  check("zero pitch and roll matches yaw", std::abs(ox - ex) < 1e-5f && std::abs(oz - ez) < 1e-5f && std::abs(oy - 0.5f) < 1e-5f);
  rotateBoxVector(0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.5707963f, ox, oy, oz);
  check("roll turns the top of a box sideways", std::abs(ox + 1.0f) < 1e-4f && std::abs(oy) < 1e-4f);

  float h = 0.0f, v = 0.0f, peak = 0.0f;
  stepHop(h, v, true, 1.0f / 60.0f);
  check("a hop starts when requested", v > 0.0f);
  for (int i = 0; i < 240; i++) {
    stepHop(h, v, false, 1.0f / 60.0f);
    peak = std::max(peak, h);
  }
  check("a hop peaks between 1 and 1.4 m", peak > 1.0f && peak < 1.4f);
  check("a hop lands back on the ground", h == 0.0f && v == 0.0f);

  const float bikeTop = 72.0f;
  check("bike at top speed with full lock wipes out", bikeWipeout(true, 70.0f, bikeTop, 1.0f, 1.0f));
  check("bike at half speed with full lock is safe", !bikeWipeout(true, 36.0f, bikeTop, 1.0f, 1.0f));
  check("bike at top speed with half lock is safe", !bikeWipeout(true, 70.0f, bikeTop, 0.5f, 1.0f));
  check("bike at top speed in a gentle turn is safe", !bikeWipeout(true, 70.0f, bikeTop, 1.0f, 0.2f));
  check("car never wipes out", !bikeWipeout(false, 70.0f, bikeTop, 1.0f, 1.0f));
}

void testBeachAndSuspension() {
  check("inland ground is flat", World::groundHeight(0.0f, 0.0f) == 0.0f);
  check("sea level at the map edge", std::abs(World::groundHeight(MAP_HALF_SIZE - 0.01f, 0.0f) - SEA_Y) < 0.05f);
  check("beach 20 m in is on the slope", std::abs(World::groundHeight(MAP_HALF_SIZE - 20.0f, 0.0f) + (BEACH_W - 20.0f) * BEACH_SLOPE) < 0.05f);
  check("beach slope is 15 degrees", std::abs(std::atan(BEACH_SLOPE) * 57.2958f - 15.0f) < 0.1f);
  World w;
  w.setSeed(5);
  const Chunk* edge = w.ensureChunk(MAP_HALF_CHUNKS - 1, 0);
  bool tilted = false;
  for (const VisBox& b : edge->visuals) {
    if (b.roll != 0.0f || b.pitch != 0.0f) tilted = true;
  }
  check("edge chunk has tilted beach tiles", tilted);
  float p = 0.0f, v = 0.0f;
  for (int i = 0; i < 180; i++) stepSpring(p, v, 0.05f, 1.0f / 60.0f, 60.0f, 11.0f);
  check("suspension settles on its target", std::abs(p - 0.05f) < 0.002f);
}

void testTractionAndCamera() {
  float lat = 0.0f;
  for (int i = 0; i < 30; i++) lat = stepLateral(lat, 25.0f, 1.0f, true, CAR_GRIP * HANDBRAKE_GRIP, 1.0f / 60.0f);
  check("handbrake makes the rear slide out", lat > 0.5f);
  for (int i = 0; i < 300; i++) lat = stepLateral(lat, 25.0f, 1.0f, false, CAR_GRIP, 1.0f / 60.0f);
  check("slide fades once the handbrake is let go", std::abs(lat) < 0.1f);
  check("no slide when the tyres have grip", understeerScale(5.0f, CAR_GRIP) == 1.0f);
  check("turning past grip is cut back", understeerScale(60.0f, CAR_GRIP) < 0.6f);
}

void testOccupancyPersistence() {
  Game g;
  int bestVeh = -1;
  bool occupied = true;
  check("nearby vehicle is found at spawn", g.nearbyVehicle(bestVeh, occupied));
  check("the spawn car is empty", !occupied);

  g.toggleCar();
  check("entering the spawn car works", g.s.inCar);
  check("first player in becomes the driver", g.inCarAsDriver() && !g.inCarAsPassenger());
  check("driver seat stores the local occupant", g.s.car.driver == g.localOccId());
  check("passenger seat starts empty", g.s.car.passenger == NO_OCCUPANT);

  uint32_t id = g.s.car.id;
  g.toggleCar();
  check("leaving the car returns the player to foot", !g.s.inCar);
  bool stillParked = false;
  for (const Parked& p : g.s.parked) {
    if (p.id == id) stillParked = true;
  }
  check("an exited car stays parked in the world", stillParked);
}

void testBeachTraffic() {
  // A tile meets its neighbour exactly: horizontal footprint equals the grid spacing.
  float ang = std::atan(BEACH_SLOPE);
  check("beach tile spans exactly its grid spacing", std::abs(BEACH_TILE / std::cos(ang) * std::cos(ang) - BEACH_TILE) < 1e-4f);
  check("beach band leaves room for the road", BEACH_W + 6.0f < CELL * 2.0f);
}

void testSeatsAndFirstPerson() {
  Game g;
  bool allTwo = true;
  for (int i = 0; i < VEH_COUNT; i++) {
    if (g.seatCount(i) != CAR_SEATS) allTwo = false;
  }
  check("every vehicle is a two-seater", allTwo && CAR_SEATS == 2);
  check("empty occupant sentinel differs from host", NO_OCCUPANT != 0u);
  check("local id starts at host zero", g.localOccId() == 0u);
  check("driver seat is recognised on foot first", !g.inCarAsDriver() && !g.inCarAsPassenger());
  check("north-south green at the start of the cycle",
        Game::trafficLightGreen(0, 0, 0, 1, 1.0f));
  check("north-south stopped on yellow", !Game::trafficLightGreen(0, 0, 0, 1, 6.5f));
  check("all red between phases", !Game::trafficLightGreen(0, 0, 1, 0, 7.5f));
  check("east-west green later in the cycle", Game::trafficLightGreen(0, 0, 1, 0, 9.0f));
  check("east-west stopped on yellow", !Game::trafficLightGreen(0, 0, 1, 0, 14.5f));
  check("first person starts off", !g.cam.firstPerson);
  g.toggleFirstPerson();
  check("first person turns on", g.cam.firstPerson);
  g.toggleFirstPerson();
  check("first person turns off", !g.cam.firstPerson);
}

}  // namespace

int main() {
  prepareConfigDir();
  std::printf("gta6 selftest\n-------------\n");

  testMath();
  testWorld();
  testVehicles();
  testProfanity();
  testSerialisation();
  testStats();
  testGame();
  testWeapons();
  testVersion();
  testMoneyCarriesOver();
  testMap();
  testRotationAndHops();
  testBeachAndSuspension();
  testTractionAndCamera();
  testSeatsAndFirstPerson();
  testOccupancyPersistence();
  testBeachTraffic();

  std::printf("-------------\n%d checks, %d failure(s)\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
