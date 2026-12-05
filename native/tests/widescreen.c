#include <assert.h>
#include <stdio.h>
#include "config.h"
#include "mods.h"
#include "ppu.h"

static void width(int mode, float aspect, int expected)
{
  g_cfg.widescreen = mode;
  mods_screen_aspect(aspect);
  assert(mods_field_width() == expected);
  assert(mods_ws_budget() <= kPpuExtraLeftRight);
}

int main(void)
{
  config_defaults(&g_cfg);
#ifdef SDL_PLATFORM_ANDROID
  assert(g_cfg.widescreen == WIDESCREEN_UNLIMITED);
#else
  assert(g_cfg.widescreen == WIDESCREEN_OFF);
#endif
  assert(WS_BUDGET <= kPpuExtraLeftRight);
  width(WIDESCREEN_OFF, 20.0f / 9, 256);
  width(WIDESCREEN_16_9, 20.0f / 9, 398);
  width(WIDESCREEN_UNLIMITED, 16.0f / 9, 398);
  width(WIDESCREEN_UNLIMITED, 20.0f / 9, 498);
  width(WIDESCREEN_UNLIMITED, 21.0f / 9, 522);
  width(WIDESCREEN_UNLIMITED, 32.0f / 9, 796);
  width(WIDESCREEN_UNLIMITED, 9.0f / 20, 256);
  width(WIDESCREEN_UNLIMITED, 1000, 800);
  width(WIDESCREEN_UNLIMITED, 0, 398);
  width(WIDESCREEN_16_9, 0, 398);
  puts("Widescreen geometry and defaults passed.");
  return 0;
}
