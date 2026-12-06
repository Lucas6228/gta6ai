#pragma once

#include <string>

#include <raylib.h>

#include "game/game.h"

namespace g6 {

// Virtual controls for touch screens, filled once per frame by the UI.
struct TouchInput {
  Vec2 move{0.0f, 0.0f};
  Vec2 look{0.0f, 0.0f};
  bool fire = false;
  bool run = false;
  bool enterCar = false;
  bool radio = false;
  bool reload = false;
  bool jump = false;
  bool pause = false;
  bool mapToggle = false;
  // True while the WPN button is held. wheelX/wheelY is the finger offset from
  // the centre of the screen, used to pick a slot on the radial weapon wheel.
  bool weaponWheel = false;
  float wheelX = 0.0f;
  float wheelY = 0.0f;
};

// Android can deliver a tap's down and up inside a single frame. Raylib then
// reports no live touch point when the game samples input, so the tap would be
// lost. The native input hook queues such taps here; drawTouchControls flashes
// them as synthetic fingers for exactly one frame.
void pushQuickTap(float x, float y);

// Android renders the 3D scene directly into the device's native framebuffer.
// The HUD was authored for a 720p-tall landscape layout, so it is drawn in a
// virtual coordinate space and scaled up uniformly. On every other platform the
// scale is 1, so these helpers return the real screen size.
float uiScale();
int uiWidth();
int uiHeight();

// Number of virtual buttons drawn by UI::drawTouchControls. Kept in sync with
// the BTN_* enum in ui.cpp (a static_assert there enforces it).
constexpr int kTouchButtonCount = 10;

struct UiState {
  bool pauseOpen = false;
  bool lobbyOpen = false;
  bool chatOpen = false;
  bool helpOpen = false;
  int field = 0;  // 0 none, 1 name, 2 room code, 4 chat
  std::string chatText;
  std::string nameEdit;
  std::string roomEdit;
  bool confirmReset = false;
  float confirmTimer = 0.0f;
  bool touchMode = false;
  bool cursorCaptured = false;
  bool mapOpen = false;
};

class UI {
 public:
  void draw(Game& game, UiState& st, float dt);
  // Draws only the HUD/map/touch layer while the full-screen city map is open.
  void drawMapOnly(Game& game, UiState& st, float dt);
  void drawTouchControls(Game& game, UiState& st, TouchInput& touch);

  // Text entry helpers, called from the app when a game field has focus.
  void textChar(UiState& st, int codepoint);
  void backspace(UiState& st);
  void clearField(UiState& st);
  bool fieldActive(const UiState& st) const { return st.field != 0; }
  void applyName(Game& game, UiState& st);

 private:
  void drawHud(Game& game, UiState& st, float dt);
  void drawMinimap(Game& game, float x, float y, float size);
  void drawWeaponHud(Game& game);
  void drawWeaponWheel(Game& game);
  void drawFullMap(Game& game, UiState& st);
  void ensureMapTexture(Game& game);
  void drawMapBase(Game& game, Rectangle dest);
  void drawChatLog(Game& game, bool chatOpen);
  void drawChatInput(Game& game, UiState& st);
  void drawPause(Game& game, UiState& st, float dt);
  void drawLobby(Game& game, UiState& st, float dt);
  void drawHelp(UiState& st);
  void drawNameTags(Game& game);

  bool button(Rectangle r, const std::string& label, bool primary = false, bool active = false);
  void panel(Rectangle r);
  void field(Rectangle r, const std::string& value, int fieldId, UiState& st,
             const std::string& placeholder, bool password = false);

  int stickId_ = -1;
  int lookId_ = -1;
  int wheelId_ = -1;
  Vector2 stickCenter_{};
  Vector2 lookLast_{};
  Vector2 wheelStart_{};
  Vector2 wheelLast_{};
  Vector2 wheelDrag_{};
  // Each virtual button remembers which finger claimed it. A look/stick finger
  // can therefore never slide onto FIRE (or any other button) and trigger it.
  int buttonOwner_[kTouchButtonCount] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
  bool touchHeldPrev_[kTouchButtonCount] = {};
  RenderTexture2D mapTex_{};
  uint32_t mapTexSeed_ = 0;
  bool mapTexReady_ = false;
};

}  // namespace g6
