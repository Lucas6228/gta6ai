#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <raylib.h>
#include <rlgl.h>

#if defined(__ANDROID__)
#include <android_native_app_glue.h>

// raylib's Android backend defines this but does not declare it in raylib.h.
extern "C" struct android_app *GetAndroidApp(void);
#endif

#include "audio/radio.h"
#include "game/version.h"
#include "game/game.h"
#include "render/renderer.h"
#include "render/ui.h"

using namespace g6;

namespace {

float clampStick(float v) {
  if (std::abs(v) < 0.18f) return 0.0f;
  float s = (v - (v > 0 ? 0.18f : -0.18f)) / (1.0f - 0.18f);
  return clampf(s, -1.0f, 1.0f);
}

void printHelp() {
  std::puts("GRAND THEFT OTOMATIC VI - native edition");
  std::puts("");
  std::puts("Controls:");
  std::puts("  WASD / arrows     move / drive");
  std::puts("  Mouse             look");
  std::puts("  Left click        shoot");
  std::puts("  E                 enter / exit vehicle");
  std::puts("  Shift             sprint");
  std::puts("  Space             handbrake");
  std::puts("  T                 text chat");
  std::puts("  R                 cycle radio");
  std::puts("  Mouse wheel       camera distance");
  std::puts("  M                 online panel");
  std::puts("  P                 pause menu");
  std::puts("  F1                help");
  std::puts("  ESC               close menu / release mouse");
  std::puts("");
  std::puts("Online: host a game and share the 5-character room code.");
  std::puts("Friends join with: gta6 --join ROOMCODE");
  std::puts("Gameplay uses direct WebRTC peer links with STUN-assisted NAT traversal.");
  std::puts("");
  std::puts("Every car seats two. The first player in drives; if the driver leaves,");
  std::puts("the passenger takes the wheel and the car stays for everyone else.");
}

}  // namespace

int runGame(int argc, char** argv) {
  int smokeFrames = 0;
  const char* shotPath = "gta6_smoke.png";
  bool smokeMenu = false;
  bool smokeLobby = false;
  bool hostRequested = false;
  std::string joinAddr;
  std::string nameOverride;
  std::string sayText;

  for (int i = 1; i < argc; i++) {
    if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
      printHelp();
      return 0;
    }
    if (std::strcmp(argv[i], "--version") == 0) {
      std::puts(("gta6 native " + std::string(GAME_VERSION)).c_str());
      return 0;
    }
    if (std::strcmp(argv[i], "--smoke") == 0) {
      smokeFrames = 120;
      if (i + 1 < argc && argv[i + 1][0] != '-') smokeFrames = std::atoi(argv[++i]);
      if (smokeFrames <= 0) smokeFrames = 120;
    }
    if (std::strcmp(argv[i], "--shot") == 0 && i + 1 < argc) {
      shotPath = argv[++i];
    }
    if (std::strcmp(argv[i], "--menu") == 0) smokeMenu = true;
    if (std::strcmp(argv[i], "--lobby") == 0) smokeLobby = true;
    if (std::strcmp(argv[i], "--host") == 0) {
      hostRequested = true;
    }
    if (std::strcmp(argv[i], "--join") == 0 && i + 1 < argc) {
      joinAddr = argv[++i];
    }
    if (std::strcmp(argv[i], "--name") == 0 && i + 1 < argc) {
      nameOverride = argv[++i];
    }
    if (std::strcmp(argv[i], "--say") == 0 && i + 1 < argc) {
      sayText = argv[++i];
    }
  }

  unsigned int flags = FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT;
  SetConfigFlags(flags);
  InitWindow(1280, 720, "GRAND THEFT OTOMATIC VI");
  SetExitKey(KEY_NULL);
  SetWindowMinSize(800, 450);
  InitAudioDevice();

  Game game;
  if (!nameOverride.empty()) game.setPlayerName(nameOverride);
  if (hostRequested) game.startHost();
  if (!joinAddr.empty()) game.joinRoom(joinAddr);
  Renderer renderer;
  renderer.init();
  Radio radio;
  radio.init();

  UI ui;
  UiState st;
  st.nameEdit = game.playerName;
  if (smokeMenu) st.pauseOpen = true;
  if (smokeLobby) {
    st.lobbyOpen = true;
    st.nameEdit = game.playerName;
  }
  TouchInput touch;

  int frameCounter = 0;

  bool padSeen = false;
  bool padAPrev = false, padBPrev = false, padYPrev = false, padXPrev = false;
  int framesToSkipLook = 2;
  double accum = 0.0;
  const double step = 1.0 / 60.0;

  bool running = true;
  while (running && !WindowShouldClose()) {
    float frame = GetFrameTime();
    if (!std::isfinite(frame) || frame < 0.0f) frame = 0.0f;
    if (frame > 0.1f) frame = 0.1f;

    game.setAspect((float)GetScreenWidth() / (float)std::max(1, GetScreenHeight()));

    // ------------------------------------------------------------ menus
    if (game.closeLobbyRequested) {
      game.closeLobbyRequested = false;
      st.lobbyOpen = false;
      st.field = 0;
    }
    if (game.lobbyRequested) {
      game.lobbyRequested = false;
      if (st.lobbyOpen) {
        st.lobbyOpen = false;
        st.field = 0;
      } else {
        st.lobbyOpen = true;
        st.pauseOpen = false;
        st.helpOpen = false;
        st.nameEdit = game.playerName;
        st.field = 0;
      }
    }
    if (game.antiJustBanned) {
      game.antiJustBanned = false;
      st.lobbyOpen = true;
      st.pauseOpen = false;
      st.field = 0;
    }

    if (st.field != 0) {
      int cp = 0;
      while ((cp = GetCharPressed()) > 0) ui.textChar(st, cp);
      if (IsKeyPressed(KEY_BACKSPACE)) ui.backspace(st);
    }

    bool chatTyping = st.chatOpen && st.field == 4;

    if (IsKeyPressed(KEY_ESCAPE)) {
      if (st.chatOpen) {
        st.chatOpen = false;
        st.chatText.clear();
        st.field = 0;
      } else if (st.field != 0) {
        st.field = 0;
      } else if (st.helpOpen) {
        st.helpOpen = false;
      } else if (st.lobbyOpen) {
        ui.applyName(game, st);
        st.lobbyOpen = false;
        st.field = 0;
      } else if (st.pauseOpen) {
        st.pauseOpen = false;
      } else {
        st.cursorCaptured = false;
      }
    }

    bool enterKey = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
    if (enterKey) {
      if (st.chatOpen) {
        if (!st.chatText.empty()) game.chatSend(st.chatText);
        st.chatText.clear();
        st.chatOpen = false;
        st.field = 0;
      } else if (st.lobbyOpen && st.field != 0) {
        if (st.field == 1) {
          ui.applyName(game, st);
        } else if (st.field == 2) {
          ui.applyName(game, st);
          game.joinRoom(st.roomEdit);
          st.field = 0;
        }
      } else if (st.pauseOpen) {
        st.pauseOpen = false;
      }
    }

    if (st.field == 0 && !chatTyping) {
      if (IsKeyPressed(KEY_T)) {
        st.chatOpen = true;
        st.chatText.clear();
        st.field = 4;
        st.cursorCaptured = false;
      }
      if (IsKeyPressed(KEY_F1)) {
        st.helpOpen = !st.helpOpen;
        st.field = 0;
      }
      if (IsKeyPressed(KEY_M)) {
        if (st.helpOpen) {
          st.helpOpen = false;
        } else if (st.lobbyOpen) {
          ui.applyName(game, st);
          st.lobbyOpen = false;
          st.field = 0;
        } else {
          st.lobbyOpen = true;
          st.pauseOpen = false;
          st.nameEdit = game.playerName;
          st.field = 0;
        }
      }
      if (IsKeyPressed(KEY_P)) {
        if (st.lobbyOpen) {
          ui.applyName(game, st);
          st.lobbyOpen = false;
          st.field = 0;
        } else {
          st.pauseOpen = !st.pauseOpen;
          st.field = 0;
          if (st.pauseOpen) game.saveNow();
        }
      }
    }

    if (st.chatOpen) st.field = 4;

    // ------------------------------------------------------ gamepad poll
    bool padAvailable = IsGamepadAvailable(0);
    if (padAvailable && !padSeen) {
      game.chatAdd("SYSTEM", "CONTROLLER CONNECTED", {0.55f, 1.0f, 0.65f});
    } else if (!padAvailable && padSeen) {
      game.chatAdd("SYSTEM", "CONTROLLER DISCONNECTED", {1.0f, 0.55f, 0.45f});
    }
    padSeen = padAvailable;

    bool padA = false, padB = false, padY = false, padX = false;
    float padLX = 0.0f, padLY = 0.0f, padRX = 0.0f, padRY = 0.0f, padRT = 0.0f;
    if (padAvailable) {
      padLX = clampStick(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X));
      padLY = clampStick(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y));
      padRX = clampStick(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X));
      padRY = clampStick(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_Y));
      padRT = GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_TRIGGER);
      padA = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
      padB = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) ||
             IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_TRIGGER_2);
      padY = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_UP);
      padX = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT);
    }

    bool menuOpen = st.pauseOpen || st.lobbyOpen || st.helpOpen;
    bool focusGame = !menuOpen && !st.chatOpen;

    if (focusGame) {
      if (padA && !padAPrev) game.toggleCar();
      if (padY && !padYPrev) game.cycleRadio();
      if (padX && !padXPrev) {
        st.chatOpen = true;
        st.chatText.clear();
        st.field = 4;
        st.cursorCaptured = false;
      }
      if (touch.enterCar) game.toggleCar();
      if (touch.radio) game.cycleRadio();
      if (st.field == 0 && !st.chatOpen) {
        if (IsKeyPressed(KEY_E)) game.toggleCar();
        if (IsKeyPressed(KEY_R)) game.cycleRadio();
        if (IsKeyPressed(KEY_V)) game.toggleFirstPerson();
        game.setWheelHeld(IsKeyDown(KEY_Q));
        if (IsKeyPressed(KEY_ONE)) game.setWeapon(0);
        if (IsKeyPressed(KEY_TWO)) game.setWeapon(1);
        if (IsKeyPressed(KEY_THREE)) game.setWeapon(2);
        if (game.wheelOpen) {
          float wheelMove = GetMouseWheelMove();
          if (wheelMove > 0.5f) game.cycleWeapon(-1);
          else if (wheelMove < -0.5f) game.cycleWeapon(1);
        }
      }
      float wheel = GetMouseWheelMove();
      if (wheel != 0.0f) game.cam.dist = clampf(game.cam.dist - wheel * 1.6f, 6.0f, 48.0f);
    }
    padAPrev = padA;
    padBPrev = padB;
    padYPrev = padY;
    padXPrev = padX;

    if (!st.touchMode && GetTouchPointCount() > 0) st.touchMode = true;

    // --------------------------------------------------------- cursor
    bool wantCapture = focusGame && IsWindowFocused();
    if (wantCapture != st.cursorCaptured) {
      if (wantCapture) DisableCursor();
      else EnableCursor();
      st.cursorCaptured = wantCapture;
      framesToSkipLook = 2;
    }
    if (!IsWindowFocused()) {
      st.cursorCaptured = false;
      EnableCursor();
    }

    if (framesToSkipLook > 0) framesToSkipLook--;

    // ----------------------------------------------------------- input
    float mx = 0.0f, mz = 0.0f;
    if (focusGame) {
      if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) mx += 1.0f;
      if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) mx -= 1.0f;
      if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) mz += 1.0f;
      if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) mz -= 1.0f;
      mx += padLX;
      mz -= padLY;
      mx += touch.move.x;
      mz += touch.move.z;
      float len = std::sqrt(mx * mx + mz * mz);
      if (len > 1.0f) {
        mx /= len;
        mz /= len;
      }
    }
    game.setMove(mx, mz);

    bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    bool sprint = focusGame && (shift || padB || touch.run);
    bool handbrake = focusGame && (IsKeyDown(KEY_SPACE) || padB);
    game.setSprint(sprint);
    game.setHandbrake(handbrake);
    if (focusGame && IsKeyPressed(KEY_SPACE)) game.requestJump();

    bool fire = false;
    if (focusGame) {
      if (st.cursorCaptured && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) fire = true;
      if (padAvailable && (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_2) || padRT > 0.4f)) {
        fire = true;
      }
      if (touch.fire) fire = true;
    }
    game.setShoot(fire);

    if (focusGame) {
      if (st.cursorCaptured && framesToSkipLook <= 0) {
        Vector2 d = GetMouseDelta();
        if (std::isfinite(d.x) && std::isfinite(d.y)) game.addLook(d.x, d.y);
      }
      if (padRX != 0.0f || padRY != 0.0f) {
        game.addLook(padRX * 680.0f * frame, padRY * 520.0f * frame);
      }
      if (touch.look.x != 0.0f || touch.look.z != 0.0f) {
        game.addLook(touch.look.x * 1.1f, touch.look.z * 1.1f);
      }
    }

    // -------------------------------------------------------- simulation
    game.netPoll();
    if (!sayText.empty() && frameCounter == 100) game.chatSend(sayText);
    if (!st.pauseOpen) {
      accum += frame;
      int steps = 0;
      while (accum >= step && steps < 6) {
        game.update((float)step);
        accum -= step;
        steps++;
      }
      if (steps >= 6) accum = 0.0;
    } else {
      accum = 0.0;
    }

    radio.update(frame, game.radioStation);

    // ----------------------------------------------------------- render
    BeginDrawing();
    renderer.draw(game);
    ui.draw(game, st, frame);
    ui.drawTouchControls(game, st, touch);
    frameCounter++;
    if (smokeFrames > 0 && frameCounter >= smokeFrames && shotPath && *shotPath) {
      // Flush the pending 2D batch so glReadPixels sees this frame's HUD.
      rlDrawRenderBatchActive();
      TakeScreenshot(shotPath);
      EndDrawing();
      break;
    }
    EndDrawing();
  }

  if (smokeFrames > 0) {
    std::printf("NETSTATUS role=%s online=%d clients=%d remotes=%zu chat=%zu parked=%zu status=%s\n",
                game.net.hosting() ? "host" : (game.net.guest() ? "guest" : "off"),
                (int)game.net.online(), game.net.clientCount(), game.remotes.size(),
                game.s.chat.size(), game.s.parked.size(), game.onlineStatus().c_str());
    for (const auto& pk : game.s.parked) {
      std::printf("PARKED veh=%d x=%.2f z=%.2f\n", pk.veh, pk.x, pk.z);
    }
  }
  game.saveNow();
  radio.shutdown();
  renderer.shutdown();
  CloseAudioDevice();
  CloseWindow();
  return 0;
}

int main(int argc, char** argv) {
#if defined(__ANDROID__)
  // Android has no writable working directory by default. Use the activity's
  // internal storage, which raylib exposes through its android_app handle.
  if (struct android_app* app = GetAndroidApp()) {
    if (app->activity && app->activity->internalDataPath) {
      setConfigDirOverride(app->activity->internalDataPath);
    }
  }
#endif
  return runGame(argc, argv);
}

#if defined(_WIN32) && defined(_MSC_VER)
int __stdcall WinMain(void*, void*, char*, int) { return runGame(__argc, __argv); }
#endif
