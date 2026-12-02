# Grand Theft Otomatic VI — Modding Documentation & Tutorial

Welcome to the official modding guide for **Grand Theft Otomatic VI** (`https://lucas6228.github.io/gta6ai/`). 

Because the game exposes a live bridge via `window.GameModAPI`, you can use **Tampermonkey** (or any userscript manager) to inject custom scripts, alter game mechanics, spawn custom entities, build cheat menus, or create entirely new game modes—all without breaking the base game when no mods are enabled.

---

## ⚠️ CRITICAL WARNING: URL Matching Rules

When setting up your Tampermonkey script header, **DO NOT** put a wildcard (`*`) at the end of the `@match` URL!

* ✅ **CORRECT:** `// @match https://lucas6228.github.io/gta6ai/`
* ✅ **CORRECT:** `// @match https://lucas6228.github.io/gta6ai/index.html`
* ❌ **DANGER / DO NOT USE:** `// @match https://lucas6228.github.io/gta6ai/*`

### Why?
There is a separate 3D version of the game hosted at `https://lucas6228.github.io/gta6ai/3d.html` which uses a completely different architecture and function structure. **Running mods on the 3D version is strictly prohibited and bannable.** Always target the exact 2D game path so your scripts never accidentally execute on `3d.html`.

---

## Step 1: Installing & Setting Up Tampermonkey

1. Install the **Tampermonkey** extension for your browser (Chrome, Firefox, Edge, Brave, etc.).
2. Click the Tampermonkey icon in your browser toolbar and select **Create a new script...**
3. Replace the default template with the starter boilerplate below.

### Starter Tampermonkey Boilerplate

```javascript
// ==UserScript==
// @name         GTO VI - My Custom Mod
// @namespace    http://tampermonkey.net/
// @version      1.0
// @description  Custom mod for Grand Theft Otomatic VI (2D)
// @author       YourName
// @match        https://lucas6228.github.io/gta6ai/
// @match        https://lucas6228.github.io/gta6ai/index.html
// @grant        unsafeWindow
// @run-at       document-end
// ==/UserScript==

(function() {
    'use strict';

    // Poll until the game finishes booting and initializes GameModAPI
    const waitForGame = setInterval(() => {
        if (unsafeWindow.GameModAPI) {
            clearInterval(waitForGame);
            onModReady(unsafeWindow.GameModAPI);
        }
    }, 50);

    function onModReady(API) {
        console.log("[GTO VI Mod] Successfully hooked into GameModAPI!", API);

        // Your modding logic goes here!
    }
})();
```

---

## Step 2: Understanding `GameModAPI`

The `GameModAPI` object gives you direct, real-time access to the game's internal variables, arrays, helper functions, and frame loop.

### 1. `API.state` (Live Game State)
Directly read or modify the active game state:
* `API.state.player` — The player object (`x`, `y`, `hp`, `angle`, `r`, `car`). If `player.car` is not `null`, the player is currently driving that vehicle object.
* `API.state.wanted` — Current wanted level (`0` to `5`).
* `API.state.heat` — Countdown timer (in seconds) before wanted stars decay.
* `API.state.score` — Player's current cash/score (`$`).
* `API.state.paused` — Boolean (`true`/`false`) indicating if the game is paused.
* `API.state.shake` — Current camera screen-shake intensity.
* `API.state.cam` — Camera coordinates (`{ x, y }`).

### 2. `API.collections` (Entity & World Arrays)
Live references to the arrays rendered and updated every frame:
* `API.collections.cars` — Active AI traffic cars on the grid.
* `API.collections.peds` — Active pedestrians walking on sidewalks.
* `API.collections.cops` — Active police cruisers chasing the player.
* `API.collections.buildings` — Static building hitboxes and dimensions (`x`, `y`, `w`, `h`, `floors`).
* `API.collections.parks` — City park zones and trees.
* `API.collections.particles` — Active visual particles (sparks, blood, explosions).

### 3. `API.actions` (Built-in Game Functions)
Trigger core game events directly:
* `API.actions.spawnCop()` — Spawns a police car off-screen that immediately pursues the player.
* `API.actions.respawnPlayer()` — Resets the player onto a random street and clears wanted level.
* `API.actions.toggleCar()` — Forces the player to enter the nearest car or exit their current car.
* `API.actions.shoot()` — Fires a bullet from the player toward the current mouse reticle.

### 4. `API.utils` (Helper & Physics Functions)
* `API.utils.burst(x, y, color, count, speed)` — Creates a particle burst at world coordinates `(x, y)`.
* `API.utils.crime(amount)` — Adds `amount` to the wanted level and resets the heat timer.
* `API.utils.hitsBuilding(x, y, radius)` — Returns `true` if a circle at `(x, y)` collides with any building or world boundary.
* `API.utils.rand(min, max)` / `API.utils.randInt(min, max)` — Random float and integer generators.

### 5. `API.on('update', callback)` (Game Loop Hook)
Registers a function that runs **every single frame** right before the game updates physics and AI.
* `dt` (Delta Time) is passed as the first argument (time in seconds since the last frame).

---

## Step 3: Modding Recipes & Examples

### Example 1: God Mode & Infinite Health
Keep the player's health locked at `100` so crashes never result in "WASTED".
```javascript
API.on('update', (dt) => {
    if (API.state.player) {
        API.state.player.hp = 100;
    }
});
```

### Example 2: Hotkey Cheat Menu (`M` for Money, `N` to Clear Cops)
Listen for keyboard events to trigger instant cheats:
```javascript
window.addEventListener('keydown', (e) => {
    // Press M for +$5,000
    if (e.code === 'KeyM') {
        API.state.score += 5000;
        API.state.msg = '+$5,000 CHEAT ACTIVATED';
        API.state.msgT = 1.5;
    }

    // Press N to clear wanted level and remove all cops
    if (e.code === 'KeyN') {
        API.state.wanted = 0;
        API.state.heat = 0;
        API.collections.cops.length = 0;
        API.state.msg = 'WANTED CLEARED';
        API.state.msgT = 1.5;
    }
});
```

### Example 3: Super-Speed / Nitro Boost
Hold `Spacebar` while driving to boost your car's speed past the normal `335` limit:
```javascript
let nitroActive = false;

window.addEventListener('keydown', (e) => {
    if (e.code === 'Space') nitroActive = true;
});
window.addEventListener('keyup', (e) => {
    if (e.code === 'Space') nitroActive = false;
});

API.on('update', (dt) => {
    const car = API.state.player && API.state.player.car;
    if (car && nitroActive) {
        car.speed = 650; // Double normal max speed
        API.utils.burst(
            car.x - Math.cos(car.angle) * 22,
            car.y - Math.sin(car.angle) * 22,
            '#38bdf8',
            2,
            80
        );
    }
});
```

### Example 4: Rapid-Fire Minigun
Override the shooting cooldown every frame so holding Left-Click fires continuously:
```javascript
API.on('update', (dt) => {
    API.state.shootCooldown = 0;
});
```

---

## Tips for Mod Developers
* **Use the Browser Console:** Open DevTools (`F12`) while playing and type `GameModAPI` in the console to inspect live values in real time.
* **Check for `null`:** Always check `if (API.state.player)` or `if (API.state.player.car)` inside `update` hooks, as `player.car` is `null` whenever the player is walking on foot.
* **Keep `@match` Strict:** Double-check your Tampermonkey header before sharing scripts with others to ensure `@match` never includes a trailing `*`.