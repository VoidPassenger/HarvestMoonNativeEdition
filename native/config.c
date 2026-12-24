/* config.c — config.ini and keybinds.ini (see config.h).
 *
 * Both are plain text next to the program and can be edited by hand; the
 * launcher writes them back when something changes. keybinds.ini is the
 * recompilation's file, in its format ([player1], a = X ...), so the keys
 * a player set there carry over. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "native.h"

Config g_cfg;

const ButtonInfo kButtons[NBUTTONS] = {
  { "a", "A", B_A }, { "b", "B", B_B }, { "x", "X", B_X }, { "y", "Y", B_Y },
  { "l", "L", B_L }, { "r", "R", B_R }, { "start", "Start", B_START }, { "select", "Select", B_SELECT },
  { "up", "Up", B_UP }, { "down", "Down", B_DOWN }, { "left", "Left", B_LEFT }, { "right", "Right", B_RIGHT },
};

const char *config_dir(void)
{
#ifdef SDL_PLATFORM_ANDROID
  /* Android/data/<the app>/files on the shared storage (reachable over USB:
   * the ROM, the diaries, config.ini), else the app's private folder */
  static char dir[1024];
  if (!dir[0]) {
    const char *p = NULL;
    if (SDL_GetAndroidExternalStorageState() & SDL_ANDROID_EXTERNAL_STORAGE_WRITE) p = SDL_GetAndroidExternalStoragePath();
    if (!p) p = SDL_GetAndroidInternalStoragePath();
    if (p) snprintf(dir, sizeof dir, "%s/", p);
  }
  return dir;
#else
  const char *b = SDL_GetBasePath();
  return b ? b : "";
#endif
}

void config_default_keys(Config *c)
{
  static const SDL_Scancode k[NBUTTONS] = {
    SDL_SCANCODE_X, SDL_SCANCODE_Z, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_C, SDL_SCANCODE_V,
    SDL_SCANCODE_RETURN, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT,
    SDL_SCANCODE_RIGHT };
  memcpy(c->keys, k, sizeof k);
}
void config_default_pad(Config *c)
{
  /* the SNES layout: A on the right, B below, X above, Y on the left */
  static const SDL_GamepadButton p[NBUTTONS] = {
    SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_START,
    SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
    SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT };
  memcpy(c->pad, p, sizeof p);
  c->pad_custom=false;
}
const char *const kLangs[] = { "en", "es", "it", "pt-BR", "fr", "de", "ru" };

static const char *supported_language(const char *tag)
{
  if (!tag) return NULL;
  size_t len = strcspn(tag, "-_.@");
  for (size_t i = 0; i < SDL_arraysize(kLangs); i++) {
    if (len == strcspn(kLangs[i], "-") && !SDL_strncasecmp(tag, kLangs[i], len))
      return kLangs[i];
  }
  return NULL;
}

static void default_language(Config *c)
{
  int count = 0;
  SDL_Locale **locales = SDL_GetPreferredLocales(&count);
  const char *code = NULL;
  for (int i = 0; locales && i < count && !code; i++)
    code = supported_language(locales[i]->language);
  SDL_free(locales);
  snprintf(c->language, sizeof c->language, "%s", code ? code : "en");
  c->follow_system_language = true;
}
void config_defaults(Config *c)
{
  memset(c, 0, sizeof *c);
  c->touch_size=100;
  c->smooth = true;
  c->native_paint = c->expanded_shed = true;
  c->animal_variety = c->restored_stone_walls = c->reinforced_fences = true;
  c->analog_stick = true;
  c->context_buttons = true;
  strcpy(c->tool_order, "ABCDEFGHIJKLMNOPQRSTUVWX");
  c->classic_touch_hud=c->keyboard_hud=c->gamepad_hud=true;
  for (int i=0;i<TOUCH_BUTTON_COUNT;i++) *touch_placement(c,i)=(struct TouchPlacement){-1,-1,100,0};
  c->vsync = true; c->scale = 3; c->volume = 100; c->ff_speed = 3; c->show_launcher = true;
  /* Existing installations keep their saved video and gameplay choices. */
  c->fullscreen = true;
  c->widescreen = WIDESCREEN_16_9;
#ifdef SDL_PLATFORM_ANDROID
  c->widescreen = WIDESCREEN_UNLIMITED;
#endif
  c->pause_menu = true; c->title_options = false; c->endless = false; c->walk_crops = false; c->single_seed = false; c->mouse = false; c->crop_bag = false;
  c->wife_help = false; c->wife_clothes = false;
  c->day_length = 0;
  c->touch = 0;                      /* TOUCH_AUTO: shown when the screen is touched */
  c->second_screen = true;           /* only where there is one */
  config_default_keys(c);
  config_default_pad(c);
  default_language(c);
  snprintf(c->last_seen_version, sizeof c->last_seen_version, "%s", HM_NATIVE_VERSION);
}

void config_apply_experience(Config *c, bool native, int widescreen)
{
  Config defaults;
  config_defaults(&defaults);
  c->widescreen = native ? defaults.widescreen : widescreen;
  c->smooth = native && defaults.smooth;
  c->exact_pixels = false;
  c->filter = c->zoom = 0;
  c->sprite_limits = !native;
  c->border_background = BORDER_BLACK;
  c->fast_text = native && defaults.fast_text;
  c->pause_menu = native && defaults.pause_menu;
  c->title_options = native && defaults.title_options;
  c->endless = native && defaults.endless;
  c->walk_crops = native && defaults.walk_crops;
  c->single_seed = native && defaults.single_seed;
  c->mouse = native && defaults.mouse;
  c->crop_bag = native;
  c->hand_feed = native && defaults.hand_feed;
  c->farm_helper = native;
  c->wife_help = native && defaults.wife_help;
  c->wife_clothes = native && defaults.wife_clothes;
  c->goddess = native && defaults.goddess;
  c->male_suitors = native && defaults.male_suitors;
  c->remote_tool_shed = native && defaults.remote_tool_shed;
  c->nearby_hearts = c->livestock_expansion = native;
  c->farm_expansion = native ? 1 : 0;
  c->native_paint = c->expanded_shed = native;
  c->animal_variety = c->restored_stone_walls = c->reinforced_fences = native;
  c->money_hud = false;
  c->endurance = native ? ENDURANCE_25 : ENDURANCE_OFF;
  c->day_length = native ? DAY_LENGTH_6 : DAY_LENGTH_OFF;
  c->context_buttons = native && defaults.context_buttons;
  c->classic_touch_hud = native && defaults.classic_touch_hud;
  c->keyboard_hud = native && defaults.keyboard_hud;
  c->gamepad_hud = native && defaults.gamepad_hud;
  c->touch_walk = native && defaults.touch_walk;
  c->analog_stick = native && defaults.analog_stick;
  c->second_screen = native && defaults.second_screen;
  c->money = c->stamina = c->freeze_clock = c->stock = c->infinite_stones = c->bags = false;
  c->early_horse = c->grown_horse = c->open_mountain_path = false;
  c->water = c->livestock_feed = c->affection = c->joy = c->shipments = c->walls = false;
  c->tool_level = 0;
  c->weather = WEATHER_STOCK;
}

static bool s_preview;
void config_preview(bool active) { s_preview = active; }

static void trim(char *t)
{
  size_t n = strlen(t);
  while (n && (t[n - 1] == ' ' || t[n - 1] == '\t' || t[n - 1] == '\r' || t[n - 1] == '\n')) t[--n] = 0;
  size_t i = 0;
  while (t[i] == ' ' || t[i] == '\t') i++;
  if (i) memmove(t, t + i, strlen(t + i) + 1);
}
static void lower(char *t) { for (; *t; t++) if (*t >= 'A' && *t <= 'Z') *t = (char)(*t + 32); }
static bool yes(const char *v) { return !SDL_strcasecmp(v, "1") || !SDL_strcasecmp(v, "true") || !SDL_strcasecmp(v, "yes") || !SDL_strcasecmp(v, "on"); }

static SDL_Scancode key_from_name(const char *val)
{
  if (!SDL_strcasecmp(val, "none") || !*val) return SDL_SCANCODE_UNKNOWN;
  SDL_Scancode sc = SDL_GetScancodeFromName(val);
  if (sc != SDL_SCANCODE_UNKNOWN) return sc;
  if (!SDL_strcasecmp(val, "enter") || !SDL_strcasecmp(val, "return")) return SDL_SCANCODE_RETURN;
  if (!SDL_strcasecmp(val, "rshift")) return SDL_SCANCODE_RSHIFT;
  if (!SDL_strcasecmp(val, "lshift")) return SDL_SCANCODE_LSHIFT;
  if (!SDL_strcasecmp(val, "space")) return SDL_SCANCODE_SPACE;
  return SDL_SCANCODE_UNKNOWN;
}

static void path_of(char *out, size_t n, const char *name) { snprintf(out, n, "%s%s", config_dir(), name); }

static void keys_load(void)
{
  char path[1100]; path_of(path, sizeof path, "keybinds.ini");
  FILE *f = fopen(path, "r");
  if (!f) return;
  char line[512]; bool p1 = false;
  while (fgets(line, sizeof line, f)) {
    trim(line);
    if (!line[0] || line[0] == '#' || line[0] == ';') continue;
    if (line[0] == '[') { p1 = !strncmp(line, "[player1]", 9); continue; }
    char *eq = strchr(line, '=');
    if (!eq || !p1) continue;
    *eq = 0;
    char *key = line, *val = eq + 1;
    trim(key); trim(val); lower(key);
    for (int i = 0; i < NBUTTONS; i++) if (!strcmp(key, kButtons[i].ini)) g_cfg.keys[i] = key_from_name(val);
  }
  fclose(f);
}
static void keys_save(void)
{
  char path[1100]; path_of(path, sizeof path, "keybinds.ini");
  FILE *f = fopen(path, "w");
  if (!f) return;
  fprintf(f, "# SNES Controller Keybinds\n# Edit values to customize (or use the launcher: Esc, Controls).\n"
             "# Use SDL key names (A ... Z, Up, Return, Right Shift...); \"None\" leaves a button unbound.\n\n[player1]\n");
  for (int i = 0; i < NBUTTONS; i++)
    fprintf(f, "%s = %s\n", kButtons[i].ini, g_cfg.keys[i] == SDL_SCANCODE_UNKNOWN ? "None" : SDL_GetScancodeName(g_cfg.keys[i]));
  fclose(f);
}

void config_add_game(const char *path)
{
  for (int i = 0; i < g_cfg.ngames; i++) if (!strcmp(g_cfg.games[i], path)) return;
  if (g_cfg.ngames == MAX_GAMES) { memmove(g_cfg.games[0], g_cfg.games[1], sizeof g_cfg.games[0] * (MAX_GAMES - 1)); g_cfg.ngames--; }
  snprintf(g_cfg.games[g_cfg.ngames++], sizeof g_cfg.games[0], "%s", path);
}

void config_load(void)
{
  config_defaults(&g_cfg);
  char path[1100]; path_of(path, sizeof path, "config.ini");
  FILE *f = fopen(path, "r");
  bool have_pad_custom=false;
  bool have_helper = false, have_tool_level = false;
  bool have_shed = false, have_last_seen = false, have_native_paint = false;
  bool have_animal_variety = false, have_restored_walls = false, have_reinforced_fences = false;
  bool have_legacy_animals = false, legacy_chickens = false, legacy_cows = false;
  if (f) {
    char line[1400], section[32] = "";
    while (fgets(line, sizeof line, f)) {
      trim(line);
      if (!line[0] || line[0] == '#' || line[0] == ';') continue;
      if (line[0] == '[') { snprintf(section, sizeof section, "%s", line); lower(section); continue; }
      char *eq = strchr(line, '=');
      if (!eq) continue;
      *eq = 0;
      char *k = line, *v = eq + 1;
      trim(k); trim(v); lower(k);
      Config *c = &g_cfg;
      if (!strcmp(section, "[games]")) {
        if (!strcmp(k, "rom")) snprintf(c->rom, sizeof c->rom, "%s", v);
        else if (!strncmp(k, "game", 4) && *v) config_add_game(v);
      } else if (!strcmp(section, "[video]")) {
        if (!strcmp(k, "fullscreen")) c->fullscreen = yes(v);
        else if (!strcmp(k, "scale")) { c->scale = atoi(v); if (c->scale < 1 || c->scale > 6) c->scale = 3; }
        else if (!strcmp(k, "vsync")) c->vsync = yes(v);
        else if (!strcmp(k, "spritelimits")) c->sprite_limits = yes(v);
        else if (!strcmp(k, "widescreen")) c->widescreen = !strcmp(v, "2") ? WIDESCREEN_UNLIMITED : yes(v) ? WIDESCREEN_16_9 : WIDESCREEN_OFF;
        else if (!strcmp(k, "borderbackground")) {
          int n = atoi(v);
          c->border_background = n >= 0 && n < BORDER_COUNT ? n : BORDER_BLACK;
        }
        else if (!strcmp(k, "zoom")) { int z = atoi(v); c->zoom = z >= 0 && z <= 3 ? z : 0; }
        else if (!strcmp(k, "exactpixels")) c->exact_pixels = yes(v);
        else if (!strcmp(k, "filter")) { c->filter = atoi(v); if (c->filter == 4) { c->filter = 0; c->smooth = true; } if (c->filter < 0 || c->filter > 3) c->filter = 0; }
        else if (!strcmp(k, "smoothpixels")) c->smooth = yes(v);
      } else if (!strcmp(section, "[sound]")) {
        if (!strcmp(k, "volume")) { c->volume = atoi(v); if (c->volume < 0) c->volume = 0; if (c->volume > 100) c->volume = 100; }
      } else if (!strcmp(section, "[general]")) {
        if (!strcmp(k, "nativepaint")) {
          c->native_paint = yes(v);
          have_native_paint = true;
        }
        else if (!strcmp(k, "language")) {
          const char *code = supported_language(v);
          if (code) {
            snprintf(c->language, sizeof c->language, "%s", code);
            c->follow_system_language = false;
          }
        }
        else if (!strcmp(k, "showlauncher")) c->show_launcher = yes(v);
        else if (!strcmp(k, "fastforward")) { c->ff_speed = atoi(v); if (c->ff_speed < 2 || c->ff_speed > 8) c->ff_speed = 3; }
        else if (!strcmp(k,"updateskipped")) SDL_strlcpy(c->update_skipped,v,sizeof c->update_skipped);
        else if (!strcmp(k,"updatedelay")) c->update_delay=SDL_clamp(atoi(v),0,3);
        else if (!strcmp(k, "lastseenversion") && *v) { snprintf(c->last_seen_version, sizeof c->last_seen_version, "%s", v); have_last_seen = true; }
      } else if (!strcmp(section, "[improvements]")) {
        if (!strcmp(k,"toolorder") && strlen(v)==24) {
          unsigned mask=0;
          for (int i=0;i<24;i++) if (v[i]>='A' && v[i]<='X') mask |= 1u<<(v[i]-'A');
          if (mask==0xffffffu) strcpy(c->tool_order,v);
        }
        else if (!strcmp(k, "fasttext")) c->fast_text = yes(v);
        else if (!strcmp(k, "endurance")) {
          int level = atoi(v);
          c->endurance = level >= 0 && level < ENDURANCE_COUNT ? level : ENDURANCE_OFF;
        }
        else if (!strcmp(k, "daylength")) {
          int length = atoi(v);
          c->day_length = length >= 0 && length < DAY_LENGTH_COUNT ? length : DAY_LENGTH_OFF;
        }
        else if (!strcmp(k, "pausemenu")) c->pause_menu = yes(v);
        else if (!strcmp(k, "titleoptions")) c->title_options = yes(v);
        else if (!strcmp(k, "endless")) c->endless = yes(v);
        else if (!strcmp(k, "walkthroughcrops")) c->walk_crops = yes(v);
        else if (!strcmp(k, "oneseedatatime")) c->single_seed = yes(v);
        else if (!strcmp(k, "mousecontrols")) c->mouse = yes(v);
        else if (!strcmp(k, "contextbuttons")) c->context_buttons = yes(v);
        else if (!strcmp(k, "remotetoolshed")) c->remote_tool_shed = yes(v);
        else if (!strcmp(k, "cropbag")) c->crop_bag = yes(v);
        else if (!strcmp(k, "nearbyhearts")) c->nearby_hearts = yes(v);
        else if (!strcmp(k, "moneyhud")) c->money_hud = yes(v);
        else if (!strcmp(k, "handfeeding")) c->hand_feed = yes(v);
        else if (!strcmp(k, "animalvariety")) {
          c->animal_variety = yes(v);
          have_animal_variety = true;
        }
        else if (!strcmp(k, "restoredstonewalls")) {
          c->restored_stone_walls = yes(v);
          have_restored_walls = true;
        }
        else if (!strcmp(k, "reinforcedfences")) {
          c->reinforced_fences = yes(v);
          have_reinforced_fences = true;
        }
        else if (!strcmp(k, "chickenbreeds")) {
          legacy_chickens = yes(v);
          have_legacy_animals = true;
        }
        else if (!strcmp(k, "cowpatterns")) {
          legacy_cows = yes(v);
          have_legacy_animals = true;
        }
        else if (!strcmp(k, "livestockexpansion")) c->livestock_expansion = yes(v);
        else if (!strcmp(k, "farmexpansion")) c->farm_expansion = !strcmp(v, "2") ? 2 : yes(v);
        else if (!strcmp(k, "goldtools") && !have_tool_level) c->tool_level = yes(v) ? 2 : 0;
        else if (!strcmp(k, "expandedshed")) { c->expanded_shed = yes(v); have_shed = true; }
        else if (!strcmp(k, "farmhelper")) { c->farm_helper = yes(v); have_helper = true; }
        else if (!strcmp(k, "wifehelps")) c->wife_help = yes(v);
        else if (!strcmp(k, "wifeoldclothes")) c->wife_clothes = yes(v);
        else if (!strcmp(k, "harvestgoddess")) c->goddess = yes(v);
        else if (!strcmp(k, "malesuitors")) c->male_suitors = yes(v);
      } else if (!strcmp(section, "[cheats]")) {
        if (!strcmp(k, "toollevel")) {
          c->tool_level = !strcmp(v, "2") ? 2 : !strcmp(v, "1") ? 1 : 0;
          have_tool_level = true;
        } else if (!strcmp(k, "money")) c->money = yes(v);
        else if (!strcmp(k, "stamina")) c->stamina = yes(v);
        else if (!strcmp(k, "water")) c->water = yes(v);
        else if (!strcmp(k, "livestock_feed")) c->livestock_feed = yes(v);
        else if (!strcmp(k, "affection")) c->affection = yes(v);
        else if (!strcmp(k, "joy")) c->joy = yes(v);
        else if (!strcmp(k, "shipments")) c->shipments = yes(v);
        else if (!strcmp(k, "walls")) c->walls = yes(v);
        else if (!strcmp(k, "earlyhorse")) c->early_horse = yes(v);
        else if (!strcmp(k, "grownhorse")) c->grown_horse = yes(v);
        else if (!strcmp(k, "openmountainpath")) c->open_mountain_path = yes(v);
        else if (!strcmp(k, "freezeclock")) c->freeze_clock = yes(v);
        else if (!strcmp(k, "stock")) c->stock = yes(v);
        else if (!strcmp(k, "infinitestones")) c->infinite_stones = yes(v);
        else if (!strcmp(k, "bags")) c->bags = yes(v);
        else if (!strcmp(k, "weather")) { c->weather = atoi(v); if (c->weather < 0 || c->weather > 3) c->weather = 0; }
      } else if (!strcmp(section, "[touch]")) {
        int index,x,y,size,hidden,transparency=0;
        if (sscanf(k,"button%d",&index)==1 && index>=0 && index<TOUCH_BUTTON_COUNT &&
            sscanf(v,"%d,%d,%d,%d,%d",&x,&y,&size,&hidden,&transparency)>=4 && transparency>=0 && transparency<=100 && x>=-1 && x<=1000 &&
            y>=-1 && y<=1000 && size>=50 && size<=150 && (hidden==0 || hidden==1))
          *touch_placement(c,index)=(struct TouchPlacement){x,y,size,hidden,transparency};
        else if (!strcmp(k,"touchwalk")) c->touch_walk=yes(v);
        else if (!strcmp(k,"contextbuttons")) c->context_buttons=yes(v);
        else if (!strcmp(k,"transparency")) c->touch_transparency=SDL_clamp(atoi(v),0,100);
        else if (!strcmp(k,"buttonscale")) c->touch_size=SDL_clamp(atoi(v),50,150);
        else if (!strcmp(k,"classichud")) c->classic_touch_hud=yes(v);
        else if (!strcmp(k,"keyboardhud")) c->keyboard_hud=yes(v);
        else if (!strcmp(k,"gamepadhud")) c->gamepad_hud=yes(v);
        else if (!strcmp(k,"hidedog")) c->hide_dog=yes(v);
        else if (!strcmp(k,"hidehorse")) c->hide_horse=yes(v);
        else if (!strcmp(k, "analogstick")) c->analog_stick = yes(v);
        else if (!strcmp(k, "controls")) { c->touch = atoi(v); if (c->touch < 0 || c->touch > 2) c->touch = 0; }
        else if (!strcmp(k, "secondscreen")) c->second_screen = yes(v);
      } else if (!strcmp(section, "[mods]")) {
        if (!strcmp(k, "on")) snprintf(c->mods_on, sizeof c->mods_on, "%s", v);
      } else if (!strcmp(section, "[gamepad]")) {
        if (!strcmp(k,"custom")) { have_pad_custom=true; c->pad_custom=yes(v); }
        if (!strcmp(k,"icons")) c->pad_icons=SDL_clamp(atoi(v),0,3);
        for (int i = 0; i < NBUTTONS; i++)
          if (!strcmp(k, kButtons[i].ini)) {
            SDL_GamepadButton b = SDL_GetGamepadButtonFromString(v);
            c->pad[i] = (!SDL_strcasecmp(v, "none")) ? SDL_GAMEPAD_BUTTON_INVALID : b;
          }
      }
    }
    fclose(f);
  }
  if (!have_pad_custom) {
    Config initial;
    config_default_pad(&initial);
    g_cfg.pad_custom=memcmp(g_cfg.pad,initial.pad,sizeof initial.pad)!=0;
  }
  if (!have_helper) g_cfg.farm_helper = g_cfg.native_paint && g_cfg.livestock_expansion;
  /* no key yet (a new install, or one from before this): nothing was
   * skipped, so "what's new" must not show for it either */
  if (!have_last_seen) snprintf(g_cfg.last_seen_version, sizeof g_cfg.last_seen_version, "%s", HM_NATIVE_VERSION);
  if (g_cfg.sprite_limits && !g_cfg.smooth && !g_cfg.classic_touch_hud &&
      !g_cfg.keyboard_hud && !g_cfg.gamepad_hud && !g_cfg.livestock_expansion && !g_cfg.farm_expansion) {
    if (!have_native_paint) g_cfg.native_paint = false;
    if (!have_animal_variety && !have_legacy_animals) g_cfg.animal_variety = g_cfg.native_paint;
    if (!have_restored_walls) g_cfg.restored_stone_walls = false;
    if (!have_reinforced_fences) g_cfg.reinforced_fences = false;
  }
  if (!have_shed) g_cfg.expanded_shed = g_cfg.native_paint;
  if (g_cfg.expanded_shed) g_cfg.native_paint=true;
  if (!have_animal_variety && have_legacy_animals)
    g_cfg.animal_variety = legacy_chickens || legacy_cows;
  keys_load();
}

void config_save(void)
{
  if (s_preview) return;
  const Config *c = config_device_settings();
  char path[1100]; path_of(path, sizeof path, "config.ini");
  FILE *f = fopen(path, "w");
  if (f) {
    fprintf(f, "# Harvest Moon (native build). The launcher (Esc) writes this file;\n"
               "# it can be edited by hand too.\n\n");
    fprintf(f, "[General]\nLanguage = %s\nShowLauncher = %d\nFastForward = %d\nLastSeenVersion = %s\nNativePaint = %d\n",
            c->follow_system_language ? "auto" : c->language, c->show_launcher, c->ff_speed, c->last_seen_version, c->native_paint);
    fprintf(f, "UpdateSkipped = %s\nUpdateDelay = %d\n\n",c->update_skipped,c->update_delay);
    fprintf(f, "[Games]\nRom = %s\n", c->rom);
    for (int i = 0; i < c->ngames; i++) fprintf(f, "Game%d = %s\n", i + 1, c->games[i]);
    fprintf(f, "\n[Video]\nFullscreen = %d\nScale = %d\nVSync = %d\nSpriteLimits = %d\n# Widescreen: 0 original (4:3), 1 16:9, 2 without limit\nWidescreen = %d\nBorderBackground = %d\nExactPixels = %d\nSmoothPixels = %d\nZoom = %d\n# Filter: 0 none, 1 scanlines, 2 CRT, 3 green\nFilter = %d\n\n",
            c->fullscreen, c->scale, c->vsync, c->sprite_limits, c->widescreen, c->border_background, c->exact_pixels, c->smooth, c->zoom, c->filter);
    fprintf(f, "[Sound]\nVolume = %d\n\n", c->volume);
    fprintf(f, "[Improvements]\nFastText = %d\nDayLength = %d\nEndurance = %d\nPauseMenu = %d\nTitleOptions = %d\nEndless = %d\nWalkThroughCrops = %d\nOneSeedAtATime = %d\nMouseControls = %d\nCropBag = %d\nHandFeeding = %d\nLivestockExpansion = %d\nFarmExpansion = %d\nExpandedShed = %d\nFarmHelper = %d\nWifeHelps = %d\nWifeOldClothes = %d\nHarvestGoddess = %d\nMaleSuitors = %d\n\n",
            c->fast_text, c->day_length, c->endurance, c->pause_menu, c->title_options, c->endless, c->walk_crops, c->single_seed, c->mouse, c->crop_bag, c->hand_feed, c->livestock_expansion, c->farm_expansion, c->expanded_shed, c->farm_helper, c->wife_help, c->wife_clothes, c->goddess, c->male_suitors);
    fprintf(f,"RemoteToolShed = %d\nNearbyHearts = %d\nMoneyHUD = %d\nToolOrder = %s\nAnimalVariety = %d\nRestoredStoneWalls = %d\nReinforcedFences = %d\n\n",
            c->remote_tool_shed,c->nearby_hearts,c->money_hud,c->tool_order,c->animal_variety,c->restored_stone_walls,c->reinforced_fences);
    fprintf(f, "[Cheats]\nToolLevel = %d\nMoney = %d\nStamina = %d\nFreezeClock = %d\nStock = %d\nInfiniteStones = %d\nBags = %d\nWeather = %d\n",
            c->tool_level, c->money, c->stamina, c->freeze_clock, c->stock, c->infinite_stones, c->bags, c->weather);
    fprintf(f,"water = %d\nlivestock_feed = %d\naffection = %d\njoy = %d\nshipments = %d\nwalls = %d\nEarlyHorse = %d\nGrownHorse = %d\nOpenMountainPath = %d\n\n",
            c->water, c->livestock_feed, c->affection, c->joy, c->shipments, c->walls, c->early_horse, c->grown_horse,
            c->open_mountain_path);
    fprintf(f, "[Touch]\n# Controls: 0 shown when the screen is touched, 1 always, 2 never\nControls = %d\nAnalogStick = %d\nSecondScreen = %d\n\n",
            c->touch, c->analog_stick, c->second_screen);
    fprintf(f,"ContextButtons = %d\nTouchWalk = %d\n",c->context_buttons,c->touch_walk);
    fprintf(f,"Transparency = %d\n",c->touch_transparency);
    fprintf(f,"HideDog = %d\nHideHorse = %d\n",c->hide_dog,c->hide_horse);
    fprintf(f,"ButtonScale = %d\n",c->touch_size);
    fprintf(f,"ClassicHUD = %d\nKeyboardHUD = %d\nGamepadHUD = %d\n",c->classic_touch_hud,c->keyboard_hud,c->gamepad_hud);
    for (int i=0;i<TOUCH_BUTTON_COUNT;i++) {
      const struct TouchPlacement *p=touch_placement(c,i);
      fprintf(f,"Button%d = %d,%d,%d,%d,%d\n",i,p->x,p->y,p->size,p->hidden,p->transparency);
    }
    fprintf(f, "[Mods]\n# the folders in mods/ that are turned on, applied in this order\nOn = %s\n\n", c->mods_on);
    fprintf(f, "[Gamepad]\n# SDL gamepad button names: a (bottom), b (right), x (left), y (top),\n"
               "# back, start, leftshoulder, rightshoulder, dpup, dpdown, dpleft, dpright...\n");
    fprintf(f,"Icons = %d\nCustom = %d\n",c->pad_icons,c->pad_custom);
    for (int i = 0; i < NBUTTONS; i++) {
      const char *n = c->pad[i] == SDL_GAMEPAD_BUTTON_INVALID ? NULL : SDL_GetGamepadStringForButton(c->pad[i]);
      fprintf(f, "%s = %s\n", kButtons[i].ini, n ? n : "none");
    }
    fclose(f);
  }
  keys_save();
}
