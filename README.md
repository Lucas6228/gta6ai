# GRAND THEFT OTOMATIC VI

Two self-contained versions, no build step and no dependencies to install:

| File | Version |
| --- | --- |
| `3d.html` | **Main game** — 3D WebGL2, infinite procedural city, online PvP |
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
- **Synced:** player and car positions, health, shots / PvP damage.
- **Local to each player:** traffic, pedestrians, police, crimes and wanted level,
  particles and blood stains.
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
| Mouse wheel | Camera distance |
| `M` | Open / close online panel |
| `P` | Pause |
| `ESC` | Close panel / release mouse |

---

## Notes

- Requires a browser with **WebGL2** and **WebRTC** (current Chrome, Edge, Firefox, Safari).
- The 3D game streams chunks on the fly, so the map is effectively endless.
- All game files are plain HTML/CSS/JS; edit them directly and reload.
