// KitBridge.h - the C interface between the Objective-C shell (KitBridge.m) and raylib's
// iOS platform layer (rcore_ios.c). The game itself never includes this directly; it gets
// its save path through the gta6_set_save_dir() export declared in game.h.
#ifndef KIT_BRIDGE_H
#define KIT_BRIDGE_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void KitRcoreSetScreenSize(int w, int h);
void KitRcoreSetFbo(unsigned int fbo, unsigned int colorRbo);
void KitRcoreSetEaglContext(void *eaglCtx);
void *KitRcoreGetEaglContext(void);
void KitRcoreRequestClose(void);
void KitRcoreSetStorageBasePath(const char *path);

void KitRcoreTouchBegin(int id, float x, float y);
void KitRcoreTouchMove(int id, float x, float y);
void KitRcoreTouchEnd(int id);

// Snapshot pushed by the GameController bridge once per frame, before game_step().
// buttons uses raylib's GAMEPAD_BUTTON_* indices, axes uses GAMEPAD_AXIS_* indices.
void KitRcoreGamepadState(int index, bool connected, const char *name,
                          const unsigned char *buttons, int buttonCount,
                          const float *axes, int axisCount);

#ifdef __cplusplus
}
#endif

#endif // KIT_BRIDGE_H
