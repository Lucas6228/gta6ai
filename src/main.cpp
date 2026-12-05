#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include <raylib.h>
#include <rlgl.h>

#if defined(__ANDROID__)
#include <android/input.h>
#include <android_native_app_glue.h>
#include <jni.h>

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

#if defined(__ANDROID__)
// Hide the status and navigation bars and let the game draw under the cutout.
// NativeActivity has no Java subclass, so JNI is the shortest path to the
// Window/DecorView APIs. Immersive-sticky means a swipe reveals the bars briefly
// and they slide away again.
void enterImmersiveMode() {
  struct android_app* app = GetAndroidApp();
  if (!app || !app->activity || !app->activity->vm || !app->activity->clazz) return;

  JavaVM* vm = app->activity->vm;
  JNIEnv* env = nullptr;
  bool attached = false;
  if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
    if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
    attached = true;
  }

  jobject activity = app->activity->clazz;
  jclass activityCls = env->GetObjectClass(activity);
  jmethodID getWindow = env->GetMethodID(activityCls, "getWindow", "()Landroid/view/Window;");
  if (getWindow) {
    jobject window = env->CallObjectMethod(activity, getWindow);
    if (window) {
      jclass windowCls = env->GetObjectClass(window);
      jmethodID getDecorView =
          env->GetMethodID(windowCls, "getDecorView", "()Landroid/view/View;");
      if (getDecorView) {
        jobject decor = env->CallObjectMethod(window, getDecorView);
        if (decor) {
          jclass viewCls = env->GetObjectClass(decor);
          jmethodID setSystemUi =
              env->GetMethodID(viewCls, "setSystemUiVisibility", "(I)V");
          if (setSystemUi) {
            // IMMERSIVE_STICKY | FULLSCREEN | HIDE_NAVIGATION |
            // LAYOUT_STABLE | LAYOUT_HIDE_NAVIGATION | LAYOUT_FULLSCREEN
            const jint flags = 4096 | 4 | 2 | 256 | 512 | 1024;
            env->CallVoidMethod(decor, setSystemUi, flags);
          }
          env->DeleteLocalRef(viewCls);
          env->DeleteLocalRef(decor);
        }
      }
      env->DeleteLocalRef(windowCls);
      env->DeleteLocalRef(window);
    }
  }
  env->DeleteLocalRef(activityCls);

  if (attached) vm->DetachCurrentThread();
}

// ---------------------------------------------------------------------------
// Quick-tap latch.
//
// raylib's Android backend only exposes the touch points that are live when the
// game polls. A tap whose press and release both land between two frames ends
// with pointCount == 0, so the UI never sees it. We chain the native input
// callback: remember each pointer's downward position and, if the release
// arrives in the same frame the press did (so the UI never sampled it), queue a
// one-frame tap for the touch UI.
// ---------------------------------------------------------------------------
unsigned g_uiFrame = 0;
int32_t (*g_raylibInput)(struct android_app*, AInputEvent*) = nullptr;

struct PendingDown {
  int id;
  Vector2 pos;
  unsigned frame;
  bool valid;
};
PendingDown g_pendingDown[16];

PendingDown* findPendingDown(int id) {
  for (PendingDown& p : g_pendingDown) {
    if (p.valid && p.id == id) return &p;
  }
  return nullptr;
}

int32_t AndroidTapInput(struct android_app* app, AInputEvent* event) {
  if (g_raylibInput == nullptr) return 0;
  if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) {
    return g_raylibInput(app, event);
  }

  int32_t action = AMotionEvent_getAction(event);
  int32_t flags = action & AMOTION_EVENT_ACTION_MASK;
  int index = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
              AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;

  if (flags == AMOTION_EVENT_ACTION_DOWN || flags == AMOTION_EVENT_ACTION_POINTER_DOWN) {
    int id = AMotionEvent_getPointerId(event, index);
    int32_t result = g_raylibInput(app, event);
    // raylib has now normalized the position into logical screen space.
    Vector2 pos{0.0f, 0.0f};
    int count = GetTouchPointCount();
    for (int i = 0; i < count; i++) {
      if (GetTouchPointId(i) == id) {
        pos = GetTouchPosition(i);
        break;
      }
    }
    for (PendingDown& slot : g_pendingDown) {
      if (!slot.valid) {
        slot = PendingDown{id, pos, g_uiFrame, true};
        break;
      }
    }
    return result;
  }

  if (flags == AMOTION_EVENT_ACTION_CANCEL) {
    // Some devices turn a very fast tap into CANCEL (raylib notes this too).
    for (PendingDown& slot : g_pendingDown) {
      if (slot.valid && slot.frame == g_uiFrame) pushQuickTap(slot.pos.x, slot.pos.y);
      slot.valid = false;
    }
    return g_raylibInput(app, event);
  }

  if (flags == AMOTION_EVENT_ACTION_UP || flags == AMOTION_EVENT_ACTION_POINTER_UP) {
    int id = AMotionEvent_getPointerId(event, index);
    if (PendingDown* slot = findPendingDown(id)) {
      if (slot->frame == g_uiFrame) pushQuickTap(slot->pos.x, slot->pos.y);
      slot->valid = false;
    }
    return g_raylibInput(app, event);
  }

  return g_raylibInput(app, event);
}
#endif

void printHelp() {
  std::puts("GRAND THEFT OTOMATIC VI - native edition");
  std::puts("");
  std::puts("Controls:");
  std::puts("  WASD / arrows     move / drive");
  std::puts("  Mouse             look");
  std::puts("  Left click        use weapon");
  std::puts("  Tab (hold)        weapon wheel");
  std::puts("  1-8               select weapon");
  std::puts("  F                 reload");
  std::puts("  E                 enter / exit vehicle");
  std::puts("  Shift             sprint");
  std::puts("  Space             handbrake");
  std::puts("  T                 text chat");
  std::puts("  R                 cycle radio");
  std::puts("  N                 city map");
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

struct AppState {
  int smokeFrames = 0;
  std::string shotPath = "gta6_smoke.png";
  bool smokeMenu = false;
  bool smokeLobby = false;
  bool hostRequested = false;
  std::string joinAddr;
  std::string nameOverride;
  std::string sayText;

  Game game;
  Renderer renderer;
  Radio radio;
  UI ui;
  UiState st;
  TouchInput touch;

  int frameCounter = 0;
  bool padSeen = false;
  bool padAPrev = false, padBPrev = false, padYPrev = false, padXPrev = false;
  bool padLBPrev = false;
  bool padDLPrev = false, padDRPrev = false;
  bool padStartPrev = false, padBackPrev = false;
  int framesToSkipLook = 2;
  double accum = 0.0;
  bool running = true;
  bool started = false;
  Vector2 wheelDrag{0.0f, 0.0f};
};

std::unique_ptr<AppState> g_app;

// Returns false when the process should exit without creating a window (--help,
// --version, or a bad argument).
bool appInit(int argc, char** argv) {
  auto app = std::make_unique<AppState>();
  for (int i = 1; i < argc; i++) {
    if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
      printHelp();
      return false;
    }
    if (std::strcmp(argv[i], "--version") == 0) {
      std::puts(("gta6 native " + std::string(GAME_VERSION)).c_str());
      return false;
    }
    if (std::strcmp(argv[i], "--smoke") == 0) {
      app->smokeFrames = 120;
      if (i + 1 < argc && argv[i + 1][0] != '-') app->smokeFrames = std::atoi(argv[++i]);
      if (app->smokeFrames <= 0) app->smokeFrames = 120;
    }
    if (std::strcmp(argv[i], "--shot") == 0 && i + 1 < argc) {
      app->shotPath = argv[++i];
    }
    if (std::strcmp(argv[i], "--menu") == 0) app->smokeMenu = true;
    if (std::strcmp(argv[i], "--lobby") == 0) app->smokeLobby = true;
    if (std::strcmp(argv[i], "--host") == 0) {
      app->hostRequested = true;
    }
    if (std::strcmp(argv[i], "--join") == 0 && i + 1 < argc) {
      app->joinAddr = argv[++i];
    }
    if (std::strcmp(argv[i], "--name") == 0 && i + 1 < argc) {
      app->nameOverride = argv[++i];
    }
    if (std::strcmp(argv[i], "--say") == 0 && i + 1 < argc) {
      app->sayText = argv[++i];
    }
  }

  unsigned int flags = FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT;
#if defined(GTA6_IOS) || defined(__ANDROID__)
  // Phones: draw at the panel's full pixel density instead of an upscaled 1x image.
  flags |= FLAG_WINDOW_HIGHDPI;
#endif
  SetConfigFlags(flags);
#if defined(GTA6_IOS) || defined(__ANDROID__)
  // The UIKit bridge pushed the real drawable size into raylib before calling
  // game_init(). InitWindow must use that size, otherwise raylib serves a
  // 1280x720 logical screen into a much larger framebuffer.
  int initW = GetScreenWidth();
  int initH = GetScreenHeight();
  if (initW <= 0 || initH <= 0) {
    initW = 1280;
    initH = 720;
  }
  InitWindow(initW, initH, "GRAND THEFT OTOMATIC VI");
#elif defined(__ANDROID__)
  // Android: size the window to the device's own surface, not a fixed 1280x720.
  InitWindow(0, 0, "GRAND THEFT OTOMATIC VI");
#else
  InitWindow(1280, 720, "GRAND THEFT OTOMATIC VI");
#endif
  SetExitKey(KEY_NULL);
  SetWindowMinSize(800, 450);
#if defined(__ANDROID__)
  // Chain raylib's native input handler so a tap that begins and ends between
  // two frames still reaches the touch UI.
  if (struct android_app* androidApp = GetAndroidApp()) {
    if (androidApp->onInputEvent != nullptr) {
      g_raylibInput = androidApp->onInputEvent;
      androidApp->onInputEvent = AndroidTapInput;
    }
  }
#if !defined(__ANDROID__)
  // Android: setSystemUiVisibility must run on the UI thread, and this runs on the
  // game thread, which crashes the app at launch. Immersive mode is off on Android for now.
  enterImmersiveMode();
#endif
#endif
  InitAudioDevice();

  if (!app->nameOverride.empty()) app->game.setPlayerName(app->nameOverride);
  if (app->hostRequested) app->game.startHost();
  if (!app->joinAddr.empty()) app->game.joinRoom(app->joinAddr);
  app->renderer.init();
  app->radio.init();

  app->st.nameEdit = app->game.playerName;
#if defined(__ANDROID__) || defined(GTA6_IOS)
  // Phones and tablets always get the virtual controls; desktop keeps them
  // hidden until a real touch arrives.
  app->st.touchMode = true;
#endif
  if (app->smokeMenu) app->st.pauseOpen = true;
  if (app->smokeLobby) {
    app->st.lobbyOpen = true;
    app->st.nameEdit = app->game.playerName;
  }
  app->started = true;
  g_app = std::move(app);
  return true;
}

void appFrame() {
#if defined(__ANDROID__)
  ++g_uiFrame;  // quick-tap latch compares this against pending presses
#endif
  AppState& a = *g_app;
  Game& game = a.game;
  UiState& st = a.st;
  TouchInput& touch = a.touch;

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
      st.mapOpen = false;
      st.nameEdit = game.playerName;
      st.field = 0;
    }
  }
  if (game.antiJustBanned) {
    game.antiJustBanned = false;
    st.lobbyOpen = true;
    st.pauseOpen = false;
    st.mapOpen = false;
    st.field = 0;
  }

  if (st.field != 0) {
    int cp = 0;
    while ((cp = GetCharPressed()) > 0) a.ui.textChar(st, cp);
    if (IsKeyPressed(KEY_BACKSPACE)) a.ui.backspace(st);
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
    } else if (st.mapOpen) {
      st.mapOpen = false;
    } else if (st.lobbyOpen) {
      a.ui.applyName(game, st);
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
        a.ui.applyName(game, st);
      } else if (st.field == 2) {
        a.ui.applyName(game, st);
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
    if (IsKeyPressed(KEY_N)) {
      st.mapOpen = !st.mapOpen;
      if (st.mapOpen) {
        st.helpOpen = false;
        st.pauseOpen = false;
        st.lobbyOpen = false;
        st.field = 0;
      }
    }
    if (IsKeyPressed(KEY_M)) {
      if (st.helpOpen) {
        st.helpOpen = false;
      } else if (st.lobbyOpen) {
        a.ui.applyName(game, st);
        st.lobbyOpen = false;
        st.field = 0;
      } else {
        st.lobbyOpen = true;
        st.pauseOpen = false;
        st.mapOpen = false;
        st.nameEdit = game.playerName;
        st.field = 0;
      }
    }
    if (IsKeyPressed(KEY_P)) {
      if (st.lobbyOpen) {
        a.ui.applyName(game, st);
        st.lobbyOpen = false;
        st.field = 0;
      } else {
        st.pauseOpen = !st.pauseOpen;
        st.field = 0;
        st.mapOpen = false;
        if (st.pauseOpen) game.saveNow();
      }
    }
  }

  if (st.chatOpen) st.field = 4;

  // ------------------------------------------------------ gamepad poll
  bool padAvailable = IsGamepadAvailable(0);
  if (padAvailable && !a.padSeen) {
    game.chatAdd("SYSTEM", "CONTROLLER CONNECTED", {0.55f, 1.0f, 0.65f});
  } else if (!padAvailable && a.padSeen) {
    game.chatAdd("SYSTEM", "CONTROLLER DISCONNECTED", {1.0f, 0.55f, 0.45f});
  }
  a.padSeen = padAvailable;

  bool padA = false, padB = false, padY = false, padX = false, padLB = false;
  bool padDPadLeft = false, padDPadRight = false;
  bool padStart = false, padBack = false;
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
    padLB = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1);
    padDPadLeft = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT);
    padDPadRight = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
    padStart = IsGamepadButtonDown(0, GAMEPAD_BUTTON_MIDDLE_RIGHT);
    padBack = IsGamepadButtonDown(0, GAMEPAD_BUTTON_MIDDLE_LEFT);
  }

  bool menuOpen = st.pauseOpen || st.lobbyOpen || st.helpOpen;
  bool mapOpen = st.mapOpen;
  bool focusGame = !menuOpen && !st.chatOpen && !mapOpen;

  // Menu shortcuts work from any state: Start pauses/resumes, Back toggles the map.
  if (padStart && !a.padStartPrev) {
    if (!st.chatOpen) {
      if (st.lobbyOpen) {
        a.ui.applyName(game, st);
        st.lobbyOpen = false;
        st.field = 0;
      } else {
        st.pauseOpen = !st.pauseOpen;
        st.field = 0;
        st.mapOpen = false;
        if (st.pauseOpen) game.saveNow();
      }
    }
  }
  // Touch pause button. The UI hides it while a menu is open, so this only
  // ever opens the menu; the overlay's RESUME button closes it.
  if (touch.pause && !st.chatOpen) {
    st.pauseOpen = !st.pauseOpen;
    st.field = 0;
    st.mapOpen = false;
    if (st.pauseOpen) game.saveNow();
  }
  if (padBack && !a.padBackPrev) {
    if (!st.pauseOpen && !st.lobbyOpen && !st.helpOpen && !st.chatOpen) {
      st.mapOpen = !st.mapOpen;
      if (st.mapOpen) st.field = 0;
    }
  }

  if (focusGame) {
    if (padA && !a.padAPrev) game.toggleCar();
    if (padY && !a.padYPrev) game.cycleRadio();
    if (padX && !a.padXPrev) {
      st.chatOpen = true;
      st.chatText.clear();
      st.field = 4;
      st.cursorCaptured = false;
    }
    if (padDPadLeft && !a.padDLPrev) game.cycleWeapon(-1);
    if (padDPadRight && !a.padDRPrev) game.cycleWeapon(1);
    if (touch.enterCar) game.toggleCar();
    if (touch.radio) game.cycleRadio();
    if (touch.mapToggle) {
      st.mapOpen = true;
      st.pauseOpen = false;
      st.helpOpen = false;
      st.lobbyOpen = false;
      st.field = 0;
    }
    if (touch.reload) game.requestReload();
    if (st.field == 0 && !st.chatOpen) {
      if (IsKeyPressed(KEY_E)) game.toggleCar();
      if (IsKeyPressed(KEY_R)) game.cycleRadio();
      if (IsKeyPressed(KEY_V)) game.toggleFirstPerson();
      if (IsKeyPressed(KEY_F)) game.requestReload();
      for (int i = 0; i < WEAPON_COUNT; i++) {
        if (IsKeyPressed(KEY_ONE + i)) game.setWeapon(i);
      }
    }
    float wheel = GetMouseWheelMove();
    if (wheel != 0.0f) {
      if (game.weaponWheelOpen()) game.cycleWeapon(wheel > 0.0f ? 1 : -1);
      else game.cam.dist = clampf(game.cam.dist - wheel * 1.6f, 6.0f, 48.0f);
    }
    // Pinch to zoom the camera on touch screens: fingers apart zooms in.
    static float lastPinchDist = 0.0f;
    if (GetTouchPointCount() >= 2) {
      Vector2 p0 = GetTouchPosition(0), p1 = GetTouchPosition(1);
      float pd = std::sqrt((p1.x - p0.x) * (p1.x - p0.x) + (p1.y - p0.y) * (p1.y - p0.y));
      if (lastPinchDist > 1.0f && pd > 1.0f) {
        game.cam.dist = clampf(game.cam.dist * (lastPinchDist / pd), 6.0f, 48.0f);
      }
      lastPinchDist = pd;
    } else {
      lastPinchDist = 0.0f;
    }
  }
  a.padAPrev = padA;
  a.padBPrev = padB;
  a.padYPrev = padY;
  a.padXPrev = padX;
  a.padDLPrev = padDPadLeft;
  a.padDRPrev = padDPadRight;
  a.padStartPrev = padStart;
  a.padBackPrev = padBack;

  // The map is an overlay, but the game keeps its last frame. Closing it with N
  // is handled above; closing from the touch MAP button is handled here.
  if (mapOpen && touch.mapToggle) st.mapOpen = false;

  if (!st.touchMode && GetTouchPointCount() > 0) st.touchMode = true;

  // --------------------------------------------------------- cursor
  bool wantCapture = focusGame && IsWindowFocused();
  if (wantCapture != st.cursorCaptured) {
    if (wantCapture) DisableCursor();
    else EnableCursor();
    st.cursorCaptured = wantCapture;
    a.framesToSkipLook = 2;
  }
  if (!IsWindowFocused()) {
    st.cursorCaptured = false;
    EnableCursor();
  }

  if (a.framesToSkipLook > 0) a.framesToSkipLook--;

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
  // RUN doubles as the handbrake once driving; setSprint has no effect in a
  // vehicle, so one touch button can serve both roles.
  bool handbrake = focusGame && (IsKeyDown(KEY_SPACE) || padB || touch.run);
  game.setSprint(sprint);
  game.setHandbrake(handbrake);
  if (focusGame && (IsKeyPressed(KEY_SPACE) || touch.jump)) game.requestJump();

  // ------------------------------------------------- weapon wheel
  bool wheelHeld = focusGame && (IsKeyDown(KEY_TAB) || padLB || touch.weaponWheel);
  if (wheelHeld != game.weaponWheelOpen()) {
    game.setWeaponWheel(wheelHeld);
    a.wheelDrag = Vector2{0.0f, 0.0f};
  }
  if (wheelHeld) {
    if (touch.weaponWheel) {
      game.wheelAim(touch.wheelX, touch.wheelY);
    } else if (padLB) {
      game.wheelAim(padRX, padRY);
    } else if (st.cursorCaptured) {
      Vector2 d = GetMouseDelta();
      a.wheelDrag.x += d.x;
      a.wheelDrag.y += d.y;
      game.wheelAim(a.wheelDrag.x, a.wheelDrag.y);
    }
  }

  bool fire = false;
  if (focusGame && !game.weaponWheelOpen()) {
    // Android/iOS map touch slot 0 onto the left mouse button, and the iOS
    // bridge also feeds the first finger into the mouse position. On a phone
    // that makes every camera or joystick drag look like a held click, so the
    // trigger would fire while looking around. In touch mode only the FIRE
    // button is allowed to shoot.
    if (!st.touchMode && st.cursorCaptured && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) fire = true;
    if (padAvailable && (IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_2) || padRT > 0.4f)) {
      fire = true;
    }
    if (touch.fire) fire = true;
  }
  game.setShoot(fire);

  if (focusGame) {
    // The touch path already forwards drag deltas below; applying GetMouseDelta
    // as well would double the camera speed on iOS (where the first finger is
    // mirrored into the mouse) and can jitter on Android.
    if (!st.touchMode && !game.weaponWheelOpen() && st.cursorCaptured &&
        a.framesToSkipLook <= 0) {
      Vector2 d = GetMouseDelta();
      if (std::isfinite(d.x) && std::isfinite(d.y)) game.addLook(d.x, d.y);
    }
    if (!game.weaponWheelOpen() && (padRX != 0.0f || padRY != 0.0f)) {
      game.addLook(padRX * 680.0f * frame, padRY * 520.0f * frame);
    }
    if (!game.weaponWheelOpen() && (touch.look.x != 0.0f || touch.look.z != 0.0f)) {
      game.addLook(touch.look.x * 1.1f, touch.look.z * 1.1f);
    }
  }

  // -------------------------------------------------------- simulation
  game.netPoll();
  if (!a.sayText.empty() && a.frameCounter == 100) game.chatSend(a.sayText);
  if (!st.pauseOpen && !st.mapOpen) {
    a.accum += frame;
    int steps = 0;
    const double step = 1.0 / 60.0;
    while (a.accum >= step && steps < 6) {
      game.update((float)step);
      a.accum -= step;
      steps++;
    }
    if (steps >= 6) a.accum = 0.0;
  } else {
    a.accum = 0.0;
  }

  a.radio.update(frame, game.radioStation);

  // ----------------------------------------------------------- render
  BeginDrawing();
  a.renderer.draw(game);
  if (st.mapOpen) {
    a.ui.drawMapOnly(game, st, frame);
  } else {
    a.ui.draw(game, st, frame);
  }
  a.ui.drawTouchControls(game, st, touch);
  a.frameCounter++;
  if (a.smokeFrames > 0 && a.frameCounter >= a.smokeFrames && !a.shotPath.empty()) {
    // Flush the pending 2D batch so glReadPixels sees this frame's HUD.
    rlDrawRenderBatchActive();
    TakeScreenshot(a.shotPath.c_str());
    EndDrawing();
    a.running = false;
    return;
  }
  EndDrawing();
}

void appShutdown() {
  if (!g_app) return;
  AppState& a = *g_app;
  if (a.smokeFrames > 0) {
    std::printf("NETSTATUS role=%s online=%d clients=%d remotes=%zu chat=%zu parked=%zu status=%s\n",
                a.game.net.hosting() ? "host" : (a.game.net.guest() ? "guest" : "off"),
                (int)a.game.net.online(), a.game.net.clientCount(), a.game.remotes.size(),
                a.game.s.chat.size(), a.game.s.parked.size(), a.game.onlineStatus().c_str());
    for (const auto& pk : a.game.s.parked) {
      std::printf("PARKED veh=%d x=%.2f z=%.2f\n", pk.veh, pk.x, pk.z);
    }
  }
  a.game.saveNow();
  a.radio.shutdown();
  a.renderer.shutdown();
  CloseAudioDevice();
  CloseWindow();
  g_app.reset();
}

int runGame(int argc, char** argv) {
  if (!appInit(argc, argv)) return 0;
  while (g_app && g_app->running && !WindowShouldClose()) appFrame();
  appShutdown();
  return 0;
}

}  // namespace

#if defined(GTA6_IOS)
// The UIKit bridge owns the display link and calls these once per frame. iOS
// does not let a game own its own while(!WindowShouldClose()) loop.
extern "C" void gta6_set_save_dir(const char* path) {
  if (path && path[0]) setConfigDirOverride(path);
}

extern "C" void game_init(int argc, char** argv) {
  (void)appInit(argc, argv);
}

extern "C" void game_step(void) {
  if (g_app && g_app->running) appFrame();
}

extern "C" void game_shutdown(void) { appShutdown(); }
#else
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
#endif
