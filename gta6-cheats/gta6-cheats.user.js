// ==UserScript==
// @name         GTA6AI Sandbox Cheats
// @namespace    https://github.com/Lucas6228/gta6ai
// @version      1.0.0
// @description  Draggable cheat panel for the GTA6AI 3D game. Local messing-around only.
// @match        https://lucas6228.github.io/gta6ai/3d.html*
// @match        *://localhost/3d.html*
// @match        *://127.0.0.1/3d.html*
// @match        file:///*/gta6/3d.html*
// @run-at       document-idle
// @grant        none
// @noframes
// ==/UserScript==

(function () {
  'use strict';

  if (window.__gtaCheatsInstalled) return;
  window.__gtaCheatsInstalled = true;

  // Matches the game's city block pitch. Only used to place traffic on roads.
  var CELL = 64;
  var TAU = Math.PI * 2;
  var DIRS = [[1, 0], [-1, 0], [0, 1], [0, -1]];
  var SKINS = [
    [0.82, 0.62, 0.45], [0.58, 0.38, 0.25], [0.93, 0.76, 0.60],
    [0.44, 0.29, 0.19], [0.98, 0.82, 0.68]
  ];

  var cheats = { god: false, noCops: false, speed: false, freeze: false };
  var ui = null;
  var ready = false;
  var lastTs = 0;

  function gta() { return window.__gta || null; }
  function netRole() {
    var g = gta();
    return (g && g.net && g.net.role) || 'off';
  }
  function isGuest() { return netRole() === 'guest'; }
  function isOnline() { return netRole() !== 'off'; }
  var onlineWarned = false;

  // Online rooms run the game's anti-cheat. Never mutate state there.
  function onlineLocked() {
    if (!isOnline()) { onlineWarned = false; return false; }
    if (!onlineWarned) {
      onlineWarned = true;
      var g = gta();
      if (g && g.state) {
        g.state.msg = 'CHEATS DISABLED ONLINE';
        g.state.msgT = 1.6;
      }
    }
    return true;
  }
  function rnd(a, b) { return a + Math.random() * (b - a); }
  function pick(a) { return a[(Math.random() * a.length) | 0]; }
  function randColor() { return [rnd(0.15, 0.95), rnd(0.15, 0.95), rnd(0.15, 0.95)]; }
  function heatFor(w) { return 9 + w * 2.4; }
  function clamp(v, a, b) { return v < a ? a : (v > b ? b : v); }

  function flash(g, text) {
    if (!g || !g.state) return;
    g.state.msg = text;
    g.state.msgT = 1.6;
  }

  /* ------------------------------------------------------------------ *
   *  CHEATS
   * ------------------------------------------------------------------ */

  function setWanted(n) {
    if (onlineLocked()) return;
    var g = gta();
    if (!g) return;
    var S = g.state;
    n = clamp(Math.round(Number(n) || 0), 0, 5);
    S.wanted = n;
    S.heat = n > 0 ? heatFor(n) : 0;
    S.seen = false;

    if (n > 0) {
      cheats.noCops = false;
      for (var i = 0; i < S.cops.length; i++) S.cops[i].leaving = false;
      if (isGuest()) {
        // police are host-authoritative: raise heat, let the host spawn them
        if (g.netSendCrime) g.netSendCrime(n);
        flash(g, n >= 4 ? 'CHEAT: MAX HEAT' : 'CHEAT: ' + n + ' STAR' + (n === 1 ? '' : 'S'));
      } else {
        var guard = 0;
        while (activeCops(S) < n && guard++ < n + 3) g.spawnCop();
        if (S.cops.length && !S.cops[S.cops.length - 1].leaving) {
          flash(g, n >= 4 ? 'CHEAT: MAX HEAT' : 'CHEAT: ' + n + ' STAR' + (n === 1 ? '' : 'S'));
        }
      }
    } else {
      if (isGuest() && g.netRequestKillCops) g.netRequestKillCops();
      S.cops.length = 0;
      flash(g, 'CHEAT: WANTED CLEARED');
    }
    syncStatus();
  }

  function activeCops(S) {
    var n = 0;
    for (var i = 0; i < S.cops.length; i++) if (!S.cops[i].leaving) n++;
    return n;
  }

  function spawnCopNow() {
    if (onlineLocked()) return;
    var g = gta();
    if (!g) return;
    var S = g.state;
    if (S.wanted <= 0) {
      S.wanted = 1;
      S.heat = heatFor(1);
    }
    for (var i = 0; i < S.cops.length; i++) S.cops[i].leaving = false;
    if (isGuest()) {
      if (g.netSendCrime) g.netSendCrime(S.wanted);
      if (g.netRequestSpawn) g.netRequestSpawn('cop', 1);
      flash(g, 'CHEAT: COP REQUESTED');
      syncStatus();
      return;
    }
    g.spawnCop();
    flash(g, 'CHEAT: COP INBOUND');
    syncStatus();
  }

  function heal() {
    if (onlineLocked()) return;
    var g = gta();
    if (!g || !g.state.player) return;
    g.state.player.hp = 100;
    g.state.busted = 0;
    flash(g, 'CHEAT: HEALED');
  }

  function addMoney(amount) {
    if (onlineLocked()) return;
    var g = gta();
    if (!g) return;
    g.state.score = Math.max(0, g.state.score + (amount || 10000));
    flash(g, 'CHEAT: +$' + Math.abs(amount || 10000));
  }

  function spawnCar() {
    if (onlineLocked()) return;
    var g = gta();
    if (!g || !g.state.player) return;
    var S = g.state, P = S.player;
    var angle = P.car ? P.car.angle : g.camera.yaw;
    P.car = {
      x: P.x, z: P.z,
      angle: angle,
      speed: 0,
      r: 1.85,
      hp: 100,
      steer: 0,
      color: randColor()
    };
    flash(g, 'CHEAT: CAR SPAWNED');
  }

  function spawnParked(count) {
    if (onlineLocked()) return;
    var g = gta();
    if (!g || !g.state.player) return;
    var S = g.state, P = S.player;
    var made = 0;
    for (var n = 0; n < (count || 8) * 20 && made < (count || 8); n++) {
      var a = rnd(0, TAU), r = rnd(5, 14);
      var x = P.x + Math.cos(a) * r;
      var z = P.z + Math.sin(a) * r;
      if (g.hitsBuilding(x, z, 2.2)) continue;
      var clash = false;
      for (var i = 0; i < S.parked.length; i++) {
        if (Math.hypot(S.parked[i].x - x, S.parked[i].z - z) < 4.4) { clash = true; break; }
      }
      if (clash) continue;
      S.parked.push({ x: x, z: z, yaw: rnd(0, TAU), color: randColor() });
      made++;
    }
    while (S.parked.length > 60) S.parked.shift();
    flash(g, 'CHEAT: ' + made + ' PARKED CAR' + (made === 1 ? '' : 'S'));
  }

  function spawnPeds(count) {
    if (onlineLocked()) return;
    var g = gta();
    if (!g || !g.state.player) return;
    var S = g.state, P = S.player;
    var made = 0;
    for (var n = 0; n < (count || 6) * 20 && made < (count || 6); n++) {
      var a = rnd(0, TAU), r = rnd(6, 24);
      var x = P.x + Math.cos(a) * r;
      var z = P.z + Math.sin(a) * r;
      if (g.hitsBuilding(x, z, 0.7)) continue;
      S.peds.push({
        x: x, z: z,
        dir: rnd(0, TAU),
        timer: rnd(0.4, 2),
        speed: rnd(1.1, 2.4),
        walk: rnd(0, 10),
        shirt: randColor(),
        skin: pick(SKINS),
        dead: false
      });
      made++;
    }
    flash(g, 'CHEAT: ' + made + ' PED' + (made === 1 ? '' : 'S'));
  }

  function spawnTraffic(count) {
    if (onlineLocked()) return;
    var g = gta();
    if (!g || !g.state.player) return;
    var made = count || 8;
    if (isGuest()) {
      // guests cannot own traffic; ask the host to spawn it on their street
      if (g.netRequestSpawn) g.netRequestSpawn('traffic', made);
      flash(g, 'CHEAT: TRAFFIC REQUESTED');
      return;
    }
    var S = g.state, P = S.player;
    var px = P.car ? P.car.x : P.x;
    var pz = P.car ? P.car.z : P.z;
    var madeN = 0;
    for (var n = 0; n < made; n++) {
      var ci = Math.round(px / CELL) + Math.round(rnd(-1, 1));
      var cj = Math.round(pz / CELL) + Math.round(rnd(-1, 1));
      var d = pick(DIRS);
      // build a clean car so we never inherit network-proxy fields
      var c = {
        i: ci,
        j: cj,
        ni: ci + d[0],
        nj: cj + d[1],
        t: rnd(0.18, 0.82),
        spd: rnd(9, 19),
        stun: 0,
        color: randColor()
      };
      S.cars.push(c);
      madeN++;
    }
    flash(g, 'CHEAT: ' + madeN + ' TRAFFIC CARS');
  }

  function teleport(dist) {
    if (onlineLocked()) return false;
    var g = gta();
    if (!g || !g.state.player) return false;
    var P = g.state.player;
    var px = P.car ? P.car.x : P.x;
    var pz = P.car ? P.car.z : P.z;
    var r = P.car ? P.car.r : P.r;
    var a = g.camera.yaw;
    var fx = Math.sin(a), fz = Math.cos(a);
    var rx = Math.cos(a), rz = -Math.sin(a);
    var found = null;

    for (var d = dist || 140; d >= 20 && !found; d -= 10) {
      var offs = [0, 5, -5, 10, -10, 16, -16];
      for (var o = 0; o < offs.length; o++) {
        var x = px + fx * d + rx * offs[o];
        var z = pz + fz * d + rz * offs[o];
        if (!g.hitsBuilding(x, z, r)) { found = { x: x, z: z }; break; }
      }
    }
    if (!found) { flash(g, 'CHEAT: NO SAFE SPOT'); return false; }

    if (P.car) { P.car.x = found.x; P.car.z = found.z; }
    P.x = found.x;
    P.z = found.z;
    flash(g, 'CHEAT: TELEPORTED');
    return true;
  }

  function chaos() {
    if (onlineLocked()) return;
    var g = gta();
    if (!g) return;
    var S = g.state;
    var pts = [];
    var i, j;

    for (i = 0; i < S.cars.length; i++) {
      if (!S.cars[i]) continue;
      var tp = g.trafficPos(S.cars[i]);
      pts.push([tp.x, tp.z]);
    }
    for (i = 0; i < S.peds.length; i++) if (S.peds[i]) pts.push([S.peds[i].x, S.peds[i].z]);
    for (i = 0; i < S.parked.length; i++) if (S.parked[i]) pts.push([S.parked[i].x, S.parked[i].z]);
    for (i = 0; i < S.cops.length; i++) if (S.cops[i]) pts.push([S.cops[i].x, S.cops[i].z]);

    for (i = 0; i < pts.length && i < 60; i++) {
      g.addParts(pts[i][0], 0.9, pts[i][1], 1.0, 0.55, 0.18, 4, 12, 0.7);
    }
    S.cars.length = 0;
    S.parked.length = 0;
    S.peds.length = 0;
    S.cops.length = 0;
    S.bullets.length = 0;
    S.wanted = 0;
    S.heat = 0;
    flash(g, 'CHEAT: CHAOS');
  }

  function resetWorld() {
    if (onlineLocked()) return;
    var g = gta();
    if (!g) return;
    g.reset();
    flash(g, 'CHEAT: WORLD RESET');
    syncStatus();
  }

  /* ------------------------------------------------------------------ *
   *  SPEED ASSIST
   * ------------------------------------------------------------------ */

  function extraMove(g, S, P, dt) {
    if (onlineLocked()) return;
    if (P.car) {
      var C = P.car;
      var dx = Math.sin(C.angle) * C.speed * dt;
      var dz = Math.cos(C.angle) * C.speed * dt;
      if (!g.hitsBuilding(C.x + dx, C.z, C.r)) C.x += dx;
      if (!g.hitsBuilding(C.x, C.z + dz, C.r)) C.z += dz;
      P.x = C.x;
      P.z = C.z;
      return;
    }

    var keys = g.keys || {};
    var ix = (keys.KeyD || keys.ArrowRight ? 1 : 0) - (keys.KeyA || keys.ArrowLeft ? 1 : 0);
    var iz = (keys.KeyW || keys.ArrowUp ? 1 : 0) - (keys.KeyS || keys.ArrowDown ? 1 : 0);
    if (ix === 0 && iz === 0) return;

    var cy = g.camera.yaw;
    var fX = Math.sin(cy), fZ = Math.cos(cy);
    var rX = -Math.cos(cy), rZ = Math.sin(cy);
    var mx = fX * iz + rX * ix;
    var mz = fZ * iz + rZ * ix;
    var ml = Math.hypot(mx, mz) || 1;
    mx /= ml;
    mz /= ml;

    var base = (keys.ShiftLeft || keys.ShiftRight) ? 8.6 : 4.6;
    var sp = base * 1.15;
    if (!g.hitsBuilding(P.x + mx * sp * dt, P.z, P.r)) P.x += mx * sp * dt;
    if (!g.hitsBuilding(P.x, P.z + mz * sp * dt, P.r)) P.z += mz * sp * dt;
    P.walk += sp * dt;
  }

  /* ------------------------------------------------------------------ *
   *  TICK
   * ------------------------------------------------------------------ */

  function apply(dt) {
    if (onlineLocked()) return;
    var g = gta();
    if (!g || !g.state) return;
    var S = g.state;
    var P = S.player;
    if (!P) return;

    if (cheats.god) {
      P.hp = 100;
      if (S.busted > 0) S.busted = 0;
    }

    if (cheats.noCops) {
      S.wanted = 0;
      S.heat = 0;
      S.seen = false;
      S.busted = 0;
      if (S.cops.length) S.cops.length = 0;
    } else if (cheats.freeze && S.wanted > 0) {
      S.heat = Math.max(S.heat, heatFor(S.wanted));
    }

    if (cheats.speed && !S.paused && S.busted <= 0) {
      extraMove(g, S, P, dt);
    }
  }

  function loop(ts) {
    if (!lastTs) lastTs = ts;
    var dt = Math.min(0.05, (ts - lastTs) / 1000) || 0.016;
    lastTs = ts;
    try { apply(dt); } catch (e) { /* never break the game */ }
    requestAnimationFrame(loop);
  }

  /* ------------------------------------------------------------------ *
   *  UI
   * ------------------------------------------------------------------ */

  var CSS = [
    ':host{all:initial;}',
    '*{box-sizing:border-box;}',
    '.panel{width:344px;background:#14181d;color:#e8e8e8;border:1px solid rgba(255,255,255,.2);',
    'border-radius:12px;box-shadow:0 22px 70px rgba(0,0,0,.65);font:12px ui-monospace,Consolas,monospace;',
    'overflow:hidden;user-select:none;}',
    '.head{display:flex;align-items:center;justify-content:space-between;gap:8px;padding:10px 12px;',
    'background:#0f1216;border-bottom:1px solid rgba(255,255,255,.12);cursor:move;}',
    '.head h1{margin:0;font-size:12px;letter-spacing:.16em;color:#ffd400;font-weight:900;}',
    '.badge{font-size:10px;letter-spacing:.1em;color:#8b949d;border:1px solid rgba(255,255,255,.18);',
    'border-radius:4px;padding:2px 6px;}',
    '.body{padding:12px;}',
    '.label{margin:12px 0 6px;font-size:10px;letter-spacing:.16em;color:#8b949d;}',
    '.label:first-child{margin-top:0;}',
    '.toggles,.grid{display:grid;grid-template-columns:1fr 1fr;gap:6px;}',
    '.grid{grid-template-columns:1fr 1fr 1fr;}',
    'button{background:#2a3138;color:#fff;border:1px solid rgba(255,255,255,.18);border-radius:6px;',
    'padding:8px 6px;font:700 10px ui-monospace,Consolas,monospace;letter-spacing:.06em;cursor:pointer;',
    'white-space:nowrap;overflow:hidden;text-overflow:ellipsis;}',
    'button:hover{background:#39424b;}',
    'button.on{background:#e0b13c;color:#161616;border-color:#e0b13c;}',
    'button.danger{border-color:rgba(255,107,94,.55);color:#ff9a91;}',
    'button.danger:hover{background:#4a2323;}',
    '.row{display:flex;align-items:center;gap:8px;}',
    '.row input[type=range]{flex:1;min-width:0;accent-color:#e0b13c;}',
    '.row button{min-width:58px;}',
    '.row3{display:grid;grid-template-columns:1fr 1fr 1fr;gap:6px;margin-top:6px;}',
    '#camVal{width:26px;text-align:right;color:#9aa4ae;}',
    '.status{margin-top:12px;padding:8px;background:#0b0d10;border:1px solid rgba(255,255,255,.1);',
    'border-radius:6px;color:#9aa4ae;font-size:10px;line-height:1.6;white-space:nowrap;overflow:hidden;',
    'text-overflow:ellipsis;}',
    '.tip{margin-top:8px;color:#6f7982;font-size:10px;line-height:1.5;}'
  ].join('');

  var HTML = [
    '<div class="panel">',
    '  <div class="head" id="drag"><h1>SANDBOX CHEATS</h1><span class="badge">F8 CLOSE</span></div>',
    '  <div class="body">',
    '    <div class="label">TOGGLES</div>',
    '    <div class="toggles">',
    '      <button type="button" data-toggle="god">GOD MODE</button>',
    '      <button type="button" data-toggle="noCops">NO COPS</button>',
    '      <button type="button" data-toggle="speed">SPEED x2</button>',
    '      <button type="button" data-toggle="freeze">FREEZE STARS</button>',
    '    </div>',
    '    <div class="label">WANTED</div>',
    '    <div class="row"><input id="wanted" type="range" min="0" max="5" step="1" value="0"><button type="button" id="applyWanted">SET</button></div>',
    '    <div class="row3">',
    '      <button type="button" id="maxWanted">5 STARS</button>',
    '      <button type="button" id="clearWanted">CLEAR</button>',
    '      <button type="button" id="killCops">KILL COPS</button>',
    '    </div>',
    '    <div class="label">ACTIONS</div>',
    '    <div class="grid">',
    '      <button type="button" data-act="money">+$10K</button>',
    '      <button type="button" data-act="heal">HEAL</button>',
    '      <button type="button" data-act="car">SPAWN CAR</button>',
    '      <button type="button" data-act="parked">PARKED CARS</button>',
    '      <button type="button" data-act="peds">PEDS</button>',
    '      <button type="button" data-act="traffic">TRAFFIC</button>',
    '      <button type="button" data-act="cop">COP</button>',
    '      <button type="button" data-act="teleport">TELEPORT</button>',
    '      <button type="button" class="danger" data-act="chaos">CHAOS</button>',
    '      <button type="button" class="danger" data-act="reset">RESET WORLD</button>',
    '    </div>',
    '    <div class="label">CAMERA</div>',
    '    <div class="row"><input id="cam" type="range" min="13" max="44" step="1" value="26"><span id="camVal">26</span></div>',
    '    <div class="status" id="status">waiting for game…</div>',
    '    <div class="tip">F9 toggles God Mode. Drag the title bar to move. All cheats are disabled in online rooms.</div>',
    '  </div>',
    '</div>'
  ].join('');

  function buildUI() {
    var host = document.createElement('div');
    host.id = 'gta6-cheats-host';
    host.style.cssText = 'position:fixed;left:18px;top:128px;z-index:2147483647;display:none;';
    (document.body || document.documentElement).appendChild(host);

    var root = host.attachShadow({ mode: 'open' });
    var style = document.createElement('style');
    style.textContent = CSS;
    root.appendChild(style);

    var wrap = document.createElement('div');
    wrap.innerHTML = HTML;
    root.appendChild(wrap.firstChild);

    ui = {
      host: host,
      root: root,
      head: root.getElementById('drag'),
      status: root.getElementById('status'),
      wanted: root.getElementById('wanted'),
      cam: root.getElementById('cam'),
      camVal: root.getElementById('camVal'),
      toggles: {}
    };

    // toggle buttons
    var toggleBtns = root.querySelectorAll('[data-toggle]');
    for (var t = 0; t < toggleBtns.length; t++) {
      (function (btn) {
        var key = btn.getAttribute('data-toggle');
        ui.toggles[key] = btn;
        btn.addEventListener('click', function () { setToggle(key, !cheats[key]); });
      })(toggleBtns[t]);
    }

    // wanted controls
    root.getElementById('applyWanted').addEventListener('click', function () {
      setWanted(Number(ui.wanted.value));
    });
    root.getElementById('maxWanted').addEventListener('click', function () {
      ui.wanted.value = '5';
      setWanted(5);
    });
    root.getElementById('clearWanted').addEventListener('click', function () {
      ui.wanted.value = '0';
      setWanted(0);
    });
    root.getElementById('killCops').addEventListener('click', function () {
      if (onlineLocked()) return;
      var g = gta();
      if (!g) return;
      if (isGuest() && g.netRequestKillCops) g.netRequestKillCops();
      g.state.cops.length = 0;
      g.state.wanted = 0;
      g.state.heat = 0;
      g.state.busted = 0;
      ui.wanted.value = '0';
      flash(g, 'CHEAT: COPS GONE');
      syncStatus();
    });

    // actions
    var actions = {
      money: function () { addMoney(10000); },
      heal: heal,
      car: spawnCar,
      parked: function () { spawnParked(8); },
      peds: function () { spawnPeds(6); },
      traffic: function () { spawnTraffic(8); },
      cop: spawnCopNow,
      teleport: function () { teleport(140); },
      chaos: chaos,
      reset: resetWorld
    };
    var actBtns = root.querySelectorAll('[data-act]');
    for (var a = 0; a < actBtns.length; a++) {
      (function (btn) {
        var name = btn.getAttribute('data-act');
        btn.addEventListener('click', function () {
          try { actions[name](); } catch (e) { /* keep the panel alive */ }
        });
      })(actBtns[a]);
    }

    // camera
    ui.cam.addEventListener('input', function () {
      var g = gta();
      if (!g) return;
      g.camera.dist = clamp(Number(ui.cam.value) || 26, 13, 44);
      ui.camVal.textContent = String(Math.round(g.camera.dist));
    });

    // drag
    var drag = null;
    ui.head.addEventListener('pointerdown', function (e) {
      if (e.button !== 0) return;
      var r = host.getBoundingClientRect();
      drag = { dx: e.clientX - r.left, dy: e.clientY - r.top };
      try { ui.head.setPointerCapture(e.pointerId); } catch (err) {}
      e.preventDefault();
    });
    ui.head.addEventListener('pointermove', function (e) {
      if (!drag) return;
      var w = host.getBoundingClientRect().width || 344;
      var x = clamp(e.clientX - drag.dx, 0, Math.max(0, window.innerWidth - w));
      var y = clamp(e.clientY - drag.dy, 0, Math.max(0, window.innerHeight - 60));
      host.style.left = x + 'px';
      host.style.top = y + 'px';
    });
    ui.head.addEventListener('pointerup', function () { drag = null; });
    ui.head.addEventListener('pointercancel', function () { drag = null; });
  }

  function setToggle(key, on) {
    if (!(key in cheats)) return;
    if (onlineLocked()) return;
    cheats[key] = !!on;
    if (key === 'noCops' && cheats.noCops) {
      var g = gta();
      if (g) {
        if (isGuest() && g.netRequestKillCops) g.netRequestKillCops();
        if (isGuest() && g.netSendCrime) g.netSendCrime(0);
        g.state.wanted = 0;
        g.state.heat = 0;
        g.state.seen = false;
        g.state.cops.length = 0;
        if (ui) ui.wanted.value = '0';
      }
    }
    if (key === 'god' && cheats.god) {
      var g2 = gta();
      if (g2 && g2.state.player) {
        g2.state.player.hp = 100;
        g2.state.busted = 0;
      }
    }
    refreshToggles();
    syncStatus();
  }

  function refreshToggles() {
    if (!ui) return;
    for (var key in ui.toggles) {
      ui.toggles[key].classList.toggle('on', !!cheats[key]);
    }
  }

  function syncStatus() {
    if (!ui || !ui.status) return;
    var g = gta();
    if (!g || !g.state || !g.state.player) {
      ui.status.textContent = 'waiting for game…';
      return;
    }
    var S = g.state, P = S.player;
    var stars = '';
    for (var i = 0; i < 5; i++) stars += i < S.wanted ? '\u2605' : '\u2606';
    var units = g.settings && g.settings.units === 'mph' ? 'MPH' : 'KM/H';
    var role = isOnline() ? '  ONLINE \u2014 CHEATS OFF' : '';
    ui.status.textContent = 'HP ' + Math.round(P.hp) + '  ' + stars +
      '  $' + Math.round(S.score) + '  cops ' + S.cops.length + '  ' + units + role;

    if (ui.root.activeElement !== ui.wanted) ui.wanted.value = String(S.wanted);
    if (ui.root.activeElement !== ui.cam) {
      ui.cam.value = String(Math.round(g.camera.dist));
      ui.camVal.textContent = String(Math.round(g.camera.dist));
    }
    refreshToggles();
  }

  function togglePanel(force) {
    if (!ui) return;
    var show = typeof force === 'boolean' ? force : ui.host.style.display === 'none';
    ui.host.style.display = show ? 'block' : 'none';
    if (show) {
      try { document.exitPointerLock(); } catch (e) {}
      syncStatus();
    }
  }

  /* ------------------------------------------------------------------ *
   *  KEYBINDS + BOOT
   * ------------------------------------------------------------------ */

  window.addEventListener('keydown', function (e) {
    var tag = (e.target && e.target.tagName) || '';
    var typing = tag === 'INPUT' || tag === 'TEXTAREA' || (e.target && e.target.isContentEditable);
    if (e.code === 'F8') {
      e.preventDefault();
      e.stopPropagation();
      togglePanel();
      return;
    }
    if (e.code === 'F9' && !typing) {
      e.preventDefault();
      e.stopPropagation();
      setToggle('god', !cheats.god);
    }
  }, true);

  function boot() {
    var g = gta();
    if (!g || !g.state || !g.state.player) {
      setTimeout(boot, 250);
      return;
    }
    if (ready) return;
    ready = true;
    buildUI();
    refreshToggles();
    flash(g, 'CHEATS READY \u2014 PRESS F8');
    window.__gtaCheats.ui = ui;
    requestAnimationFrame(loop);
    setInterval(syncStatus, 350);
  }

  // Console / automation API.
  window.__gtaCheats = {
    cheats: cheats,
    open: function () { togglePanel(true); },
    close: function () { togglePanel(false); },
    toggle: function () { togglePanel(); },
    isOpen: function () { return !!(ui && ui.host.style.display !== 'none'); },
    setToggle: setToggle,
    setWanted: setWanted,
    clearWanted: function () { setWanted(0); },
    spawnCop: spawnCopNow,
    heal: heal,
    money: addMoney,
    spawnCar: spawnCar,
    spawnParked: spawnParked,
    spawnPeds: spawnPeds,
    spawnTraffic: spawnTraffic,
    teleport: teleport,
    chaos: chaos,
    resetWorld: resetWorld,
    sync: syncStatus,
    tick: apply
  };

  boot();
})();
