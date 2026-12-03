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
};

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
};

class UI {
 public:
  void draw(Game& game, UiState& st, float dt);
  void drawTouchControls(Game& game, UiState& st, TouchInput& touch);

  // Text entry helpers, called from the app when a game field has focus.
  void textChar(UiState& st, int codepoint);
  void backspace(UiState& st);
  void clearField(UiState& st);
  bool fieldActive(const UiState& st) const { return st.field != 0; }
  void applyName(Game& game, UiState& st);

 private:
  void drawHud(Game& game, UiState& st, float dt);
  void drawWeaponWheel(Game& game);
  void drawMinimap(Game& game, float x, float y, float size);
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
  Vector2 stickCenter_{};
  Vector2 lookLast_{};
  bool touchHeldPrev_[5] = {false, false, false, false, false};
};

}  // namespace g6
