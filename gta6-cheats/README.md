# GTA6AI Sandbox Cheats

A standalone **Tampermonkey** userscript with a draggable cheat panel for the 3D
game. Nothing in the game folder is modified — this is a separate client-side
script for messing around in **single-player**. Online rooms disable every cheat,
and the game's anti-cheat blocks a browser that is caught cheating.

```
gta6-cheats/
  gta6-cheats.user.js   <- the Tampermonkey script
  README.md             <- this file
```

---

## Install

1. Install **Tampermonkey** for your browser: <https://www.tampermonkey.net/>
2. Open the Tampermonkey dashboard → **+** (Create a new script).
3. Delete the template, paste the entire contents of `gta6-cheats.user.js`, and
   press **Ctrl+S** (or File → Save).
4. Open the game:
   - <https://lucas6228.github.io/gta6ai/3d.html>
   - or your local server, e.g. `http://localhost:8000/3d.html`
5. Press **F8** to open the panel.

The header already matches the live game, `localhost`, `127.0.0.1`, and a local
`gta6/3d.html` file. If you move the game to another domain, add one line to the
header, for example:

```js
// @match        https://your-domain.example/3d.html*
```

---

## Controls

| Input | Action |
| --- | --- |
| `F8` | Open / close the cheat panel |
| `F9` | Toggle God Mode |
| Drag the title bar | Move the panel |

### Toggles

| Toggle | Effect |
| --- | --- |
| **GOD MODE** | Health stays at 100 and BUSTED/WASTED is cancelled. |
| **NO COPS** | Wanted level, heat and all police are cleared continuously. |
| **SPEED x2** | Extra movement on foot and in cars (still respects walls). |
| **FREEZE STARS** | Wanted stars stop counting down while you are wanted. |

All toggles, buttons and actions return immediately while the game is in an online
room. The title bar shows `ONLINE — CHEATS OFF` in that state.

### Wanted

- **Slider + SET** — jump to 0–5 stars; stars spawn matching police.
- **5 STARS** — maximum heat, cops incoming.
- **CLEAR** — remove stars and police.
- **KILL COPS** — delete every cop immediately.

### Actions

| Button | Effect |
| --- | --- |
| **+$10K** | Add $10,000 to your score. |
| **HEAL** | Restore health and clear BUSTED/WASTED. |
| **SPAWN CAR** | Give yourself a fresh car where you stand. |
| **PARKED CARS** | Place 8 parked cars around you. |
| **PEDS** | Spawn 6 pedestrians nearby. |
| **TRAFFIC** | Spawn 8 traffic cars on nearby roads. |
| **COP** | Add a police car (and start a 1-star wanted level if clear). |
| **TELEPORT** | Jump ~140 m in the camera direction to a safe spot. |
| **CHAOS** | Blow up every car/ped/cop around you (visual blast). |
| **RESET WORLD** | Same as a fresh spawn: new player, traffic and peds. |

### Camera

The camera slider sets zoom distance (13–44). The game's mouse wheel still works.

---

## Console API

The script exposes `window.__gtaCheats` so you can script things from DevTools:

```js
__gtaCheats.open();                 // show the panel
__gtaCheats.close();                // hide it
__gtaCheats.setWanted(5);           // 5 stars + cops
__gtaCheats.spawnCar();             // instant car
__gtaCheats.teleport(200);          // long jump
__gtaCheats.spawnPeds(20);          // crowd
__gtaCheats.spawnTraffic(20);       // traffic jam
__gtaCheats.spawnParked(20);        // parking lot
__gtaCheats.spawnCop();             // one cop
__gtaCheats.money(10000);           // +$10,000
__gtaCheats.chaos();                // boom
__gtaCheats.resetWorld();           // fresh world
__gtaCheats.setToggle('god', true); // enable a toggle
```

Toggle keys: `god`, `noCops`, `speed`, `freeze`.

Every API call is also a no-op while `__gta.net.role` is `host` or `guest`.

---

## Notes and limits

- **Single-player only.** The script refuses to change the game while online. The
  panel still opens so you can see the `ONLINE — CHEATS OFF` status, but toggles,
  money, teleports, spawns, wanted changes and heal are all no-ops.
- **The game also checks for this script.** Hosting or joining with the panel
  installed is treated as cheat software and blocks online play for **5 minutes**.
  While online, detecting the panel or an impossible game value disconnects the
  room and starts the same 5-minute block.
- **Client-side only.** Traffic, pedestrians, police, money and collisions changed
  by this script are local to your browser. Use it in single-player.
- **No files or servers are modified.** Disable or delete the script in
  Tampermonkey and the game is back to normal.
- The speed assist checks walls on each axis but may still clip traffic at very
  high speed, same as the base game.
- The script waits for `window.__gta`. If the game is updated and those hooks
  change, the panel will show `waiting for game…` and some actions may stop
  working.
- F8/F9 are reserved by this script while it is enabled. Use the panel buttons if
  your keyboard layout makes function keys awkward.
- The userscript header intentionally matches only:

  ```text
  https://lucas6228.github.io/gta6ai/3d.html*
  *://localhost/3d.html*
  *://127.0.0.1/3d.html*
  file:///*/gta6/3d.html*
  ```

  Add your own `@match` line if needed.
