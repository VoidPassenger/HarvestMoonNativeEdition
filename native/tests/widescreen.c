#include <assert.h>
#include <stdio.h>
#include "config.h"
#include "mods.h"
#include "ppu.h"

/* This standalone test runs with SDL headers only. Simulate a machine
   without a preferred locale when config_defaults queries SDL. */
#ifdef HM_TEST_NO_LOCALE
SDL_Locale **SDLCALL SDL_GetPreferredLocales(int *count) { *count = 0; return NULL; }
void SDLCALL SDL_free(void *p) { assert(p == NULL); }
int SDLCALL SDL_strncasecmp(const char *a, const char *b, size_t n)
{
  (void)a; (void)b; (void)n;
  assert(0 && "no locales to compare");
  return 0;
}
#endif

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
  assert(g_cfg.widescreen == WIDESCREEN_16_9);
#endif
  config_apply_experience(&g_cfg, true, WIDESCREEN_OFF);
  assert(g_cfg.farm_helper && g_cfg.livestock_expansion && g_cfg.expanded_shed);
  assert(g_cfg.day_length == DAY_LENGTH_6 && g_cfg.endurance == ENDURANCE_25);
  config_apply_experience(&g_cfg, false, WIDESCREEN_OFF);
  assert(!g_cfg.farm_helper && !g_cfg.livestock_expansion && !g_cfg.expanded_shed);
  assert(g_cfg.widescreen == WIDESCREEN_OFF);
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
