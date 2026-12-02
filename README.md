# GRAND THEFT OTOMATIC VI

Two self-contained versions, no build step and no dependencies to install:

| File | Version |
| --- | --- |
| `3d.html` | **Main game** — 3D WebGL2, infinite procedural city, collisions, wanted system, online PvP |
| `index.html` | 2D top-down version |

`3d.html` has the PeerJS library embedded, so it is a single portable file.

---

## Play locally

WebRTC (online play) and pointer lock need a secure context. From the folder
containing `3d.html`:

```sh
python -m http.server 8000
```

Then open:

```
http://localhost:8000/3d.html
```

Single-player works immediately. Online play needs the server (or any HTTPS host).

---

## Publish on GitHub Pages

The game files are at the repository root, so publishing is two steps:

1. In the repo: **Settings → Pages → Build and deployment**
   - **Source:** Deploy from a branch
   - **Branch:** `main`, folder `/ (root)` → **Save**
2. Wait for the deployment, then open:

```
https://lucas6228.github.io/gta6ai/3d.html
```

No API keys, accounts, database, or backend are required. HTTPS matters: browsers
only allow WebRTC / pointer lock on secure origins (GitHub Pages provides HTTPS).

---

## Online multiplayer

1. Both players open the **same deployed URL**.
2. Click **ONLINE** (bottom-left) or press **M**.
3. Enter a name, then **HOST GAME**.
4. Share the 5-character room code, or press **COPY INVITE LINK**.
5. Friends open the link (code pre-filled) or type the code and press **JOIN**.

Details:

- Up to **8 players** total (host + 7 guests).
- The **host relays** all traffic. If the host leaves or closes the tab, the room ends.
- New guests spawn next to the host, so you can find each other on the infinite map.
- **Synced:** player and car positions, health, shots / PvP damage, **traffic, and
  police cars**. The host simulates traffic and cops and broadcasts snapshots ~7×
  per second; guests render the same cars and cruisers, smoothly interpolated.
- **Host-authoritative police:** a guest's crimes and wanted level are sent to the
  host, which spawns cruisers near that guest and targets them. Guests still handle
  their own wanted countdown, busted checks and HUD locally.
- **Local to each player:** pedestrians, parked cars, particles, blood stains and
  score. Car and player collisions are resolved locally against the synced positions,
  so bumps feel instant; hard impacts still damage you.
- **Text chat:** press `T`, type, press `Enter`. Messages are masked locally, sent
  cleaned, re-checked by the host, and re-checked again on every recipient. `ESC`
  cancels. The last few lines stay on screen for 14 seconds.
- **Anti-cheat:** online rooms reject known cheat panels and watch for impossible
  state (teleporting, invalid health, impossible speed, impossible wanted jumps,
  and money gained faster than the game allows). A detection disconnects the room
  and blocks that browser from online play for **5 minutes** (stored in
  `localStorage` as `gto6_online_block`). The separate cheat userscript also
  disables every action while online.
- **Player names are filtered.** Names are checked in the lobby, in storage, on the
  wire, and when displayed above remote players. Profanity is masked with `*`
  (e.g. `fuck` → `****`) and common leetspeak / separator tricks are normalized.
  Chat uses the same filter, word by word.
- The world is deterministic from chunk coordinates, so every player sees the same city.
- PeerJS's free public signaling service is best-effort. A strict/symmetric NAT can
  prevent a direct connection (no TURN relay is bundled); try another network or a
  phone hotspot if a friend cannot join.

---

## Controls

| Input | Action |
| --- | --- |
| `W A S D` / arrows | Move / drive |
| Mouse | Look (click the game to capture the mouse) |
| Left click | Shoot |
| `E` | Enter / exit vehicle |
| `Shift` | Sprint |
| `Space` | Handbrake (in a car) |
| `T` | Text chat |
| `R` | Cycle radio station |
| Mouse wheel | Camera distance |
| `M` | Open / close online panel |
| `P` | Pause menu (resume, online, speed units) |
| `ESC` | Close chat / pause / online panel, release mouse |

The pause menu also has a **SPEED UNITS** setting: **KM/H** or **MPH**. The HUD
speedometer converts automatically and the choice is saved in `localStorage`.

### Controller

| Input | Action |
| --- | --- |
| Left stick | Move / steer |
| Right stick | Look |
| `RT` | Shoot |
| `A` | Enter / exit vehicle |
| `B` or `LT` | Sprint on foot / handbrake in a car |
| `Y` | Cycle radio |
| `X` | Text chat |

Plug in the controller before or during play; the game polls it every frame and
shows `CONTROLLER CONNECTED` when it appears.

### Mobile / touch

On a touch screen the game shows an on-screen stick, a look area, and buttons for
run, car, radio, chat and fire. Dragging the look area rotates the camera; dragging
the stick moves the player. The HUD and online/chat bars move above the controls.

---

## Gameplay systems

### Vehicle and player collisions

- Your car collides with **traffic, parked cars, police cars and remote players**
  (and their cars). Contacts push the bodies apart, so you cannot drive through them.
- Hard impacts above roughly **47 km/h (29 mph)** damage the player and throw sparks;
  damage has a short cooldown so one crash cannot drain all health in a single frame.
- **On foot**, cars are solid obstacles. Being clipped by a moving car hurts and
  pushes you aside, with a cooldown between hits.
- Traffic cars are briefly **stunned** by a collision before driving on.

### Wanted system

- Police use a **~155° vision cone**, a sight range that grows with the wanted level,
  and **line-of-sight** checks, so hiding behind buildings works.
- When a cop sees you it reports your **last-known position** and gives chase.
- If you break line of sight, cops drive to that last-known spot, then **search**
  nearby while the wanted meter only decays when nobody can see you.
- Losing all stars makes surviving cops **leave the area** instead of vanishing.
- Committing another crime while police are searching re-alerts them immediately.

### Vehicles

Traffic is a mix of six vehicle types, each with its own top speed,
acceleration, handling and collision size:

| Vehicle | Top speed |
| --- | --- |
| **BOX VAN** | 67 mph |
| **SEDAN** | 89 mph |
| **SPORTS CAR** | 152 mph |
| **SUPERCAR** | 215 mph |
| **STREET BIKE** | 161 mph |
| **BLACKBIRD** | 300 mph |

- The **BLACKBIRD** is an all-black bike. One is always parked near the start,
  and a few more can appear in traffic at random.
- Slow vans and fast sports cars share the roads, so traffic has a real speed range.
- Bikes have two wheels and a visible rider; cars have four wheels.
- The HUD shows the name of the vehicle you are driving.

### Driving and vehicles

- Throttle, braking and reverse are separate: `W` accelerates and `S` brakes while
  moving forward, then reverses once stopped.
- Speed-sensitive steering makes fast vehicles less twitchy; the handbrake
  (`Space` / `LT` / gamepad `B`) scrubs speed and tightens turns.
- Cars have four visible wheels and bikes have two; the front wheel(s) turn with
  the steering input.
- Player vehicles and traffic take collision, ram and bullet damage. Damaged
  vehicles smoke, badly damaged ones catch fire, and a wreck explodes and
  disappears. Guests forward their damage to the host so co-op stays consistent.

### Ragdolls and destruction

- Dead pedestrians and a wasted player leave a short-lived ragdoll made of six
  loose boxes with gravity, bounce and spin, capped at 24 simultaneous ragdolls.
- Car destruction is deliberately non-physical: hits reduce `hp`, then produce
  sparks, smoke, fire, an explosion and removal. No soft-body simulation.

### Radio

- Three built-in procedural stations (**SYNTH**, **ROCK**, **CHILL**) plus **OFF**
  are generated with WebAudio, so there are no audio files to load.
- `R`, gamepad `Y`, or the touch **RADIO** button cycles stations; the HUD shows
  the current one.

### Stats and playtime

- `gto6_stats` in `localStorage` stores **playtime**, **money** and **best money**.
- Playtime is counted internally and saved every 5 seconds, when the tab is
  hidden, and when the page unloads. The pause menu shows it.
- Saves from before this system, or saves with **0 seconds played**, are reset to a
  clean profile. Money from a valid save is restored into the score.

### Anti-cheat

- Online joining/hosting is refused when a known cheat panel is present or when
  the browser is inside an active 5-minute block.
- While online, the game watches health, position, car speed, wanted level and
  money rate. An impossible value disconnects the room, rolls the score back to the
  last valid value, and writes `gto6_online_block`.
- A blocked lobby shows a live `m:ss` countdown; the block expires automatically.
- The cheat userscript is single-player only. Its panel shows
  `ONLINE — CHEATS OFF` and every action returns early while connected, so cheats
  cannot change co-op traffic, police, money, health or position.

---

## Notes

- Requires a browser with **WebGL2** and **WebRTC** (current Chrome, Edge, Firefox, Safari).
- The 3D game streams chunks on the fly, so the map is effectively endless.
- All game files are plain HTML/CSS/JS; edit them directly and reload.
