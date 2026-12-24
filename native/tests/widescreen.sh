#!/bin/sh
# Run the geometry/defaults checks without linking the complete game.
set -eu
cd "$(dirname "$0")/../.."
sdl=${HM_SDL3_SOURCE_DIR:-build/validation/_deps/sdl3-src}
out=build/widescreen-tests
mkdir -p "$out"
for platform in desktop android; do
  define=
  if [ "$platform" = android ]; then define=-DSDL_PLATFORM_ANDROID; fi
  "${CC:-cc}" -std=c11 -DHM_TEST_NO_LOCALE -ffunction-sections -fdata-sections $define \
    -I native -I src -I native/chips -I native/chips/snes -I "$sdl/include" \
    native/tests/widescreen.c native/config.c native/diary.c native/mods.c \
    -Wl,--gc-sections -lm -o "$out/$platform"
  "$out/$platform"
done
