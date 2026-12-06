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

// One-frame taps queued by the native Android input hook (see main.cpp). These
// are taps whose press and release both happened between two frames, so the
// game never sampled them as live touch points.
constexpr int kMaxQuickTaps = 16;
float g_quickTapX[kMaxQuickTaps];
float g_quickTapY[kMaxQuickTaps];
int g_quickTapCount = 0;

// Mouse position and touch points arrive in native framebuffer pixels. Convert
// them into the virtual UI space before hit-testing or drawing.
Vector2 uiPointer() {
  Vector2 p = GetMousePosition();
  float s = uiScale();
  if (s > 0.0f) {
    p.x /= s;
    p.y /= s;
  }
  return p;
}

Vector2 uiTouchPoint(int index) {
  Vector2 p = GetTouchPosition(index);
  float s = uiScale();
  if (s > 0.0f) {
    p.x /= s;
    p.y /= s;
  }
  return p;
}

}  // namespace

float uiScale() {
#if defined(__ANDROID__)
  int h = GetScreenHeight();
  if (h <= 0) return 1.0f;
  // Preserve the authored physical size of HUD text and touch targets while the
  // 3D pass uses the whole native framebuffer. The clamp only guards unusual
  // window sizes.
  return clampf((float)h / 720.0f, 0.6f, 4.0f);
#else
  return 1.0f;
#endif
}

int uiWidth() {
  float s = uiScale();
  int w = GetScreenWidth();
  if (s <= 0.0f) return w;
  return (int)std::lround((float)w / s);
}

int uiHeight() {
  float s = uiScale();
  int h = GetScreenHeight();
  if (s <= 0.0f) return h;
  return (int)std::lround((float)h / s);
}

void pushQuickTap(float x, float y) {
  if (g_quickTapCount >= kMaxQuickTaps) return;
  g_quickTapX[g_quickTapCount] = x;
  g_quickTapY[g_quickTapCount] = y;
  g_quickTapCount++;
}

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
  Vector2 m = uiPointer();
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
  Vector2 m = uiPointer();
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
  int W = uiWidth();
  (void)W;
  int H = uiHeight();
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
  int W = uiWidth();
  int H = uiHeight();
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

namespace {

constexpr int MAP_TEX_SIZE = 1024;
constexpr float MAP_WORLD_SIZE = MAP_HALF_SIZE * 2.0f;

Color mapBuildingColor(int cx, int cz) {
  unsigned int h = (unsigned int)(cx * 73856093) ^ (unsigned int)(cz * 19349663);
  int tint = (int)(h % 26u);
  return Color{(unsigned char)(88 + tint), (unsigned char)(96 + tint),
               (unsigned char)(105 + tint), 255};
}

}  // namespace

void UI::ensureMapTexture(Game& game) {
  if (mapTexReady_ && mapTexSeed_ == game.world.seed()) return;
  if (!mapTexReady_) {
    mapTex_ = LoadRenderTexture(MAP_TEX_SIZE, MAP_TEX_SIZE);
    if (mapTex_.texture.id == 0) return;
    SetTextureFilter(mapTex_.texture, TEXTURE_FILTER_BILINEAR);
    mapTexReady_ = true;
  }
  mapTexSeed_ = game.world.seed();

  const float scale = (float)MAP_TEX_SIZE / MAP_WORLD_SIZE;
  auto px = [&](float wx) { return (wx + MAP_HALF_SIZE) * scale; };
  auto pz = [&](float wz) { return (wz + MAP_HALF_SIZE) * scale; };

  BeginTextureMode(mapTex_);
  ClearBackground(Color{13, 34, 48, 255});                      // ocean
  DrawRectangle(0, 0, MAP_TEX_SIZE, MAP_TEX_SIZE, Color{32, 37, 43, 255});  // land

  // Road grid: every city cell boundary is a road, exactly as in the world.
  const float roadPx = std::max(2.0f, ROAD * scale);
  for (int k = -40; k <= 40; k++) {
    float x = px((float)k * CELL);
    float z = pz((float)k * CELL);
    DrawRectangle((int)(x - roadPx * 0.5f), 0, (int)roadPx, MAP_TEX_SIZE,
                  Color{49, 55, 63, 255});
    DrawRectangle(0, (int)(z - roadPx * 0.5f), MAP_TEX_SIZE, (int)roadPx,
                  Color{49, 55, 63, 255});
  }
  for (int k = -40; k <= 40; k++) {
    float x = px((float)k * CELL + CELL * 0.5f);
    float z = pz((float)k * CELL + CELL * 0.5f);
    DrawRectangle((int)(x - 0.7f), 0, 2, MAP_TEX_SIZE, Color{72, 78, 86, 140});
    DrawRectangle(0, (int)(z - 0.7f), MAP_TEX_SIZE, 2, Color{72, 78, 86, 140});
  }

  // Build from a throwaway World so all 400 chunks do not stay resident (and
  // do not leak into the renderer's streaming mesh set). Generation is
  // deterministic from the seed, so this matches the live city exactly.
  World mapWorld;
  mapWorld.setSeed(game.world.seed());
  for (int cx = -MAP_HALF_CHUNKS; cx < MAP_HALF_CHUNKS; cx++) {
    for (int cz = -MAP_HALF_CHUNKS; cz < MAP_HALF_CHUNKS; cz++) {
      Chunk* ch = mapWorld.ensureChunk(cx, cz);
      if (!ch) continue;
      Color col = mapBuildingColor(cx, cz);
      for (const RectXZ& b : ch->boxes) {
        float rx = px(b.x0);
        float rz = pz(b.z0);
        float rw = (b.x1 - b.x0) * scale;
        float rh = (b.z1 - b.z0) * scale;
        if (rw < 0.8f || rh < 0.8f) continue;
        DrawRectangle((int)rx, (int)rz, (int)std::ceil(rw), (int)std::ceil(rh), col);
      }
    }
  }

  // Sand ring around the city, then the hard map boundary.
  int sand = (int)std::ceil(BEACH_W * scale);
  DrawRectangle(0, 0, MAP_TEX_SIZE, sand, Color{196, 174, 122, 255});
  DrawRectangle(0, MAP_TEX_SIZE - sand, MAP_TEX_SIZE, sand, Color{196, 174, 122, 255});
  DrawRectangle(0, 0, sand, MAP_TEX_SIZE, Color{196, 174, 122, 255});
  DrawRectangle(MAP_TEX_SIZE - sand, 0, sand, MAP_TEX_SIZE, Color{196, 174, 122, 255});
  DrawRectangleLinesEx(Rectangle{0.0f, 0.0f, (float)MAP_TEX_SIZE, (float)MAP_TEX_SIZE},
                       2.0f, Color{150, 190, 215, 200});
  EndTextureMode();
}

void UI::drawMapBase(Game& game, Rectangle dest) {
  ensureMapTexture(game);
  if (!mapTexReady_) {
    DrawRectangleRec(dest, Color{25, 29, 34, 255});
    return;
  }
  Rectangle src{0.0f, 0.0f, (float)mapTex_.texture.width, -(float)mapTex_.texture.height};
  DrawTexturePro(mapTex_.texture, src, dest, Vector2{0.0f, 0.0f}, 0.0f, WHITE);
}

void UI::drawMinimap(Game& game, float x0, float y0, float mm) {
  const Player& P = game.s.player;
  float cx = game.s.inCar ? game.s.car.x : P.x;
  float cz = game.s.inCar ? game.s.car.z : P.z;
  const float range = 150.0f;
  float s = (mm * 0.5f) / range;

  ensureMapTexture(game);

  auto tx = [&](float wx) { return x0 + mm * 0.5f + (wx - cx) * s; };
  auto tz = [&](float wz) { return y0 + mm * 0.5f + (wz - cz) * s; };

  BeginScissorMode((int)std::lround(x0 * uiScale()), (int)std::lround(y0 * uiScale()),
                   (int)std::lround(mm * uiScale()), (int)std::lround(mm * uiScale()));
  DrawRectangle((int)x0, (int)y0, (int)mm, (int)mm, Color{13, 34, 48, 255});

  float destX = x0 + mm * 0.5f + (-MAP_HALF_SIZE - cx) * s;
  float destZ = y0 + mm * 0.5f + (-MAP_HALF_SIZE - cz) * s;
  drawMapBase(game, Rectangle{destX, destZ, MAP_WORLD_SIZE * s, MAP_WORLD_SIZE * s});

  for (const Traffic& c : game.s.cars) {
    float x, z;
    approxTrafficPos(c, x, z);
    DrawRectangle((int)tx(x) - 1, (int)tz(z) - 1, 2, 2, Color{70, 140, 205, 230});
  }
  for (const Parked& pk : game.s.parked) {
    DrawRectangle((int)tx(pk.x) - 1, (int)tz(pk.z) - 1, 3, 3, Color{226, 186, 82, 230});
  }
  for (const Cop& c : game.s.cops) {
    DrawCircleV(Vector2{tx(c.x), tz(c.z)}, 2.9f, Color{255, 59, 59, 255});
  }
  for (const RemotePlayer& r : game.remotes) {
    if (r.busted) continue;
    DrawCircleV(Vector2{tx(r.x), tz(r.z)}, 3.2f, toColor(r.color));
  }

  float dir = game.s.inCar ? game.s.car.angle : P.angle;
  float fx = std::sin(dir), fz = std::cos(dir);
  Vector2 c{(float)x0 + mm * 0.5f, (float)y0 + mm * 0.5f};
  Vector2 a{c.x + fx * 8.0f, c.y + fz * 8.0f};
  Vector2 b{c.x - fx * 4.5f - fz * 4.5f, c.y - fz * 4.5f + fx * 4.5f};
  Vector2 d{c.x - fx * 4.5f + fz * 4.5f, c.y - fz * 4.5f - fx * 4.5f};
  DrawTriangle(a, b, d, Color{255, 255, 255, 255});
  DrawTriangle(d, b, a, Color{255, 255, 255, 255});
  DrawCircleV(c, 2.2f, Color{255, 255, 255, 255});

  EndScissorMode();
  DrawRectangleLinesEx(Rectangle{x0 - 1.0f, y0 - 1.0f, mm + 2.0f, mm + 2.0f}, 2.0f,
                       Color{255, 255, 255, 72});
  text("N", x0 + mm - 13.0f, y0 + 4.0f, 11.0f, Color{255, 255, 255, 180});
}

void UI::drawFullMap(Game& game, UiState& st) {
  int W = uiWidth();
  int H = uiHeight();
  DrawRectangle(0, 0, W, H, Color{5, 7, 9, 236});

  float mapSize = std::min((float)W * 0.86f, (float)H * 0.80f);
  mapSize = std::max(220.0f, mapSize);
  float mx = ((float)W - mapSize) * 0.5f;
  float my = ((float)H - mapSize) * 0.5f + 10.0f;
  Rectangle box{mx, my, mapSize, mapSize};

  auto tx = [&](float wx) { return box.x + (wx + MAP_HALF_SIZE) / MAP_WORLD_SIZE * box.width; };
  auto tz = [&](float wz) { return box.y + (wz + MAP_HALF_SIZE) / MAP_WORLD_SIZE * box.height; };

  drawMapBase(game, box);

  for (const Traffic& c : game.s.cars) {
    float x, z;
    approxTrafficPos(c, x, z);
    DrawRectangle((int)tx(x) - 1, (int)tz(z) - 1, 2, 2, Color{70, 140, 205, 220});
  }
  for (const Parked& pk : game.s.parked) {
    DrawRectangle((int)tx(pk.x) - 2, (int)tz(pk.z) - 2, 4, 4, Color{226, 186, 82, 240});
  }
  for (const Cop& c : game.s.cops) {
    DrawCircleV(Vector2{tx(c.x), tz(c.z)}, 4.0f, Color{255, 59, 59, 255});
  }
  for (const RemotePlayer& r : game.remotes) {
    if (r.busted) continue;
    DrawCircleV(Vector2{tx(r.x), tz(r.z)}, 4.2f, toColor(r.color));
    if (r.name.size() && mapSize > 520.0f) {
      textCenter(fit(r.name, 14), tx(r.x), tz(r.z) - 14.0f, 9.0f, toColor(r.color));
    }
  }

  const Player& P = game.s.player;
  float px = game.s.inCar ? game.s.car.x : P.x;
  float pz = game.s.inCar ? game.s.car.z : P.z;
  float dir = game.s.inCar ? game.s.car.angle : P.angle;
  float fx = std::sin(dir), fz = std::cos(dir);
  float arrow = std::max(7.0f, mapSize * 0.014f);
  Vector2 pc{tx(px), tz(pz)};
  Vector2 pa{pc.x + fx * arrow, pc.y + fz * arrow};
  Vector2 pb{pc.x - fx * arrow * 0.55f - fz * arrow * 0.55f,
             pc.y - fz * arrow * 0.55f + fx * arrow * 0.55f};
  Vector2 pd{pc.x - fx * arrow * 0.55f + fz * arrow * 0.55f,
             pc.y - fz * arrow * 0.55f - fx * arrow * 0.55f};
  DrawTriangle(pa, pb, pd, Color{255, 255, 255, 255});
  DrawTriangle(pd, pb, pa, Color{255, 255, 255, 255});

  DrawRectangleLinesEx(box, 2.0f, Color{255, 255, 255, 110});
  text("CITY MAP", box.x, box.y - 34.0f, 22.0f, kGold);
  text("SEED " + std::to_string(game.world.seed()), box.x, box.y - 14.0f, 10.0f, kMuted);
  textRight("N", box.x + box.width, box.y - 34.0f, 18.0f, Color{255, 255, 255, 190});

  float ly = box.y + box.height + 12.0f;
  DrawCircleV(Vector2{box.x + 6.0f, ly + 6.0f}, 4.0f, Color{255, 59, 59, 255});
  text("COPS", box.x + 16.0f, ly, 11.0f, kText);
  DrawRectangle((int)box.x + 72, (int)ly + 3, 4, 4, Color{226, 186, 82, 240});
  text("PARKED", box.x + 82.0f, ly, 11.0f, kText);
  DrawRectangle((int)box.x + 160, (int)ly + 3, 4, 4, Color{70, 140, 205, 220});
  text("TRAFFIC", box.x + 170.0f, ly, 11.0f, kText);
  textRight("[N] / MAP CLOSE", box.x + box.width, ly, 11.0f, kMuted);
  (void)st;
}

void UI::drawMapOnly(Game& game, UiState& st, float dt) {
  (void)dt;
  drawFullMap(game, st);
}

void UI::drawNameTags(Game& game) {
  if (game.remotes.empty()) return;
  int W = uiWidth();
  int H = uiHeight();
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
    // GetWorldToScreen works in native framebuffer space; the HUD is drawn in
    // the virtual (scaled) UI space.
    float ss = uiScale();
    if (ss > 0.0f) {
      sp.x /= ss;
      sp.y /= ss;
    }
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

void UI::drawWeaponHud(Game& game) {
  int idx = clampi(game.s.weapon, 0, WEAPON_COUNT - 1);
  const WeaponDef& w = WEAPONS[idx];

  const float panelW = 186.0f;
  const float panelH = 56.0f;
  Rectangle p{18.0f, 124.0f, panelW, panelH};
  DrawRectangleRounded(p, 0.28f, 6, Color{0, 0, 0, 125});
  DrawRectangleRoundedLinesEx(p, 0.28f, 6, 1.2f, Color{255, 255, 255, 40});

  text(std::to_string(idx + 1), p.x + 10.0f, p.y + 9.0f, 15.0f, kGold);
  text(w.label, p.x + 30.0f, p.y + 8.0f, 14.0f, kText);
  DrawRectangleRounded(Rectangle{p.x + p.width - 42.0f, p.y + 10.0f, 32.0f, 10.0f},
                       0.5f, 4, toColor(w.swatch));

  std::string ammo;
  Color ammoCol = kText;
  if (w.melee) {
    ammo = "MELEE";
    ammoCol = Color{214, 204, 182, 220};
  } else if (game.s.reloadT > 0.0f) {
    ammo = "RELOADING";
    ammoCol = Color{255, 210, 120, 255};
    float total = std::max(0.001f, w.reloadTime);
    float frac = clampf(1.0f - game.s.reloadT / total, 0.0f, 1.0f);
    DrawRectangleRounded(Rectangle{p.x + 10.0f, p.y + 40.0f, p.width - 20.0f, 5.0f},
                         0.5f, 4, Color{255, 255, 255, 40});
    DrawRectangleRounded(Rectangle{p.x + 10.0f, p.y + 40.0f,
                                   (p.width - 20.0f) * frac, 5.0f},
                         0.5f, 4, kGold);
  } else {
    ammo = std::to_string(game.s.mag[idx]) + " / " + std::to_string(w.magSize);
    if (game.s.mag[idx] <= 0) ammoCol = kDanger;
  }
  text(ammo, p.x + 30.0f, p.y + 29.0f, 12.0f, ammoCol);
  if (!w.melee) {
    textRight("F RELOAD", p.x + p.width - 10.0f, p.y + 30.0f, 9.0f,
              Color{255, 255, 255, 110});
  }
}

void UI::drawWeaponWheel(Game& game) {
  if (!game.s.wheelOpen) return;
  int W = uiWidth();
  int H = uiHeight();
  float cx = (float)W * 0.5f;
  float cy = (float)H * 0.5f;
  float radius = std::min((float)W, (float)H) * 0.29f;
  float itemR = radius * 0.235f;
  float outer = radius + itemR + 8.0f;

  DrawRectangle(0, 0, W, H, Color{4, 6, 9, 145});
  DrawCircleV(Vector2{cx, cy}, outer, Color{12, 15, 20, 190});
  DrawCircleLines((int)cx, (int)cy, outer, Color{255, 255, 255, 60});

  const float slice = TAU / (float)WEAPON_COUNT;
  for (int i = 0; i < WEAPON_COUNT; i++) {
    // Slot 0 sits at the top, matching Game::wheelAim's screen-space angle.
    float ang = -PI * 0.5f + (float)i * slice;
    Vector2 sc{cx + std::cos(ang) * radius, cy + std::sin(ang) * radius};
    bool hover = i == game.s.wheelHover;
    bool cur = i == game.s.weapon;
    Color bg = hover ? Color{224, 177, 60, 235} : Color{22, 27, 33, 232};
    DrawCircleV(sc, itemR, bg);
    DrawCircleLines((int)sc.x, (int)sc.y, itemR,
                    cur ? kGold : (hover ? Color{255, 245, 210, 255}
                                         : Color{255, 255, 255, 70}));
    if (cur && !hover) {
      DrawCircleLines((int)sc.x, (int)sc.y, itemR - 3.0f, Color{224, 177, 60, 160});
    }
    Color fg = hover ? Color{24, 20, 10, 255} : kText;
    textCenter(WEAPONS[i].label, sc.x, sc.y - 11.0f, 9.5f, fg);
    textCenter(std::to_string(i + 1), sc.x, sc.y + 3.0f, 9.0f,
               hover ? Color{48, 38, 12, 255} : kMuted);
  }

  const WeaponDef& hov = WEAPONS[clampi(game.s.wheelHover, 0, WEAPON_COUNT - 1)];
  textCenter(hov.label, cx, cy - 22.0f, 22.0f, kGold);
  textCenter(WEAPONS[clampi(game.s.weapon, 0, WEAPON_COUNT - 1)].label, cx, cy + 4.0f,
             10.0f, kMuted);
  textCenter("HOLD TAB / LB / WPN, THEN AIM", cx, cy + 22.0f, 9.0f,
             Color{255, 255, 255, 130});
}

void UI::drawHud(Game& game, UiState& st, float dt) {
  (void)dt;
  int W = uiWidth();
  int H = uiHeight();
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
    textCenter("WASD move  -  mouse look  -  click fire  -  Tab weapon wheel  -  E vehicle",
               (float)W * 0.5f, (float)H - 42.0f, 11.0f,
               Color{255, 255, 255, (unsigned char)(150.0f * a)});
    textCenter("1-8 weapons  -  F reload  -  N map  -  T chat  -  R radio  -  F1 help",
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
  int W = uiWidth();
  int H = uiHeight();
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
  int W = uiWidth();
  int H = uiHeight();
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
  Rectangle closeBtn{p.x + pw - 22.0f - 64.0f, p.y + 18.0f, 64.0f, 26.0f};
  if (button(closeBtn, "CLOSE")) {
    st.lobbyOpen = false;
    st.field = 0;
  }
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
  int W = uiWidth();
  int H = uiHeight();
  DrawRectangle(0, 0, W, H, Color{5, 7, 9, 158});
  float pw = std::min((float)W * 0.94f, 500.0f);
  float ph = std::min((float)H * 0.94f, 540.0f);
  Rectangle p{((float)W - pw) * 0.5f, ((float)H - ph) * 0.5f, pw, ph};
  panel(p);

  float x = p.x + 22.0f, y = p.y + 18.0f;
  text("CONTROLS", x, y, 22.0f, kGold);
  y += 32.0f;
  const char* lines[] = {
      "W A S D / arrows    move / drive",
      "Mouse               look (captured)",
      "Left click          use weapon",
      "Tab (hold)          weapon wheel, aim to pick",
      "1 - 8               quick-select weapon",
      "F                   reload",
      "E                   enter / exit vehicle",
      "Shift               sprint",
      "Space               handbrake / jump",
      "T                   text chat",
      "R                   cycle radio station",
      "N                   full city map",
      "Mouse wheel         camera distance / wheel slots",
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
      "LB hold weapon wheel (aim with right stick),",
      "Y radio, X chat, D-pad cycle weapons.",
  };
  const int lineCount = (int)(sizeof(lines) / sizeof(lines[0]));
  float lh = std::min(20.0f, (p.height - 72.0f) / (float)lineCount);
  float fontSize = clampf(lh * 0.62f, 9.0f, 12.0f);
  for (const char* line : lines) {
    text(line, x, y, fontSize, kText);
    y += lh;
  }
  text("F1 or ESC closes", x, y + 2.0f, 11.0f, kMuted);
  st.helpOpen = true;
}

void UI::draw(Game& game, UiState& st, float dt) {
  drawHud(game, st, dt);
  drawWeaponHud(game);

  if (st.chatOpen) drawChatInput(game, st);
  if (st.pauseOpen) drawPause(game, st, dt);
  if (st.lobbyOpen) drawLobby(game, st, dt);
  if (st.helpOpen) drawHelp(st);
  drawWeaponWheel(game);
}

void UI::drawTouchControls(Game& game, UiState& st, TouchInput& touch) {
  (void)game;
  touch.move = Vec2{0.0f, 0.0f};
  touch.look = Vec2{0.0f, 0.0f};
  touch.fire = false;
  touch.run = false;
  touch.enterCar = false;
  touch.radio = false;
  touch.reload = false;
  touch.jump = false;
  touch.pause = false;
  touch.mapToggle = false;
  touch.weaponWheel = false;
  touch.wheelX = 0.0f;
  touch.wheelY = 0.0f;

  // Drain quick taps even while the controls are hidden, so a stale tap cannot
  // fire when a menu closes.
  Vector2 quickPos[kMaxQuickTaps];
  int quickCount = g_quickTapCount;
  if (quickCount > kMaxQuickTaps) quickCount = kMaxQuickTaps;
  for (int i = 0; i < quickCount; i++) {
    Vector2 q{g_quickTapX[i], g_quickTapY[i]};
    float s = uiScale();
    if (s > 0.0f) {
      q.x /= s;
      q.y /= s;
    }
    quickPos[i] = q;
  }
  g_quickTapCount = 0;

  if (!st.touchMode) return;
  if (st.pauseOpen || st.lobbyOpen || st.helpOpen) return;

  int W = uiWidth();
  int H = uiHeight();
  // Scale the whole cluster with the shortest screen edge so phones and
  // tablets get comfortable targets without overflowing.
  float u = clampf(std::min((float)W, (float)H) / 720.0f, 0.72f, 1.55f);
  float pad = 20.0f * u;

  Vector2 stickBase{pad + 66.0f * u, (float)H - pad - 66.0f * u};
  float stickR = 66.0f * u;

  enum { BTN_FIRE, BTN_CAR, BTN_RUN, BTN_RADIO, BTN_CHAT, BTN_WPN, BTN_MAP,
         BTN_JUMP, BTN_RELOAD, BTN_PAUSE, BTN_COUNT };
  static_assert((int)BTN_COUNT == kTouchButtonCount, "update kTouchButtonCount");
  struct Btn {
    Vector2 c;
    float r;
    const char* label;
    bool big;
  };
  Btn buttons[BTN_COUNT];
  buttons[BTN_FIRE] = {Vector2{(float)W - pad - 48.0f * u, (float)H - pad - 48.0f * u},
                       48.0f * u, "FIRE", true};
  buttons[BTN_WPN] = {Vector2{(float)W - pad - 48.0f * u, (float)H - pad - 164.0f * u},
                      31.0f * u, "WPN", false};
  buttons[BTN_CAR] = {Vector2{(float)W - pad - 146.0f * u, (float)H - pad - 48.0f * u},
                      31.0f * u, "CAR", false};
  buttons[BTN_RUN] = {Vector2{(float)W - pad - 146.0f * u, (float)H - pad - 128.0f * u},
                      28.0f * u, "RUN", false};
  buttons[BTN_RADIO] = {Vector2{(float)W - pad - 240.0f * u, (float)H - pad - 48.0f * u},
                        26.0f * u, "RADIO", false};
  buttons[BTN_MAP] = {Vector2{(float)W - pad - 240.0f * u, (float)H - pad - 120.0f * u},
                      25.0f * u, "MAP", false};
  buttons[BTN_CHAT] = {Vector2{(float)W - pad - 240.0f * u, (float)H - pad - 196.0f * u},
                       24.0f * u, "CHAT", false};
  buttons[BTN_JUMP] = {Vector2{(float)W - pad - 146.0f * u, (float)H - pad - 214.0f * u},
                       28.0f * u, "JUMP", false};
  buttons[BTN_RELOAD] = {Vector2{(float)W - pad - 48.0f * u, (float)H - pad - 252.0f * u},
                         26.0f * u, "RELOAD", false};
  buttons[BTN_PAUSE] = {Vector2{(float)W * 0.5f, pad + 24.0f * u},
                        24.0f * u, "PAUSE", false};

  auto inside = [&](Vector2 p, Vector2 c, float r) {
    float dx = p.x - c.x, dz = p.y - c.y;
    return dx * dx + dz * dz <= r * r;
  };

  int count = GetTouchPointCount();
  if (count > 32) count = 32;
  int ids[32];
  Vector2 pos[32];
  bool synthetic[32] = {};
  for (int i = 0; i < count; i++) {
    ids[i] = GetTouchPointId(i);
    pos[i] = uiTouchPoint(i);
  }
  // Flash queued one-frame taps as synthetic fingers. Negative ids keep them
  // distinct from any real pointer.
  for (int q = 0; q < quickCount && count < 32; q++) {
    ids[count] = -2 - q;
    pos[count] = quickPos[q];
    synthetic[count] = true;
    count++;
  }
  auto alive = [&](int id) {
    for (int i = 0; i < count; i++) {
      if (ids[i] == id) return true;
    }
    return false;
  };

  // Release button fingers that lifted, even if they never drew another frame.
  // Synthetic ids are negative, so compare against -1 rather than >= 0.
  for (int b = 0; b < BTN_COUNT; b++) {
    if (buttonOwner_[b] != -1 && !alive(buttonOwner_[b])) buttonOwner_[b] = -1;
  }
  if (stickId_ >= 0 && !alive(stickId_)) stickId_ = -1;
  if (lookId_ >= 0 && !alive(lookId_)) lookId_ = -1;

  bool btnHeld[BTN_COUNT] = {};
  bool mapOnly = st.mapOpen;

  for (int i = 0; i < count; i++) {
    int id = ids[i];
    Vector2 p = pos[i];
    bool claimed = false;

    // 1. A finger that owns a button keeps it, wherever it slides.
    for (int b = 0; b < BTN_COUNT; b++) {
      if (buttonOwner_[b] == id) {
        btnHeld[b] = true;
        claimed = true;
        break;
      }
    }

    // 2. Claim a free button before the look/stick logic can grab the touch.
    //    Ownership is per finger, so a look drag can never slide onto FIRE.
    bool ownsPointer = id == stickId_ || id == lookId_;
    if (!claimed && !ownsPointer) {
      for (int b = 0; b < BTN_COUNT; b++) {
        if (mapOnly && b != BTN_MAP) continue;
        if (buttonOwner_[b] != -1) continue;
        if (!inside(p, buttons[b].c, buttons[b].r + 10.0f * u)) continue;
        buttonOwner_[b] = id;
        btnHeld[b] = true;
        claimed = true;
        break;
      }
    }

    if (claimed) {
      if (buttonOwner_[BTN_WPN] == id) {
        touch.wheelX = p.x - buttons[BTN_WPN].c.x;
        touch.wheelY = p.y - buttons[BTN_WPN].c.y;
      }
      continue;
    }
    // Synthetic quick taps only press buttons; never the stick or look area.
    if (synthetic[i]) continue;
    if (mapOnly) continue;

    if (id == stickId_) {
      Vector2 d{p.x - stickBase.x, p.y - stickBase.y};
      float len = std::sqrt(d.x * d.x + d.y * d.y);
      if (len > 0.001f) {
        float cl = std::min(len, stickR) / stickR;
        touch.move.x = (d.x / len) * cl;
        touch.move.z = -(d.y / len) * cl;
      }
      continue;
    }
    if (id == lookId_) {
      touch.look.x += p.x - lookLast_.x;
      touch.look.z += p.y - lookLast_.y;
      lookLast_ = p;
      continue;
    }
    if (stickId_ < 0 && p.x < (float)W * 0.44f && p.y > (float)H * 0.40f &&
        inside(p, stickBase, stickR + pad * 2.0f)) {
      stickId_ = id;
      Vector2 d{p.x - stickBase.x, p.y - stickBase.y};
      float len = std::sqrt(d.x * d.x + d.y * d.y);
      if (len > 0.001f) {
        float cl = std::min(len, stickR) / stickR;
        touch.move.x = (d.x / len) * cl;
        touch.move.z = -(d.y / len) * cl;
      }
      continue;
    }
    if (lookId_ < 0 && p.x > (float)W * 0.42f) {
      lookId_ = id;
      lookLast_ = p;
      continue;
    }
  }

  touch.fire = btnHeld[BTN_FIRE];
  touch.run = btnHeld[BTN_RUN];
  touch.weaponWheel = btnHeld[BTN_WPN];
  touch.enterCar = btnHeld[BTN_CAR] && !touchHeldPrev_[BTN_CAR];
  touch.radio = btnHeld[BTN_RADIO] && !touchHeldPrev_[BTN_RADIO];
  touch.reload = btnHeld[BTN_RELOAD] && !touchHeldPrev_[BTN_RELOAD];
  touch.jump = btnHeld[BTN_JUMP] && !touchHeldPrev_[BTN_JUMP];
  touch.pause = btnHeld[BTN_PAUSE] && !touchHeldPrev_[BTN_PAUSE];
  touch.mapToggle = btnHeld[BTN_MAP] && !touchHeldPrev_[BTN_MAP];
  if (btnHeld[BTN_CHAT] && !touchHeldPrev_[BTN_CHAT]) {
    if (!st.chatOpen) {
      st.chatOpen = true;
      st.field = 4;
      st.chatText.clear();
      st.cursorCaptured = false;
    } else {
      st.chatOpen = false;
      st.field = 0;
    }
  }
  for (int b = 0; b < BTN_COUNT; b++) touchHeldPrev_[b] = btnHeld[b];

  // ---- draw virtual controls
  if (mapOnly) {
    const Btn& b = buttons[BTN_MAP];
    DrawCircleV(b.c, b.r, Color{224, 177, 60, 230});
    DrawCircleLines((int)b.c.x, (int)b.c.y, b.r, Color{255, 255, 255, 110});
    DrawTextEx(GetFontDefault(), b.label,
               Vector2{b.c.x - textW(b.label, 10.0f) * 0.5f, b.c.y - 5.0f}, 10.0f, 0.8f,
               Color{22, 22, 22, 255});
    return;
  }

  DrawCircleV(stickBase, stickR, Color{255, 255, 255, 20});
  DrawCircleLines((int)stickBase.x, (int)stickBase.y, stickR, Color{255, 255, 255, 56});
  Vector2 knob{stickBase.x + touch.move.x * stickR * 0.75f,
               stickBase.y - touch.move.z * stickR * 0.75f};
  DrawCircleV(knob, stickR * 0.44f, Color{255, 255, 255, 82});
  DrawCircleLines((int)knob.x, (int)knob.y, stickR * 0.44f, Color{255, 255, 255, 128});

  for (int i = 0; i < BTN_COUNT; i++) {
    const Btn& b = buttons[i];
    bool on = btnHeld[i];
    Color bg = b.big ? Color{224, 177, 60, 210} : Color{18, 22, 27, 184};
    if (i == BTN_WPN && game.s.wheelOpen) bg = Color{224, 177, 60, 240};
    if (on) bg = Color{224, 177, 60, 235};
    DrawCircleV(b.c, b.r, bg);
    DrawCircleLines((int)b.c.x, (int)b.c.y, b.r, Color{255, 255, 255, 82});
    float labelSize = clampf(b.r * 0.30f, 8.0f, 11.0f);
    DrawTextEx(GetFontDefault(), b.label,
               Vector2{b.c.x - textW(b.label, labelSize) * 0.5f,
                       b.c.y - labelSize * 0.5f},
               labelSize, 0.8f, (b.big || on) ? Color{22, 22, 22, 255} : kText);
  }
}

}  // namespace g6
