#!/usr/bin/env bash
# install-raylib-ios.sh
#
# Makes a private raylib 6.2 checkout buildable for iOS:
#   1. Clones vendor/raylib-src (or replaces it when the tag changes)
#   2. Copies mobile/ios/rcore_ios.c into raylib's platforms/ directory
#   3. Adds the PLATFORM_IOS dispatch branch in rcore.c
#   4. Teaches rlgl.h about <OpenGLES/ES3/gl.h> and the bridge's default FBO
#
# Idempotent. Run by build-raylib.sh; useful on its own for code review.

set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
vendor_root="$repo/vendor/raylib-src"
vendor="$vendor_root/src"
RAYLIB_TAG="${RAYLIB_TAG:-6.2}"
marker="$vendor_root/.gta6-raylib-tag"

need_clone=1
if [[ -f "$vendor/rcore.c" && -f "$marker" && "$(cat "$marker")" == "$RAYLIB_TAG" ]]; then
    need_clone=0
fi

if [[ $need_clone -eq 1 ]]; then
    echo "==> Cloning raylib $RAYLIB_TAG for iOS"
    rm -rf "$vendor_root"
    mkdir -p "$repo/vendor"
    git clone --depth 1 --branch "$RAYLIB_TAG" https://github.com/raysan5/raylib.git "$vendor_root"
    printf '%s\n' "$RAYLIB_TAG" > "$marker"
fi

# 1) Our platform module lives beside raylib's own backends.
cp "$here/rcore_ios.c" "$vendor/platforms/rcore_ios.c"
echo "Copied rcore_ios.c -> $vendor/platforms/"

# 2) Patch rcore.c so the platform switch reaches our module. raylib 6.x names
#    PLATFORM_MEMORY in two places; only the module-scope one may get the include.
if grep -q 'PLATFORM_IOS' "$vendor/rcore.c"; then
    echo "rcore.c already patched - skipping."
else
    tmp="$(mktemp)"
    awk '
        /^#elif defined\(PLATFORM_MEMORY\)/ && !done {
            print "#elif defined(PLATFORM_IOS)"
            print "    #include \"platforms/rcore_ios.c\""
            done = 1
        }
        { print }
    ' "$vendor/rcore.c" > "$tmp"
    mv "$tmp" "$vendor/rcore.c"
    echo "Patched rcore.c with PLATFORM_IOS dispatch branch."
fi

# 3) rlgl.h includes <GLES3/gl3.h> for ES3, which Apple does not ship.
if grep -q 'OpenGLES/ES3/gl.h' "$vendor/rlgl.h"; then
    echo "rlgl.h already patched - skipping."
else
    tmp="$(mktemp)"
    awk '
        /^    #include <GLES3\/gl3.h>/ && !done {
            print "  #if defined(__APPLE__)"
            print "    #include <OpenGLES/ES3/gl.h>"
            print "    #include <OpenGLES/ES3/glext.h>"
            print "  #else"
            print "    #include <GLES3/gl3.h>              // OpenGL ES 3.0 library"
            print "    #define GL_GLEXT_PROTOTYPES"
            print "    #include <GLES2/gl2ext.h>           // OpenGL ES 2.0 extensions library"
            print "  #endif"
            done = 1
            getline; getline
            next
        }
        { print }
    ' "$vendor/rlgl.h" > "$tmp"
    mv "$tmp" "$vendor/rlgl.h"
    echo "Patched rlgl.h to use OpenGLES/ES3 on Apple."
fi

# 4) "Return to the screen" must bind the bridge's FBO, not 0.
if grep -q 'KitRcoreGetDefaultFbo' "$vendor/rlgl.h"; then
    echo "rlgl.h rlDisableFramebuffer already patched - skipping."
else
    tmp="$(mktemp)"
    awk '
        BEGIN { in_dis = 0; patched = 0 }
        /^void rlDisableFramebuffer\(void\)/ { in_dis = 1 }
        in_dis && /glBindFramebuffer\(GL_FRAMEBUFFER, 0\);/ && !patched {
            print "#if defined(PLATFORM_IOS)"
            print "    extern unsigned int KitRcoreGetDefaultFbo(void);"
            print "    glBindFramebuffer(GL_FRAMEBUFFER, KitRcoreGetDefaultFbo());"
            print "#else"
            print $0
            print "#endif"
            patched = 1
            next
        }
        /^}/ && in_dis { in_dis = 0 }
        { print }
    ' "$vendor/rlgl.h" > "$tmp"
    mv "$tmp" "$vendor/rlgl.h"
    echo "Patched rlDisableFramebuffer to use the iOS default FBO."
fi

echo "raylib source ready for iOS ($RAYLIB_TAG)."
