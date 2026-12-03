#include "render/ui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/profanity.h"
#include "game/stats.h"

namespace g6 {

namespace {

const Color kPanelBg{20, 24, 29, 250};
const Color kPanelBorder{255, 255, 255, 48};
const Color kGold{224, 177, 60, 255};
const Color kGoldHover{242, 198, 92, 255};
const Color kBtn{42, 49, 56, 255};
const Color kBtnHover{57, 66, 75, 255};
const Color kText{232, 232, 232, 255};
const Color kMuted{139, 148, 157, 255};
const Color kOk{127, 224, 138, 255};
const Color kDanger{255, 107, 94, 255};
const Color kDark{11, 13, 16, 255};

float textW(const std::string& s, float size) {
  if (s.empty()) return 0.0f;
  return MeasureTextEx(GetFontDefault(), s.c_str(), size, size * 0.08f).x;
}

void text(const std::string& s, float x, float y, float size, Color c) {
  if (s.empty()) return;
  DrawTextEx(GetFontDefault(), s.c_str(), Vector2{x, y}, size, size * 0.08f, c);
}

void textRight(const std::string& s, float x, float y, float size, Color c) {
  text(s, x - textW(s, size), y, size, c);
}

void textCenter(const std::string& s, float x, float y, float size, Color c) {
  text(s, x - textW(s, size) * 0.5f, y, size, c);
}

Color toColor(const Col& c, int alpha = 255) {
  return Color{(unsigned char)clampi((int)std::round(clampf(c.r, 0.0f, 1.0f) * 255.0f), 0, 255),
               (unsigned char)clampi((int)std::round(clampf(c.g, 0.0f, 1.0f) * 255.0f), 0, 255),
               (unsigned char)clampi((int)std::round(clampf(c.b, 0.0f, 1.0f) * 255.0f), 0, 255),
               (unsigned char)clampi(alpha, 0, 255)};
}

std::string moneyText(double v) {
  long long n = (long long)std::llround(std::max(0.0, v));
  std::string raw = std::to_string(n);
  std::string out;
  int count = 0;
  for (int i = (int)raw.size() - 1; i >= 0; i--) {
    out.push_back(raw[(size_t)i]);
    if (++count % 3 == 0 && i > 0) out.push_back(',');
  }
  std::reverse(out.begin(), out.end());
  return "$" + out;
}

std::string fit(const std::string& s, size_t maxLen) {
  if (s.size() <= maxLen) return s;
  return s.substr(0, maxLen > 1 ? maxLen - 2 : 0) + "..";
}

void drawStar(float cx, float cy, float r, Color c) {
  Vector2 pts[10];
  for (int i = 0; i < 10; i++) {
    float a = -PI * 0.5f + (float)i * PI / 5.0f;
    float rr = (i % 2 == 0) ? r : r * 0.45f;
    pts[i] = Vector2{cx + std::cos(a) * rr, cy + std::sin(a) * rr};
  }
  for (int i = 0; i < 10; i++) {
    // The 3D renderer leaves back-face culling enabled. Reverse the fan winding
    // so these 2D star faces remain front-facing in screen coordinates.
    DrawTriangle(Vector2{cx, cy}, pts[(i + 1) % 10], pts[i], c);
  }
}

void drawStarOutline(float cx, float cy, float r, Color c, float thickness) {
  Vector2 pts[10];
  for (int i = 0; i < 10; i++) {
    float a = -PI * 0.5f + (float)i * PI / 5.0f;
    float rr = (i % 2 == 0) ? r : r * 0.45f;
    pts[i] = Vector2{cx + std::cos(a) * rr, cy + std::sin(a) * rr};
  }
  for (int i = 0; i < 10; i++) {
    DrawLineEx(pts[i], pts[(i + 1) % 10], thickness, c);
  }
}

void approxTrafficPos(const Traffic& c, float& x, float& z) {
  if (c.net) {
    x = c.wx;
    z = c.wz;
    return;
  }
  float ax = (float)c.i * CELL, az = (float)c.j * CELL;
  float bx = (float)c.ni * CELL, bz = (float)c.nj * CELL;
  x = ax + (bx - ax) * c.t;
  z = az + (bz - az) * c.t;
}

Rectangle insetRect(Rectangle r, float m) {
  return Rectangle{r.x + m, r.y + m, r.width - m * 2.0f, r.height - m * 2.0f};
}

}  // namespace

void UI::applyName(Game& game, UiState& st) {
  std::string cleaned = sanitizeName(st.nameEdit, "");
  if (!cleaned.empty()) game.setPlayerName(cleaned);
  st.nameEdit = game.playerName;
}

void UI::textChar(UiState& st, int codepoint) {
  if (codepoint < 32 || codepoint > 126) return;
  char ch = (char)codepoint;
  switch (st.field) {
    case 1:
      if (st.nameEdit.size() < 14) st.nameEdit.push_back(ch);
      break;
    case 2:
      if (st.roomEdit.size() < 5 && std::isalnum((unsigned char)ch)) {
        st.roomEdit.push_back((char)std::toupper((unsigned char)ch));
      }
      break;
    case 4:
      if (st.chatText.size() < 80) st.chatText.push_back(ch);
      break;
    default:
      break;
  }
}

void UI::backspace(UiState& st) {
  std::string* target = nullptr;
  switch (st.field) {
    case 1: target = &st.nameEdit; break;
    case 2: target = &st.roomEdit; break;
    case 4: target = &st.chatText; break;
    default: break;
  }
  if (target && !target->empty()) target->pop_back();
}

void UI::clearField(UiState& st) {
  st.field = 0;
  st.confirmReset = false;
}

void UI::panel(Rectangle r) {
  DrawRectangleRounded(r, 0.035f, 10, kPanelBorder);
  DrawRectangleRounded(insetRect(r, 1.0f), 0.035f, 10, kPanelBg);
}

bool UI::button(Rectangle r, const std::string& label, bool primary, bool active) {
  Vector2 m = GetMousePosition();
  bool hover = CheckCollisionPointRec(m, r);
  bool lit = primary || active;
  Color bg = lit ? kGold : kBtn;
  if (hover) bg = lit ? kGoldHover : kBtnHover;
  Color border = lit ? Color{255, 226, 140, 255} : Color{94, 105, 116, 255};
  DrawRectangleRounded(r, 0.28f, 8, border);
  DrawRectangleRounded(insetRect(r, 1.2f), 0.28f, 8, bg);
  float size = 12.0f;
  Color fg = lit ? Color{22, 22, 22, 255} : Color{255, 255, 255, 255};
  textCenter(label, r.x + r.width * 0.5f, r.y + (r.height - size * 1.15f) * 0.5f, size, fg);
  return hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

void UI::field(Rectangle r, const std::string& value, int fieldId, UiState& st,
               const std::string& placeholder, bool password) {
  bool focused = st.field == fieldId;
  Vector2 m = GetMousePosition();
  if (CheckCollisionPointRec(m, r) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    st.field = fieldId;
    st.confirmReset = false;
    focused = true;
  }
  DrawRectangleRounded(r, 0.18f, 6, focused ? kGold : Color{60, 68, 77, 255});
  DrawRectangleRounded(insetRect(r, 1.2f), 0.18f, 6, kDark);

  std::string shown = password ? std::string(value.size(), '*') : value;
  float size = 13.0f;
  float ty = r.y + (r.height - size * 1.15f) * 0.5f;
  if (shown.empty()) {
    text(placeholder, r.x + 10.0f, ty, size, Color{120, 130, 139, 255});
  } else {
    text(shown, r.x + 10.0f, ty, size, kText);
  }
  if (focused && std::fmod((float)GetTime(), 1.0f) < 0.55f) {
    float cx = r.x + 10.0f + textW(shown, size) + 2.0f;
    DrawRectangle((int)cx, (int)(r.y + 9.0f), 2, (int)(r.height - 18.0f), kGold);
  }
}

void UI::drawChatLog(Game& game, bool chatOpen) {
  if (game.s.chat.empty()) return;
  int W = GetScreenWidth();
  (void)W;
  int H = GetScreenHeight();
  float base = (float)H - (chatOpen ? 232.0f : 158.0f);
  int shown = 0;
  for (int i = (int)game.s.chat.size() - 1; i >= 0 && shown < 6; i--) {
    const ChatLine& cl = game.s.chat[(size_t)i];
    float age = game.s.t - cl.t;
    if (age > 14.0f) continue;
    float alpha = clampf((14.0f - age) / 2.0f, 0.0f, 1.0f);
    std::string line = cl.name + ": " + cl.text;
    if (line.size() > 78) line = line.substr(0, 76) + "..";
    float y = base - (float)shown * 19.0f;
    float width = textW(line, 12.0f);
    DrawRectangleRounded(Rectangle{18.0f, y - 14.0f, width + 16.0f, 19.0f}, 0.4f, 4,
                         Color{0, 0, 0, (unsigned char)(122.0f * alpha)});
    Color nameCol = toColor(cl.color, (int)(255.0f * alpha));
    text(cl.name + ": ", 26.0f, y - 11.0f, 12.0f, nameCol);
    text(cl.text, 26.0f + textW(cl.name + ": ", 12.0f), y - 11.0f, 12.0f,
         Color{235, 235, 235, (unsigned char)(235.0f * alpha)});
    shown++;
  }
}

void UI::drawChatInput(Game& game, UiState& st) {
  int W = GetScreenWidth();
  int H = GetScreenHeight();
  float w = std::min(560.0f, W * 0.86f);
  float x = (W - w) * 0.5f;
  Rectangle r{x, (float)H - 96.0f, w, 38.0f};
  bool focused = st.field == 4;
  DrawRectangleRounded(r, 0.25f, 8, focused ? kGold : Color{94, 105, 116, 255});
  DrawRectangleRounded(insetRect(r, 1.2f), 0.25f, 8, Color{6, 8, 10, 235});
  float size = 13.0f;
  float ty = r.y + (r.height - size * 1.15f) * 0.5f;
  if (st.chatText.empty()) {
    text("Say something...", r.x + 12.0f, ty, size, Color{120, 130, 139, 255});
  } else {
    text(st.chatText, r.x + 12.0f, ty, size, kText);
  }
  if (std::fmod((float)GetTime(), 1.0f) < 0.55f) {
    float cx = r.x + 12.0f + textW(st.chatText, size) + 2.0f;
    DrawRectangle((int)cx, (int)(r.y + 10.0f), 2, (int)(r.height - 20.0f), kGold);
  }
  textCenter("ENTER send  -  ESC cancel", (float)W * 0.5f, r.y + r.height + 7.0f, 11.0f, kMuted);
  (void)game;
}

void UI::drawMinimap(Game& game, float x0, float y0, float mm) {
  const Player& P = game.s.player;
  float cx = game.s.inCar ? game.s.car.x : P.x;
  float cz = game.s.inCar ? game.s.car.z : P.z;
  const float range = 150.0f;
  float s = (mm * 0.5f) / range;

  auto tx = [&](float wx) { return x0 + mm * 0.5f + (wx - cx) * s; };
  auto tz = [&](float wz) { return y0 + mm * 0.5f + (wz - cz) * s; };

  BeginScissorMode((int)x0, (int)y0, (int)mm, (int)mm);
  DrawRectangle((int)x0, (int)y0, (int)mm, (int)mm, Color{25, 29, 34, 255});

  int i0 = (int)std::floor((cx - range) / CELL) - 1;
  int i1 = (int)std::ceil((cx + range) / CELL) + 1;
  int j0 = (int)std::floor((cz - range) / CELL) - 1;
  int j1 = (int)std::ceil((cz + range) / CELL) + 1;
  for (int gx = i0; gx <= i1; gx++) {
    for (int gz = j0; gz <= j1; gz++) {
      float rx = tx((float)gx * CELL + ROAD * 0.5f);
      float rz = tz((float)gz * CELL + ROAD * 0.5f);
      float rw = (CELL - ROAD) * s;
      if (rw > 0.5f) DrawRectangle((int)rx, (int)rz, (int)rw, (int)rw, Color{56, 61, 68, 255});
    }
  }

  for (const auto& kv : game.world.chunks()) {
    const Chunk& ch = *kv.second;
    for (const RectXZ& b : ch.boxes) {
      float rx = tx(b.x0);
      float rz = tz(b.z0);
      float rw = (b.x1 - b.x0) * s;
      float rh = (b.z1 - b.z0) * s;
      if (rw < 0.6f || rh < 0.6f) continue;
      DrawRectangle((int)rx, (int)rz, (int)rw, (int)rh, Color{109, 116, 125, 255});
    }
  }

  for (const Traffic& c : game.s.cars) {
    float x, z;
    approxTrafficPos(c, x, z);
    DrawRectangle((int)tx(x) - 1, (int)tz(z) - 1, 2, 2, Color{70, 130, 190, 220});
  }
  for (const Cop& c : game.s.cops) {
    DrawCircleV(Vector2{tx(c.x), tz(c.z)}, 2.8f, Color{255, 59, 59, 255});
  }
  for (const RemotePlayer& r : game.remotes) {
    if (r.busted) continue;
    DrawCircleV(Vector2{tx(r.x), tz(r.z)}, 3.0f, toColor(r.color));
  }

  float dir = game.s.inCar ? game.s.car.angle : P.angle;
  float fx = std::sin(dir), fz = std::cos(dir);
  Vector2 c{(float)x0 + mm * 0.5f, (float)y0 + mm * 0.5f};
  Vector2 a{c.x + fx * 7.0f, c.y + fz * 7.0f};
  Vector2 b{c.x - fx * 4.0f - fz * 4.0f, c.y - fz * 4.0f + fx * 4.0f};
  Vector2 d{c.x - fx * 4.0f + fz * 4.0f, c.y - fz * 4.0f - fx * 4.0f};
  DrawTriangle(a, b, d, Color{255, 255, 255, 255});
  DrawCircleV(c, 2.2f, Color{255, 255, 255, 255});

  EndScissorMode();
  DrawRectangleLinesEx(Rectangle{x0 - 1.0f, y0 - 1.0f, mm + 2.0f, mm + 2.0f}, 2.0f,
                       Color{255, 255, 255, 72});
}

void UI::drawNameTags(Game& game) {
  if (game.remotes.empty()) return;
  int W = GetScreenWidth();
  int H = GetScreenHeight();
  Camera3D camera{};
  camera.position = {game.cam.eye.x, game.cam.eye.y, game.cam.eye.z};
  camera.target = {game.cam.eye.x + game.cam.fwd.x * 20.0f,
                   game.cam.eye.y + game.cam.fwd.y * 20.0f,
                   game.cam.eye.z + game.cam.fwd.z * 20.0f};
  camera.up = {0.0f, 1.0f, 0.0f};
  camera.fovy = 55.0f;
  camera.projection = CAMERA_PERSPECTIVE;

  for (const RemotePlayer& r : game.remotes) {
    if (r.busted) continue;
    Vector3 wp{r.x, 2.7f, r.z};
    // GetWorldToScreen also maps points behind the camera, and they land on the
    // far side of the screen. That is the second copy of the name. Skip them.
    float dwx = wp.x - game.cam.eye.x, dwy = wp.y - game.cam.eye.y, dwz = wp.z - game.cam.eye.z;
    if (dwx * game.cam.fwd.x + dwy * game.cam.fwd.y + dwz * game.cam.fwd.z <= 0.0f) continue;
    Vector2 sp = GetWorldToScreen(wp, camera);
    if (sp.x < -60.0f || sp.x > (float)W + 60.0f || sp.y < -40.0f || sp.y > (float)H + 40.0f) continue;

    std::string name = fit(r.name, 18);
    Color col = toColor(r.color);
    float tw = textW(name, 12.0f);
    DrawRectangleRounded(Rectangle{sp.x - tw * 0.5f - 5.0f, sp.y - 16.0f, tw + 10.0f, 17.0f},
                         0.4f, 4, Color{0, 0, 0, 120});
    textCenter(name, sp.x, sp.y - 14.0f, 12.0f, col);
    float hp = clampf(r.hp / 100.0f, 0.0f, 1.0f);
    if (hp < 0.999f) {
      DrawRectangle((int)(sp.x - 22.0f), (int)(sp.y + 3.0f), 44, 3, Color{0, 0, 0, 140});
      DrawRectangle((int)(sp.x - 22.0f), (int)(sp.y + 3.0f), (int)(44.0f * hp), 3,
                    hp > 0.5f ? kOk : (hp > 0.25f ? kGold : kDanger));
    }
  }
}

void UI::drawWeaponWheel(Game& game) {
  if (!game.wheelOpen) return;
  float cx = GetScreenWidth() * 0.5f, cy = GetScreenHeight() * 0.5f;
  const float r = 130.0f;
  for (int i = 0; i < Game::WEAPON_COUNT; i++) {
    float a0 = -90.0f + i * 120.0f, a1 = a0 + 120.0f;
    bool active = i == game.weapon;
    Color c = active ? Color{255, 190, 60, 235} : Color{20, 22, 28, 200};
    DrawCircleSector(Vector2{cx, cy}, r, a0, a1, 48, c);
    float mid = (a0 + a1) * 0.5f * DEG2RAD;
    textCenter(game.weaponNameAt(i), cx + std::cos(mid) * r * 0.62f, cy + std::sin(mid) * r * 0.62f,
               18.0f, active ? Color{20, 20, 20, 255} : Color{235, 235, 235, 255});
  }
}

void UI::drawHud(Game& game, UiState& st, float dt) {
  (void)dt;
  int W = GetScreenWidth();
  int H = GetScreenHeight();
  const Player& P = game.s.player;

  // ---- health
  DrawRectangleRounded(Rectangle{18.0f, 18.0f, 190.0f, 26.0f}, 0.35f, 6, Color{0, 0, 0, 115});
  float hp = clampf(P.hp / 100.0f, 0.0f, 1.0f);
  Color hpCol = hp > 0.5f ? Color{67, 196, 99, 255} : (hp > 0.25f ? Color{224, 177, 60, 255}
                                                                 : Color{217, 75, 63, 255});
  if (hp > 0.001f) {
    DrawRectangleRounded(Rectangle{22.0f, 22.0f, 182.0f * hp, 18.0f}, 0.4f, 4, hpCol);
  }
  text("HEALTH", 214.0f, 25.0f, 11.0f, Color{255, 255, 255, 153});

  // ---- wanted stars
  for (int i = 0; i < 5; i++) {
    float cx = 30.0f + (float)i * 30.0f;
    float cy = 66.0f;
    if (i < game.s.wanted) {
      bool flash = game.s.seen && std::sin(game.s.t * 9.0f) > 0.0f;
      drawStar(cx, cy, 11.0f, flash ? Color{255, 241, 168, 255} : Color{255, 212, 0, 255});
    } else {
      drawStar(cx, cy, 11.0f, Color{0, 0, 0, 70});
      drawStarOutline(cx, cy, 11.0f, Color{255, 255, 255, 76}, 1.2f);
    }
  }

  if (game.s.wanted > 0) {
    bool on = !game.s.seen && std::sin(game.s.t * 5.0f) > -0.2f;
    text(game.s.seen ? "PURSUIT" : "SEARCHING", 22.0f, 84.0f, 11.0f,
         game.s.seen ? Color{255, 91, 77, 255}
                     : Color{255, 207, 63, (unsigned char)(on ? 255 : 110)});
  }

  if (game.radioStation > 0) {
    text(std::string("RADIO  ") + game.radioStationName(), 22.0f, 106.0f, 11.0f,
         Color{255, 255, 255, 178});
  }

  // ---- online pill
  if (game.net.online() || game.connecting) {
    std::string label = game.connecting ? "CONNECTING..." : game.onlineStatus();
    label = fit(label, 54);
    float tw = textW(label, 11.0f);
    float px = ((float)W - tw) * 0.5f;
    DrawRectangleRounded(Rectangle{px - 10.0f, 14.0f, tw + 20.0f, 22.0f}, 0.5f, 6,
                         Color{0, 0, 0, 120});
    text(label, px, 20.0f, 11.0f, kOk);
  }

  // ---- minimap + money
  float mm = clampf((float)H * 0.22f, 128.0f, 178.0f);
  float mmx = (float)W - mm - 18.0f;
  drawMinimap(game, mmx, 18.0f, mm);
  textRight(moneyText(game.s.score), (float)W - 18.0f, 18.0f + mm + 10.0f, 20.0f, kText);

  // ---- chat
  drawChatLog(game, st.chatOpen);

  // ---- speed
  if (game.s.inCar) {
    const VehicleDef& def = VEHICLES[clampi(game.s.car.veh, 0, VEH_COUNT - 1)];
    float shown = std::abs(game.s.car.speed) * (game.settings.units == "mph" ? 2.23694f : 3.6f);
    std::string unit = game.settings.units == "mph" ? "MPH" : "KM/H";
    std::string vlabel = def.label;
    if (game.inCarAsPassenger()) vlabel += "  -  PASSENGER";
    textRight(vlabel, (float)W - 18.0f, (float)H - 62.0f, 12.0f, Color{255, 255, 255, 140});
    textRight(std::to_string((int)std::round(shown)), (float)W - 78.0f, (float)H - 48.0f, 34.0f,
              Color{255, 255, 255, 235});
    textRight(unit, (float)W - 18.0f, (float)H - 38.0f, 13.0f, Color{255, 255, 255, 128});
  }

  // ---- jack prompt
  if (!game.s.inCar && game.s.busted <= 0.0f) {
    int bestVeh = -1;
    bool occupied = false;
    if (game.nearbyVehicle(bestVeh, occupied)) {
      const VehicleDef& def = VEHICLES[clampi(bestVeh, 0, VEH_COUNT - 1)];
      std::string label = std::string(occupied ? "[E]  RIDE " : "[E]  DRIVE ") + def.label;
      float tw = textW(label, 13.0f);
      Rectangle pr{((float)W - tw) * 0.5f - 12.0f, (float)H - 96.0f, tw + 24.0f, 30.0f};
      DrawRectangleRounded(pr, 0.35f, 6, Color{0, 0, 0, 150});
      DrawRectangleRoundedLinesEx(pr, 0.35f, 6, 1.2f, Color{255, 226, 140, 110});
      textCenter(label, (float)W * 0.5f + 1.0f, (float)H - 87.0f, 13.0f, Color{0, 0, 0, 160});
      textCenter(label, (float)W * 0.5f, (float)H - 88.0f, 13.0f, Color{255, 233, 168, 255});
    }
  }

  // ---- flash message
  if (game.s.msgT > 0.0f && !game.s.msg.empty()) {
    float a = clampf(game.s.msgT / 0.6f, 0.0f, 1.0f);
    textCenter(game.s.msg, (float)W * 0.5f + 1.5f, (float)H * 0.30f + 1.5f, 18.0f,
               Color{0, 0, 0, (unsigned char)(160.0f * a)});
    textCenter(game.s.msg, (float)W * 0.5f, (float)H * 0.30f, 18.0f,
               Color{255, 245, 210, (unsigned char)(255.0f * a)});
  }

  // ---- first-run hint
  if (game.s.hintT < 14.0f && !st.pauseOpen && !st.lobbyOpen) {
    float a = clampf((14.0f - game.s.hintT) / 2.0f, 0.0f, 1.0f) *
              clampf(game.s.hintT / 1.5f, 0.0f, 1.0f);
    textCenter("WASD move  -  mouse look  -  click fire  -  E vehicle  -  Shift sprint",
               (float)W * 0.5f, (float)H - 42.0f, 11.0f,
               Color{255, 255, 255, (unsigned char)(150.0f * a)});
    textCenter("T chat  -  R radio  -  M online  -  P pause  -  F1 help",
               (float)W * 0.5f, (float)H - 26.0f, 11.0f,
               Color{255, 255, 255, (unsigned char)(120.0f * a)});
  }

  // ---- crosshair
  float chx = (float)W * 0.5f, chy = (float)H * 0.5f;
  Color shadow{0, 0, 0, 140};
  Color mark{255, 255, 255, 235};
  DrawLineEx(Vector2{chx - 11, chy}, Vector2{chx - 4, chy}, 3.0f, shadow);
  DrawLineEx(Vector2{chx + 4, chy}, Vector2{chx + 11, chy}, 3.0f, shadow);
  DrawLineEx(Vector2{chx, chy - 11}, Vector2{chx, chy - 4}, 3.0f, shadow);
  DrawLineEx(Vector2{chx, chy + 4}, Vector2{chx, chy + 11}, 3.0f, shadow);
  DrawLineEx(Vector2{chx - 10, chy}, Vector2{chx - 4, chy}, 1.6f, mark);
  DrawLineEx(Vector2{chx + 4, chy}, Vector2{chx + 10, chy}, 1.6f, mark);
  DrawLineEx(Vector2{chx, chy - 10}, Vector2{chx, chy - 4}, 1.6f, mark);
  DrawLineEx(Vector2{chx, chy + 4}, Vector2{chx, chy + 10}, 1.6f, mark);
  DrawRectangle((int)chx - 1, (int)chy - 1, 2, 2, mark);

  drawNameTags(game);

  // ---- busted / wasted
  if (game.s.busted > 0.0f) {
    DrawRectangle(0, 0, W, H, Color{0, 0, 0, 90});
    float size = 54.0f;
    std::string label = game.s.bustedText;
    textCenter(label, (float)W * 0.5f + 2.0f, (float)H * 0.42f + 2.0f, size, Color{0, 0, 0, 180});
    textCenter(label, (float)W * 0.5f, (float)H * 0.42f, size,
               label == "WASTED" ? Color{214, 64, 54, 255} : Color{235, 235, 235, 255});
  }
}

void UI::drawPause(Game& game, UiState& st, float dt) {
  int W = GetScreenWidth();
  int H = GetScreenHeight();
  DrawRectangle(0, 0, W, H, Color{5, 7, 9, 158});

  float pw = std::min((float)W * 0.92f, 430.0f);
  float ph = std::min((float)H * 0.94f, 500.0f);
  Rectangle p{((float)W - pw) * 0.5f, ((float)H - ph) * 0.5f, pw, ph};
  panel(p);

  float x = p.x + 22.0f;
  float y = p.y + 18.0f;
  float cw = pw - 44.0f;
  text("PAUSED", x, y, 24.0f, kGold);
  y += 32.0f;
  text("GAME PAUSED - SETTINGS", x, y, 11.0f, kMuted);
  y += 28.0f;

  text("SPEED UNITS", x, y + 8.0f, 12.0f, kText);
  float bw = 74.0f, bh = 30.0f;
  Rectangle kmh{p.x + pw - 22.0f - bw * 2.0f - 6.0f, y, bw, bh};
  Rectangle mph{p.x + pw - 22.0f - bw, y, bw, bh};
  if (button(kmh, "KM/H", false, game.settings.units == "kmh")) {
    game.settings.units = "kmh";
    saveSettings(game.settings);
  }
  if (button(mph, "MPH", false, game.settings.units == "mph")) {
    game.settings.units = "mph";
    saveSettings(game.settings);
  }
  y += bh + 16.0f;

  float sh = 148.0f;
  DrawRectangleRounded(Rectangle{x, y, cw, sh}, 0.06f, 6, kDark);
  DrawRectangleLinesEx(Rectangle{x, y, cw, sh}, 1.0f, Color{255, 255, 255, 30});
  float sy = y + 10.0f;
  auto statLine = [&](const std::string& key, const std::string& value, Color valueCol) {
    text(key, x + 12.0f, sy, 11.0f, kMuted);
    textRight(value, x + cw - 12.0f, sy, 11.0f, valueCol);
    sy += 20.0f;
  };
  statLine("PLAYER", fit(game.playerName, 18), kText);
  statLine("PLAYTIME", formatPlaytime(game.stats.playtime), kText);
  statLine("MONEY", moneyText(game.stats.money), kText);
  statLine("BEST MONEY", moneyText(game.stats.best), kText);
  uint64_t blockLeft = 0;
  if (game.blockRemainingMs(blockLeft)) {
    statLine("ONLINE BLOCK", game.blockText(), kDanger);
  } else {
    statLine("ONLINE", fit(game.net.online() ? game.onlineStatus() : std::string("single-player"), 26),
             game.net.online() ? kOk : kMuted);
  }
  y += sh + 14.0f;

  Rectangle resume{x, y, cw, 38.0f};
  if (button(resume, "RESUME", true)) st.pauseOpen = false;
  y += 46.0f;

  Rectangle online{x, y, cw, 34.0f};
  if (button(online, "ONLINE MENU")) {
    st.pauseOpen = false;
    st.lobbyOpen = true;
    st.nameEdit = game.playerName;
    st.field = 0;
  }
  y += 42.0f;

  if (!st.confirmReset && st.confirmTimer > 0.0f) st.confirmTimer = 0.0f;
  Rectangle reset{x, y, cw, 32.0f};
  std::string resetLabel = st.confirmReset ? "CONFIRM RESET?" : "RESET STATS";
  if (button(reset, resetLabel, false, st.confirmReset)) {
    if (st.confirmReset) {
      game.resetStats();
      st.confirmReset = false;
      st.confirmTimer = 0.0f;
    } else {
      st.confirmReset = true;
      st.confirmTimer = 4.0f;
    }
  }
  y += 40.0f;

  if (st.confirmReset) {
    st.confirmTimer -= dt;
    if (st.confirmTimer <= 0.0f) {
      st.confirmReset = false;
      st.confirmTimer = 0.0f;
    }
  }

  text("P or ESC resumes  -  M opens online", x, y, 11.0f, kMuted);
  text("Speed units are remembered between sessions.", x, y + 16.0f, 11.0f, kMuted);
}

void UI::drawLobby(Game& game, UiState& st, float dt) {
  int W = GetScreenWidth();
  int H = GetScreenHeight();
  DrawRectangle(0, 0, W, H, Color{5, 7, 9, 158});

  uint64_t blockLeft = 0;
  bool blocked = game.blockRemainingMs(blockLeft);
  bool hosting = game.net.hosting();
  bool guest = game.net.guest();

  float pw = std::min((float)W * 0.92f, 400.0f);
  float ph = std::min((float)H * 0.95f, hosting ? 540.0f : (455.0f + (blocked ? 46.0f : 0.0f)));
  Rectangle p{((float)W - pw) * 0.5f, ((float)H - ph) * 0.5f, pw, ph};
  panel(p);

  float x = p.x + 22.0f;
  float y = p.y + 18.0f;
  float cw = pw - 44.0f;
  text("ONLINE", x, y, 24.0f, kGold);
  y += 32.0f;
  text("8-PLAYER INTERNET CO-OP", x, y, 11.0f, kMuted);
  y += 26.0f;

  text("NAME", x, y, 10.0f, kMuted);
  y += 15.0f;
  field(Rectangle{x, y, cw, 36.0f}, st.nameEdit, 1, st, "Your name", false);
  y += 46.0f;

  if (!hosting && !guest) {
    Rectangle host{x, y, cw, 38.0f};
    if (button(host, "HOST GAME", true) && !blocked) {
      applyName(game, st);
      st.field = 0;
      game.startHost();
    }
    y += 46.0f;

    text("JOIN WITH ROOM CODE", x, y, 10.0f, kMuted);
    y += 15.0f;
    float joinW = 72.0f;
    field(Rectangle{x, y, cw - joinW - 8.0f, 36.0f}, st.roomEdit, 2, st, "5-character code", false);
    Rectangle join{x + cw - joinW, y, joinW, 36.0f};
    if (button(join, "JOIN") && !blocked) {
      applyName(game, st);
      st.field = 0;
      game.joinRoom(st.roomEdit);
    }
    y += 44.0f;
  } else {
    y += 2.0f;
  }

  if (blocked) {
    DrawRectangleRounded(Rectangle{x, y, cw, 38.0f}, 0.15f, 6, Color{60, 16, 16, 235});
    text("ONLINE BLOCKED  " + game.blockText(), x + 12.0f, y + 11.0f, 12.0f, kDanger);
    y += 46.0f;
  }

  std::string status = game.onlineStatus();
  if (status.empty()) status = "single-player";
  Color statusCol = kMuted;
  if (blocked) statusCol = kDanger;
  else if (game.net.online()) statusCol = kOk;
  else if (status.find("fail") != std::string::npos || status.find("could") != std::string::npos ||
           status.find("CHEAT") != std::string::npos) {
    statusCol = kDanger;
  }
  text(fit(status, 56), x, y, 11.0f, statusCol);
  y += 24.0f;

  if (hosting) {
    float roomH = 106.0f;
    DrawRectangleRounded(Rectangle{x, y, cw, roomH}, 0.08f, 6, kDark);
    DrawRectangleLinesEx(Rectangle{x, y, cw, roomH}, 1.0f, Color{255, 255, 255, 24});
    text("SHARE THIS ROOM CODE", x + cw * 0.5f - textW("SHARE THIS ROOM CODE", 10.0f) * 0.5f,
         y + 10.0f, 10.0f, kMuted);
    std::string code = game.net.roomCode();
    textCenter(code, x + cw * 0.5f, y + 26.0f, 23.0f, kOk);
    Rectangle copy{x + 12.0f, y + 60.0f, cw - 24.0f, 30.0f};
    if (button(copy, "COPY ROOM CODE") && !code.empty()) {
      SetClipboardText(code.c_str());
      game.chatAdd("SYSTEM", "ROOM CODE COPIED TO CLIPBOARD", {0.55f, 1.0f, 0.65f});
    }
    std::string joined = std::to_string(game.net.clientCount()) + " / 7 joined";
    textCenter(joined, x + cw * 0.5f, y + 91.0f, 10.0f, kMuted);
    y += roomH + 12.0f;
  }

  if (game.net.online() || game.connecting) {
    Rectangle leave{x, y, cw, 34.0f};
    if (button(leave, "LEAVE ROOM")) {
      game.leaveNet();
      st.field = 0;
    }
    y += 42.0f;
  }

  text("M or ESC closes this panel  -  P pauses", x, y, 10.0f, kMuted);
  text("Share the room code with friends over the Internet.", x, y + 14.0f, 10.0f, kMuted);
  text("Gameplay connects directly between players.", x, y + 28.0f, 10.0f, kMuted);
  (void)dt;
}

void UI::drawHelp(UiState& st) {
  int W = GetScreenWidth();
  int H = GetScreenHeight();
  DrawRectangle(0, 0, W, H, Color{5, 7, 9, 158});
  float pw = std::min((float)W * 0.92f, 470.0f);
  float ph = std::min((float)H * 0.92f, 430.0f);
  Rectangle p{((float)W - pw) * 0.5f, ((float)H - ph) * 0.5f, pw, ph};
  panel(p);

  float x = p.x + 22.0f, y = p.y + 18.0f;
  text("CONTROLS", x, y, 22.0f, kGold);
  y += 32.0f;
  const char* lines[] = {
      "W A S D / arrows    move / drive",
      "Mouse               look (captured)",
      "Left click          shoot",
      "E                   enter / exit vehicle",
      "Shift               sprint",
      "Space               handbrake",
      "T                   text chat",
      "R                   cycle radio station",
      "Mouse wheel         camera distance",
      "M                   online panel",
      "P                   pause menu",
      "F1                  this help",
      "ESC                 close menus / release mouse",
      "",
      "Cars seat two: the first player in drives, and the",
      "passenger takes over when the driver leaves.",
      "",
      "Gamepad: left stick move, right stick look,",
      "RT fire, A vehicle, LT/B sprint+handbrake,",
      "Y radio, X chat.",
  };
  for (const char* line : lines) {
    text(line, x, y, 12.0f, kText);
    y += 20.0f;
  }
  text("F1 or ESC closes", x, y + 4.0f, 11.0f, kMuted);
  st.helpOpen = true;
}

void UI::draw(Game& game, UiState& st, float dt) {
  drawHud(game, st, dt);
  drawWeaponWheel(game);

  if (st.chatOpen) drawChatInput(game, st);
  if (st.pauseOpen) drawPause(game, st, dt);
  if (st.lobbyOpen) drawLobby(game, st, dt);
  if (st.helpOpen) drawHelp(st);
}

void UI::drawTouchControls(Game& game, UiState& st, TouchInput& touch) {
  (void)game;
  touch.move = Vec2{0.0f, 0.0f};
  touch.look = Vec2{0.0f, 0.0f};
  touch.fire = false;
  touch.run = false;
  touch.enterCar = false;
  touch.radio = false;

  if (!st.touchMode) return;
  if (st.pauseOpen || st.lobbyOpen || st.helpOpen) return;

  int W = GetScreenWidth();
  int H = GetScreenHeight();
  Vector2 stickBase{104.0f, (float)H - 104.0f};
  float stickR = 64.0f;

  struct Btn {
    Vector2 c;
    float r;
    const char* label;
    bool big;
  };
  Btn buttons[5] = {
      {Vector2{(float)W - 92.0f, (float)H - 100.0f}, 44.0f, "FIRE", true},
      {Vector2{(float)W - 190.0f, (float)H - 88.0f}, 30.0f, "CAR", false},
      {Vector2{(float)W - 190.0f, (float)H - 156.0f}, 28.0f, "RUN", false},
      {Vector2{(float)W - 92.0f, (float)H - 194.0f}, 28.0f, "RADIO", false},
      {Vector2{(float)W - 190.0f, (float)H - 222.0f}, 25.0f, "CHAT", false},
  };

  auto inside = [&](Vector2 p, Vector2 c, float r) {
    float dx = p.x - c.x, dz = p.y - c.y;
    return dx * dx + dz * dz <= r * r;
  };

  int count = GetTouchPointCount();
  bool fireHeld = false, runHeld = false;
  bool btnHeld[5] = {false, false, false, false, false};
  for (int i = 0; i < count; i++) {
    int id = GetTouchPointId(i);
    Vector2 pos = GetTouchPosition(i);
    bool claimed = false;

    for (int b = 0; b < 5; b++) {
      if (!inside(pos, buttons[b].c, buttons[b].r + 8.0f)) continue;
      claimed = true;
      btnHeld[b] = true;
      if (b == 0) fireHeld = true;
      else if (b == 2) runHeld = true;
      break;
    }
    if (claimed) continue;

    if (id == stickId_) {
      Vector2 d{pos.x - stickBase.x, pos.y - stickBase.y};
      float len = std::sqrt(d.x * d.x + d.y * d.y);
      if (len > 0.001f) {
        float cl = std::min(len, stickR) / stickR;
        touch.move.x = (d.x / len) * cl;
        touch.move.z = -(d.y / len) * cl;
      }
      stickCenter_ = pos;
      continue;
    }
    if (id == lookId_) {
      touch.look.x += pos.x - lookLast_.x;
      touch.look.z += pos.y - lookLast_.y;
      lookLast_ = pos;
      continue;
    }
    if (stickId_ < 0 && pos.x < (float)W * 0.42f && pos.y > (float)H * 0.5f &&
        inside(pos, stickBase, stickR + 34.0f)) {
      stickId_ = id;
      stickCenter_ = pos;
      continue;
    }
    if (lookId_ < 0 && pos.x > (float)W * 0.40f) {
      lookId_ = id;
      lookLast_ = pos;
      continue;
    }
  }

  // Drop ids whose touch has ended.
  bool stickAlive = false, lookAlive = false;
  for (int i = 0; i < count; i++) {
    int id = GetTouchPointId(i);
    if (id == stickId_) stickAlive = true;
    if (id == lookId_) lookAlive = true;
  }
  if (!stickAlive) stickId_ = -1;
  if (!lookAlive) lookId_ = -1;

  touch.fire = fireHeld;
  touch.run = runHeld;
  touch.enterCar = btnHeld[1] && !touchHeldPrev_[1];
  touch.radio = btnHeld[3] && !touchHeldPrev_[3];
  if (btnHeld[4] && !touchHeldPrev_[4]) {
    if (!st.chatOpen) {
      st.chatOpen = true;
      st.field = 4;
      st.chatText.clear();
    } else {
      st.chatOpen = false;
      st.field = 0;
    }
  }
  for (int i = 0; i < 5; i++) touchHeldPrev_[i] = btnHeld[i];

  // ---- draw virtual controls
  DrawCircleV(stickBase, stickR, Color{255, 255, 255, 20});
  DrawCircleLines((int)stickBase.x, (int)stickBase.y, stickR, Color{255, 255, 255, 56});
  Vector2 knob{stickBase.x + touch.move.x * 48.0f, stickBase.y - touch.move.z * 48.0f};
  DrawCircleV(knob, 28.0f, Color{255, 255, 255, 82});
  DrawCircleLines((int)knob.x, (int)knob.y, 28.0f, Color{255, 255, 255, 128});

  for (int i = 0; i < 5; i++) {
    const Btn& b = buttons[i];
    bool on = btnHeld[i];
    Color bg = b.big ? Color{224, 177, 60, 210} : Color{18, 22, 27, 184};
    if (on) bg = Color{224, 177, 60, 230};
    DrawCircleV(b.c, b.r, bg);
    DrawCircleLines((int)b.c.x, (int)b.c.y, b.r, Color{255, 255, 255, 82});
    DrawTextEx(GetFontDefault(), b.label, Vector2{b.c.x - textW(b.label, 10.0f) * 0.5f,
                                                  b.c.y - 5.0f},
               10.0f, 0.8f, b.big ? Color{22, 22, 22, 255} : kText);
  }
}

}  // namespace g6
