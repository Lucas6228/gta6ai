# GTA6AI — Native C++ Edition — Codebase Handoff

This document is a full technical handoff for the native C++ remake of the browser game
`gta6/3d.html`. It describes the **latest cloned source**, what is implemented, how each
system works, where the important code lives, what is broken or missing, and how to
continue development.

It was written after reading the entire tree listed below. The browser game is **not**
part of this repository and was not modified.

---

## 0. Snapshot

| Item | Value |
| --- | --- |
| Local path | `C:\Users\Joe Biden Nigga\Documents\Default Project\gta6ai-latest` |
| Remote | `https://github.com/Lucas6228/gta6ai.git` |
| Branch | `main` |
| Commit | `9ee5472ff2009db06a77a3e941ddaa68827bea84` |
| Commit date | 2026-12-06 10:35:56 -0500 |
| Base commit | `e796f1d` (`v1.3.6.2`) plus the v1.4.0 through v1.5.3 work described below |
| Game version | `1.5.3` (`src/game/version.h`, `CMakeLists.txt`) |
| Protocol version | `8` (`src/game/net.h`) |
| Latest git tag | `v1.5.3` |
| Working tree | clean; v1.5.3 tagged |
| Build directory | none in the clone; dependencies are fetched on first configure |

The clone is the source of truth. The older `gta6-cpp` directory is stale. The local
`gta6-github` directory has uncommitted edits and must not be overwritten.

---

## 1. What the project is

A small, low-poly, GTA-style third-person sandbox in C++17 using raylib for window,
input, audio, and OpenGL rendering, plus libdatachannel/WebRTC for co-op.

Implemented gameplay:

- Procedurally generated, effectively infinite-looking city made of 256 m chunks.
- Walking, sprinting, jumping, first-person toggle, driving, handbrake, bike wipeouts.
- 18 vehicle types with different top speed, acceleration, steering, size, and colours.
- Traffic that follows the road grid, pedestrians, police pursuit, wanted stars, shooting,
  particles, ragdolls, blood stains, explosions, busted/wasted/respawn.
- Procedural radio with three generated music stations.
- Host-and-guest online co-op for up to 8 players using five-character room codes.
- Local stats/money, speed-unit setting, player name, persistent map seed.
- A client-side anti-cheat guard for online play.
- Keyboard/mouse, gamepad, and touch input; HUD, minimap, pause menu, online lobby,
  chat, help panel.

Implemented in v1.4.0 and v1.5.0 (see §18):

- Two-seat occupancy with driver/passenger handoff.
- Networked player-parked cars that persist for everyone.
- Traffic lights and inter-car following/spacing.
- Eight-weapon radial wheel with melee, magazines, reloading, and quick-select.
- Cached full-city map for the minimap and the full-screen map.
- Native iOS target (UIKit + OpenGL ES 3 + raylib 6.2) and GameController support.
- Edge-to-edge Android fullscreen, generated app icons, and per-finger touch ownership.
- Police interceptor and police truck added to the 18-vehicle roster.

Not implemented / not present:

- Intersection reservation, traffic-car collision response, car ownership.
- Day/night, weather, engine/gun sound effects, saved player position.

---

## 2. Repository layout

```
CMakeLists.txt                     build, targets, options, dependencies
README.md                          user-facing docs
.github/workflows/build.yml        Windows + Linux + macOS CI
.github/workflows/mobile.yml       Android APK + unsigned iOS IPA CI
mobile/android/                    Gradle + CMake native raylib APK (single-player)
mobile/ios/                        XcodeGen native C++/raylib project (UIKit + GLES3 bridge)
cmake/mingw-space-specs.cmake      MinGW path-with-spaces linker workaround
src/main.cpp                       startup, CLI, input merge, fixed-step loop, render
src/game/
  game.h / game.cpp                all simulation, vehicles, traffic, cops, net logic
  world.h / world.cpp              chunk streaming, city/beach generation, collisions
  math.h / math.cpp                math helpers, RNG, config dir, time, path helpers
  net.h / net_p2p.cpp              binary protocol, PeerJS/WebRTC transport
  stats.h / stats.cpp              stats, settings, name, map seed, online ban file
  profanity.h / profanity.cpp      name/chat filtering
  version.h                        GAME_VERSION
src/render/
  renderer.h / renderer.cpp        chunk meshes, dynamic mesh, shader, camera draw
  ui.h / ui.cpp                    HUD, minimap, menus, chat, touch controls
src/audio/
  radio.h / radio.cpp              procedural radio synth
tests/
  selftest.cpp                     deterministic unit/integration checks
  p2p_smoke.cpp                    opt-in live WebRTC room probe
```

---

## 3. Build system and targets

`CMakeLists.txt`:

- CMake ≥ 3.24, C++17, extensions off.
- `CMAKE_POLICY_VERSION_MINIMUM 3.5` for raylib/libdatachannel.
- Default build type Release when no generator supplies one.
- Desktop targets: Windows, Linux, macOS. Android is built from `mobile/android`.
- Options:
  - `GTA6_ENABLE_NETWORK` — default `ON`.
  - `GTA6_BUILD_P2P_SMOKE_TEST` — default `OFF`.
- FetchContent:
  - raylib `5.5` tarball.
  - libdatachannel `v0.25.0` (NO_MEDIA, NO_EXAMPLES, NO_TESTS, static).
  - nlohmann/json `3.11.3`.
- Targets:
  - `gta6_core` static library: math, world, profanity, stats, net_p2p, game.
  - `gta6` executable: main, renderer, ui, radio; links `gta6_core` + raylib.
  - `gta6_selftest`: links `gta6_core`, registered with CTest as `selftest`.
  - `gta6_p2p_smoke`: only when network + smoke option are ON.
- Platform linking:
  - Windows: `ws2_32` (core), `winmm gdi32 opengl32 shell32` (app), `WIN32_EXECUTABLE TRUE`.
  - MinGW: `-static` on all executables.
  - Linux: `pthread dl rt m`.
- `src/` is the public include root (`#include "game/game.h"`, etc.).

### Build commands

Windows (Visual Studio 2022 + vcpkg):

```powershell
$env:VCPKG_ROOT = "C:\vcpkg"
& "$env:VCPKG_ROOT\vcpkg.exe" install openssl:x64-windows-static
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure
```

Linux (Debian/Ubuntu):

```sh
sudo apt-get install -y build-essential cmake libgl1-mesa-dev libx11-dev \
  libxcursor-dev libxrandr-dev libxinerama-dev libxi-dev libasound2-dev libssl-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
./build/gta6
```

Offline-only build:

```sh
cmake -S . -B build-offline -DGTA6_ENABLE_NETWORK=OFF -DCMAKE_BUILD_TYPE=Release
```

macOS is documented and has a CI job (`macos-14`) that installs `openssl@3` and builds the
arm64 binary. Local verification was not possible on this Windows host.

### CLI flags (`src/main.cpp`)

| Flag | Meaning |
| --- | --- |
| `--help`, `-h` | print controls |
| `--version` | print `gta6 native <version>` |
| `--smoke [N]` | render N frames (default 120), screenshot, print diagnostics, exit |
| `--shot PATH` | screenshot path (default `gta6_smoke.png`) |
| `--menu` | open pause menu at start (smoke testing) |
| `--lobby` | open online lobby at start |
| `--host` | host immediately |
| `--join CODE` | join a room immediately |
| `--name NAME` | override player name |
| `--say TEXT` | send chat at frame 100 (smoke testing) |

`--smoke` prints one `NETSTATUS ...` line plus one `PARKED ...` line per locally parked car.
`WinMain` is defined for MSVC so the Windows build is a GUI app.

---

## 4. Runtime architecture and frame flow

`main.cpp` is the only place that owns the window and the loop.

1. Parse CLI, `InitWindow(1280x720, "GRAND THEFT OTOMATIC VI")`, `InitAudioDevice`.
2. Construct `Game`, optional name/host/join, `Renderer`, `Radio`, `UI`, `UiState`, `TouchInput`.
3. Loop at a fixed 60 Hz simulation step (`1/60`), max 6 catch-up steps per frame:
   - `game.setAspect(...)`
   - menu/lobby state transitions driven by `game.closeLobbyRequested`, `game.lobbyRequested`, `game.antiJustBanned`
   - text entry, ESC/ENTER handling, hotkeys T/F1/M/P
   - gamepad poll, edge detection for A/B/X/Y
   - merge keyboard + left stick + touch into `moveX/moveZ`; `setMove`, `setSprint`,
     `setHandbrake`, `requestJump`; fire from mouse/gamepad/touch; look from mouse/right
     stick/touch
   - `game.netPoll()`
   - `game.update(step)` repeatedly while not paused
   - `radio.update(frame, game.radioStation)`
   - `renderer.draw(game)`, `ui.draw(...)`, `ui.drawTouchControls(...)`
4. On exit: `game.saveNow()`, `radio.shutdown()`, `renderer.shutdown()`, close audio/window.

`Game::update` order (`game.cpp:281`):

```
dt clamp to 0.1
s.t += dt; statsTick; autosave stats every 5 s
busted countdown -> respawnPlayer()
cooldowns, message timers
if shootHeld: shoot()
if guest && netWorldReady: applyGuestWorldTick(); guestCops()
else: updateTraffic(); if (!guest) updateCops()
updatePlayer()
updatePeds()
updateBullets()
updateParts()
updateRagdolls()
updateWanted()
updateNet()
antiTick()
updateCamera()
world.updateChunks(player/car position)
if outside map: wasted("DROWNED")
```

Hosts simulate traffic and cops. Guests mirror host world snapshots and only run local
player/ped/bullet simulation plus a local cop "can I be busted" check.

---

## 5. Input, camera, controls

### Default controls

| Action | Keyboard/mouse | Controller | Touch |
| --- | --- | --- | --- |
| Move/steer | WASD / arrows | left stick | left virtual stick |
| Look | mouse | right stick | drag right side |
| Shoot | left mouse | right trigger | FIRE |
| Enter/exit vehicle | E | A | CAR |
| Sprint | Shift | B / left trigger | RUN |
| Handbrake | Space (in car) | B / left trigger | — |
| Jump (on foot) | Space | — | — |
| Chat | T | X | CHAT |
| Radio | R | Y | RADIO |
| First person | V | — | — |
| Camera distance | mouse wheel | — | — |
| Online panel | M | — | — |
| Pause | P | — | — |
| Help | F1 | — | — |
| Close menu/release mouse | ESC | — | — |

README and the F1 help panel are missing **V** and the on-foot **Space jump**; they also
list no touch controls. Code is authoritative.

### Camera (`Game::updateCamera`, `game.cpp:230`)

- Third person default: `dist = 22`, `pitch = 0.42`, wheel changes dist in `[6, 48]`.
- Auto-recentres behind the player after `1.5 s` in a car or `0.6 s` on foot, with
  exponential follow rates `2.2` / `3.2`.
- Look-ahead while driving: `min(13, 4 + |speed| * 0.35)` metres.
- First person (`cam.firstPerson`, toggled by V):
  - eye height `1.6 m` on foot (+ jump height) and `1.15 m` in a car,
  - eye 0.15 m forward of the position,
  - own body/car is not drawn (`buildBoxes`), so the view is clean.
- `addLook` scales mouse by `0.0032` yaw / `0.0022` pitch, clamps pitch to `[0.05, 1.35]`.

### Movement numbers

- On foot: walk `4.6 m/s`, sprint `8.6 m/s`; facing lerps at `15/s`.
- Jump: `HOP_SPEED = 6.5`, `HOP_GRAVITY = 18` → ~1.17 m peak (`math.h:28`).
- Health regenerates `0.55 hp/s` up to 100.
- Space is both jump and handbrake; `updatePlayer` only consumes the jump when `!inCar`.
- Player radius `PLAYER_R = 0.55`.

---

## 6. World generation

`src/game/world.h` / `world.cpp`.

### Constants

| Constant | Value | Meaning |
| --- | --- | --- |
| `CELL` | 64 m | city grid cell |
| `ROAD` | 20 m | road width inside a cell |
| `CHUNK_CELLS` | 4 | cells per chunk side |
| `CHUNK` | 256 m | chunk size |
| `LOAD_R` | 2 | load 5×5 chunks around player |
| `LANE` | 4.4 m | traffic lane offset |
| `MAP_HALF_CHUNKS` | 10 | 20 chunks across |
| `MAP_HALF_SIZE` | 2560 m | half map; full map 5120 m |
| `BEACH_W` | 64 m | beach band (one cell) |
| `BEACH_SLOPE` | 0.2679 | tan(15°) |
| `BEACH_TILE` | 4 m | sand tile |
| `SEA_Y` | `-64 * 0.2679 ≈ -17.15 m` | sea level |

Note: `world.h` has a stale comment saying sea level is "about -10.7 m". The formula and
tests use `SEA_Y`, so the real value is ≈ -17.15 m.

### Streaming

- `World::updateChunks(px, pz)` recomputes the player's chunk; if unchanged, returns.
- Ensures chunks in `[-2..2]²`, then erases chunks farther than `LOAD_R + 1` (3) in either
  axis. So roughly 5×5 loaded, 7×7 retained briefly.
- `forceChunksNow` clears `lastChunkKey_` and streams immediately (spawn/respawn/join warp).
- `World::setSeed(seed)` clears all chunks and regenerates deterministically.
- Seed is persisted in `map.cfg`; first run chooses `std::random_device`.
- Chunk key is `((int64_t)cx << 32) ^ (uint32_t)cz`.
- Chunk generation uses `Rng(hashSeed(cx, cz) ^ (seed * 0x85EBCA6B))`, deterministic
  mulberry32.

### Chunk contents

- Outside map: one water box at `SEA_Y - 0.5`.
- Chunks near the edge (`edgeDist < BEACH_W + CHUNK*0.8`) are "partial":
  - beach strips along each map edge, tilted by `atan(BEACH_SLOPE)` and stretched by
    `1/cos(angle)` so the horizontal footprint is exactly 64 m;
  - 16 m corner tiles where strips do not meet;
  - road is laid per cell instead of one chunk-wide slab.
- For each of the 16 cells:
  - centre lines on the cell's two grid lines, shortened by 0.56 m so overlapping line
    tops never z-fight;
  - raised sidewalk block `44×44 m`, 0.16 m high;
  - inner lot `36×36 m` at 4 m inset.
  - 15% chance of a park: grass slab + 3–8 trees (trunk + leaf box, sometimes a second
    leaf box).
  - otherwise buildings: random 1/2/4 lot split, 0.5–2.2 m inset, height
    `5.5 + rng*rng*32` (12% tall: `36 + rng*34`), rooftop box 55% if height > 12, antenna
    if tall. Walls use style `1` so the shader draws windows.
  - two streetlights at opposite block corners (pole 5.6 m + lamp arm).
- Collision is axis-aligned building footprints (`Chunk::boxes`), tested by
  `World::hitsBuilding(x, z, r)` against the 3×3 chunk neighbourhood. Road, sidewalks,
  parks, beach and water do not collide.

### Ground height

```cpp
if (!inMap(x,z)) return SEA_Y;
d = min(MAP_HALF_SIZE - |x|, MAP_HALF_SIZE - |z|);
return d >= BEACH_W ? 0 : -(BEACH_W - d) * BEACH_SLOPE;
```

Everything inland is flat at y=0. The beach is one continuous 15° slope down to the sea.
Cars and people sit on this height; leaving the map triggers drowning.

### Map edge

- `World::inMap` is `[-2560, 2560)` on both axes.
- `edgeDist` is distance to nearest edge.
- Traffic and spawns avoid the beach band; cops can be anywhere valid.
- Walking/driving outside the map calls `wasted()` and sets `bustedText = "DROWNED"`.

---

## 7. Vehicle catalog and physics

### Catalog (`VEHICLES[16]`, `game.cpp:78`)

| # | id | Label | Max m/s | MPH | Weight | Seats* | Bike | Fixed colour |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | `van` | BOX VAN | 30 | 67 | 21 | 2 | no | — |
| 1 | `sedan` | SEDAN | 40 | 89 | 40 | 2 | no | — |
| 2 | `sport` | SPORTS CAR | 68 | 152 | 21 | 2 | no | — |
| 3 | `super` | SUPERCAR | 96 | 215 | 7 | 2 | no | — |
| 4 | `hatch` | HATCHBACK | 36 | 81 | 36 | 2 | no | — |
| 5 | `pickup` | PICKUP | 34 | 76 | 18 | 2 | no | — |
| 6 | `suv` | SUV | 42 | 94 | 24 | 2 | no | — |
| 7 | `taxi` | TAXI | 39 | 87 | 22 | 2 | no | yellow |
| 8 | `bike` | STREET BIKE | 72 | 161 | 6 | 2 | yes | — |
| 9 | `blackbird` | BLACKBIRD | 134.1 | 300 | 2 | 2 | yes | near-black |
| 10 | `coupe` | COUPE | 40 | 89 | 14 | 2 | no | — |
| 11 | `muscle` | MUSCLE | 68 | 152 | 10 | 2 | no | — |
| 12 | `dirtbike` | DIRT BIKE | 72 | 161 | 9 | 2 | yes | — |
| 13 | `police` | POLICE CRUISER | 40 | 89 | 0 | 2 | no | white |
| 14 | `police_suv` | POLICE SUV | 42 | 94 | 0 | 2 | no | white |
| 15 | `police_bike` | POLICE BIKE | 72 | 161 | 0 | 2 | yes | white |

\* Seats come from `Game::seatCount()` (`game.cpp:210`), which always returns
`CAR_SEATS = 2`; `VehicleDef` no longer carries a seat count. Police vehicles have weight
0 so they are never picked as random traffic. The Blackbird is a fixed black 300 mph bike
parked near the spawn point.

`pickVehicle()` uses weighted random over all 16 (total weight 230). `vehicleIndex(id)`
returns the index or 1 (sedan) if unknown. `applyVehicleColor` uses fixed colour for
`fixed` vehicles, bike palette for bikes, car palette otherwise.

### Handling (`Game::updatePlayer`, `game.cpp:779`)

- Throttle > 0.08: `accel = def.accel * (1 - clamp(|v| / def.accelFall, 0, 0.82))`.
- Reverse/brake < -0.08: if moving forward > 1.5 m/s, brake at 34 m/s²; else reverse at
  `max(12, def.rev)`.
- Coast drag: `v *= exp(-0.55 dt)`.
- Rolling resistance: subtract `(0.9 + |v| * 0.035) dt` toward zero.
- Handbrake: `v *= exp(-3.4 dt)`.
- Speed clamp `[-rev, max]`.
- Steering:
  - `grip = clamp(|v|/6, 0, 1)`;
  - `rate = 0.62 * def.steer * grip * (1 - clamp(|v|/def.steerFall, 0, 0.42))`;
  - handbrake multiplies rate by 1.5;
  - `understeerScale` cuts rate when lateral demand exceeds tyre grip;
  - `angle -= steer * rate * dt * sign(v)`;
  - visual steering wheel lerps at `5/s`.
- Tyre grip: car 22 m/s², bike 18, handbrake 55% (0.55 multiplier).
- Lateral slide (`stepLateral`): handbrake + speed > 8 adds `steer * speed * 0.35 dt`;
  decays by `exp(-grip * 0.12 dt)`.
- Position: forward speed plus lateral slide; axis-separated building collision; on hit,
  speed reverses to `-24%`; above 12 m/s applies player damage `0.45 * speed` and car
  damage `0.85 * speed`, possibly wrecking/exploding.
- Suspension:
  - damped spring `K=60`, `C=11`;
  - longitudinal accel causes pitch, lateral accel causes roll, scale `0.004`;
  - terrain slope adds `atan(slopeFwd)` pitch and `atan(slopeSide)` roll;
  - clamped to ±0.25 rad;
  - wheels stay on the ground, body tilts around a pivot 0.65 m above ground.
- Wheel spin: `speed / 0.28` rad/s, wrapped to 2π; spokes use this pitch so they visibly
  rotate.
- Bike wipeout:
  - only bikes, at ≥ 90% top speed, ≥ 95% steering lock, lateral accel ≥ 20 m/s²,
  - **and** full lock sustained for > 0.4 s, **and** `bikeCalm <= 0` (1.5 s grace after a
    crash);
  - result: `wasted()` with `bustedText = "WIPED OUT"`.
- Collisions with traffic/parked/cops/remotes use circle push-out and impact damage.
  Traffic above 9 m/s impact gets damaged; cops hit above 9 m/s adds a crime.
- Running over a pedestrian within 3.1 m at > 5 m/s kills them.

### Exiting/entering (`Game::toggleCar`, `game.cpp:416`)

- Exit: tries 4 side offsets at 3.2 m, picks the first non-building spot; falls back to the
  car centre. Online, the host parks the car (or promotes a passenger) and broadcasts
  occupancy; the local `s.parked` cap is 64.
- Enter: `nearestCar`/`nearbyVehicle` within 5.5 m, considering traffic, parked cars, and
  remote drivers. Empty cars make you the driver; a car with a driver offers seat 1.
  Guests send `'e'` and wait for the host; the host broadcasts `'o'`.
- If the target is a network traffic car and we are a guest, send `'j'` to the host before
  removing it locally.
- Seats are enforced: a full two-seat car refuses a third occupant.

---

## 8. Player, combat, police, economy

### Shooting (`Game::shoot`, `game.cpp:586`)

- Cooldown 0.13 s.
- Ray from camera eye through camera forward to y=1.1 plane; fallback 120 m if parallel.
- Bullet spawns 1.6 m ahead, speed 140 m/s, life 0.9 s, y=1.15.
- Network: `'f'` packet with origin and direction.
- Bullet update steps 0.5 m; wall hit spawns debris; hits:
  - traffic radius 2.0 → 50 damage,
  - ped radius 0.85 → kill,
  - cop radius 2.2 → remove, `crime(2)`, +250 score.
- `Bullet::ghost` exists and is checked but is never set true (dead field).

### Police (`updateCops`, `spawnCop`, `updateWanted`)

- Wanted 0–5; heat threshold `9 + 2.4 * wanted` seconds.
- If seen, heat is topped up; if unseen, heat drains and loses one star at a time.
- `s.seen` drives the HUD "PURSUIT" / "SEARCHING".
- Cop cap = `maxWanted + 2`, spawn cooldown `max(0.55, 1.8 - 0.2*maxWanted)`.
- Spawn 110–320 m away at wanted ≥ 4, else 170–430 m; 75% police cruiser, 25% police SUV.
- Max speed `21 + 2.6*wanted`.
- Sight: range `155 + 12*wanted`, forward dot ≥ 0.22 (unless within 7 m), building LOS.
- Lost target: search around last seen position with random wander points.
- Bust: within 4 m and LOS → `busted()` (2.4 s, respawn).
- `leaving` cops drive away for 9 s or until > 700 m; any cop > 950 m is erased.
- Host picks a focus target among local + remote wanted players (highest wanted, sticky
  `s.copFocus`), spawns cops for remote players too.
- Guest cops are host-mirrored; guest still checks bust distance locally.

### Damage, death, respawn

- `wasted()`: 2.6 s, ragdoll, `bustedText="WASTED"`.
- `busted()`: 2.4 s, `bustedText="BUSTED"`.
- `respawnPlayer()`: 60–260 m away snapped to the 64 m grid, clears car/cops/bullets/
  particles/ragdolls/wanted/heat, forces chunks, ignores anti-cheat for 1.5 s, resets
  camera yaw, flashes "BACK ON THE STREETS".
- Drowning at map edge uses `wasted()` and changes text to "DROWNED".
- Health and car HP regenerate? Health does (0.55/s); car HP does not.

### Economy/score

- +25 jack a car, +10 kill a pedestrian, +25 destroy traffic, +250 kill a cop.
- Score is saved as money; `best` tracks the maximum.
- No cheats/menus for money.

### Effects

- `Particle`: gravity 24, bounces at y=0.12 with 0.35 restitution and friction.
- `Ragdoll`: six boxes, gravity 23, 2.8 s life, max 24 ragdolls.
- `Stain`: blood decals, max 70, only drawn within 320 m.
- Car explosions spawn three particle bursts (fire, smoke, sparks).

---

## 9. Traffic and pedestrians

### Traffic model (`Traffic`, `makeTrafficCar`, `updateTraffic`, `trafficPos`)

- Each car lives on a directed grid edge: current node `(i,j)` to next node `(ni,nj)`,
  parameter `t ∈ [0,1]`.
- Position = linear interpolation along the edge, plus a lane offset `LANE=4.4 m`
  perpendicular to travel, blended in/out near the endpoints with `smoothstep01` over
  `min(t, 1-t)/0.16`. This makes cars drift into the correct lane at intersections.
- Yaw = `atan2(dx, dz)` of the edge.
- At `t >= 1`: advance node, choose a random new direction from the 3 non-U-turn options.
- `spd` is chosen from the vehicle's `spdMin..spdMax` on spawn.
- `stun` freezes movement briefly after a collision (0.5 s on foot contact, 0.65 s on car
  contact).
- Spawn:
  - baseline target 26 cars;
  - host with N clients: `min(46, 26 + N*8)`;
  - spawned 120–420 m from a random anchor (player on host, plus remotes);
  - 40 attempts to find a valid distance, then fallback.
- Despawn when > 470 m from every anchor, outside the map, or within `BEACH_W + 4` of the
  edge.
- No car-to-car collision, no traffic lights, no following distance, no honking. Cars can
  overlap each other.
- `trafficPos` returns `wx/wz/wyaw` for network cars instead of grid interpolation.

### Pedestrians (`updatePeds`)

- 70 peds kept alive, spawned 24–190 m from the player, outside the beach.
- Wander with random direction changes every 0.8–2.6 s.
- When wanted > 0 and within 26 m, they flee at 4.8 m/s.
- Move with building collision; reverse direction if blocked.
- Removed when dead or > 300 m away; immediately replenished.
- Peds are **not networked**; each player sees their own crowd.

### Traffic damage/network

- `damageTrafficCar` clamps damage 0–200, tracks HP 0–100.
- Guest hitting a host car sends `'d'` with 1–60 damage; host applies it.
- Destroyed car explodes, +25 score if by player.
- Host broadcasts traffic/cops in `'w'` snapshots; guests mirror them.

---

## 10. Rendering (`renderer.cpp`)

- raylib `Camera3D`, perspective, fov 55°, sky `{163,190,214}`.
- Custom GLSL 330 shader:
  - vertices are already world-space; `mvp` uniform only;
  - fog mixes to sky colour over `150..430 m` using distance from `eyePos`;
  - style-1 boxes get a procedural window grid on vertical faces (UV.x > 0.5),
    deterministic from world x/z/y.
- Geometry is built as triangles in a single mesh per chunk:
  - 6 faces × 2 triangles per box;
  - `WHEEL_STYLE=7` boxes become 14-segment cylinders (tyre) with side caps and spokes
    rendered as separate boxes;
  - faces are reverse-wound because the face table is inward-wound; back-face culling
    removes interiors and coplanar bottoms;
  - simple directional light `(0.43, 0.80, 0.42)` with `shade = 0.6 + 0.4 * N·L`.
- Chunk meshes are cached by chunk key and uploaded once.
- Dynamic boxes (cars, peds, bullets, particles, stains) are rebuilt into one mesh every
  frame and uploaded every frame.
- Shadows are thin boxes at one of 12 pseudo-random heights (`0.06 + layer*0.009`) to
  avoid z-fighting between overlapping shadows.
- First person hides the local car/body.
- All wheels/hubcaps use disc geometry; hubcap + spoke boxes make rotation visible.
- Cars are assembled from ~20 boxes (body, cabin, roof, lights, bumpers, mirrors,
  wheels, hubcaps, spokes), bikes from a smaller custom set.
- Cop cars add a flashing red/blue bar and a dark side stripe.

Potential issue: `Renderer::chunkMeshes_` is keyed only by chunk coordinates. If
`world.setSeed()` replaces the world with a different city but the same chunk keys (for
example when a guest joins a host with a different seed), old meshes are **not**
invalidated and can be displayed until the player moves far enough for chunks to unload.
This is a real visual bug to fix.

---

## 11. UI (`ui.cpp`)

### HUD

- Health bar top-left with colour thresholds.
- Five wanted stars; filled stars flash when seen; "PURSUIT"/"SEARCHING" label.
- Current radio station name.
- Online status pill (centre top) while online/connecting.
- Minimap top-right, 150 m range, roads/buildings/traffic/cops/remotes/player arrow.
- Money under minimap.
- Vehicle label + speed (km/h or mph) bottom-right.
- "[E] JACK <label>" prompt when a car is within 5.5 m.
- Centre flash message with shadow.
- First-run control hints for 14 s.
- Crosshair with shadow.
- Remote name tags with HP bars, culled when behind camera.
- Full-screen BUSTED/WASTED overlay.

### Menus

- Pause (P): speed units KM/H vs MPH, stats (name, playtime, money, best, online/block),
  Resume, Online Menu, Reset Stats (two-click confirm with 4 s timeout).
- Online lobby (M): name field, Host Game, room-code field + Join, status, room code with
  Copy, joined count `N / 7`, Leave Room, help text.
- Help (F1): control list.
- Chat (T): 80-char input, 7-line history with 14 s fade.
- Text entry: name max 14, room code max 5 alphanumeric uppercased, chat max 80.

### Touch

- Enabled automatically on first touch.
- Left virtual stick, right drag look, FIRE, CAR, RUN, RADIO, CHAT.
- No touch button for jump or first person.

---

## 12. Audio (`radio.cpp`)

- 44.1 kHz, 32-bit float, mono `AudioStream`, 1024-frame buffers.
- 4 stations: OFF, SYNTH (triangle), ROCK (square), CHILL (sine).
- 40-voice synth; each note has attack 12 ms and a `(1-t)^1.6` decay; master gain 0.9 and
  hard limiter at ±0.95.
- Each station has a beat period, root note, volume, and 8-note pattern (semitone offsets).
- Extra bass every 4th step and octave sparkle every odd step.
- No engine, gun, siren, footstep, or impact sound effects.

---

## 13. Networking

### Transport (`net_p2p.cpp`)

- PeerJS Cloud signaling: `wss://0.peerjs.com/peerjs?key=peerjs&id=...&token=...&version=1.5.4`.
- Host peer id: `gta6-fanmade-<ROOMCODE>`.
- Guest peer id: `gta6-fanmade-p-<18 random chars>`.
- Room codes: 5 chars from `ABCDEFGHJKLMNPQRSTUVWXYZ23456789` (no I/O/0/1).
- Host accepts up to `NET_MAX_PLAYERS - 1 = 7` guests.
- WebRTC config: `stun:stun.l.google.com:19302`; optional TURN from
  `GTA6_TURN_URL`, `GTA6_TURN_USERNAME`, `GTA6_TURN_PASSWORD` (scheme added if missing).
- Reliable, ordered binary data channel named `gta6-game`.
- Signaling JSON messages: `OPEN`, `OFFER`, `ANSWER`, `CANDIDATE`, `LEAVE`, `HEARTBEAT`,
  plus PeerJS `ID-TAKEN`, `EXPIRE`, `ERROR`.
- Heartbeat every 5 s while registered.
- Thread-safe via `std::recursive_mutex`; events are queued and drained by `Net::poll()`.
- `NetEvent::Kind`: Ready, Connected, Disconnected, Received, HostLost, Failed.
- Host assigns numeric peer ids starting at 1; guest sees host as peer 0.
- Broadcasts only reach connected + verified peers; `sendTo` reaches unverified peers so
  the handshake can happen.

### Protocol (`net.h`)

Little-endian `ByteWriter`/`ByteReader`: u8/u16/u32/f32/str(max 400)/color(rgb bytes).
`str` length is u16. `writeU32At` patches a sender id in place for relay.

Constants:

| Constant | Value |
| --- | --- |
| `NET_HZ` | 15 |
| `NET_WORLD_HZ` | 7 |
| `NET_WORLD_RANGE` | 320 m |
| `NET_COP_RANGE` | 520 m |
| `NET_MAX_PLAYERS` | 8 |
| `NET_PROTOCOL_VERSION` | 7 |
| `NET_HANDSHAKE_TIMEOUT` | 5 s |

### Handshake

- Guest on `Connected` sends `'V'` = protocol u8 + game version string.
- Host:
  - keeps peer in `netPendingAge`; if no valid `'V'` within 5 s, disconnects and flashes
    "PLAYER REMOVED: OUTDATED GAME";
  - if protocol mismatches, sends `'X'` with a human-readable reason, disconnects;
  - if accepted, `setVerified(peer)`, sends `'A'` = protocol + version, then `admitPeer`.
- Guest:
  - ignores all packets except `'A'`/`'X'` until accepted;
  - 5 s timeout → `rejectJoin` with "Host did not answer. Both players need v...".
- Host drops any packet from an unverified peer except `'V'`.
- `admitPeer` sends `'i'` (assigned id + map seed), current state, a full world snapshot,
  and a `'p'` warp near the host.
- Guest applies the host's map seed via `world.setSeed(mapSeed)`.

### Packet types

Every packet starts with a type byte. Most include a u32 sender id at offset 1 (zero when
sent by a guest, rewritten by the host when relaying).

| Type | Direction | Payload |
| --- | --- | --- |
| `V` | guest → host | protocol u8, version str |
| `A` | host → guest | protocol u8, version str |
| `X` | host → guest | reason str |
| `s` | both, relayed | sender u32, name str, colour rgb, x, z, angle, inCar u8, carAngle, carType u8, carColour rgb, hp u8, wanted u8, busted u8, carId u32, seat u8 (255 = on foot), passengerId u32 (driver's seat 1) |
| `f` | both, relayed | sender u32, x, z, dirX, dirZ |
| `w` | host → guests | seq u32, carCount u8, cars..., copCount u8, cops..., parkedCount u8, parked... |
| `e` | guest → host | sender u32, carId u32, seat u8 (enter request) |
| `x` | guest → host | sender u32, carId u32, seat u8 (exit request) |
| `o` | host → guests | carId u32, driver u32, passenger u32, x, z, yaw, veh u8, colour rgb, hp u8 |
| `c` | guest → host | sender u32, wanted u8 |
| `k` | guest → host | sender u32, cop id u32 |
| `j` | guest → host | sender u32, traffic id u32 |
| `d` | guest → host | sender u32, traffic id u32, damage u8 |
| `h` | both, relayed | sender u32, name str, text str |
| `b` | both | peer id u32 (leave) |
| `p` | host → guest | x, z (spawn warp) |
| `i` | host → guest | client id u32, map seed u32 |

`'w'` car entry: `id u32, x f32, z f32, yaw f32, r u8, g u8, b u8, hp u8, veh u8`.
`'w'` cop entry: `id u32, x f32, z f32, angle f32, leaving u8, veh u8`.
Caps: 46 cars, 20 cops per snapshot.

### Runtime behavior

- Host sends own/remote player state at 15 Hz (`sendState`), world at 7 Hz (`sendWorld`).
- Guest sends state at 15 Hz after acceptance; host relays `'s'` to other guests with the
  sender id rewritten.
- Remote players interpolate at `1 - exp(-13 dt)`, snap if > 90 m, and are dropped after
  6 s without a state.
- Guest world:
  - `applyWorld` upserts net cars/cops, removes those missing for > 3 snapshots;
  - `applyGuestWorldTick` interpolates at `1 - exp(-11 dt)`, snaps if > 70 m (cars) or
    80 m (cops), estimates speed for animation;
  - `guestCops` checks local bust distance and sets `s.seen`.
- Guest actions:
  - shooting → `'f'`;
  - wanted changes → `'c'`;
  - jacking a net car → `'j'` then removes locally;
  - killing a net cop → `'k'`;
  - damaging net traffic → `'d'`.
- Host relays `'s'`, `'f'`, `'h'`; handles `'c'`, `'k'`, `'j'`, `'d'`, `'b'`.
- `'b'` removes a remote and is rebroadcast.
- Host leaving → guests get `HostLost`, leave the room, and return to single-player.
- Guest leaving → host removes remote and tells everyone.
- On leaving, `leaveNet` sends `'b'`, stops net, restores the local map seed, removes net
  entities, and (if guest) refills local traffic to 26.

### Anti-cheat (`antiTick`, `antiBan`)

Client-side guard active only while online, after a 1.5 s grace:

- HP must stay within `[-0.01, 100.5]`; score finite.
- Single-frame score gain > 2000 → ban.
- Score gain > 100,000 in a rolling 5-minute window → ban.
- Position jump > 12 m while not busted → ban (teleport).
- Car speed > `max(48, def.max * 1.05 + 4)` → ban.
- Wanted increase > 2 in one tick → ban.
- Wanted dropping from ≥ 2 to 0 without a busted state → ban (guarded by `antiSync` after
  respawn).
- Ban writes `online_block.cfg` for `ANTI_BLOCK_MS = 5 minutes`, restores HP/score/wanted
  to the last synced values, leaves the room, and shows "CHEAT DETECTED - ONLINE BLOCKED".
- This is local-only and trivially bypassed by deleting the file; it is not server
  authority.

### Known networking limitations

- Host-authoritative but no rollback/prediction; 15 Hz + lerp is fine for co-op, not
  competitive.
- `'w'` includes a sequence number but the guest ignores it, so out-of-order snapshots
  are applied as if fresh.
- Traffic/cops are host-simulated; pedestrians and bullets are local-only (shots are
  events, not synchronized projectiles).
- v1.4.0 adds a stable car id, driver/passenger seats, and host-side occupancy authority.
- Exited cars are kept as `Parked` entries (with ids) and mirrored to guests in `'w'`.
- Traffic now follows the car ahead, stops at red lights, and prefers going straight, but
  there is still no intersection reservation or collision response between traffic cars.

---

## 14. Persistence

`configDir()` (`math.cpp:52`):

| Platform | Path |
| --- | --- |
| Windows | `%APPDATA%\GTA6AI`, fallback `%USERPROFILE%\GTA6AI` |
| macOS | `~/Library/Application Support/GTA6AI` |
| Linux | `$XDG_DATA_HOME/gta6ai`, fallback `~/.local/share/gta6ai` |
| Override | `GTA6_CONFIG_DIR` environment variable |
| Android | `setConfigDirOverride(app->activity->internalDataPath)` via `GetAndroidApp()` in `main()` |

Files:

| File | Contents |
| --- | --- |
| `stats.cfg` | `v=2`, `playtime`, `money`, `best`, `created`, `updated` (epoch ms) |
| `settings.cfg` | `units=kmh` or `units=mph` |
| `name.txt` | player name |
| `map.cfg` | `v=1`, `seed=<uint32>` |
| `online_block.cfg` | epoch milliseconds until online is blocked |

Behavior:

- `STATS_VERSION = 2`, `MAP_VERSION = 1`.
- Saves with wrong version, zero playtime, or missing/invalid data reset to zero.
  (`loadStats` writes a fresh file; `reset` flag tells the UI.)
- Stats autosave every 5 s while playing, on pause (`saveNow`), and on exit.
- Money loads into `s.score` on construction and seeds the anti-cheat baseline.
- Map seed is created once with `std::random_device` and reused forever unless the file is
  deleted or invalid.
- Player name is generated as `PLAYERnn` on first run.
- No player position, parked cars, or traffic state is saved.

---

## 15. Profanity filter (`profanity.cpp`)

- Name filter is strict: strong list + exact list + leet normalization + suffix rules,
  with a large safe-word list (`classic`, `assassin`, `Scunthorpe`, etc.).
- Chat filter only blocks identity-based slurs; ordinary profanity is allowed.
- Names: max 14 chars, alphanumeric + `_ - . space`; profane names are replaced with
  `*` of the same length.
- Chat: control characters become spaces, whitespace collapsed, max 80 chars; blocked
  messages are masked.
- Four normalization modes handle `@`, `*`, leet digits, and symbols.

---

## 16. Tests and CI

### `tests/selftest.cpp`

Deterministic checks (no window, uses temp config dir via `GTA6_CONFIG_DIR`):

- math: clamps, angle wrap, segment distance, seed determinism, RNG sequence.
- world: 5×5 streaming, deterministic chunks, building collision, road clear, chunk keys.
- vehicles: exact MPH for all 16, id→index mapping, Blackbird fixed black/bike, speed text.
- profanity: clean/profane/leet/empty/chat cases, length limit.
- serialization: all byte types, malformed reader, `writeU32At`, protocol constants, room
  codes.
- stats: round-trip, zero-playtime reset, legacy reset, settings, name, playtime format,
  online block.
- game: Blackbird parked at spawn, 240 frames walking finite, 900 frames Blackbird driving
  finite/accelerates/top-speed cap, traffic ≥ 26, world streamed, shooting finite, reset
  stats.
- version: `GAME_VERSION == "1.5.3"`, current protocol accepted, 1 and 0 refused.
- occupancy: every vehicle reports `CAR_SEATS = 2`, `NO_OCCUPANT` is distinct from the
  host id, entering makes the local player driver, and exiting leaves a parked car.
- traffic: light cycle phases (NS/EW green, yellow, all red), following distance, and
  straight-preference turns.
- money carry-over into score and anti-cheat baseline.
- map: same seed same chunk, map bounds, open-water chunk.
- rotation: yaw-only equivalence, roll, hop start/peak/land, bike wipeout matrix.
- beach: flat inland, sea at edge, 20 m slope, 15°, tilted edge tiles, suspension settle.
- traction: handbrake slide, slide fade, understeer.
- seats/first person: all 16 vehicle types are two-seaters; V toggle.
- beach traffic: tile footprint and road clearance.

Run with `ctest --test-dir build -C Release --output-on-failure` or `gta6_selftest`.

### `tests/p2p_smoke.cpp`

Opt-in live test (`-DGTA6_BUILD_P2P_SMOKE_TEST=ON`): hosts a room, joins from a second
`Net`, waits for both `Connected` events, then exits. Requires outbound Internet and the
PeerJS cloud.

### CI (`.github/workflows/build.yml`)

- Matrix: `windows-latest`, `ubuntu-24.04`, `macos-14`.
- Installs Linux GL/X11/audio/OpenSSL dev packages; installs OpenSSL static via vcpkg on
  Windows; installs `openssl@3` via Homebrew on macOS.
- Configure, build Release parallel 2.
- Runs CTest with `continue-on-error: true` (a failing self-test does **not** fail CI).
- Uploads `gta6.exe` or `gta6` as artifacts on non-PR runs.
- `mobile.yml` separately builds the Android APK and unsigned iOS IPA.

### Mobile packaging

- Android (`mobile/android/`) is a native raylib 5.5 Gradle/CMake project for API 24+,
  `arm64-v8a`, `armeabi-v7a`, `x86_64`, and `x86` (the x86 ones for emulators and Intel
  Chromebooks), OpenGL ES 2. No ABI splits are configured, so `assembleRelease` produces
  one universal APK. It builds the same `gta6_core`, renderer, UI, audio, and `main.cpp`,
  but with `GTA6_ENABLE_NETWORK=OFF`.
- The Android CMake project passes `PLATFORM=Android` and
  `GRAPHICS_API_OPENGL_ES2`, includes the NDK `native_app_glue`, and forces
  `ANativeActivity_onCreate` into the final `libmain.so`.
- `renderer.cpp` selects a GLSL ES 100 shader when
  `PLATFORM_ANDROID`/`GRAPHICS_API_OPENGL_ES2` is defined; desktop builds keep GLSL 330.
- The Android config directory is `android_app::activity->internalDataPath`, obtained
  through raylib's `GetAndroidApp()`.
- Since v1.5.3 Android renders the 3D pass directly into the native surface: `main.cpp`
  calls `InitWindow(1, 0)` so raylib adopts the display size (the non-zero width keeps
  its orientation check landscape), while the HUD keeps its authored 720p layout by
  drawing through a uniform `uiScale()` matrix. Pointers, touch points, scissor rects,
  and world-to-screen name tags are converted between native and virtual space in
  `ui.cpp`. The custom immersive-sticky JNI path is disabled because
  `View.setSystemUiVisibility` must run on the Android UI thread; raylib's
  `AWINDOW_FLAG_FULLSCREEN` still hides the status bar.
- iOS (`mobile/ios/`) is a native C++/raylib 6.2 project: `KitBridge.m` owns the UIKit
  view, EAGL/GLES3 framebuffer, CADisplayLink loop, touch dispatch, and GameController
  input, while `rcore_ios.c` provides raylib's platform layer. `project.yml` declares a
  shared `GTA6AI` scheme so headless `xcodebuild -scheme` works in CI. It is packaged
  unsigned for AltStore, Sideloadly, or a developer certificate.
- `mobile.yml` produces `gta6ai-android-1.5.3.apk` and
  `gta6ai-ios-1.5.3-unsigned.ipa` on tag or manual runs.

---

## 17. Known gaps, bugs, and technical debt

Ordered roughly by remaining relevance.

### A. Seats, drivers, passengers — fixed in v1.4.0

- `seatCount()` now returns `CAR_SEATS = 2` for every vehicle.
- `PlayerCar` stores `id`, `driver`, `passenger`; `RemotePlayer` stores `carId`, `seat`,
  and `passengerId`.
- Occupancy is host-authoritative; guests send `'e'`/`'x'` and the host broadcasts `'o'`.
- Driver state (`'s'`) also carries the driver's passenger id, so a late joiner can tell
  whether seat 1 is free without waiting for an occupancy change.
- Driver exit promotes the passenger; disconnects are handled by `handlePeerLeft`.

### B. Exited cars persist — fixed in v1.4.0

- `Parked` entries have stable ids, are included in `'w'`, and are drawn by guests.
- The cap is 64 and only applies locally; parked cars are not persisted to disk.
- Entering a networked parked car sends `'e'`; the host removes it and broadcasts occupancy.

### C. Traffic quality — improved in v1.4.0

- Traffic lights use a 16 s north-south/east-west cycle and stop lines.
- Cars keep a following distance, brake smoothly via `spdNow`, and prefer going straight
  (62% straight preference).
- New traffic keeps 26 m of spacing so cars do not spawn into each other.
- Still missing: intersection reservation, collision response between traffic cars, lane
  changes, turn signals, honking, headlights/brake lights, and siren/gunfire reactions.
- Pedestrians remain local-only, and traffic density stays fixed.

### D. Rendering / performance

- Dynamic mesh is rebuilt and uploaded every frame.
- Chunk mesh cache is not invalidated when `world.setSeed()` changes (stale city after
  joining a host with a different seed).
- No frustum culling per chunk; every loaded chunk is drawn.
- No LOD; each building is a handful of boxes.
- Fog is shader-only, not matched by background geometry edges.
- `world.h` sea-level comment is stale (`-10.7` vs actual `-17.15`).

### E. Input/documentation drift

- README and F1 help omit V (first person), Space jump on foot, and all touch controls.
- README now lists Windows/Linux/macOS; only the CI build verifies macOS.
- `printHelp()` also omits V/jump/touch.
- Pause menu says "M opens online" while the lobby also opens with M; fine but duplicated.

### F. Networking/robustness

- No sequence validation for `'w'`; out-of-order snapshots jitter.
- No prediction/reconciliation for the local player.
- Host trust model; a modified client can send arbitrary state (anti-cheat is local only).
- Peds and projectiles are not shared; parked cars now are.
- `rebuildGuestWorld()` is an empty stub.
- `'j'` validation only checks the car is within 12 m of the remote; no seat/ownership
  check.
- `'d'` damage is capped at 60 per packet but not rate-limited.
- Chat sender id is computed but unused in `handleNetMessage('h')`; name is trusted from
  the packet (sanitized).
- `Net::sendToHost` uses `links.begin()`, which is fine for a guest with one link.
- Room code collision is handled by PeerJS `ID-TAKEN`; host must retry manually.
- `onlineStatus()` calls `blockedRemainingMs()` every frame while offline, which reads
  `online_block.cfg` from disk every frame (minor I/O waste).
- `Bullet::ghost` is dead code.
- `Game::resetWorld()` does not reset `cam.firstPerson`, `radioStation`, or `bikeCalm`
  (it resets `GameState` only; `cam` fields are partially reset).

### G. Gameplay/content gaps

- No missions, shops, garages, fuel, damage model per panel, or vehicle ownership.
- No day/night, weather, or lighting.
- No sound effects (engine, gun, siren, impacts, footsteps); radio only.
- No save/load of world position or owned vehicles.
- No localization; ASCII text only.

---

## 18. Feature request — implemented in v1.4.0

Requested:

> improve car traffic. also can u make all vehicles two seater so the first player that
> gets in it is the driver and if the driver gets out then the passenger becomes driver
> and also make it so when i get out my car it doesnt disappear for people in my server

v1.4.0 implements this request; the plan below is kept as the design record. All
vehicles now report `CAR_SEATS = 2`, occupancy is host-authoritative, and exited cars
persist as networked `Parked` entries.

### 18.1 Data model

Implemented in `game.h`:

```cpp
constexpr uint32_t NO_OCCUPANT = 0xFFFFFFFFu;
constexpr int CAR_SEATS = 2;

struct PlayerCar {
  ...
  uint32_t id = 0;             // stable car identity for networking/parking
  uint32_t driver = NO_OCCUPANT;
  uint32_t passenger = NO_OCCUPANT;
};

struct Parked {
  uint32_t id = 0;
  ...
  uint32_t driver = NO_OCCUPANT;
  uint32_t passenger = NO_OCCUPANT;
  bool net = false;            // mirrored from host
};

struct RemotePlayer {
  ...
  uint32_t carId = 0;          // which car they occupy
  uint8_t seat = 255;          // 0 driver, 1 passenger, 255 on foot
  uint32_t passengerId = NO_OCCUPANT;  // set on the driver's replicated record
};
```

`seatCount()` always returns `CAR_SEATS = 2`, so every vehicle behaves as a two-seater.
The local occupant id is the network player id: host/single-player is 0, guests are 1–7.

### 18.2 Enter/exit flow

Local host:

1. `toggleCar()` calls `nearestCar()` within 5.5 m, considering traffic, parked cars,
   and remote drivers.
2. If empty: become driver (`driver = localOccId()`, `passenger = NO_OCCUPANT`).
3. If occupied by a remote driver and seat 1 is free: become the passenger.
4. If full: flash "VEHICLE FULL" and stay on foot.
5. On exit: if the driver leaves and a passenger remains, the passenger is promoted to
   driver. If nobody remains, the car becomes a `Parked` entry with its existing id,
   colour, type, and damage.

Guest:

1. Send `'e'` (enter request) or `'x'` (exit request) with the car id and desired seat.
2. The host checks the car, seats, and current occupants, applies the change, and
   broadcasts `'o'`. A full-seat request gets an `'o'` back so the optimistic guest
   leaves the car instead of becoming a ghost passenger.
3. The host is authoritative for driver promotion and for creating the parked car.

Packet types as implemented in protocol 7 (the earlier `'P'`/`'R'` ideas were folded into
`'o'` and the `'w'` parked list):

| Type | Direction | Payload |
| --- | --- | --- |
| `e` | guest → host | sender u32, car id u32, desired seat u8 |
| `x` | guest → host | sender u32, car id u32, current seat u8 |
| `o` | host → all | car id u32, driver u32, passenger u32, x, z, yaw, veh u8, colour rgb, hp u8 |
| `w` (extended) | host → all | parked list appended so exited cars stay visible |
| `s` (extended) | both, relayed | car id u32, seat u8, driver's passenger id u32 |

`RemotePlayer` stores `carId`, `seat`, and (on the driver's record) `passengerId`, so
remotes are drawn in the right car and late joiners can tell whether seat 1 is free.

### 18.3 Keeping exited cars visible

Implemented flow:

1. `Parked` has a stable `id` from `nextEntId++`.
2. When the host driver exits, the host calls `parkCar()` and broadcasts `'o'` with both
   seats empty. The `'w'` snapshot also carries the parked list.
3. When a guest driver exits, it sends `'x'`; the host parks the car at the guest's last
   replicated position and broadcasts `'o'`. A guest passenger leaving only frees seat 1.
4. `'w'` includes up to 64 nearby parked cars. Guests create/update `Parked` entries from
   it and remove networked entries after three snapshots without them.
5. Guests render `Parked` entries exactly like the host. Entering one sends `'e'`, and the
   host removes it and broadcasts the new occupancy.
6. A guest clears its local parked list on the first `'w'` snapshot so it does not keep a
   duplicate of a car the host also sent. `applyParkedSnapshot()` also refuses to keep a
   parked ghost of the car the guest is currently sitting in.
7. `applyWorld()` ignores a traffic entry whose id matches the car the guest is driving, so
   a snapshot prepared just before the jack cannot spawn a duplicate driving alongside it.

Treating a parked car as a `Traffic` entry with `spd = 0` was rejected because it conflicts
with the grid traffic model; the dedicated `Parked` list is clearer.

### 18.4 Traffic improvements (suggested, incremental)

Implemented:

1. **Traffic lights**: a shared 16 s cycle (NS green 0–6, yellow 6–7, all red 7–8,
   EW green 8–14, yellow 14–15, all red 15–16). Cars stop at `t = 0.72` on the edge
   instead of creeping through the red.
2. **Car following**: each car looks for the nearest car ahead within a 2.4 m lateral
   corridor and lowers its target speed when the gap closes. `spdNow` smooths braking
   and acceleration.
3. **Straight preference**: 62% of cars continue straight through a node, which removes
   most of the old zigzag turning.
4. **Spawn spacing**: new traffic is placed at least 26 m from the nearest anchored
   player, so cars no longer spawn on top of each other.

Still open:

1. **Intersection reservation**: only one car per node at a time, or a short lock.
2. **Collision response**: push traffic cars apart and apply `stun`, not just to the player.
3. **Lane discipline**: keep right/left consistently, add turn indicators; make the lane
   blend longer than 0.16 of the edge.
4. **Despawn/spawn polish**: fade or scale cars near the 470 m boundary and prefer road
   cells.
5. **Density**: scale target count with time of day/area; add a "rush hour" multiplier.
6. **Reactions**: stop/yield for cops with sirens, swerve from gunfire, honk when blocked.
7. **Visuals**: headlights/taillights, brake lights, tyre smoke on handbrake.
8. **Network**: buffer out-of-order world snapshots; consider 10 Hz world / 15 Hz players.

### 18.5 Tests to add

Added to `tests/selftest.cpp`:

- every vehicle reports `CAR_SEATS = 2`;
- `NO_OCCUPANT` differs from the host id;
- local host id starts at 0;
- the spawn car is recognised as empty, entering makes the local player driver, and
  exiting leaves the car in `s.parked`;
- traffic-light phases for NS green/yellow, all red, and EW green/yellow;
- protocol 7 is accepted while protocols 0 and 1 are refused.

Networked enter/exit still needs a live two-client test because the self-test links with
`GTA6_ENABLE_NETWORK=0`.

### 18.6 Files touched

- `src/game/game.h` — `NO_OCCUPANT`, `CAR_SEATS`, `PlayerCar`/`Parked`/`RemotePlayer`
  occupancy fields, traffic helpers.
- `src/game/game.cpp` — `toggleCar`, `enterVehicle`, `parkCar`, `updatePassenger`,
  `updatePlayer`, `nearestCar`, `nearbyVehicle`, `sendState`, `sendWorld`, `applyWorld`,
  `applyParkedSnapshot`, `handleNetMessage`, occupancy/parking helpers, traffic update.
- `src/game/net.h` — protocol 7.
- `src/game/version.h`, `CMakeLists.txt` — version 1.4.0.
- `src/render/ui.cpp` — `[E] DRIVE`/`[E] RIDE` prompt, passenger HUD, help text.
- `src/main.cpp` — Android config dir and CLI help.
- `tests/selftest.cpp` — occupancy, parked persistence, traffic-light, and version checks.
- `README.md`, `CODEBASE_SUMMARY.md` — feature/build documentation.
- `mobile/android/`, `mobile/ios/`, `.github/workflows/mobile.yml` — Android APK and iOS
  sideload wrapper.

---

## 19. Suggested next steps

1. Build and run the self-test to confirm the baseline:
   ```powershell
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build --config Release --parallel 2
   ctest --test-dir build -C Release --output-on-failure
   ```
   On Windows with vcpkg, use the toolchain flags from §3.
2. Fix the stale chunk-mesh bug when the map seed changes (clear `Renderer::chunkMeshes_`
   on seed change, or include the seed in the mesh key).
3. Done in v1.4.0: two-seat occupancy and driver handoff (§18.1–18.2).
4. Done in v1.4.0: networked parked cars so exiting does not despawn the car (§18.3).
5. Done in v1.4.0: following distance, traffic lights, and straight-preference turns.
   Still open from §18.4: intersection locks, traffic collision response, and visuals.
6. Done: regression tests cover occupancy, parked persistence, and light phases.
7. Done: README/F1/CLI help updated and a macOS CI job added.

---

## Appendix A — Key code anchors

| Area | Location |
| --- | --- |
| Vehicle table | `src/game/game.cpp:78` |
| `seatCount` | `src/game/game.cpp:210` |
| Camera | `src/game/game.cpp:230` |
| Main update order | `src/game/game.cpp:281` |
| Enter/exit car | `src/game/game.cpp:416` |
| Shooting | `src/game/game.cpp:586` |
| Car physics | `src/game/game.cpp:779` |
| Traffic spawn/maker | `src/game/game.cpp:1049` |
| Traffic update | `src/game/game.cpp:1143` |
| Ped update | `src/game/game.cpp:1271` |
| Cop update | `src/game/game.cpp:1325` |
| Wanted/heat | `src/game/game.cpp:1581` |
| Busted/wasted/respawn | `src/game/game.cpp:1713` |
| Net send state | `src/game/game.cpp:2045` |
| World snapshot | `src/game/game.cpp:2083` |
| World apply | `src/game/game.cpp:2193` |
| Net message dispatch | `src/game/game.cpp:2897` |
| Anti-cheat | `src/game/game.cpp:3320` |
| Car mesh builder | `src/game/game.cpp:3496` |
| Dynamic boxes | `src/game/game.cpp:3674` |
| World constants | `src/game/world.h:19` |
| Chunk generation | `src/game/world.cpp:109` |
| Ground height | `src/game/world.cpp:103` |
| Shader | `src/render/renderer.cpp:19` |
| Chunk mesh cache | `src/render/renderer.cpp:323` |
| HUD | `src/render/ui.cpp:358` |
| Minimap | `src/render/ui.cpp:255` |
| Pause menu | `src/render/ui.cpp:496` |
| Lobby | `src/render/ui.cpp:590` |
| Touch controls | `src/render/ui.cpp:744` |
| Radio synth | `src/audio/radio.cpp:35` |
| Config dir | `src/game/math.cpp:52` |
| Stats load/save | `src/game/stats.cpp:120` |
| Net transport | `src/game/net_p2p.cpp:460` |
| Protocol constants | `src/game/net.h:12` |
| Selftest | `tests/selftest.cpp:416` |

## Appendix B — Protocol quick reference

```
u8 type
u32 sender (0 from guest; host rewrites on relay)
... payload
```

```
V  protocol:u8 version:str
A  protocol:u8 version:str
X  reason:str
s  sender:u32 name:str rgb:3 x:f32 z:f32 angle:f32 inCar:u8 carAngle:f32
   carType:u8 carRGB:3 hp:u8 wanted:u8 busted:u8 carId:u32 seat:u8 passengerId:u32
f  sender:u32 x:f32 z:f32 dx:f32 dz:f32
w  seq:u32 carCount:u8 [id:u32 x:f32 z:f32 yaw:f32 rgb:3 hp:u8 veh:u8]*
   copCount:u8 [id:u32 x:f32 z:f32 angle:f32 leaving:u8 veh:u8]*
   parkedCount:u8 [id:u32 x:f32 z:f32 yaw:f32 veh:u8 rgb:3 hp:u8]*
c  sender:u32 wanted:u8
k  sender:u32 copId:u32
j  sender:u32 carId:u32
d  sender:u32 carId:u32 damage:u8
e  sender:u32 carId:u32 seat:u8
x  sender:u32 carId:u32 seat:u8
o  carId:u32 driver:u32 passenger:u32 x:f32 z:f32 yaw:f32 veh:u8 rgb:3 hp:u8
h  sender:u32 name:str text:str
b  id:u32
p  x:f32 z:f32
i  clientId:u32 mapSeed:u32
```

## Appendix C — Tuning constants

| Constant | Value | Where |
| --- | --- | --- |
| `FOV` | 55° | `game.h:18` |
| `PLAYER_R` | 0.55 | `game.h:19` |
| `VEH_COUNT` | 16 | `game.h:20` |
| `CAR_SEATS` | 2 | `game.h:25` |
| `NO_OCCUPANT` | `0xFFFFFFFF` | `game.h:24` |
| `HOP_SPEED` / `HOP_GRAVITY` | 6.5 / 18 | `math.h:28` |
| `CAR_GRIP` / `BIKE_GRIP` | 22 / 18 | `math.h:49` |
| `HANDBRAKE_GRIP` | 0.55 | `math.h:51` |
| `BIKE_WIPEOUT_*` | 0.90 / 0.95 / 20 | `math.h:68` |
| `STEER_EASE` / `STEER_RESPONSE` | 0.62 / 5 | `game.cpp:17` |
| `SUSP_K` / `SUSP_C` | 60 / 11 | `game.cpp:21` |
| `SUSP_PITCH_PER_ACCEL` / `SUSP_ROLL_PER_ACCEL` | 0.004 / 0.004 | `game.cpp:23` |
| `SHADOW_HALF` | 0.004 | `game.cpp:26` |
| `NET_HZ` / `NET_WORLD_HZ` | 15 / 7 | `net.h:12` |
| `NET_WORLD_RANGE` / `NET_COP_RANGE` | 320 / 520 | `net.h:14` |
| `NET_MAX_PLAYERS` | 8 | `net.h:16` |
| `NET_PROTOCOL_VERSION` | 7 | `net.h:21` |
| `NET_HANDSHAKE_TIMEOUT` | 5 s | `net.h:22` |
| `ANTI_BLOCK_MS` | 5 min | `stats.h:10` |
| `STATS_VERSION` / `MAP_VERSION` | 2 / 1 | `stats.h:8` |

---

*End of handoff.*
