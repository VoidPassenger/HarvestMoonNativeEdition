/*
 * launcher.c — the native build's launcher, in the look of the game.
 *
 * Before the game starts it is the program's first screen, on a farm on a
 * sunny day; in the game it opens over the last picture
 * (Escape, the pad's L3 or Guide button, or OPTIONS on the title screen)
 * with the game standing still. Its pages:
 *   Change ROM    (by itself the first time, when no ROM is found) the
 *                 ROMs found next to the program (and in roms/), or any
 *                 other picked with the system's file window; each is
 *                 checked (its header, its CRC) and the choice is
 *                 remembered. In the game another one starts it again.
 *   Options       window, full screen, the picture, vsync, widescreen,
 *                 sprites, volume, fast forward, language.
 *   Controls      the keys and the gamepad's buttons for each SNES button,
 *                 the gamepads connected (and which one plays).
 *   Improvements  the recompilation's quality-of-life features and cheats.
 *   Save states   (in the game) ten slots.
 * Everything is saved at once in config.ini / keybinds.ini.
 *
 * Drawn on a canvas at the console's resolution (ui.c), with the menus'
 * wooden frames, parchment and the pointing hand, so it has the game's own
 * size of pixels. Keyboard (arrows, Enter, Escape, and the game's keys),
 * gamepad and mouse all work.
 */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "i18n.h"
#include "launcher.h"
#include "update.h"
#include "romfile.h"
#include "mods.h"
#include "helper.h"
#include "suitors.h"
#include "achievements.h"
#include "pause.h"
#include "hm_decomp.h"
#include "hm_ram.h"
#include "hm_vars.h"
#include "modpack.h"
#include "native.h"
#include "second.h"
#include "touch.h"
#include "ui.h"
#include "title_art.h"

enum { P_MAIN, P_GAMES, P_OPTIONS, P_CONTROLS, P_MODS, P_STATES, P_WORLD,
       P_EXPERIENCE, P_ORIGINAL_SIZE, P_CUSTOM_EXPERIENCE, NPAGES };
enum { K_ACTION, K_TOGGLE, K_CHOICE, K_SLIDER, K_KEY, K_PAD };
enum Feedback { TIP, CAUTION, SUCCESS };
enum {
  A_PLAY = 1, A_GAMES, A_OPTIONS, A_UPDATE, A_CONTROLS, A_MODS, A_STATES, A_RESET, A_QUIT, A_BROWSE,
  A_BACKUP, A_RESTORE, A_DEFAULT_OPTIONS, A_DEFAULT_KEYS, A_DEFAULT_PAD, A_HOTKEYS, A_PADHELP, A_PACKDIR, A_PACKHELP,
  A_POSITION, A_RESTORE_TOUCH, A_INVENTORY,
  A_GRANT_HAND,A_GRANT_PACK,A_SHED,A_BERRIES,A_DATE,A_TIME,A_UPGRADE,A_CLEAR_FARM,A_REINFORCE_ALL,A_SKIP_INTRODUCTIONS,
  A_LIVESTOCK_NOW, A_LIVESTOCK_ORIGINAL, A_FILL_COOP, A_FILL_BARN, A_CURE_COWS, A_HELPER_REMOVE, A_HELPER_VISIT,
  A_EXPERIENCE, A_EXPERIENCE_NATIVE, A_EXPERIENCE_ORIGINAL, A_EXPERIENCE_CUSTOM,
  A_EXPERIENCE_4_3, A_EXPERIENCE_16_9, A_EXPERIENCE_UNLIMITED, A_EXPERIENCE_CONFIRM,
  A_GAME = 100, A_SLOT = 200,
};
enum {
  V_FULLSCREEN = 1, V_SCALE, V_PICTURE, V_VSYNC, V_WIDESCREEN, V_SPRITES, V_VOLUME, V_FF, V_LANG,
  V_SHOWLAUNCHER, V_FASTTEXT, V_ENDURANCE, V_DAYLEN, V_PAUSE, V_TITLEOPT, V_ENDLESS, V_MONEY, V_STAMINA,
  V_HANDFEED, V_LIVESTOCK_EXPANSION, V_FARM_EXPANSION, V_CLOCK, V_STOCK, V_STONES, V_BAGS, V_WEATHER, V_PADSEL, V_PAD_ICONS, V_CROPS, V_SEEDS, V_MOUSE, V_CONTEXT_BUTTONS, V_TOUCH_WALK, V_REMOTE_SHED, V_BAG, V_TOUCH, V_SECOND, V_BIG_SHED, V_HELPER, V_WIFE, V_CLOTHES, V_FILTER, V_ZOOM,
  V_TOUCH_HUD, V_KEY_HUD, V_PAD_HUD, V_GAME_ICONS, V_CONTROL, V_SIZE, V_TRANSPARENCY, V_HIDE, V_DOG, V_HORSE,
  V_WATER,V_LIVESTOCK_FEED,V_AFFECTION,V_JOY,V_SHIPMENTS,V_WALLS, V_TOOL_ID,V_HOUR,V_YEAR,V_SEASON,V_WEEKDAY,V_DATE,
  V_BORDER_BACKGROUND,
  V_GODDESS, V_SUITORS, V_NEARBY_HEARTS, V_MONEY_HUD, V_TOOL_LEVEL, V_EARLY_HORSE, V_GROWN_HORSE, V_OPEN_MOUNTAIN_PATH,
  V_ANIMAL_VARIETY, V_RESTORED_STONE_WALLS, V_REINFORCED_FENCES,
  V_PACK = 1000,          /* + the mod's place (modpack.c) */
};

typedef struct {
  int kind, id;
  const char *label, *desc;
  const char *choices[TOUCH_BUTTON_COUNT];
  int n;                  /* choices; a slider's top */
  char value[96];         /* the right-hand text (keys, buttons, games) */
  bool lit, dim, caution;
  uint32_t mark;          /* a coloured dot before the label (games), 0 none */
} Item;

typedef struct {
  char path[1024], file[256], title[24];
  uint32_t size, crc;
  int region;
  int verdict;            /* 2 + region for recognized ROMs, 1 another Harvest Moon, 0 another game, -1 unreadable,
                             -2 a compressed file (.zip, .7z, .rar, .gz): to extract first */
} Game;

static struct {
  bool positioning,gear_focus;
  bool from_rom_picker;
  int current_region;
  bool rom_picker, rom_ask;
  int rom_answer;
  SDL_Rect rom_choices[2];
  int rom_focus, rom_start, rom_count;
  SDL_Rect rom_hits[8]; /* Browse, four games, back, previous/next page */
  enum { EDIT_MOVE, EDIT_SIZE, EDIT_OPACITY } edit_mode;
  struct { bool down; SDL_FingerID id; float x,y; } contact[2];
  float origin_x,origin_y,spacing;
  int center_x,center_y,initial_value;
  bool dirty;
  int screen_width;
  SDL_Rect preview, photo_source, photo_target;
  int control, preview_width;
  bool in_game, pause_overlay;
  int pause_focus;
  Uint64 pause_focus_since, focus_since;
  int focus_page, focus_tab, focus_row;
  int page, tab[NPAGES], sel[NPAGES], scroll[NPAGES];
  /* Keep results in the selected row's help panel until the player moves. */
  struct {
    const char *text;
    enum Feedback kind;
    int page, tab, row;
  } notice;
  int wait;               /* 1 a key, 2 a pad button, for button wait_i */
  int wait_i;
  uint32_t wait_frames;
  int confirm, confirm_sel;   /* an A_* asking yes / no */
  int confirm_arg;
  Game picked_game;
  Game games[40];
  int ngames;
  bool no_rom;            /* the ROM page is open because there is none yet: Quit on it, and nothing to go back to */
  bool new_diary, customizing;
  Config experience_before;
  int slot;
  uint32_t frame;
  char endurance_info[192];
  Item items[48];
  int nitems;
  struct Hit { int x, y, w, h, i; } hits[48];
  int nhits;
  struct Hit tabhits[4];  /* the header's tabs (a click or a tap there) */
  int ntabhits;
  struct Hit pause_tabs[3];
  struct Hit chits[2];
} L;

/* ── The ROMs ────────────────────────────────────────────────────────── */
static uint32_t crc32(const uint8_t *d, size_t n)
{
  static uint32_t t[256];
  if (!t[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[i] = c; }
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; i++) c = t[(c ^ d[i]) & 255] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}
static const char *const region_names[HM_ROM_COUNT] = {"USA","Europe","Japan","Germany"};
static const char *const region_codes[HM_ROM_COUNT] = {"USA","EUR","JPN","DEU"};
enum { KNOWN_CRC_US_ALT = 0x06D97758u, KNOWN_CRC_GERMANY = 0x3C1037C1u,
       KNOWN_CRC = 0xF829129Eu,          /* Harvest Moon (USA), 2 MB */
       KNOWN_CRC_EUROPE = 0xD54E1452u,    /* Harvest Moon (Europe), 2 MB: played through src/romver.c */
       KNOWN_CRC_JAPAN = 0xD10C3CFAu };   /* Bokujou Monogatari (Japan), 2 MB: the same, its title in kana */

/* Display only. Patched headers must never select a different routine table. */
static int display_region(const uint8_t *rom, uint32_t size, uint32_t crc)
{
  if (!rom || size < 0x8000) return -1;
  if (crc == KNOWN_CRC_GERMANY) return HM_ROM_GERMANY;
  if (crc == KNOWN_CRC || crc == KNOWN_CRC_US_ALT) return HM_ROM_USA;
  if (crc == KNOWN_CRC_EUROPE) return HM_ROM_EUROPE;
  if (crc == KNOWN_CRC_JAPAN) return HM_ROM_JAPAN;
  int known = hm_rom_identify(rom, size);
  if (known >= 0) return known;
  unsigned region = rom[0x7fd9];
  if (region == 0) return HM_ROM_JAPAN;
  if (region == 9) return HM_ROM_GERMANY;
  if (region == 1) return HM_ROM_USA;
  return region >= 2 && region <= 12 ? HM_ROM_EUROPE : -1;
}

static void inspect(Game *g)
{
  const char *b = strrchr(g->path, '/'), *b2 = strrchr(g->path, '\\');
  if (b2 > b) b = b2;
  snprintf(g->file, sizeof g->file, "%s", b ? b + 1 : g->path);
  g->region = -1; g->verdict = -1; g->title[0] = 0; g->size = 0; g->crc = 0;
  bool zipped;
  uint8_t *rom = romfile_read(g->path, &g->size, &zipped);
  if (!rom) { if (zipped) g->verdict = -2; return; }
  g->crc = crc32(rom, g->size);
  int k = 0;
  for (int i = 0; i < 21; i++) { uint8_t c = rom[0x7FC0 + i]; g->title[k++] = (c >= 32 && c < 127) ? (char)c : ' '; }
  while (k && g->title[k - 1] == ' ') k--;
  g->title[k] = 0;
  g->region = display_region(rom, g->size, g->crc);
  bool recognized = g->crc == KNOWN_CRC || g->crc == KNOWN_CRC_US_ALT ||
      g->crc == KNOWN_CRC_EUROPE || g->crc == KNOWN_CRC_JAPAN || g->crc == KNOWN_CRC_GERMANY;
  if (g->crc == KNOWN_CRC_JAPAN) snprintf(g->title, sizeof g->title, "BOKUJOU MONOGATARI");
  g->verdict = recognized ? 2 + g->region : !strncmp(g->title, "HARVEST MOON", 12) ? 1 : 0;
  free(rom);
}
static const char *verdict_text(int v)
{
  return v == 2 ? T("Harvest Moon (USA): checked, ready to play.")
       : v == 3 ? T("Harvest Moon (Europe): checked, ready to play.")
       : v == 4 ? T("Bokujou Monogatari (Japan): checked, ready to play.")
       : v == 5 ? T("Harvest Moon (Germany): checked, ready to play.")
       : v == 1 ? T("Another version of Harvest Moon: it may work (the program follows the USA one).")
       : v == 0 ? T("Not Harvest Moon: this program only plays Harvest Moon (SNES).")
       : v == -2 ? T("No readable Harvest Moon ROM was found in the ZIP.")
       : T("The file could not be read.");
}
bool launcher_rom_ok(const char *path, char *out, size_t n)
{
  static Game g;
  snprintf(g.path, sizeof g.path, "%s", path);
  inspect(&g);
  if (out) snprintf(out, n, "%s", verdict_text(g.verdict));
  return g.verdict >= 1;
}
static bool have_rom(void)
{
  Game game={0};
  if (!g_cfg.rom[0]) return false;
  snprintf(game.path,sizeof game.path,"%s",g_cfg.rom);
  inspect(&game);
  L.current_region=game.region;
  return game.verdict>=1;
}
static void add_game(const char *path)
{
  if (L.ngames == (int)(sizeof L.games / sizeof L.games[0])) return;
  for (int i = 0; i < L.ngames; i++) if (!strcmp(L.games[i].path, path)) return;
  Game *g = &L.games[L.ngames];
  snprintf(g->path, sizeof g->path, "%s", path);
  inspect(g);
  if (g->verdict < 1) return;
  for (int i = 0; i < L.ngames; i++)             /* ignore filenames and copier headers */
    if (L.games[i].crc == g->crc && L.games[i].size == g->size) return;
  L.ngames++;
}
static void scan_dir(const char *dir, bool smc_only)
{
  static const char *pats[] = { "*.smc", "*.sfc", "*.zip", "*.7z" };
  int patterns=smc_only ? 1 : SDL_arraysize(pats);
  for (int p = 0; p < patterns; p++) {
    int n = 0;
    char **list = SDL_GlobDirectory(*dir ? dir : ".", pats[p], SDL_GLOB_CASEINSENSITIVE, &n);
    if (!list) continue;
    for (int i = 0; i < n; i++) {
      char full[1200];
      size_t dl = strlen(dir);
      snprintf(full, sizeof full, "%s%s%s", dir, (dl && dir[dl - 1] != '/' && dir[dl - 1] != '\\') ? "/" : "", list[i]);
      add_game(full);
    }
    SDL_free(list);
  }
}
#ifdef SDL_PLATFORM_ANDROID
static SDL_AtomicInt storage_granted;
static void SDLCALL storage_result(void *unused,const char *permission,bool granted)
{
  (void)unused; (void)permission;
  if (granted) SDL_SetAtomicInt(&storage_granted,1);
}
#endif
static void scan_games(void)
{
  L.ngames = 0;
  if (g_cfg.rom[0]) add_game(g_cfg.rom);
  for (int i = 0; i < g_cfg.ngames; i++) add_game(g_cfg.games[i]);
  const char *base = config_dir();
  scan_dir(base,false);
  char roms[1100]; snprintf(roms, sizeof roms, "%sroms", base);
  scan_dir(roms,false);
#ifdef SDL_PLATFORM_ANDROID
  /* Restrict the shared-storage probe to loose SMC files. Scanning
     unrelated archives in Download can stall a TV with slow storage. */
  scan_dir("/sdcard",true);
  scan_dir("/sdcard/Download",true);
  scan_dir("/sdcard/download",true);
#else
  /* Also support a library alongside the application directory. */
  snprintf(roms, sizeof roms, "%s../roms", base);
  scan_dir(roms,false);
#endif
  char *cwd = SDL_GetCurrentDirectory();          /* and where it was started from */
  if (cwd && strcmp(cwd, base)) scan_dir("",false);
  SDL_free(cwd);
}
/* ── Values ──────────────────────────────────────────────────────────── */
static const int kFF[4] = { 2, 3, 4, 6 };
static int grant_tool,grant_hour,grant_year,grant_season,grant_weekday,grant_date;
static int get_value(int id)
{
  const Config *c = &g_cfg;
  switch (id) {
  case V_DOG: return !c->hide_dog;
  case V_HORSE: return !c->hide_horse;
  case V_TRANSPARENCY: return (100-c->touch_transparency)/10;
  case V_GAME_ICONS: return c->keyboard_hud && c->gamepad_hud && c->classic_touch_hud;
  case V_TOUCH_HUD: return c->classic_touch_hud;
  case V_KEY_HUD: return c->keyboard_hud;
  case V_PAD_HUD: return c->gamepad_hud;
  case V_CONTROL: return L.control-(L.control>6)-(L.control>=HUD_PORTRAIT ? 3 : 0);
  case V_SIZE: return (c->touch_size-50)/10;
  case V_HIDE: return touch_placement(c,L.control)->hidden;
  case V_FULLSCREEN: return c->fullscreen;
  case V_SCALE: return c->scale - 1;
  case V_PICTURE: return c->smooth ? 2 : c->exact_pixels;
  case V_VSYNC: return c->vsync;
  case V_BORDER_BACKGROUND: return c->border_background;
  case V_WIDESCREEN: return c->widescreen;
  case V_SPRITES: return c->sprite_limits;
  case V_VOLUME: return c->volume / 10;
  case V_FF: for (int i = 0; i < 4; i++) if (kFF[i] == c->ff_speed) return i; return 1;
  case V_LANG: for (int i = 0; i < (int)(sizeof kLangs / sizeof kLangs[0]); i++) if (!strcmp(kLangs[i], c->language)) return i; return 0;
  case V_SHOWLAUNCHER: return c->show_launcher;
  case V_FASTTEXT: return c->fast_text;
  case V_ENDURANCE: return c->endurance;
  case V_DAYLEN: return c->day_length;
  case V_PAUSE: return c->pause_menu;
  case V_TITLEOPT: return c->title_options;
  case V_ENDLESS: return c->endless;
  case V_CROPS: return c->walk_crops;
  case V_SEEDS: return c->single_seed;
  case V_MOUSE: return c->mouse;
  case V_TOUCH_WALK: return c->touch_walk;
  case V_CONTEXT_BUTTONS: return c->context_buttons;
  case V_REMOTE_SHED: return c->remote_tool_shed;
  case V_BAG: return c->crop_bag;
  case V_HANDFEED: return c->hand_feed;
  case V_LIVESTOCK_EXPANSION: return c->livestock_expansion;
  case V_ANIMAL_VARIETY: return c->animal_variety;
  case V_RESTORED_STONE_WALLS: return c->restored_stone_walls;
  case V_REINFORCED_FENCES: return c->reinforced_fences;
  case V_FARM_EXPANSION: return c->farm_expansion;
  case V_MONEY: return c->money;
  case V_STAMINA: return c->stamina;
  case V_WATER: return c->water;
  case V_LIVESTOCK_FEED: return c->livestock_feed;
  case V_AFFECTION: return c->affection;
  case V_JOY: return c->joy;
  case V_SHIPMENTS: return c->shipments;
  case V_WALLS: return c->walls;
  case V_TOOL_ID: return grant_tool;
  case V_HOUR: return grant_hour;
  case V_YEAR: return grant_year;
  case V_SEASON: return grant_season;
  case V_WEEKDAY: return grant_weekday;
  case V_DATE: return grant_date;
  case V_CLOCK: return c->freeze_clock;
  case V_STOCK: return c->stock;
  case V_STONES: return c->infinite_stones;
  case V_BAGS: return c->bags;
  case V_WEATHER: return c->weather;
  case V_PAD_ICONS: return c->pad_icons;
  case V_PADSEL: return host_gamepad_current();
  case V_TOUCH: return c->touch;
  case V_BIG_SHED: return c->expanded_shed;
  case V_HELPER: return c->farm_helper;
  case V_WIFE: return c->wife_help;
  case V_CLOTHES: return c->wife_clothes;
  case V_ZOOM: return c->zoom;
  case V_FILTER: return c->filter;
  case V_GODDESS: return c->goddess;
  case V_SUITORS: return c->male_suitors;
  case V_NEARBY_HEARTS: return c->nearby_hearts;
  case V_MONEY_HUD: return c->money_hud;
  case V_TOOL_LEVEL: return c->tool_level;
  case V_EARLY_HORSE: return c->early_horse;
  case V_GROWN_HORSE: return c->grown_horse;
  case V_OPEN_MOUNTAIN_PATH: return c->open_mountain_path;
  case V_SECOND: return c->second_screen;
  }
  if (id >= V_PACK) { const ModPack *m = modpack_get(id - V_PACK); return m && m->on; }
  return 0;
}
static void feedback(enum Feedback kind, const char *text)
{
  L.notice.text=text;
  L.notice.kind=kind;
  L.notice.page=L.page;
  L.notice.tab=L.tab[L.page];
  L.notice.row=L.sel[L.page];
  L.focus_since=SDL_GetTicks();
}

static const char *shed_requirement(void)
{
  return T("Enable Larger tool shed in Quality of life for the hay bag and five paint cans.");
}

/* A preview can be cancelled. Only committed changes schedule a visit. */
static void commit_helper(bool was_enabled)
{
  bool playing=L.in_game && !L.new_diary && hm_diary_loaded(g_ram);
  config_helper_changed(was_enabled,playing);
  if (playing && (g_cfg.livestock_expansion || config_helper_ready()))
    mods_request_livestock_plot();
}

static void set_value(int id, int v)
{
  Config *c = &g_cfg;
  switch (id) {
  case V_DOG: c->hide_dog=!v; config_save(); return;
  case V_HORSE: c->hide_horse=!v; config_save(); return;
  case V_TRANSPARENCY: c->touch_transparency=100-v*10; config_save(); return;
  case V_GAME_ICONS:
    c->keyboard_hud=c->gamepad_hud=c->classic_touch_hud=v;
    break;
  case V_TOUCH_HUD: c->classic_touch_hud=v; break;
  case V_KEY_HUD: c->keyboard_hud=v; break;
  case V_PAD_HUD: c->gamepad_hud=v; break;
  case V_CONTROL: L.control=v+(v>=6)+(c->context_buttons && v>=10 ? 3 : 0); return;
  case V_SIZE: c->touch_size=50+10*v; config_save(); return;
  case V_HIDE: touch_placement(c,L.control)->hidden=v; config_save(); return;
  case V_FULLSCREEN: c->fullscreen = v; break;
  case V_SCALE: c->scale = v + 1; break;
  case V_PICTURE: c->exact_pixels = v == 1; c->smooth = v == 2; break;
  case V_VSYNC: c->vsync = v; break;
  case V_BORDER_BACKGROUND: c->border_background=v; break;
  case V_WIDESCREEN: c->widescreen = v; break;
  case V_SPRITES: c->sprite_limits = v; break;
  case V_VOLUME: c->volume = v * 10; break;
  case V_FF: c->ff_speed = kFF[v]; break;
  case V_LANG:
    snprintf(c->language, sizeof c->language, "%s", kLangs[v]);
    c->follow_system_language = false;
    host_apply_language();
    break;
  case V_SHOWLAUNCHER: c->show_launcher = v; break;
  case V_FASTTEXT: c->fast_text = v; break;
  case V_ENDURANCE: c->endurance = v; break;
  case V_DAYLEN: c->day_length = v; break;
  case V_PAUSE: c->pause_menu = v; break;
  case V_TITLEOPT: c->title_options = v; break;
  case V_ENDLESS: c->endless = v; break;
  case V_CROPS: c->walk_crops = v; break;
  case V_SEEDS: c->single_seed = v; break;
  case V_MOUSE: c->mouse = v; break;
  case V_TOUCH_WALK: c->touch_walk=v; break;
  case V_CONTEXT_BUTTONS: c->context_buttons = v; break;
  case V_BIG_SHED:
    if (L.in_game && !L.new_diary && g_ram[HM_MAP_ID]==0x26) {
      feedback(CAUTION,T("Leave the tool shed first."));
      return;
    }
    c->expanded_shed=v;
    if (v) {
      c->native_paint=true;
      feedback(SUCCESS,T("The larger shed has room for the hay bag and five paint cans."));
    } else feedback(CAUTION,shed_requirement());
    break;
  case V_REMOTE_SHED: c->remote_tool_shed = v; break;
  case V_BAG: c->crop_bag = v; break;
  case V_HANDFEED: c->hand_feed = v; break;
  case V_FARM_EXPANSION: c->farm_expansion = v; config_save(); return;
  case V_ANIMAL_VARIETY: c->animal_variety = v; break;
  case V_RESTORED_STONE_WALLS: c->restored_stone_walls = v; break;
  case V_REINFORCED_FENCES:
    c->reinforced_fences = v;
    if (!v) c->infinite_stones=false;
    break;
  case V_LIVESTOCK_EXPANSION:
    c->livestock_expansion = v;
    if (v && L.in_game && !L.customizing) mods_request_livestock_plot();
    break;
  case V_MONEY: c->money = v; break;
  case V_STAMINA: c->stamina = v; break;
  case V_WATER: c->water=v; break;
  case V_LIVESTOCK_FEED: c->livestock_feed=v; break;
  case V_AFFECTION: c->affection=v; break;
  case V_JOY: c->joy=v; break;
  case V_SHIPMENTS: c->shipments=v; break;
  case V_WALLS: c->walls=v; break;
  case V_TOOL_ID: grant_tool=v; return;
  case V_HOUR: grant_hour=v; return;
  case V_YEAR: grant_year=v; return;
  case V_SEASON: grant_season=v; return;
  case V_WEEKDAY: grant_weekday=v; return;
  case V_DATE: grant_date=v; return;
  case V_CLOCK: c->freeze_clock = v; break;
  case V_STOCK: c->stock = v; break;
  case V_STONES:
    c->infinite_stones = v;
    if (v && L.in_game && !L.new_diary && hm_diary_loaded(g_ram)) {
      if (!g_ram[HM_FENCE_UPGRADE]) feedback(CAUTION,T("Upgrade the lumber stack to store stones."));
      else if (g_ram[HM_FENCE_UPGRADE]!=HM_FENCE_FINISHED) feedback(CAUTION,mods_stone_notice());
      else feedback(SUCCESS,T("Keeps 999 stones in the lumber stack after the upgrade is complete."));
    }
    break;
  case V_BAGS: c->bags = v; break;
  case V_WEATHER: c->weather = v; break;
  case V_PAD_ICONS: c->pad_icons=v; break;
  case V_PADSEL: host_gamepad_select(v); return;
  case V_TOUCH: c->touch = v; break;
  case V_HELPER: {
    bool previous=c->farm_helper;
    if (!v && L.in_game && !L.new_diary && g_ram[HM_HELPER_STATUS]==HM_HELPER_HIRED) {
      host_toast(T("Remove Milo in Cheats first, or start a new diary."));
      return;
    }
    c->farm_helper = v;
    if (!L.customizing) config_helper_changed(previous,L.in_game && !L.new_diary && hm_diary_loaded(g_ram));
    break;
  }
  case V_WIFE: c->wife_help = v; break;
  case V_CLOTHES: c->wife_clothes = v; break;
  case V_ZOOM: c->zoom = v; break;
  case V_FILTER: c->filter = v; break;
  case V_GODDESS: c->goddess = v; break;
  case V_SUITORS: c->male_suitors = v; break;
  case V_NEARBY_HEARTS: c->nearby_hearts = v; break;
  case V_MONEY_HUD: c->money_hud = v; break;
  case V_TOOL_LEVEL: c->tool_level = v; break;
  case V_EARLY_HORSE: c->early_horse = v; break;
  case V_GROWN_HORSE: c->grown_horse = v; break;
  case V_OPEN_MOUNTAIN_PATH: c->open_mountain_path = v; break;
  case V_SECOND: c->second_screen = v; second_apply(); break;
  }
  if (id >= V_PACK) {
    modpack_set(id - V_PACK, v);
    if (L.in_game) host_toast(modpack_changed() ? T("Restart the game to apply the mods.") : T("The mods are as the game started with."));
    return;
  }
  host_apply_video();
  host_apply_sound();
  config_save();
}

/* ── The pages' rows ─────────────────────────────────────────────────── */
static Item *add(int kind, int id, const char *label, const char *desc)
{
  Item *it = &L.items[L.nitems++];
  memset(it, 0, sizeof *it);
  it->kind = kind; it->id = id; it->label = label; it->desc = desc;
  return it;
}
static void toggle(int id, const char *label, const char *desc) { add(K_TOGGLE, id, T(label), T(desc)); }
static Item *choice(int id, const char *label, const char *desc, int n, ...)
{
  Item *it = add(K_CHOICE, id, T(label), T(desc));
  va_list ap; va_start(ap, n);
  for (int i = 0; i < n && i < TOUCH_BUTTON_COUNT; i++) it->choices[i] = va_arg(ap, const char *);
  va_end(ap);
  it->n = n;
  return it;
}

static void language_choice(const char *label)
{
  choice(V_LANG, label, "The language of these menus and of the pause menu (the game's own text is the ROM's).",
           SDL_arraysize(kLangs), "English", "Español", "Italiano", "Português (Brasil)", "Français", "Deutsch", "Русский");
}

static const char *key_name(SDL_Scancode k)
{
  switch (k) {
  case SDL_SCANCODE_UNKNOWN: return T("(none)");
  case SDL_SCANCODE_UP: return T("Up");
  case SDL_SCANCODE_DOWN: return T("Down");
  case SDL_SCANCODE_LEFT: return T("Left");
  case SDL_SCANCODE_RIGHT: return T("Right");
  case SDL_SCANCODE_RETURN: return "Enter";
  case SDL_SCANCODE_RSHIFT: return T("Right Shift");
  case SDL_SCANCODE_LSHIFT: return T("Left Shift");
  case SDL_SCANCODE_RCTRL: return T("Right Ctrl");
  case SDL_SCANCODE_LCTRL: return T("Left Ctrl");
  case SDL_SCANCODE_SPACE: return T("Space");
  default: break;
  }
  const char *n = SDL_GetScancodeName(k);
  return n && *n ? n : "?";
}

/* what a mod does, for its line in the list (host_mod_report: its code,
 * the improvements, the other mods that change the same bytes); kept per
 * mod folder and ROM, worked out once */
static bool s_mod_fits[MAX_PACKS];
static bool mod_fits(int i) { return i < 0 || i >= MAX_PACKS || s_mod_fits[i]; }
static void mod_what(int i, char *out, size_t n)
{
  static struct { char folder[128], rom[1024]; ModReport r; bool ok; } cache[MAX_PACKS];
  const ModPack *m = modpack_get(i);
  const char *rom = host_running() ? host_rom() : g_cfg.rom;
  if (!m || i >= MAX_PACKS) { out[0] = 0; return; }
  if (strcmp(cache[i].folder, m->folder) || strcmp(cache[i].rom, rom)) {
    snprintf(cache[i].folder, sizeof cache[i].folder, "%s", m->folder);
    snprintf(cache[i].rom, sizeof cache[i].rom, "%s", rom);
    cache[i].ok = host_mod_report(i, &cache[i].r);
  }
  out[0] = 0;
  s_mod_fits[i] = !cache[i].ok || cache[i].r.fits;
  if (!cache[i].ok) return;
  const ModReport *r = &cache[i].r;
  const RomcodeReport *c = &r->code;
  size_t at = 0;
#define ADD(...) do { if (at < n) at += (size_t)snprintf(out + at, n - at, __VA_ARGS__); } while (0)
  /* the ROM it is for (mod.ini ROM =; USA when it says nothing) */
  char roms[120] = "";
  int nroms = 0, last = 0;
  for (int v = 0; v < HM_ROM_COUNT; v++) if (m->roms >> v & 1) { nroms++; last = v; }
  for (int v = 0, k = 0; v < HM_ROM_COUNT; v++)
    if (m->roms >> v & 1) {
      snprintf(roms + strlen(roms), sizeof roms - strlen(roms), "%s%s", k == 0 ? "" : v == last ? T(" and ") : ", ", T(region_names[v]));
      k++;
    }
  if (c->routines) ADD(T("Only for the %s ROM."), T(region_names[0]));   /* a code mod: the routines are the USA ROM's */
  else ADD(T(nroms > 1 ? "For the %s ROMs." : m->roms_stated ? "For the %s ROM." : "For the %s ROM (assumed)."), roms);
  if (!r->fits) {
    ADD(" ");
    ADD(T("Not applied: this ROM is %s."), r->version >= 0 && r->version < HM_ROM_COUNT ? T(region_names[r->version]) : T("another one"));
    return;
  }
  if (r->version != 0) return;                       /* what it does: worked out on the USA ROM only */
  ADD(" ");
  if (!c->routines) ADD("%s", T("Changes only data (text, pictures, maps): the improvements are not affected."));
  else {
    ADD("%s", T("Changes the code."));
    const char *ok[3], *lost[3]; int nok = 0, nlost = 0;
#define PUT(works, name) do { if (works) ok[nok++] = (name); else lost[nlost++] = (name); } while (0)
    if (c->bag) { PUT(c->bag_ok, T("crop bag")); PUT(c->bag_ok, T("walking through crops")); }
    if (c->seeds) PUT(c->seeds_ok, T("one seed at a time"));
#undef PUT
    if (!nok && !nlost) ADD(" %s", T("The improvements are not affected."));
    else if (!nlost && c->known) { ADD(" "); ADD(T("Improvements adapted only to %s: all work."), ROMCODE_ADAPTED_TO); }
    else for (int pass = 0; pass < 2; pass++) {
      const char **list = pass ? lost : ok; int k = pass ? nlost : nok;
      if (!k) continue;
      char names[200] = "";
      for (int j = 0; j < k; j++)
        snprintf(names + strlen(names), sizeof names - strlen(names), "%s%s", j == 0 ? "" : j == k - 1 ? T(" and ") : ", ", list[j]);
      ADD(" ");
      ADD(pass ? T("Improvements adapted only to %s: %s do not work with this mod or version.") : T("Improvements adapted only to %s: %s work."), ROMCODE_ADAPTED_TO, names);
    }
  }
  for (int k = 0; k < r->n; k++) {
    const ModPack *o = modpack_get(r->with[k]);   /* only the ones turned on matter */
    if (o && o->on && m->on) { ADD(" "); ADD(T("Overlaps %s: the last one on wins."), o->name); }
  }
#undef ADD
}

static void build(void)
{
  L.nitems = 0;
  Config *c = &g_cfg;
  switch (L.page) {
  case P_MAIN:
    if (L.pause_overlay) {
      add(K_ACTION, A_PLAY, T("Back to the game"), NULL);
      add(K_ACTION, A_STATES, T("Save / Load state"), T("Save or load a moment of the game."));
      add(K_ACTION, A_RESET, T("Restart"), T("Start the game again from its first screen (as the console's RESET button). Diaries saved in the game are kept."));
      if (hm_diary_loaded(g_ram)) add(K_ACTION, A_INVENTORY, T("Inventory"), NULL);
      add(K_ACTION, A_QUIT, T("Quit the game"), T("Close the program. The game saves only in its diaries (when you sleep)."));
      break;
    } else if (L.in_game) {
      add(K_ACTION, A_PLAY, T("Back to the game"), T("Close this menu and go on playing."));
      add(K_ACTION, A_STATES, T("Save states"), T("Save or load a moment of the game."));
    } else if (L.from_rom_picker) {
      add(K_ACTION, A_GAMES, T("Back"), T("Select your ROM"));
    } else {
      add(K_ACTION, A_PLAY, T("Play"), T("Start Harvest Moon with your ROM."));
    }
    add(K_ACTION, A_OPTIONS, T("Options"), T("Window, full screen, the picture, widescreen, sound, fast forward and language."));
    add(K_ACTION, A_CONTROLS, T("Controls"), T("The keys and the gamepad's buttons. Connect a gamepad (USB or Bluetooth) at any time: it appears here."));
    add(K_ACTION, A_QUIT, L.in_game ? T("Quit the game") : T("Quit"), T("Close the program. The game saves only in its diaries (when you sleep)."));
    break;
  case P_GAMES:
    add(K_ACTION, A_BROWSE, T("Select your ROM"), NULL);
    add(K_ACTION, A_QUIT, T("Quit"), NULL);
    break;
  case P_WORLD:
    add(K_ACTION,A_BROWSE,T("Change ROM"),NULL);
    language_choice("Change language");
    break;
  case P_EXPERIENCE:
    add(K_ACTION, A_EXPERIENCE_NATIVE, T("Enhanced Mode"),
        T("More farmland, deluxe farm buildings, nearby hearts and six-minute days."));
    add(K_ACTION, A_EXPERIENCE_ORIGINAL, T("Original Mode"),
        T("Original gameplay and controls, with sharp pixels. Choose your screen size."));
    add(K_ACTION, A_EXPERIENCE_CUSTOM, T("Custom"),
        T("Choose the picture, controls, improvements and cheats before confirming."));
    break;
  case P_ORIGINAL_SIZE:
    add(K_ACTION, A_EXPERIENCE_4_3, "4:3", T("The original picture and framing."));
    add(K_ACTION, A_EXPERIENCE_16_9, "16:9", T("A wider view with the original gameplay."));
    add(K_ACTION, A_EXPERIENCE_UNLIMITED, T("Without limit"), T("The view follows the width of your screen."));
    break;
  case P_CUSTOM_EXPERIENCE:
    add(K_ACTION, A_OPTIONS, T("Options"), NULL);
    add(K_ACTION, A_CONTROLS, T("Controls"), NULL);
    add(K_ACTION, A_MODS, T("Improvements"), NULL);
    add(K_ACTION, A_EXPERIENCE_CONFIRM, T(L.new_diary ? "Start diary" : "Apply experience"), NULL);
    break;
  case P_OPTIONS:
    if (update_latest()) add(K_ACTION,A_UPDATE,T("Update available"),T("What's new"));
    if (L.pause_overlay && !L.customizing) {
      add(K_ACTION, A_CONTROLS, T("Controls"), T("The keys and the gamepad's buttons. Connect a gamepad (USB or Bluetooth) at any time: it appears here."));
      add(K_ACTION, A_EXPERIENCE, T("Game mode"), NULL);
    }
#ifndef SDL_PLATFORM_ANDROID
    toggle(V_FULLSCREEN, "Full screen", "The game over the whole screen (also F11 or Alt+Enter).");
    choice(V_SCALE, "Window size", "How many times the console's picture the window is (when it is not full screen).",
           6, "×1", "×2", "×3", "×4", "×5", "×6");
#endif
    choice(V_PICTURE, "Picture", "Sharp: as large as the window allows, with no uneven pixels. Exact: whole multiples only, with a border. Smooth: the pixels' edges rounded, for a softer picture (it goes with any filter).",
           3, T("Sharp"), T("Exact pixels"), T("Smooth"));
    choice(V_ZOOM, "Zoom", "Magnify the view around the player.", 4, "100%", "125%", "150%", "200%");
    choice(V_FILTER, "Filter", "The look of an old TV. Scanlines: dark lines between the picture's rows. CRT: the lines plus the screen's red, green and blue stripes and its rounded glow. Green: four shades of green, as on the first handheld screens.",
           4, T("Off"), T("Scanlines"), T("CRT"), T("Green"));
    toggle(V_VSYNC, "Vertical sync", "Frames follow the screen's refresh (smoothest on 60 Hz screens). Turned off by itself if the screen cannot keep up.");
    choice(V_WIDESCREEN, "Widescreen", "4:3: original picture. 16:9: wider picture. Without limit: follows your screen. Map edges and small rooms keep their original limits.",
           3, "4:3", "16:9", T("Without limit"));
    choice(V_BORDER_BACKGROUND, "Screen borders", "Background outside the game picture.",
           BORDER_COUNT, T("Black"), T("Henhouse"), T("Orchard"), T("Wheat field"),
           T("Blue tiles"), T("Starry night"));
    choice(V_SPRITES, "Sprites", "Without limit: no flicker when many things share a line. Console: its limit of 32 sprites a line, as on the SNES.",
           2, T("Without limit"), T("As the console"));
    add(K_SLIDER, V_VOLUME, T("Volume"), T("The sound's volume."))->n = 10;
    choice(V_FF, host_show_button_hints() ? "Fast forward (Tab)" : "Fast forward", host_show_button_hints() ? "How fast the game goes while Tab (or the gamepad's right trigger) is held. The music speeds up with it." : "Choose the fast-forward speed.",
           4, "×2", "×3", "×4", "×6");
    language_choice("Language");
    toggle(V_SHOWLAUNCHER, "Show this menu at start", host_show_button_hints() ? "Off: the game starts at once with the chosen ROM (this menu is still on Escape)." : "Open the menu before playing.");
    if (!L.customizing) {
      add(K_ACTION, A_BACKUP, T("Back up diaries"), T("Export the current ROM's diaries to a .srm file."))->dim = !L.in_game;
      add(K_ACTION, A_RESTORE, T("Restore diaries"), T("Import a .srm file and restart the game."))->dim = !L.in_game;
      if (L.pause_overlay)
        add(K_ACTION, A_QUIT, T("Quit the game"), T("Close the program. The game saves only in its diaries (when you sleep)."));
      else if (L.in_game)
        add(K_ACTION, A_RESET, T("Restart"), T("Start the game again from its first screen (as the console's RESET button). Diaries saved in the game are kept."));
    }
    add(K_ACTION, A_DEFAULT_OPTIONS, T("Default options"), T("Put every option on this page back as it first was."));
    break;
  case P_CONTROLS: {
#ifdef SDL_PLATFORM_ANDROID
    const int keyboard_tab = -1;
#else
    const int keyboard_tab = 0;
#endif
    if (L.tab[P_CONTROLS] == keyboard_tab) {
      toggle(V_KEY_HUD, "Gameplay icons", "Show the clock, portrait, tools and animals during play.");
      for (int i = 0; i < NBUTTONS; i++) {
        Item *it = add(K_KEY, i, T(kButtons[i].label), T("Enter: press the new key (Escape keeps the old one, Delete leaves it empty)."));
        snprintf(it->value, sizeof it->value, "%s", key_name(c->keys[i]));
      }
      add(K_ACTION, A_DEFAULT_KEYS, T("Default keys"), T("X = A, Z = B, S = X, A = Y, C = L, V = R, Enter = Start, Right Shift = Select, arrows."));
      add(K_ACTION, A_HOTKEYS, T("Other keys"), T("Tab: fast forward · M: inventory · P / Esc: pause · F11 / Alt+Enter: full screen · F1-F10: load · Shift+F1-F10: save."));
      toggle(V_MOUSE, "Mouse controls", "Left click next to you uses the tool there, left click farther walks there, right click talks or picks up. The keyboard and the pad still work.");
    } else if (L.tab[P_CONTROLS] == 1) {
      toggle(V_PAD_HUD, "Gameplay icons", "Show the clock, portrait, tools and animals during play.");
      int n = host_gamepad_count();
      Item *it = add(K_CHOICE, V_PADSEL, T("Gamepad"), n ? T("The gamepad that plays. Left / right: another one, when more are connected.")
                                                          : T("No gamepad connected. Plug one in (USB) or pair it (Bluetooth): it appears here at once."));
      it->n = SDL_min(n,8);
      for (int i = 0; i < n && i < 8; i++) it->choices[i] = host_gamepad_name(i);
      if (!n) snprintf(it->value, sizeof it->value, "%s", T("(none)"));
      if (n) choice(V_PAD_ICONS,"Button icons","Change the button symbols without changing the controls.",
                    4,T("Auto"),"PlayStation","Xbox","SNES");
      if (!host_show_button_hints()) break;
      for (int i = 0; i < NBUTTONS; i++) {
        Item *b = add(K_PAD, i, T(kButtons[i].label), T("A / Enter: press the new button on the gamepad (Escape keeps the old one, Delete leaves it empty)."));
        SDL_GamepadButton button=host_pad_binding(i);
        snprintf(b->value,sizeof b->value,"%s",button==SDL_GAMEPAD_BUTTON_INVALID ? T("(none)") : host_gamepad_label(button));
        b->lit=button!=SDL_GAMEPAD_BUTTON_INVALID && host_gamepad_down(button);
        b->dim = !n;
      }
      add(K_ACTION, A_DEFAULT_PAD, T("Default buttons"), T("PlayStation and Xbox use the bottom button to confirm and the right button to go back."));
      add(K_ACTION, A_PADHELP, T("Other buttons"), T("Left stick: moves too · R3: pause menu · L3 or Guide: this menu · right trigger: fast forward."));
    } else {
      choice(V_TOUCH, "On-screen controls", "Buttons on a touch screen, in the look of the game's menus. Auto: they show when you touch the screen and hide when you use keys or a gamepad.",
             3, T("Auto"), T("Always"), T("Off"));
#ifdef SDL_PLATFORM_ANDROID
      if (second_available())
      toggle(V_SECOND, "Second screen", "On devices with two screens (the AYN Thor): the pause menu stays on the lower screen while you play, live, and is used by touch.");
#endif
      toggle(V_CONTEXT_BUTTONS, "Contextual touch buttons", "Show icons for the actions available to the player.");
#ifdef SDL_PLATFORM_ANDROID
      if (c->context_buttons) toggle(V_TOUCH_WALK,"Tap to walk","Tap a spot to walk there. The directional pad appears for choices.");
#endif
      toggle(V_TOUCH_HUD, "Gameplay icons", "Show the clock, portrait, tools and animals during play.");
      bool snes=!c->context_buttons && !c->classic_touch_hud;
      if (L.control>=TOUCH_ORIGINAL_COUNT && !(snes && L.control<HUD_PORTRAIT) &&
          !(c->context_buttons && L.control>=HUD_PORTRAIT)) L.control=0;
      Item *controls=choice(V_CONTROL,"Edit button","Choose the touch control to customize.",10,
             T("Directional pad"),"A","B","X","Y","Start",T("Crop bag"),
             T("Options"),T("Fast forward"),T("Switch directional pad"));
      if (snes) {
        controls->choices[controls->n++]="L"; controls->choices[controls->n++]="R"; controls->choices[controls->n++]="Select";
      } else if (c->context_buttons) {
        const char *labels[]={"Player portrait","Clock","Hand","Bag","Dog","Horse"};
        for (int i=0;i<6;i++) controls->choices[controls->n++]=T(labels[i]);
      }
      add(K_ACTION,A_POSITION,T("Edit touch layout"),T("Tap a button to edit it."));
      add(K_SLIDER,V_TRANSPARENCY,T("Overall opacity"),NULL)->n=10;
      add(K_SLIDER,V_SIZE,T("Overall button size"),NULL)->n=10;
      toggle(V_HIDE,"Hide button","Turn this control off individually.");
      toggle(V_DOG,"Dog","Show the dog shortcut when nearby.");
      toggle(V_HORSE,"Horse","Show the horse shortcut when nearby.");
      add(K_ACTION,A_RESTORE_TOUCH,T("Restore touch layout"),T("Restore positions, sizes and visibility for all buttons."));
      toggle(V_MOUSE, "Mouse controls", "Left click next to you uses the tool there, left click farther walks there, right click talks or picks up. The keyboard and the pad still work.");
    }
    break;
  }
  case P_MODS:
    if (L.tab[P_MODS] == 0) {
      /* Presets set defaults only. Keep one switch for all input methods,
         and let Controls override each independently. */
      Item *icons=add(K_TOGGLE,V_GAME_ICONS,T("Gameplay icons"),
          T("Show stamina, clock, tools and animals for all controls. Adjust each input in Controls."));
      if (c->keyboard_hud!=c->gamepad_hud || c->classic_touch_hud!=c->keyboard_hud)
        snprintf(icons->value,sizeof icons->value,"%s",T("Custom"));
      toggle(V_DOG,"Dog","Show the dog shortcut when nearby.");
      toggle(V_HORSE,"Horse","Show the horse shortcut when nearby.");
      toggle(V_FASTTEXT, "Fast text", "Dialogue is written 4 times faster, as if you held A all the time.");
      Item *energy=choice(V_ENDURANCE, "Endurance", "Work longer on the same energy.",
                          ENDURANCE_COUNT, T("Off"), "+23%", "+25%", "+50%", "+75%", T("Unlimited"));
      if (c->stamina || c->endurance==ENDURANCE_UNLIMITED)
        energy->desc=T("Your stamina is always topped up: you never get tired.");
      else if (c->endurance!=ENDURANCE_OFF) {
        snprintf(L.endurance_info,sizeof L.endurance_info,T("Use the same tool %d times for the energy of 100 uses."),
                 (int)(100+endurance_bonus(c->endurance)));
        energy->desc=L.endurance_info;
      }
      choice(V_DAYLEN, "Longer days", "The game clock runs slower. Normally a day (6:00 to 18:00) lasts 3 real minutes.",
             DAY_LENGTH_COUNT, T("Off"), T("1.5x (4.5 minutes)"), T("2x (6 minutes)"),
             T("3x (9 minutes)"), T("4x (12 minutes)"), T("15 minutes"), T("20 minutes"));
      toggle(V_BIG_SHED, "Larger tool shed", "Room for five paint colors. Ann's father visits five days after you hire Milo to show you the hay bag.");
      toggle(V_REMOTE_SHED, "Remote tool shed", "Take out or store tools from the inventory menu anywhere.");
      toggle(V_PAUSE, "Pause menu (Harvest Moon 64 style)", "Open the inventory by tapping the player portrait.");
      toggle(V_NEARBY_HEARTS, "Nearby hearts", "Show affection above nearby marriage candidates during play.");
      toggle(V_MONEY_HUD, "Money on screen", "Show your money in the upper-right corner during play.");
      toggle(V_BAG, "Crop bag", "Store up to ten matching items in each of nine slots.");
      choice(V_FARM_EXPANSION, "Expand farm land",
             "Adds land to the east and south, with weeds, rocks and stumps to clear.",
             3, T("Off"), "+15%", "+30%");
      toggle(V_LIVESTOCK_EXPANSION, "Expand livestock buildings", "After the final house upgrade, the carpenter can expand the barn and coop to 20 animals each for 5,000 G and 400 lumber.");
      toggle(V_ANIMAL_VARIETY, "Animal variety", "Choose between White Leghorn and ISA Brown hens, sell brown eggs for more, and see cows with varied coat patterns.");
      toggle(V_RESTORED_STONE_WALLS, "Restore stone walls", "Repair the broken stone walls behind the house and barn when their final expansions are complete.");
      toggle(V_REINFORCED_FENCES, "Reinforce fences with stones", "After the first house expansion, upgrade the lumber stack for 500 G. Reinforced fences are 80% less likely to break in bad weather.");
      toggle(V_HANDFEED, "Hand feeding", "In the barn, with fodder from the silo in your hands, press A facing a grown cow: she eats it from your hand and is fed for the day; her trough stays empty.");
      toggle(V_ENDLESS, "Endless game", "The game no longer stops after Year 3: you watch the ending, then wake up on Summer 30 and keep farming through Year 4, 5 and beyond.");
      toggle(V_CROPS, "Walk through crops", "Crops on the farm no longer block your way, so you can reach the middle of a 3x3 patch to water it. They sway as you pass.");
      toggle(V_HELPER, "Farm helper",
             L.new_diary ? "The guest house starts at the north end of the farm. Milo visits on Spring 10, Year 1." :
             !config_helper_ready() ? "The guest house and Milo will arrive tomorrow. Leave your house in the morning to meet him." :
             "Plan up to three jobs a day at Milo's house at the north end of the farm.");
      toggle(V_WIFE, "Your wife helps", "Married, with her ten hearts: talk to her twice in a day and she offers to help on the farm for a day, three or a week. Mornings, she feeds the animals and waters the crops (half of the work at most), then goes to her own midday chores.");
      toggle(V_CLOTHES, "Her old clothes some days", "Married: some days (one in two) your wife wears the clothes she wore before the wedding, wherever she is.");
      toggle(V_SEEDS, "One seed at a time", "A seed bag is 9 seeds: each use sows only the tile in front of you, in any order you like. The bag and the stamina go at the 9th seed.");
      choice(V_WIDESCREEN, "Widescreen", "4:3: original picture. 16:9: wider picture. Without limit: follows your screen. Map edges and small rooms keep their original limits.",
           3, "4:3", "16:9", T("Without limit"));
    } else if (L.tab[P_MODS] == 1) {
      if (L.in_game && !L.customizing && !g_hm_skip_introductions && hm_is_first_day(g_ram))
        add(K_ACTION,A_SKIP_INTRODUCTIONS,T("Skip introductions"),
            T("After choosing your name, skip the town introductions and wake up on Spring 2, when the dog arrives."));
      toggle(V_MONEY, "Infinite money", "Keeps your money at the most the game allows: 9,999,990 G.");
      toggle(V_STAMINA, "Infinite stamina", "Your stamina is always topped up: you never get tired.");
      choice(V_TOOL_LEVEL, "Tool level", "Sets your tools and Milo's to basic or gold. Gold includes the sprinkler. Changes stay in the diary.",
             3, T("Off"), T("Lv. 1 - Basic"), T("Lv. 2 - Gold"));
      toggle(V_CLOCK, "Stop the clock", "Time does not pass during the day. Going to bed still moves on to the next day.");
      toggle(V_STOCK, "Infinite lumber and fodder", "Keeps the lumber and the fodder in the silo at 999 (the game's maximum).");
      if (g_cfg.reinforced_fences) {
        bool waiting=L.in_game && !L.new_diary && hm_diary_loaded(g_ram) &&
                     g_ram[HM_FENCE_UPGRADE]!=HM_FENCE_FINISHED;
        const char *info=T("Keeps 999 stones in the lumber stack after the upgrade is complete.");
        if (waiting) info=g_ram[HM_FENCE_UPGRADE] ? T("Wait for the carpenter to finish the lumber stack.")
                                                 : T("Upgrade the lumber stack to store stones.");
        add(K_TOGGLE,V_STONES,T("Infinite stones"),info)->caution=waiting;
      }
      toggle(V_BAGS, "Infinite seeds and feed", "Seed and feed bags you already have are refilled to 99.");
      add(K_TOGGLE,V_WATER,T("Unlimited water"),NULL);
      add(K_TOGGLE,V_LIVESTOCK_FEED,T("Always-full feeders"),NULL);
      add(K_TOGGLE,V_AFFECTION,T("Maximum hearts"),NULL);
      add(K_TOGGLE,V_JOY,T("Maximum happiness"),NULL);
      add(K_TOGGLE,V_SHIPMENTS,T("999 of each crop shipped"),NULL);
      add(K_TOGGLE,V_WALLS,T("Walk through walls"),NULL);
      toggle(V_EARLY_HORSE, "Early horse encounter", "Find the foal when you enter the crossroads after the introduction, in any season. Your date stays the same.");
      toggle(V_GROWN_HORSE, "Adult horse with saddlebags", "Grow your horse and equip its saddlebags as soon as you own it. The change stays in the diary.");
      toggle(V_OPEN_MOUNTAIN_PATH, "Open the mountain path", "Clear the rock that blocks the mountain path before the earthquake.");
      choice(V_WEATHER, "Weather", "Choose the weather of ordinary days. Festivals are left alone.",
             4, T("As the game"), T("Always sunny"), T("Always rain (waters your crops; snow in winter)"), T("No hurricanes or storms"));
      if (L.in_game && !L.customizing && hm_diary_loaded(g_ram)) {
        add(K_ACTION,A_CLEAR_FARM,T("Clear farm debris"),
            T("Remove weeds, rocks and stumps from the farm. Fences and crops stay in place."));
        if (g_cfg.reinforced_fences && g_ram[HM_FENCE_UPGRADE] == HM_FENCE_FINISHED)
          add(K_ACTION,A_REINFORCE_ALL,T("Reinforce all fences"),NULL);
        add(K_ACTION,A_UPGRADE,T("Upgrade house overnight"),NULL)->dim=(hm_rd16(g_ram,HM_FLAGS_64)&0x80)!=0;
        if (g_cfg.livestock_expansion)
          add(K_ACTION,A_LIVESTOCK_NOW,T("Expand barn and coop"),
              T("Schedule three days of free work starting tomorrow. Requires the livestock buildings improvement."));
        if (g_cfg.livestock_expansion || g_ram[HM_LIVESTOCK_STATUS] || g_ram[HM_LIVESTOCK_FARM_BUILT])
          add(K_ACTION,A_LIVESTOCK_ORIGINAL,T("Restore original barn and coop"),
              T("Extra animals are removed."))->dim=!g_ram[HM_LIVESTOCK_STATUS] && !g_ram[HM_LIVESTOCK_FARM_BUILT];
        {
          unsigned limit = hm_livestock_limit(g_ram);
          add(K_ACTION,A_FILL_COOP,T(limit == 12 ? "Fill coop with 12 hens" : "Fill coop with 20 hens"),
              NULL)->dim=g_ram[HM_CHICKEN_N] >= limit;
          add(K_ACTION,A_FILL_BARN,T(limit == 12 ? "Fill barn with 12 cows" : "Fill barn with 20 cows"),
              NULL)->dim=g_ram[HM_COW_N] >= limit;
        }
        if (hm_has_sick_cows(g_ram))
          add(K_ACTION,A_CURE_COWS,T("Cure all sick cows"),NULL);
        if (config_helper_ready()) {
          add(K_ACTION,A_HELPER_REMOVE,T("Remove helper"),T("Stop work and cancel any visit. Keep the weekly schedule."));
          add(K_ACTION,A_HELPER_VISIT,T("Helper visit tomorrow"),T("Repeat the hiring scene after sleeping, even if already hired."));
        }
        Item *shed=add(K_ACTION,A_SHED,T("Fill tool shed"),g_cfg.expanded_shed ?
            T("Adds tools and the hay bag, and fills empty paint slots without replacing your colors.") :
            shed_requirement());
        shed->caution=!g_cfg.expanded_shed;
        add(K_ACTION,A_BERRIES,T("Ten power berries"),NULL);
        const char *paint_tip=NULL;
        if (grant_tool==0x0d) {
          if (!g_cfg.expanded_shed) paint_tip=T("To display five paints, enable Larger tool shed in Quality of life.");
          else if (!hm_all_paint_owned(g_ram)) paint_tip=T("No paint colors yet. Buy paint or use Fill tool shed.");
        }
        Item *tool=add(K_SLIDER,V_TOOL_ID,T("Tool"),paint_tip);
        tool->n=26;
        tool->caution=paint_tip!=NULL;
        add(K_ACTION,A_GRANT_HAND,T("Equip in hand"),paint_tip)->caution=tool->caution;
        add(K_ACTION,A_GRANT_PACK,T("Equip in backpack"),paint_tip)->caution=tool->caution;
        add(K_SLIDER,V_HOUR,T("Time"),NULL)->n=12;
        add(K_ACTION,A_TIME,T("Set time"),NULL);
        add(K_SLIDER,V_YEAR,T("Year"),NULL)->n=SDL_max(2,g_ram[HM_YEAR]);
        choice(V_SEASON,"Season","Wake-up date",4,T("Spring"),T("Summer"),T("Fall"),T("Winter"));
        choice(V_WEEKDAY,"Weekday","Wake-up date",7,T("Sunday"),T("Monday"),T("Tuesday"),T("Wednesday"),T("Thursday"),T("Friday"),T("Saturday"));
        add(K_SLIDER,V_DATE,T("Day"),NULL)->n=29;
        add(K_ACTION,A_DATE,T("Set wake-up date"),T("Wake-up date"));
      }
    } else {
      toggle(V_GODDESS, "The Goddess of Spring", "Throw something into her small pond on the mountain: the first offering each day raises her hearts by what it is worth, and her favourites, the dear things, much more. With her ten hearts and the house built up, a Golden Feather (sold for 5,000 G by the Blue Feather's seller, on Sundays in town) shown at her pond may get a yes, and a week later the wedding is in front of the church, with the Harvest Sprites as guests. Her hearts are in the pause menu.");
      toggle(V_SUITORS, "Male suitors", "Court the five men in town and Milo after hiring him. Talk, give gifts and dance. At ten hearts, show the Blue Feather after expanding your home.");
    static char descs[MAX_PACKS][1200];
    for (int i = 0; i < modpack_count() && L.nitems < 44; i++) {
      const ModPack *m = modpack_get(i);
      char who[160] = "";
      if (m->author[0] && m->version[0]) snprintf(who, sizeof who, "%s %s · %s %s", T("By"), m->author, T("version"), m->version);
      else if (m->author[0]) snprintf(who, sizeof who, "%s %s", T("By"), m->author);
      else if (m->version[0]) snprintf(who, sizeof who, "%s %s", T("Version"), m->version);
      char what[700] = "";
      if (m->patches) mod_what(i, what, sizeof what);
      snprintf(descs[i], sizeof descs[i], "%s%s%s%s%s%s", who, who[0] ? "\n" : "",
               m->desc[0] ? m->desc : what[0] ? "" : T("(no description)"),
               m->patches ? "" : T(" — it has no .ips or .bps patch, so it changes nothing."),
               what[0] && (m->desc[0] || who[0]) ? "\n" : "", what);
      Item *it = add(K_TOGGLE, V_PACK + i, m->name, descs[i]);
      it->dim = !m->patches || !mod_fits(i);
      for (int v = 0; v < HM_ROM_COUNT; v++)
        if (m->roms >> v & 1)
          snprintf(it->value + strlen(it->value), sizeof it->value - strlen(it->value), "%s%s", it->value[0] ? " " : "", region_codes[v]);
    }
    static char where[1300];
    snprintf(where, sizeof where, "%s\n%s", T("Each mod is a folder in here, with its .ips or .bps patches and a mod.ini (its name, author and description)."), modpack_dir());
#ifdef SDL_PLATFORM_ANDROID
      add(K_ACTION, A_PACKHELP, T("The mods folder"), where);
#else
      add(K_ACTION, A_PACKDIR, T("Open the mods folder"), where);
#endif
      add(K_ACTION, A_PACKHELP, T("About mods"), T("A mod changes the game's pictures, text, maps, music or tables (ROM patches, as ROM hackers make them). Your ROM file is never changed: mods are applied in memory when the game starts, in the order you turned them on."));
    }
    break;
  case P_STATES:
    for (int i = 1; i <= 10; i++) {
      char when[64];
      bool have = host_state_info(i, when, sizeof when);
      Item *it = add(K_ACTION, A_SLOT + i, NULL, NULL);
      snprintf(it->value, sizeof it->value, "%s", have ? when : T("(empty)"));
      it->dim = L.tab[P_STATES] == 1 && !have;
      it->desc = L.tab[P_STATES] == 0 ? T("Keep the game as it is now in this slot (what was in it is replaced).")
                                      : T("Go back to the moment kept in this slot.");
    }
    break;
  }
}

enum { SETTINGS_ROW_HEIGHT = 17 };

/* ── Acting ──────────────────────────────────────────────────────────── */
static int act_result;
static void open_news(bool standalone);

static void go(int page)
{
  L.page = page;
  if (page == P_WORLD) {
    if (host_running()) {
      /* Show the region of the actual cartridge, including the header
       * fallback for home translations not in the verified CRC list. */
      Game game={0};
      snprintf(game.path,sizeof game.path,"%s",host_rom());
      inspect(&game);
      L.current_region=game.region>=0 ? game.region : g_hm_rom_version;
    }
    L.sel[page]=0;
  }
  if (L.sel[page] < 0) L.sel[page] = 0;
  if (page == P_GAMES) {
    L.sel[page] = 0;
    L.no_rom = !have_rom();
  }
}
static void confirm(int what, int arg) { L.confirm = what; L.confirm_arg = arg; L.confirm_sel = 1; }

static void apply_experience(bool native, int widescreen)
{
  if (!native && L.in_game && !L.new_diary && g_ram[HM_HELPER_STATUS]==HM_HELPER_HIRED) {
    host_toast(T("Remove Milo in Cheats first, or start a new diary."));
    return;
  }
  bool previous=g_cfg.farm_helper;
  config_apply_experience(&g_cfg, native, widescreen);
  commit_helper(previous);
  host_apply_video();
  second_apply();
  config_save();
  act_result = LA_PLAY;
}

static bool show_navigation(void)
{
  if (L.pause_overlay || L.page >= P_EXPERIENCE || L.customizing) return host_touch_navigation();
  return MOBILE_MENU && !host_tv_remote();
}

static int experience_back(void)
{
  if (L.page == P_EXPERIENCE) {
    if (L.new_diary) return LA_CANCEL;
    go(L.pause_overlay ? P_OPTIONS : P_MAIN);
  } else if (L.page == P_ORIGINAL_SIZE) go(P_EXPERIENCE);
  else if (L.page == P_CUSTOM_EXPERIENCE) {
    bool mods_changed = strcmp(g_cfg.mods_on, L.experience_before.mods_on) != 0;
    g_cfg = L.experience_before;
    if (mods_changed) modpack_scan();
    L.customizing = false;
    config_preview(false);
    host_apply_language();
    host_apply_video();
    host_apply_sound();
    second_apply();
    go(P_EXPERIENCE);
  } else if (L.customizing) go(P_CUSTOM_EXPERIENCE);
  return LA_NONE;
}

static void choose_game(void)
{
  Game *g = &L.picked_game;
  if (g->verdict < 1) { host_toast(verdict_text(g->verdict)); return; }
  bool changed = strcmp(g->path, g_cfg.rom) != 0;
  if (L.in_game && changed && strcmp(g->path, host_rom())) { confirm(A_GAME, 0); return; }
  snprintf(g_cfg.rom, sizeof g_cfg.rom, "%s", g->path);
  config_save();
  L.no_rom = false;
  L.current_region=g->region;
  L.page = P_MAIN;
  if (!L.in_game) L.sel[P_MAIN] = 0;   /* on Play */
}

static void activate(Item *it, int dir)
{
  L.notice.text=NULL;
  switch (it->kind) {
  case K_TOGGLE: set_value(it->id, !get_value(it->id)); return;
  case K_CHOICE: {
    if (it->n <= 1 && it->id != V_PADSEL) return;
    if (it->n == 0) return;
    int v = get_value(it->id);
    if (v < 0) v = 0;
    set_value(it->id, (v + it->n + (dir ? dir : 1)) % it->n);
    return;
  }
  case K_SLIDER: {
    int v = get_value(it->id) + (dir ? dir : 1);
    if (!dir && v > it->n) v = 0;
    if (v < 0) v = 0;
    if (v > it->n) v = it->n;
    set_value(it->id, v);
    return;
  }
  case K_KEY: if (!dir) { L.wait = 1; L.wait_i = it->id; L.wait_frames = 0; } return;
  case K_PAD: if (!dir && host_gamepad_count()) { L.wait = 2; L.wait_i = it->id; L.wait_frames = 0; } return;
  }
  if (dir) return;
  int id = it->id;
  if (id >= A_SLOT) {
    L.slot = id - A_SLOT;
    if (L.tab[P_STATES] == 0) act_result = LA_SAVE_STATE;
    else if (host_state_info(L.slot, NULL, 0)) act_result = LA_LOAD_STATE;
    return;
  }
  switch (id) {
  case A_EXPERIENCE: go(P_EXPERIENCE); return;
  case A_EXPERIENCE_NATIVE: apply_experience(true, WIDESCREEN_OFF); return;
  case A_EXPERIENCE_ORIGINAL: go(P_ORIGINAL_SIZE); return;
  case A_EXPERIENCE_CUSTOM:
    L.experience_before = g_cfg;
    if (L.new_diary) {
      g_cfg.farm_helper = false;
      g_cfg.animal_variety = true;
      g_cfg.money_hud = false;
    }
    L.customizing = true;
    config_preview(true);
    go(P_CUSTOM_EXPERIENCE);
    return;
  case A_EXPERIENCE_4_3: case A_EXPERIENCE_16_9: case A_EXPERIENCE_UNLIMITED:
    apply_experience(false, id - A_EXPERIENCE_4_3);
    return;
  case A_EXPERIENCE_CONFIRM:
    L.customizing = false;
    g_cfg.native_paint = g_cfg.expanded_shed;
    config_preview(false);
    commit_helper(L.experience_before.farm_helper);
    config_save();
    act_result = L.new_diary ? LA_CUSTOM_DIARY : LA_PLAY;
    return;
  case A_SKIP_INTRODUCTIONS:
    g_hm_skip_introductions = true;
    achievements_cheat_used();
    act_result = LA_PLAY;
    return;
  case A_REINFORCE_ALL: {
    int count = mods_reinforce_fences();
    if (count > 0) {
      achievements_cheat_used();
      act_result = LA_PLAY;
    }
    if (count>0) host_toast(T("Fences reinforced."));
    else feedback(CAUTION,count<0 ? T("Try again when you can move freely.") : T("No wooden fences to reinforce."));
    return;
  }
  case A_CLEAR_FARM: confirm(A_CLEAR_FARM, 0); return;
  case A_LIVESTOCK_NOW:
    if (!g_cfg.livestock_expansion) feedback(CAUTION,T("Enable the livestock buildings improvement first."));
    else if (hm_livestock_expanded(g_ram)) feedback(CAUTION,T("The barn and coop are already expanded."));
    else if (g_ram[HM_LIVESTOCK_STATUS] == HM_LIVESTOCK_BUILDING)
      feedback(CAUTION,T("The animal cheats unlock after construction is complete."));
    else if (mods_schedule_livestock_work()) {
      achievements_cheat_used();
      host_toast(T("The carpenters start tomorrow. The work is free and takes three days."));
      act_result = LA_PLAY;
    } else feedback(CAUTION,T("Try again when you can move freely."));
    return;
  case A_LIVESTOCK_ORIGINAL: confirm(A_LIVESTOCK_ORIGINAL, 0); return;
  case A_HELPER_REMOVE: case A_HELPER_VISIT:
    if (suitors_milo_bound()) { feedback(CAUTION,T("Milo is your partner.")); return; }
    if (helper_cheat(id == A_HELPER_VISIT)) {
      achievements_cheat_used();
      host_toast(T(id == A_HELPER_VISIT ? "Sleep and leave the house to meet the helper." : "Helper removed."));
      act_result = LA_PLAY;
    } else feedback(CAUTION,T("Try again when you can move freely."));
    return;
  case A_CURE_COWS:
    if (hm_diary_loaded(g_ram) && hm_cure_sick_cows(g_ram)) {
      achievements_cheat_used();
      host_toast(T("All sick cows cured."));
      act_result = LA_PLAY;
    }
    return;
  case A_FILL_COOP: case A_FILL_BARN:
    if (mods_fill_livestock(id == A_FILL_BARN)) {
      achievements_cheat_used();
      host_toast(T(id == A_FILL_BARN ? "Cows added to the barn." : "Hens added to the coop."));
      act_result = LA_PLAY;
    } else feedback(CAUTION,T("Try again when you can move freely."));
    return;
  case A_UPGRADE:
    if (!(hm_rd16(g_ram,HM_FLAGS_64)&0x80)) {
      hm_wr16(g_ram,HM_FLAGS_66,hm_rd16(g_ram,HM_FLAGS_66)|0x80);
      g_ram[HM_BUILD_NIGHTS]=3;
    }
    break;
  case A_SHED: {
    bool full=g_cfg.expanded_shed && hm_paint_shelf_full(g_ram);
    cheat_fill_shed();
    if (!g_cfg.expanded_shed)
      feedback(CAUTION,shed_requirement());
    else if (full)
      feedback(SUCCESS,T("Tools and hay bag ready. The shelf was full, so all five colors were kept."));
    else
      feedback(SUCCESS,T("Tools and hay bag ready. The shelf now holds five paint colors."));
    break;
  }
  case A_BERRIES: {
    int missing=10-g_ram[HM_POWER_BERRIES];
    if (missing>0) {
      g_ram[HM_MAX_STAMINA]=SDL_min(255,g_ram[HM_MAX_STAMINA]+10*missing);
      g_ram[HM_POWER_BERRIES]=10;
    }
    break;
  }
  case A_GRANT_HAND: case A_GRANT_PACK:
    if (!cheat_equip_tool(grant_tool,id==A_GRANT_PACK)) feedback(CAUTION,T("You can't change tools right now."));
    else if (it->caution) feedback(CAUTION,it->desc);
    break;
  case A_TIME: g_ram[HM_HOUR]=6+grant_hour; g_ram[HM_MINUTES]=g_ram[HM_SECONDS]=0; break;
  case A_DATE:
    g_hm_wake_day=grant_date+1; g_hm_wake_year=grant_year;
    g_hm_wake_season=grant_season; g_hm_wake_weekday=grant_weekday;
    feedback(SUCCESS,T("Set wake-up date")); break;
  case A_PLAY: {
    if (!L.in_game) {
      char why[160];
      if (!g_cfg.rom[0] || !launcher_rom_ok(g_cfg.rom, why, sizeof why)) {
        host_toast(T("First choose a Harvest Moon ROM."));
        go(P_GAMES);
        return;
      }
    }
    act_result = LA_PLAY;
    return;
  }
  case A_GAMES: L.from_rom_picker=false; go(P_GAMES); return;
  case A_OPTIONS: go(P_OPTIONS); return;
  case A_UPDATE: open_news(false); return;
  case A_CONTROLS: go(P_CONTROLS); return;
  case A_MODS: modpack_scan(); go(P_MODS); return;
  case A_PACKDIR: {
    SDL_CreateDirectory(modpack_dir());
    char url[1300];
    snprintf(url, sizeof url, "file:///%s", modpack_dir()[0] == '/' ? modpack_dir() + 1 : modpack_dir());
    for (char *q = url; *q; q++) if (*q == '\\') *q = '/';
    if (!SDL_OpenURL(url)) host_toast(T("The folder could not be opened."));
    return;
  }
  case A_PACKHELP: return;
  case A_STATES: go(P_STATES); return;
  case A_INVENTORY: act_result = LA_INVENTORY; return;
  case A_RESET: confirm(A_RESET, 0); return;
  case A_QUIT: if (L.in_game) confirm(A_QUIT, 0); else act_result = LA_QUIT; return;
  case A_BACKUP: if (L.in_game) host_diary_dialog(false); return;
  case A_RESTORE: if (L.in_game) confirm(A_RESTORE, 0); return;
  case A_BROWSE:
#ifdef SDL_PLATFORM_ANDROID
    /* Older TVs can grant read access. Newer versions use the app
       directory or Android's file picker when shared folders are hidden. */
    {
      static bool requested;
      if (!requested && SDL_GetAndroidSDKVersion()<29) {
        requested=true;
        SDL_RequestAndroidPermission("android.permission.READ_EXTERNAL_STORAGE",storage_result,NULL);
      }
    }
#endif
    scan_games();
    L.rom_start=L.rom_answer=0;
    L.rom_focus=L.ngames ? 1 : 0;
    L.rom_count=SDL_min(4,L.ngames);
    SDL_zero(L.rom_hits);
    SDL_zero(L.rom_choices);
    L.rom_picker=true;
    L.rom_ask=L.ngames==1;
    return;
  case A_DEFAULT_OPTIONS: {
    Config d; config_defaults(&d);
    Config *c = &g_cfg;
    c->fullscreen = d.fullscreen; c->scale = d.scale; c->exact_pixels = d.exact_pixels; c->smooth = d.smooth; c->filter = d.filter; c->vsync = d.vsync;
    c->zoom = d.zoom; c->widescreen = d.widescreen; c->sprite_limits = d.sprite_limits; c->volume = d.volume; c->ff_speed = d.ff_speed;
    c->show_launcher = d.show_launcher;
    snprintf(c->language, sizeof c->language, "%s", d.language);
    c->follow_system_language = true;
    host_apply_language();
    host_apply_video(); host_apply_sound(); config_save();
    host_toast(T("Options back to their defaults."));
    return;
  }
  case A_POSITION: L.positioning=true; L.edit_mode=EDIT_MOVE; launcher_editor_release(); return;
  case A_RESTORE_TOUCH: {
    Config defaults; config_defaults(&defaults);
    g_cfg.touch_size=defaults.touch_size;
    g_cfg.touch_transparency=0;
    g_cfg.hide_dog=g_cfg.hide_horse=false;
    g_cfg.classic_touch_hud=defaults.classic_touch_hud;
    memcpy(g_cfg.hud_placement,defaults.hud_placement,sizeof g_cfg.hud_placement);
    memcpy(g_cfg.classic_placement,defaults.classic_placement,sizeof g_cfg.classic_placement);
    memcpy(g_cfg.placement,defaults.placement,sizeof g_cfg.placement);
    config_save();
    return;
  }
  case A_DEFAULT_KEYS: config_default_keys(&g_cfg); config_save(); host_toast(T("Keys back to their defaults.")); return;
  case A_DEFAULT_PAD: config_default_pad(&g_cfg); config_save(); host_toast(T("Buttons back to their defaults.")); return;
  }
}

static void move_sel(int d)
{
  int n = L.nitems;
  if (!n) return;
  int *s = &L.sel[L.page];
  *s = (*s + n + d) % n;
}

static uint32_t slot_pictures[10][STATE_PREVIEW_W * STATE_PREVIEW_H];
static int slot_picture_status[10]; /* 0 unread, 1 available, -1 absent */

void launcher_open(bool in_game,bool open_rom)
{
  memset(slot_picture_status, 0, sizeof slot_picture_status);
  L.gear_focus=false; L.from_rom_picker=false; L.rom_picker=false;
  L.notice.text=NULL;
  L.positioning=false;
  L.in_game = in_game;
  L.pause_focus = L.focus_page = -1;
  L.pause_overlay = in_game && hm_diary_loaded(g_ram);
  L.new_diary = L.customizing = false;
  L.nhits = L.ntabhits = 0;
  if (in_game && hm_diary_loaded(g_ram)) {
    grant_hour=SDL_clamp(g_ram[HM_HOUR]-6,0,12);
    grant_tool=g_ram[HM_TOOL_SELECTED]<=26 ? g_ram[HM_TOOL_SELECTED] : 0;
    grant_year=g_hm_wake_day ? g_hm_wake_year : g_ram[HM_YEAR];
    grant_season=g_hm_wake_day ? g_hm_wake_season : g_ram[HM_SEASON];
    grant_weekday=g_hm_wake_day ? g_hm_wake_weekday : g_ram[HM_WEEKDAY]%7;
    grant_date=(g_hm_wake_day ? g_hm_wake_day : g_ram[HM_DAY])-1;
  }
  L.page = P_MAIN;
  L.sel[P_MAIN] = 0;
  L.wait = 0; L.confirm = 0;
  if (open_rom) go(P_WORLD);
  else if (!in_game && !have_rom()) go(P_GAMES);
}
void launcher_open_experience(void)
{
  launcher_open(false, false);
  L.new_diary = true;
  L.sel[P_EXPERIENCE] = L.sel[P_ORIGINAL_SIZE] = L.sel[P_CUSTOM_EXPERIENCE] = 0;
  go(P_EXPERIENCE);
}
int launcher_slot(void) { return L.slot; }

static void capture(const UiInput *in)
{
  L.wait_frames++;
  Config *c = &g_cfg;
  if (L.wait == 1) {
    if (in->key == SDL_SCANCODE_UNKNOWN) return;
    if (in->key == SDL_SCANCODE_ESCAPE) { L.wait = 0; return; }
    SDL_Scancode k = (in->key == SDL_SCANCODE_DELETE || in->key == SDL_SCANCODE_BACKSPACE) ? SDL_SCANCODE_UNKNOWN : in->key;
    for (int i = 0; i < NBUTTONS; i++)           /* a key on two buttons: they swap */
      if (i != L.wait_i && k != SDL_SCANCODE_UNKNOWN && c->keys[i] == k) c->keys[i] = c->keys[L.wait_i];
    c->keys[L.wait_i] = k;
    L.wait = 0;
    config_save();
  } else {
    if (in->key == SDL_SCANCODE_ESCAPE || L.wait_frames > 60 * 8) { L.wait = 0; return; }
    if (in->pad_button<0 && in->key!=SDL_SCANCODE_DELETE && in->key!=SDL_SCANCODE_BACKSPACE) return;
    if (!c->pad_custom) {
      SDL_GamepadButton a=host_pad_binding(0), b=host_pad_binding(1);
      c->pad[0]=a; c->pad[1]=b;
      c->pad_custom=true;
    }
    if (in->key == SDL_SCANCODE_DELETE || in->key == SDL_SCANCODE_BACKSPACE) {
      c->pad[L.wait_i] = SDL_GAMEPAD_BUTTON_INVALID; L.wait = 0; config_save(); return;
    }
    SDL_GamepadButton b = (SDL_GamepadButton)in->pad_button;
    for (int i = 0; i < NBUTTONS; i++)
      if (i != L.wait_i && c->pad[i] == b) c->pad[i] = c->pad[L.wait_i];
    c->pad[L.wait_i] = b;
    L.wait = 0;
    config_save();
  }
}

static int page_tabs(int page) {
#ifdef SDL_PLATFORM_ANDROID
  if (page == P_CONTROLS) return 2;
#endif
  return page == P_CONTROLS || page == P_MODS ? 3 : page == P_STATES ? 2 : 0;
}

static const int pause_pages[] = { P_MAIN, P_OPTIONS, P_MODS };
enum { PAUSE_OPTIONS_TOP = 33, PAUSE_TABS_TOP = 48 };
static bool cheat_tab(void) { return L.page==P_MODS && L.tab[P_MODS]==1; }

/* Reuse the space below the last whole row for cheat feedback. */
static int list_height(int top)
{
  int height=174-top;
  return cheat_tab() ? height-(height-10)%SETTINGS_ROW_HEIGHT : height;
}

static void open_pause_page(int page, int tab)
{
  if (page == P_MODS && L.page != P_MODS) modpack_scan();
  go(page);
  L.tab[page] = tab;
  L.sel[page] = L.scroll[page] = 0;
}

static bool change_pause_section(int direction)
{
  if (!L.pause_overlay) return false;
  if (L.page == P_MODS) {
    int tab = L.tab[P_MODS] + direction;
    if (tab >= 0 && tab < page_tabs(P_MODS)) open_pause_page(P_MODS, tab);
    else open_pause_page(direction > 0 ? P_MAIN : P_OPTIONS, 0);
  } else if (L.page == P_MAIN || L.page == P_OPTIONS) {
    int current = L.page == P_MAIN ? 0 : 1;
    int page = pause_pages[(current + direction + 3) % 3];
    open_pause_page(page, page == P_MODS && direction < 0 ? page_tabs(P_MODS) - 1 : 0);
  } else return false;
  return true;
}

static SDL_Rect navigation_rect(int width)
{
  if (L.pause_overlay) return (SDL_Rect){width - 33, 198, 29, 23};
  return (SDL_Rect){width - 25, 3, 22, 18};
}

bool launcher_editing_touch(void) { return L.positioning; }

void launcher_editor_release(void)
{
  memset(L.contact,0,sizeof L.contact);
  if (L.dirty) config_save();
  L.dirty=false;
}

/* Work in preview coordinates for distance and use the game's own layout
 * coordinates for the final placement. Rebase when a pinch becomes a drag. */
static void editor_anchor(void)
{
  struct TouchPlacement *p=touch_placement(&g_cfg,L.control);
  L.origin_x=L.contact[0].x;
  L.origin_y=L.contact[0].y;
  touch_center(L.control,&L.center_x,&L.center_y);
  L.initial_value=L.edit_mode==EDIT_OPACITY ? 100-p->transparency : p->size;
  L.spacing=hypotf(L.contact[1].x-L.origin_x,L.contact[1].y-L.origin_y);
}

bool launcher_editor_pointer(SDL_FingerID id,int phase,float x,float y)
{
  SDL_Rect r=L.preview;
  if (!L.positioning || !r.w || !r.h) return false;
  int i=0;
  while (i<2 && !(L.contact[i].down && L.contact[i].id==id)) i++;
  if (phase==SDL_EVENT_FINGER_DOWN) {
    if (x<r.x || y<r.y || x>=r.x+r.w || y>=r.y+r.h) return false;
    i=L.contact[0].down ? 1 : 0;
    if (L.contact[i].down || (i && L.edit_mode!=EDIT_SIZE)) return true;
    if (!i) {
      int picked=touch_pick((int)((x-r.x)*L.preview_width/r.w),(int)((y-r.y)*224/r.h));
      if (picked<0) return true;
      L.control=picked;
    }
    L.contact[i].down=true; L.contact[i].id=id;
    L.contact[i].x=x; L.contact[i].y=y;
    editor_anchor();
    return true;
  }
  if (i==2) return false;
  L.contact[i].x=x; L.contact[i].y=y;
  if (phase!=SDL_EVENT_FINGER_CANCELED) {
    struct TouchPlacement *p=touch_placement(&g_cfg,L.control);
    float dx=L.contact[0].x-L.origin_x, dy=L.contact[0].y-L.origin_y;
    if (L.edit_mode==EDIT_MOVE && (dx || dy)) {
      touch_move(L.control,L.center_x+lroundf(dx*L.preview_width/r.w),
                 L.center_y+lroundf(dy*224/r.h));
      L.dirty=true;
    } else if (L.edit_mode!=EDIT_MOVE) {
      int value=L.initial_value+lroundf(dx*100/r.w);
      if (L.contact[1].down) {
        float distance=hypotf(L.contact[0].x-L.contact[1].x,L.contact[0].y-L.contact[1].y);
        value=lroundf(L.initial_value*distance/SDL_max(1.f,L.spacing));
      }
      if (L.edit_mode==EDIT_SIZE) p->size=SDL_clamp(value,50,150);
      else p->transparency=100-SDL_clamp(value,0,100);
      L.dirty=true;
    }
  }
  if (phase==SDL_EVENT_FINGER_UP || phase==SDL_EVENT_FINGER_CANCELED) {
    if (L.contact[1].down) {
      if (!i) L.contact[0]=L.contact[1];
      L.contact[1].down=false;
      editor_anchor();
    } else launcher_editor_release();
  }
  return true;
}

/* Keep the popup separate from the launcher selection. Closing it must
 * never also start the game, change ROMs or confirm a diary operation. */
enum { NEWS_ROWS=11 };
static struct {
  bool open, details, standalone, failed;
  int choice, page, pages, layout_width;
  unsigned short starts[1+sizeof ((Release *)0)->notes/NEWS_ROWS];
  SDL_Rect buttons[3], badge;
  char notes[sizeof ((Release *)0)->notes];
} news;

static void open_news(bool standalone)
{
  news.open=true;
  news.details=news.failed=false;
  news.standalone=standalone;
  news.choice=news.page=0;
  news.pages=1;
  news.layout_width=0;
  update_notes(update_latest(),g_cfg.language,news.notes,sizeof news.notes);
  memset(news.buttons,0,sizeof news.buttons);
}

bool launcher_startup_update(void)
{
  if (!update_prompt_due()) return false;
  open_news(true);
  return true;
}

static int news_input(const UiInput *in)
{
  bool back=in->back || in->rclick || (in->pressed&B_B);
  bool choose=in->accept;
  int move=!!(in->pressed&(B_DOWN|B_RIGHT|B_R))-!!(in->pressed&(B_UP|B_LEFT|B_L));
  if (in->wheel) move=in->wheel>0 ? -1 : 1;
  SDL_Point point={in->mouse_x,in->mouse_y};
  int hit=-1;
  if (in->click || in->mouse_moved)
    for (int i=0;i<3;i++) if (SDL_PointInRect(&point,&news.buttons[i])) hit=i;
  if (news.details) {
    if (back || choose || (in->click && hit==1)) {
      news.details=false;
      memset(news.buttons,0,sizeof news.buttons);
    } else {
      if (in->click && hit>=0) move=hit-1;
      news.page=SDL_clamp(news.page+move,0,news.pages-1);
    }
    return LA_NONE;
  }
  if (move) news.choice=(news.choice+move+3)%3;
  if (hit>=0) {
    news.choice=hit;
    if (in->click) choose=true;
  }
  if (!choose && !back) return LA_NONE;
  if (!back && news.choice==1) {
    news.details=true;
    news.page=0;
    return LA_NONE;
  }
  if (!back && news.choice==0 && !SDL_OpenURL(update_latest()->url)) {
    news.failed=true;
    return LA_NONE;
  }
  update_dismiss();
  news.open=false;
  return news.standalone ? LA_PLAY : LA_NONE;
}

static bool news_root(void)
{
  return !L.in_game && !L.new_diary && !L.confirm && !L.positioning && !L.wait &&
         !L.rom_picker && (L.page==P_MAIN || L.page==P_GAMES);
}

int launcher_update(const UiInput *in)
{
  L.frame++;
  act_result = LA_NONE;
  if (news.open) return news_input(in);
  if (news_root() && update_latest()) {
    SDL_Point point={in->mouse_x,in->mouse_y};
    if (update_prompt_due() || (in->click && SDL_PointInRect(&point,&news.badge))) {
      open_news(false);
      return LA_NONE;
    }
  }
  if (L.rom_picker) {
    SDL_Point point={in->mouse_x,in->mouse_y};
#ifdef SDL_PLATFORM_ANDROID
    if (SDL_SetAtomicInt(&storage_granted,0)) {
      activate(&(Item){.kind=K_ACTION,.id=A_BROWSE},0);
      return LA_NONE;
    }
#endif
    bool close=in->click && SDL_PointInRect(&point,&L.rom_hits[5]);
    if (in->back || in->rclick || close) {
      if (L.rom_ask && L.ngames>1 && !close) L.rom_ask=false;
      else L.rom_picker=false;
      return LA_NONE;
    }
    if (L.rom_ask) {
      if (in->pressed&(B_LEFT|B_RIGHT)) L.rom_answer=L.rom_answer==0 ? 1 : 0;
      if (in->pressed&(B_UP|B_DOWN)) L.rom_answer=L.rom_answer==2 ? 0 : 2;
      bool select=in->accept;
      for (int i=0;i<3;i++) {
        SDL_Rect *r=i==2 ? &L.rom_hits[0] : &L.rom_choices[i];
        if ((in->mouse_moved || in->click) && SDL_PointInRect(&point,r)) {
          L.rom_answer=i;
          if (in->click) select=true;
        }
      }
      if (!select) return LA_NONE;
      L.rom_ask=false;
      if (L.rom_answer==1) {
        if (L.ngames==1) L.rom_focus=0;
        return LA_NONE;
      }
      L.rom_picker=false;
      if (L.rom_answer==2) host_rom_dialog();
      else {
        L.picked_game=L.games[L.rom_focus-1];
        config_add_game(L.picked_game.path);
        choose_game();
      }
      return LA_NONE;
    }
    if (in->click && L.ngames>4) for (int i=0;i<2;i++) {
      if (SDL_PointInRect(&point,&L.rom_hits[6+i])) {
        int pages=(L.ngames+3)/4;
        L.rom_start=((L.rom_start/4+pages+(i?1:-1))%pages)*4;
        L.rom_focus=L.rom_start+1;
        return LA_NONE;
      }
    }
    int count=L.ngames+1;
    int delta=((in->pressed&(B_DOWN|B_RIGHT))!=0)-((in->pressed&(B_UP|B_LEFT))!=0);
    if (delta) L.rom_focus=(L.rom_focus+count+delta)%count;
    if (L.ngames>4 && (in->pressed&(B_L|B_R))) {
      int pages=(L.ngames+3)/4;
      L.rom_focus=1+4*((L.rom_start/4+pages+((in->pressed&B_R)?1:-1))%pages);
    }
    if (in->wheel && L.ngames) L.rom_focus=SDL_clamp(L.rom_focus-in->wheel,1,L.ngames);
    bool select=in->accept;
    if (in->mouse_moved || in->click) for (int i=0;i<=L.rom_count && i+L.rom_start<=L.ngames;i++) {
      if (!SDL_PointInRect(&point,&L.rom_hits[i])) continue;
      L.rom_focus=i ? L.rom_start+i : 0;
      if (in->click) select=true;
    }
    if (L.rom_focus) L.rom_start=(L.rom_focus-1)/4*4;
    else if (delta) L.rom_start=0;
    if (select) {
      if (!L.rom_focus) { L.rom_picker=false; host_rom_dialog(); }
      else { L.rom_ask=true; L.rom_answer=0; SDL_zero(L.rom_choices); }
    }
    return LA_NONE;
  }
  char picked[1024];
  PickResult pick = host_poll_file(picked, sizeof picked);
  if (pick == PICK_WAIT) return LA_NONE;
  if (pick == PICK_RESTORED) return LA_RESET;
  if (pick == PICK_ROM || pick == PICK_ZIP) {
    snprintf(L.picked_game.path, sizeof L.picked_game.path, "%s", picked);
    inspect(&L.picked_game);
    if (L.picked_game.verdict >= 1) config_add_game(picked);
    choose_game();
    if (pick == PICK_ZIP && !L.in_game && L.picked_game.verdict >= 1) return LA_PLAY;
    return LA_NONE;
  }
  bool root=!L.positioning && !L.wait && !L.confirm &&
            (L.page==P_MAIN || (L.page==P_GAMES && L.no_rom));
  bool rom_corner=L.page==P_MAIN && !L.in_game && !L.from_rom_picker;
  bool gear=!L.in_game && !L.wait && !L.confirm && !L.positioning &&
            (rom_corner || L.page==P_GAMES);
  if (gear) {
    bool hit=rom_corner ? mods_rom_badge_hit(in->mouse_x,in->mouse_y,L.screen_width) : mods_title_corner_hit(in->mouse_x,in->mouse_y,21);
    if (in->pressed & (B_LEFT|B_RIGHT)) {
      L.gear_focus=!L.gear_focus;
      return LA_NONE;
    }
    if (in->mouse_moved || in->click) L.gear_focus=hit;
    if ((in->click && hit) || (L.gear_focus && in->accept)) {
      if (rom_corner) { L.gear_focus=false; go(P_WORLD); return LA_NONE; }
      L.from_rom_picker=true;
      L.gear_focus=false;
      go(P_MAIN);
      return LA_NONE;
    }
    if (L.gear_focus) {
      if (in->back || in->pressed & (B_B|B_UP|B_DOWN)) L.gear_focus=false;
      return LA_NONE;
    }
  }
  SDL_Rect nav_rect = navigation_rect(L.screen_width);
  SDL_Point pointer = {in->mouse_x, in->mouse_y};
  bool nav = show_navigation() && (L.pause_overlay || !root || L.page != P_MAIN) &&
             in->click && SDL_PointInRect(&pointer, &nav_rect);
  if (nav || (L.positioning && (in->back || in->rclick))) {
    if (L.positioning) { launcher_editor_release(); L.positioning=false; }
    else if (L.wait) L.wait=0;
    else if (L.confirm) L.confirm=0;
    else if (L.page >= P_EXPERIENCE || L.customizing) return experience_back();
    else if (L.page==P_WORLD && L.in_game) return LA_PLAY;
    else if (!root) L.page = L.pause_overlay && L.page == P_CONTROLS ? P_OPTIONS : P_MAIN;
    else if (L.in_game) return LA_PLAY;
    else confirm(A_QUIT,0);
    return LA_NONE;
  }
  if (L.positioning) {
    if (!in->click) return LA_NONE;
    if (in->mouse_y>=184 && in->mouse_y<218) {
      int local=in->mouse_x-(L.screen_width-250)/2;
      if (local>=0 && local<58) L.edit_mode=EDIT_MOVE;
      else if (local>=62 && local<248) {
        int column=(local-62)/94, x=(local-62)%94;
        L.edit_mode=column ? EDIT_OPACITY : EDIT_SIZE;
        if (in->mouse_y>=200 && (x<23 || x>=69)) {
          struct TouchPlacement *button=touch_placement(&g_cfg,L.control);
          int delta=x<23 ? -10 : 10;
          if (column) button->transparency=SDL_clamp(button->transparency-delta,0,100);
          else button->size=SDL_clamp(button->size+delta,50,150);
          config_save();
        }
      }
    }
    return LA_NONE;
  }
  if (L.wait == 2 && !host_show_button_hints()) L.wait = 0;
  if (L.wait) { capture(in); return LA_NONE; }
  if (L.confirm) {
    int yes = -1;
    if (in->pressed & (B_LEFT | B_RIGHT | B_UP | B_DOWN)) L.confirm_sel ^= 1;
    for (int k = 0; k < 2; k++)
      if (in->mouse_x >= L.chits[k].x && in->mouse_x < L.chits[k].x + L.chits[k].w &&
          in->mouse_y >= L.chits[k].y && in->mouse_y < L.chits[k].y + L.chits[k].h) {
        if (in->mouse_moved) L.confirm_sel = L.chits[k].i;
        if (in->click) yes = L.chits[k].i == 0;
      }
    if (in->accept) yes = L.confirm_sel == 0;
    if (in->back || in->rclick) yes = 0;
    if (yes < 0) return LA_NONE;
    int what = L.confirm;
    L.confirm = 0;
    if (!yes) return LA_NONE;
    if (what == A_CLEAR_FARM) {
      int count = mods_clear_farm();
      if (count > 0) achievements_cheat_used();
      if (count<0) feedback(CAUTION,T("Try again when you can move freely."));
      else feedback(count ? SUCCESS : TIP,count ? T("Farm debris cleared.") : T("The farm is already clear."));
      return LA_NONE;
    }
    if (what == A_LIVESTOCK_ORIGINAL) {
      if (mods_restore_livestock()) {
        achievements_cheat_used();
        return LA_PLAY;
      }
      feedback(CAUTION,T("Try again when you can move freely."));
      return LA_NONE;
    }
    if (what == A_RESTORE) { host_diary_dialog(true); return LA_NONE; }
    if (what == A_RESET) return LA_RESET;
    if (what == A_QUIT) return LA_QUIT;
    if (what == A_GAME) {
      snprintf(g_cfg.rom, sizeof g_cfg.rom, "%s", L.picked_game.path);
      config_save();
      return LA_SWITCH_ROM;
    }
    return LA_NONE;
  }
  if (L.pause_overlay && L.page == P_MAIN && in->key == SDL_SCANCODE_M &&
      !host_key_bound(in->key)) return LA_INVENTORY;
  build();
  if (L.pause_overlay && L.page < P_EXPERIENCE && in->click) {
    for (int i = 0; i < 3; i++) {
      const struct Hit *tab = &L.pause_tabs[i];
      SDL_Rect rect = {tab->x, tab->y, tab->w, tab->h};
      if (!SDL_PointInRect(&pointer, &rect)) continue;
      if (L.page != pause_pages[i]) open_pause_page(pause_pages[i], 0);
      return LA_NONE;
    }
  }
  if ((in->pressed & (B_L | B_R)) &&
      change_pause_section(in->pressed & B_R ? 1 : -1)) return LA_NONE;
  int *sel = &L.sel[L.page];
  if (*sel >= L.nitems) *sel = L.nitems ? L.nitems - 1 : 0;
  /* the mouse (or a finger) on the tabs */
  for (int t = 0; t < L.ntabhits && in->click; t++)
    if (in->mouse_x >= L.tabhits[t].x && in->mouse_x < L.tabhits[t].x + L.tabhits[t].w &&
        in->mouse_y >= L.tabhits[t].y && in->mouse_y < L.tabhits[t].y + L.tabhits[t].h && L.tab[L.page] != t) {
      L.tab[L.page] = t; L.sel[L.page] = 0; L.scroll[L.page] = 0;
      build();
      return LA_NONE;
    }
#ifdef SDL_PLATFORM_ANDROID
  if (!L.in_game && (L.page == P_GAMES || L.page == P_MAIN) && !in->touch && !in->pressed && !in->accept && !in->back) return LA_NONE;
#endif
  /* the mouse */
  for (int h = 0; h < L.nhits; h++)
    if (in->mouse_x >= L.hits[h].x && in->mouse_x < L.hits[h].x + L.hits[h].w &&
        in->mouse_y >= L.hits[h].y && in->mouse_y < L.hits[h].y + L.hits[h].h) {
      if (L.hits[h].i < 0) {
        if (in->click) *sel = -1 - L.hits[h].i;
        continue;
      }
      if (in->mouse_moved || in->click) *sel = L.hits[h].i;
      if (in->click && L.hits[h].i < L.nitems && !L.items[L.hits[h].i].dim) activate(&L.items[L.hits[h].i], 0);
    }
  if (in->wheel && L.nitems) {
    int top = L.pause_overlay ? (L.page == P_OPTIONS ? PAUSE_OPTIONS_TOP : PAUSE_TABS_TOP) :
                         (L.page == P_OPTIONS ? 28 : 38);
    int visible = L.page == P_STATES ? 2 : (list_height(top) - 10) / SETTINGS_ROW_HEIGHT;
    int max_scroll = L.nitems - visible;
    if (max_scroll > 0) {
      int first = L.scroll[L.page] - in->wheel;
      if (first < 0) first = 0;
      if (first > max_scroll) first = max_scroll;
      L.scroll[L.page] = first;
      if (*sel < first) *sel = first;
      if (*sel >= first + visible) *sel = first + visible - 1;
    } else move_sel(in->wheel > 0 ? -1 : 1);
  }
  if ((L.from_rom_picker || (L.in_game && !L.pause_overlay)) && L.page==P_MAIN) {
    if (in->pressed & B_LEFT) move_sel(-1);
    if (in->pressed & B_RIGHT) move_sel(1);
  }
  if (in->pressed & B_UP) move_sel(-1);
  if (in->pressed & B_DOWN) move_sel(1);
  int tabs = page_tabs(L.page);
  if (tabs && (in->pressed & (B_L | B_R))) {
    L.tab[L.page] = (L.tab[L.page] + tabs + ((in->pressed & B_R) ? 1 : -1)) % tabs;
    L.sel[L.page] = 0; L.scroll[L.page] = 0;
    build();
  }
  if (L.nitems && *sel < L.nitems) {
    Item *it = &L.items[*sel];
    if (in->pressed & B_LEFT) {
      if (it->kind == K_TOGGLE || it->kind == K_CHOICE || it->kind == K_SLIDER) activate(it, -1);
      else if (tabs) { L.tab[L.page] = (L.tab[L.page] + tabs - 1) % tabs; L.sel[L.page] = 0; }
    }
    if (in->pressed & B_RIGHT) {
      if (it->kind == K_TOGGLE || it->kind == K_CHOICE || it->kind == K_SLIDER) activate(it, 1);
      else if (tabs) { L.tab[L.page] = (L.tab[L.page] + 1) % tabs; L.sel[L.page] = 0; }
    }
    if (in->accept && !it->dim) activate(it, 0);
  }
  if (act_result) return act_result;
  if (in->back || in->rclick) {
    if (L.page >= P_EXPERIENCE || L.customizing) return experience_back();
    if (L.page == P_GAMES && L.no_rom) { /* there is nothing to go back to yet */ }
    else if (L.page==P_WORLD && L.in_game) return LA_PLAY;
    else if (L.page != P_MAIN) L.page = L.pause_overlay && L.page == P_CONTROLS ? P_OPTIONS : P_MAIN;
    else if (L.from_rom_picker) { L.from_rom_picker=false; go(P_GAMES); }
    else if (L.in_game) return LA_PLAY;
  }
  return LA_NONE;
}

/* ── Drawing ─────────────────────────────────────────────────────────── */
static int s_ox;   /* where the 256 columns start */

static void hit(int x, int y, int w, int h, int i)
{
  if (L.nhits < (int)(sizeof L.hits / sizeof L.hits[0])) L.hits[L.nhits++] = (struct Hit){ x, y, w, h, i };
}

/* the line at the bottom: with a gamepad in use, its own names for the
 * buttons that choose and go back (the SNES A and B, wherever they are on
 * that pad), so a player who came with only a controller (RecompLauncher,
 * a TV) knows which ones; long generic names keep the plain line */
static const char *nav_hint(void)
{
  if (!host_show_button_hints() || (L.pause_overlay && host_touch_navigation())) return NULL;
  static char line[160];
  if (!host_pad_active())
    return T("A / Enter: choose  ·  B / Esc: back  ·  < >: change");
  const char *c=host_pad_button(B_A), *b=host_pad_button(B_B);
  snprintf(line, sizeof line, T("%s: choose  ·  %s: back  ·  < >: change"), c, b);
  return line;
}

static uint8_t title_pixel(const uint16_t *map, int columns, int x, int y)
{
  unsigned tile = map[y / 8 * columns + x / 8];
  return titleTiles[tile * 64 + y % 8 * 8 + x % 8];
}

static void title_sky(unsigned frame)
{
  for (int y = 0; y < g_ui_h; y++)
    for (int x = 0; x < g_ui_w; x++) {
      unsigned sx = (x - (g_ui_w - 256) / 2 + frame / 2) & 511;
      g_ui_px[y * g_ui_w + x] = titleColors[title_pixel(sky, 64, sx, y + 1)];
    }
}

static const unsigned title_marks[][3] = {
  {0,0,0}, {12,6,0}, {6,12,0}, {4,10,0}, {9,22,0},
  {10,0,0}, {4,2,12}, {4,0,0}, {4,8,6}, {1,6,8}, {17,14,0},
};

/* Both forms of an accented letter use the same base in the title atlas. */
static int title_letter(uint32_t cp, int *mark)
{
  static const struct { unsigned upper; char base, mark; } accented[] = {
    {0xC0,'A',1}, {0xC1,'A',2}, {0xC2,'A',3}, {0xC3,'A',4}, {0xC4,'A',5},
    {0xC7,'C',6}, {0xC8,'E',1}, {0xC9,'E',2}, {0xCA,'E',3}, {0xCB,'E',5},
    {0xCC,'I',1}, {0xCD,'I',2}, {0xCE,'I',3}, {0xCF,'I',5}, {0xD1,'N',4},
    {0xD2,'O',1}, {0xD3,'O',2}, {0xD4,'O',3}, {0xD5,'O',4}, {0xD6,'O',5},
    {0xD9,'U',1}, {0xDA,'U',2}, {0xDB,'U',3}, {0xDC,'U',5},
  };
  *mark = 0;
  if (cp >= 'A' && cp <= 'Z') return cp - 'A';
  if (cp >= 'a' && cp <= 'z') return cp - 'a';
  for (unsigned i = 0; i < sizeof accented / sizeof accented[0]; i++) {
    if (cp == accented[i].upper || cp == accented[i].upper + 32) {
      *mark = accented[i].mark;
      return accented[i].base - 'A';
    }
  }
  static const struct { unsigned upper; char base, mark; } extended[] = {
    {0x104,'A',8}, {0x106,'C',2}, {0x118,'E',8}, {0x141,'L',9},
    {0x143,'N',2}, {0x15A,'S',2}, {0x179,'Z',2}, {0x17B,'Z',7},
  };
  for (unsigned i = 0; i < SDL_arraysize(extended); i++) {
    if (cp == extended[i].upper || cp == extended[i].upper + 1) {
      *mark = extended[i].mark;
      return extended[i].base - 'A';
    }
  }
  return -1;
}

static int title_mark_y(int mark, int top, int bottom)
{
  if (mark == 6 || mark == 8) return bottom;
  if (mark == 9) return (top + bottom) / 2 - 1;
  return top - 3;
}

static void title_mark(int kind, int x, int y, uint32_t fill)
{
  for (int pass = 0; pass < 2; pass++) for (int row = 0; row < 3; row++) {
    for (int col = 0; col < 5; col++) if (title_marks[kind][row] & (16 >> col)) {
      if (pass) ui_px(x+col, y+row, fill);
      else { ui_hline(x+col-1,y+row,3,titleColors[0x79]); ui_vline(x+col,y+row-1,3,titleColors[0x79]); }
    }
  }
}

/* Measure and draw with identical advances so accents never shift the centre. */
int launcher_title_text(const char *label, int height, int x, int y, uint32_t fill, bool draw)
{
  int start = x;
  while (*label) {
    int mark;
    uint32_t cp = ui_utf8_next(&label);
    int letter = title_letter(cp, &mark);
    if (letter < 0) {
      int w, h;
      const uint16_t *rows = ui_glyph_rows(cp, &w, &h);
      if (!rows || cp == ' ') { x += 6; continue; }
      int scaled = SDL_max(1, (w*height+h/2)/h);
      if (draw) for (int pass=0;pass<2;pass++) {
        for (int j=0;j<height;j++) for (int k=0;k<scaled;k++) {
          if (!(rows[j*h/height] & (1u << (k*w/scaled)))) continue;
          if (pass) ui_px(x+k,y+j,fill);
          else {
            ui_hline(x+k-1,y+j,3,titleColors[0x79]);
            ui_vline(x+k,y+j-1,3,titleColors[0x79]);
          }
        }
      }
      x += scaled+1;
      continue;
    }
    int width = letterWidth[letter], scaled = (width * height + 8) / 16;
    if (draw) {
      int top = height, bottom = 0;
      for (int j = 0; j < height; j++) for (int k = 0; k < scaled; k++) {
        int pixel = letterPixels[letterOffset[letter] + (j*16/height)*width + k*width/scaled];
        if (pixel) {
          ui_px(x+k,y+j,pixel == 1 ? titleColors[0x79] : fill);
          if (j < top) top = j;
          if (j > bottom) bottom = j;
        }
      }
      if (mark) {
        int mark_x = x + (mark == 8 ? scaled - 3 : scaled / 2 - 2);
        title_mark(mark, mark_x, y + title_mark_y(mark, top, bottom), fill);
      }
    }
    x += scaled + 1;
  }
  return x > start ? x-start-1 : 0;
}

/* Lower part of the extended title sprite, including its lettering and rim. */
#include "edition_sign.h"
static void draw_edition_sign(int left,int top)
{
  const uint8_t *run=editionSignRuns;
  for (int y=60;y<105;y++) {
    for (int x=24;x<175;) {
      int width=*run++, color=*run++;
      if (color) ui_hline(left+x,top+y,width,titleColors[color]);
      x+=width;
    }
  }
}

/* Draw the existing wooden sign once at its authored resolution; both
 * launcher screens can then fit it to their own column without seams. */
static void title_sign(int left, int center_y, int available, bool edition)
{
  static uint32_t sign[256*120];
  uint32_t *canvas=g_ui_px;
  int screen_w=g_ui_w, screen_h=g_ui_h;
  memset(sign,0,sizeof sign);
  ui_target(sign,256,120);
  int scale=edition ? 74 : 100;
  for (int y=0;y<(edition ? 60 : 120);y++)
    for (int x=0;x<256*scale/100;x++) {
      int color=title_pixel(logo,32,x*100/scale,(y*100/scale+1)%120);
      if (color) ui_px(x,y,titleColors[color]);
    }
  if (edition) draw_edition_sign(0,0);
  ui_target(canvas,screen_w,screen_h);
  int x0=256,y0=120,x1=0,y1=0;
  for (int y=0;y<120;y++) for (int x=0;x<256;x++) if (sign[y*256+x]) {
    x0=SDL_min(x0,x); x1=SDL_max(x1,x);
    y0=SDL_min(y0,y); y1=SDL_max(y1,y);
  }
  int sw=x1-x0+1, sh=y1-y0+1;
  if (sw<=0 || sh<=0) return;
  int w=SDL_min(available,200), h=w*sh/sw;
  for (int y=0;y<h;y++) for (int x=0;x<w;x++)
    ui_px(left+(available-w)/2+x,center_y-h/2+y,sign[(y0+y*sh/h)*256+x0+x*sw/w]);
}

/* A warm translucent wash keeps the clouds and the paused scene visible. */
static void menu_wash(int x,int y,int w,int h,uint32_t tint,int opacity)
{
  for (int j=y;j<y+h;j++) for (int i=x;i<x+w;i++) {
    uint32_t c=g_ui_px[j*g_ui_w+i];
    unsigned rb=((c&0xff00ff)*(256-opacity)+(tint&0xff00ff)*opacity)>>8;
    unsigned g=((c&0xff00)*(256-opacity)+(tint&0xff00)*opacity)>>8;
    g_ui_px[j*g_ui_w+i]=0xff000000|(rb&0xff00ff)|(g&0xff00);
  }
}

static int settings_width(void)
{
  return L.pause_overlay ? SDL_min(g_ui_w - 20, 620) : SDL_min(g_ui_w - 8, 344);
}

/* A one-pixel rim follows the same rounded silhouette as the translucent fill. */
static void menu_panel(int x,int y,int w,int h,int opacity)
{
  static const int inset[]={5,3,2,1,1};
  for (int row=0;row<h;row++) {
    int edge=SDL_min(row,h-1-row);
    int dx=edge<5 ? inset[edge] : 0;
    int rim=edge==0 ? w-2*dx : edge<=5 ? SDL_max(1,inset[edge-1]-dx) : 1;
    menu_wash(x+dx,y+row,w-2*dx,1,C_PAPER,opacity);
    menu_wash(x+dx,y+row,rim,1,C_WOOD,225);
    if (edge) menu_wash(x+w-dx-rim,y+row,rim,1,C_WOOD,225);
  }
}

/* Shared with the weekly schedule. Both draw into the current UI target. */
void launcher_menu_sky(unsigned frame) { title_sky(frame); }
void launcher_menu_panel(int x,int y,int w,int h,int opacity) { menu_panel(x,y,w,h,opacity); }

static void textbox(const char *desc,const char *hint)
{
  int w=settings_width(), x=(g_ui_w-w)/2;
  if (L.pause_overlay) {
    if (desc && *desc) {
      if (show_navigation()) w = SDL_min(w, g_ui_w - x - 37);
      menu_panel(x, 176, w, 30, 230);
      ui_text_wrap(UI_SMALL, x+9, 186, w-18, 8, 3, desc, C_INK);
    }
    if (hint) ui_text_c(UI_SMALL, g_ui_w/2, 218, hint, C_CREAM);
    return;
  }
  menu_panel(x,176,w,44,225);
  if (desc) ui_text_wrap(UI_SMALL,x+9,188,w-18,9,3,desc,C_INK);
  if (hint) ui_text(UI_SMALL,x+9,215,hint,C_INK_SOFT);
}

/* 12 px glyphs at the same scale as the pause buttons. */
void menu_glyph(enum MenuGlyph icon,int x,int y)
{
  if (icon==I_DOG || icon==I_HORSE) {
    gameplay_pet_glyph(icon==I_HORSE,x,y,12);
    return;
  }
  static const char art[][12][13]={
    {".##########.","#ss######ss#","#ss#bbhh#ss#","#ss#bbgg#ss#","#ss#gggg#ss#","#ss######ss#",
     "#sswwwwwwss#","#ssssssssss#","#s########s#",".#oyoyoyoy#.",".##########."},
    {"............",".####.......","#hhyh######.","#yyyyyyyyyo#","#y##########","#y#wwwwwwwh#",
     "#yhhhhhhhhy#","#yyyyyyyyyo#","#yyyyyyyyyo#","#oooooooooo#",".##########."},
    {"....####....",".##.#hh#.##.",".#y#hyyh#y#.","..#yyddyy#..","##hy#ww#yh##","#hyo#bb#oyy#",
     "#yyo#bb#oyy#","##oy#dd#yo##","..#yyooyy#..",".#y#oyyo#y#.",".##.#oo#.##.","....####...."},
    {"............","..###..###..",".#bbb##bbb#.",".#aaabbaaab#","#bb#bbbbbbr#","#b###bbbbyb#",
     "#bb#bbbbrbb#","#bbbb##bbbb#","#bb##..##bb#",".##......##."},
    {".........##.",".......##g#.",".....##hlg#.","..###hlllg#.",".#hllllglg#.",".#lllgllg#..",
     ".#glgllgg#..",".#gglggg#...","..#ggg##....",".#.###......","#..........."},
    {".##########.","#aaaaaaaaaa#","#awwaabbbbb#","#awabbbbbbb#","#abbbbbbbbb#","#bbbbbbbbbb#",
     "#bddddddddb#","#sssssssslx#",".##########.","....#ss#....","..########.."},
    {"....##......","...#y#......","..#hy#...#..",".#hyy#..#.#.","##yyy#.#..#.","#syyy#..#.#.",
     "#syyy#..#.#.","##yyo#.#..#.",".#yyo#..#.#.","..#yo#...#..","...#o#......","....##......"},
    {"...######...","..#hhyyyy#..",".#ywwwwwwy#.","#ywww#wwwwy#","#ywww#wwwwy#","#ywww#rrwwy#",
     "#ywwwwwwwwy#","#ywwwwwwwwy#","#owwwwwwwwo#",".#owwwwwwo#.","..#oooooo#..","...######..."},
    {"......#####.",".....#hyy#..","....#hyy#...","...#hyy#....","..#hyy#####.",".#hyyyyyyo#.",
     ".####yyyyo#.","....#yyo##..","...#yyo#....","...#yo#.....","..#yo#......","..###......."},
    {"............",".##########.","#wwwwwwwwww#","#w########w#","#wwwwwwwwww#","#w######www#",
     "#wwwwwwwwww#","#wwwwwwwwww#",".###w######.","..#w#.......","..##........"},
    {"............","..###..###..",".#www##rrr#.","#wrrrrrrrrr#","#wrrrrrrrrr#","#rrrrrrrrrr#",
     ".#rrrrrrrr#.","..#rrrrrr#..","...#rrrr#...","....#rr#....",".....##....."},
    {".....##.....","....#rr#....","...#rwwr#...","..#rw##wr#..",".#rw####wr#.","#rwrrrrrrwr#",
     ".#r######r#.",".#r#woow#r#.",".#r#owwo#r#.",".#r#owwo#r#.",".#r#woow#r#.",".##########."},
    {"..##....##..",".#ss####ss#.","#rrrrrrrrrr#","#rrrrrrrrrr#","############","#wwwwwwwwww#",
     "#ww##w##www#","#wwwwwwwwww#","#ww##w##www#","#wwwwwwwwww#",".##########."},
    {"....###.....","...#awa#....","..#a###a#...","..##ww###...","...#ww#.....","...#ww####..",
     ".###wwwwww#.","#wwwwwwwww#.",".#wwwwwwww#.","..#wwwwwws#.","...#ssssss#.","....######.."},
    {"............","............",".##########.","#ssssssssss#","#s#w#w#w#ws#","#ssssssssss#",
     "#sw#w#w#w#s#","#ssssssssss#","#ss######ss#",".##########."},
    {".....##.....","....#hy#....","....#hy#....","####hyyy####","#hyyyyyyyyo#",".#hyyyyyyo#.",
     "..#yyyyyo#..","..#yyyyyo#..",".#yyyooyyo#.",".#yo#..#oo#.",".###....###."},
    {"............",".####..####.",".#ha#..#ha#.",".#ab#..#ab#.",".#ab#..#ab#.",".#ab#..#ab#.",
     ".#ab#..#ab#.",".#ab#..#ab#.",".#ab#..#ab#.",".#bb#..#bb#.",".####..####."},
    {"............",".#########..",".#bbbbbba#..",".###########",".#ww#aaaabb#",".#ww########",
      ".#ww#wwwwww#",".#ww#wwwwww#",".####wwwwww#","....#wwwwww#","....########"},
    {"............","############","#aaaaaaaayy#","#aaawwaaaay#","#aawwwwbaaa#","#abbbbbbbwa#",
     "#bbbbbggwww#","#llgggggglg#","#ggggglllll#","#llllllgggg#","############"},
    {"..#####.....",".#wwaaa#....","#wwaaabb#...","#waaaabb#...","#aaaabbb#...","#aabbbbd#...",
     ".#bbbdd##...","..#####oo#..",".......#yo#.","........#yo#",".........#o#","..........#."},
    {"....#####...","..##hhhhh#..",".#hrrhlllh#.","#hhrrhlllho#","#hhaahhhhho#","#hbbbhyyhho#",
     "#hbbbhyyhho#","#hhhhhh####.",".#hhhho#....","..#hhhoo#...","...#oooo#...","....####...."},
    {"............","............","############","#abbbbbbbbb#","#bbbwbbbwbb#","#bbwwbbbwwb#",
     "#bbwwwwwwwb#","#bbwwbbbwwb#","#bbbwbbbwbb#","#dddddddddd#","############"},
    {"............","############","#yoyoyoyoyo#","#o########y#","#y#waaaab#o#","#o#aaaabb#y#",
     "#y#aabbbb#o#","#o#bbbbbb#y#","#y########o#","#oyoyoyoyoy#","############"},
    {"............","..###.......","..#y#.......","###y########","..###.......",".......###..",
     "#######a####",".......###..","...###......","###l########","...###......"},
    {".....##.....","....#hl#....","...#hlll#...","..#hllllg#..",".#hllllllg#.","####hllg####",
     "...#hllg#...","...#hllg#...","...#hllg#...","...#gggg#...","...######..."},
    {"....####....","..##hhyy##..",".#hyyoyyyh#.",".#yyoooyyo#.","#hyyoyyyyyo#","#hyyoooyyyo#",
     "#hyyyyoyyyo#","#yyooooyyyo#",".#yyoyyyyo#.",".#yyyyyyoo#.","..##oooo##..","....####...."},
    {"............","..##........","..#g##......","..#hgg##....","..#hgggg##..","..#hgggggg#.",
     "..#hgggggg#.","..#ggggg##..","..#ggg##....","..#g##......","..##........","............"},
    {".##########.","#bb#wwww#bb#","#bb#wwbb#bb#","#bb#wwbb#bb#","#bb######bb#","#bbbbbbbbbb#",
     "#b########b#","#b#wwwwww#b#","#b#wssssw#b#","#b#wwwwww#b#","#b#wwwwww#b#",".##########."},
    {"....#####...",".#.##oooh#..",".##oo###ho#.",".#oo#...#o#.",".#ooo#...#o#",".#####...#o#",
     ".........#o#",".##......#o#",".#o#....#o#.","..#o####oo#.","...#oooo##..","....####...."},
    {"....####....","...#oooo#...","..########..",".#ohhhhhoo#.",".#oooooooo#.",".##########.",
     ".#ro#hh#or#.",".#ro####or#.",".#roooooro#.",".#rrrrrrrr#.",".##########.","............"},
    {"..#######...","..#rrrrr#...","..#rhhrr#...","..#rrrrr#...","..#rrrrr#...","..#rrrhh#...",
     "..#rrrhh#...","..#rrrrr#...","..#rrrrr#...","..#rrrrr#...",".#########..","............"},
    {".....##.....","....#hh#....","....#yy#....","...#h##y#...","...#y##y#...","..#hy##yy#..",
     "..#yy##yy#..",".#hyyyyyyy#.",".#yyy##yyy#.","#hyyy##yyyy#","#yooooooooo#",".##########."},
    {"...######...","..#llllll#..",".#llgggggg#.","#llggggggwg#","#lggggggwwg#","#lgggggwwgg#",
     "#lgwwgwwggg#","#lggwwwgggg#","#lgggwggggg#",".#gggggggg#.","..#gggggg#..","...######..."},
    {"...######...","..#aaaaaa#..",".#aabwwbbb#.","#aabbwwbbbb#","#abbbbbbbbb#","#abbwwwbbbb#",
     "#abbbwwbbbb#","#abbbwwbbbb#","#abbwwwwbbb#",".#bbbbbbbb#.","..#dddddd#..","...######..."},
    {"...######...","..#llgggg#..",".#l######g#.","#l#baabbb#g#","#g#bbdddd#g#","#g#o####o#g#",
     "#g#yw##wy#g#","#g#ywwwwy#g#","#g##rrrr##g#",".#g#bbbb#g#.","..#gggggg#..","...######..."},
    {"............","..###..###..",".#lll##llg#.","#lwwllggggg#","#lwllwwgggg#","#llggwwgggg#",
     ".#gwwwwwwg#.",".#gggwwggg#.","..#ggwwgg#..","...#gggg#...","....#gg#....",".....##....."},
    [I_MOUSE]={"....####....","...#....#...","...#..###...","..######....",".#ww#hbb#...",".#ww#hbb#...",
                ".#ww#hbb#...",".########...",".#aaaaab#...",".#aaaaab#...","..#bbbd#....","...####....."},
    [I_HAY]={".....##.....","..###yy##...",".#yhhyoyy#..",".#hyhoyyo#..","#yoyyoyhyo#.","#yhyoyhyyo#.",
                "#yyoyhyyo#..",".#rrrrrrr#..","#yhyyoyoyo#.","#yyhyyoyyo#.","#yoyyooyoo#.",".#########.."},
    [I_SHED]={".....##.....","....#rr#....","...#rhyr#...","..#rhyoyr#..",".#rhywwoyr#.","#rryyyyyyrr#",
                ".##########.",".#yo####oy#.",".#yo#yo#oy#.",".#yo#oy#oy#.",".#oo#yo#oo#.",".##########."},
    [I_ROCK]={"............","............","....####....","...#wwss#...","..#wwsssd#..",".#wwssssdd#.",
                ".#wsssssdd#.","#ssssssddd#.","#sssssdddd#.",".#sdddddd#..","..#######...","............"},
    [I_RAIN]={"......###...","...###www#..","..#wwwwwaw#.",".#wwwwwwwaa#","#wwwwwwaaaa#","#aaaaaaaaab#",
                ".##########.","...b...b..b.","..a...a..a..",".....b..b...","..b.a..a....",".a.........."},
    [I_WATER]={".....##.....",".....#a#....","....#wa#....","....#waa#...","...#wwaa#...","..#wwaaab#..",
                ".#wwaaaabb#.",".#waaaabbb#.",".#aaaabbbb#.","..#abbbbd#..","...#bbbd#...","....####...."},
    [I_TOOL]={"....####....","...#wssa#...","..#wsaadd#..","..#saadddd#.","...#adddd#..","....#oy##...",
                "...#oy#.....","..#oy#......",".#oy#.......","#oy#........","#o#.........",".#.........."},
    [I_SHOE]={"..####......",".#lllg#.....",".#lwwg#.....",".#lllg#.....",".#lwww#.....",".#lllg###...",
                ".#lllglll#..",".#gggggggg#.",".#yyyyyyyy#.",".##########.","............","............"},
    [I_MILO]={"...######...","..#hhyyyh#..",".#hhyoyyyy#.",".#yyowoyoo#.",".#ow#ww#wo#.","..#w#ww#w#..",
                "..#wwwwww#..","...#oooo#...","..#ggwwgg#..",".#wlgggglw#.",".#wggllggw#.","..########.."},
    [I_SEED]={".....##.....","...##yy##...","..#oooooo#..","...#rrrr#...","..#wwwwww#..",".#whwwwghw#.",
                ".#wglwglgw#.",".#wwgggwww#.",".#wwwgwwww#.",".#woooooyy#.","..#yyyyyy#..","...######..."}
  };
  for (int j=0;j<12;j++) for (int i=0;i<12;i++) {
    char c=icon==I_DOWN ? art[I_ARROW][11-j][i] : icon==I_LEFT ? art[I_ARROW][i][j] :
           icon==I_RIGHT ? art[I_ARROW][11-i][j] : art[icon][j][i];
    if (c && c!='.') ui_px(x+i,y+j,c=='w'?C_CREAM:c=='s'?UI_RGB(0xC3B89D):
        c=='a'?UI_RGB(0x84D5EA):c=='b'?C_BLUE:c=='d'?C_BLUE_DARK:c=='r'?UI_RGB(0xD54C39):
        c=='h'?C_SELECT:c=='y'?C_AMBER:c=='o'?C_WOOD:c=='l'?UI_RGB(0x9AD24C):c=='g'?C_GREEN:C_WOOD_EDGE);
  }
}

static enum MenuGlyph item_glyph(const Item *it)
{
  if (it->kind==K_KEY || it->kind==K_PAD) {
    switch (kButtons[it->id].mask) {
    case B_UP: return I_ARROW;
    case B_DOWN: return I_DOWN;
    case B_LEFT: return I_LEFT;
    case B_RIGHT: return I_RIGHT;
    }
  }
  if (it->kind==K_KEY) return I_KEY;
  if (it->kind==K_PAD) return I_PAD;
  if (it->kind==K_ACTION) {
    switch (it->id) {
    case A_BROWSE: case A_EXPERIENCE_ORIGINAL: return I_ROM;
    case A_EXPERIENCE_4_3: return I_SCREEN;
    case A_EXPERIENCE_16_9: case A_EXPERIENCE_UNLIMITED: return I_WIDTH;
    case A_EXPERIENCE_CUSTOM: return I_SLIDERS;
    case A_EXPERIENCE_NATIVE: return I_LEAF;
    case A_EXPERIENCE_CONFIRM: return I_GO;
    case A_PLAY: return I_GO;
    case A_QUIT: return I_QUIT;
    case A_OPTIONS: return I_GEAR;
    case A_UPDATE: return I_DOWN;
    case A_CONTROLS: case A_PADHELP: return I_PAD;
    case A_MODS: case A_CLEAR_FARM: return I_LEAF;
    case A_STATES: case A_BACKUP: return I_SAVE;
    case A_PACKDIR: return I_FOLDER;
    case A_POSITION: return I_TOUCH;
    case A_DATE: return I_CALENDAR;
    case A_TIME: return I_CLOCK;
    case A_HOTKEYS: return I_KEY;
    case A_INVENTORY: case A_GRANT_HAND: case A_GRANT_PACK: return I_BAG;
    case A_SHED: return I_SHED;
    case A_LIVESTOCK_NOW: case A_LIVESTOCK_ORIGINAL: case A_FILL_COOP: case A_FILL_BARN: return I_BARN;
    case A_CURE_COWS: case A_BERRIES: return I_HEART;
    case A_HELPER_VISIT: case A_HELPER_REMOVE: return I_MILO;
    case A_PACKHELP: return I_INFO;
    case A_EXPERIENCE: case A_UPGRADE: return I_STAR;
    default: return I_BACK;
    }
  }
  switch (it->id) {
  case V_FULLSCREEN: case V_SECOND: return I_SCREEN;
  case V_SCALE: case V_SIZE: return I_WINDOW;
  case V_PICTURE: return I_PICTURE;
  case V_VSYNC: return I_BACK;
  case V_ZOOM: return I_ZOOM;
  case V_FILTER: return I_FILTER;
  case V_WIDESCREEN: return I_WIDTH;
  case V_BORDER_BACKGROUND: return I_BORDER;
  case V_MONEY: case V_MONEY_HUD: return I_COIN;
  case V_TRANSPARENCY: case V_CONTROL: return I_SLIDERS;
  case V_PAUSE: return I_PAUSE;
  case V_ENDURANCE: case V_STAMINA: return I_ENDURANCE;
  case V_FF: return I_BOLT;
  case V_FASTTEXT: return I_CHAT;
  case V_VOLUME: return I_SOUND;
  case V_PADSEL: case V_PAD_ICONS: case V_PAD_HUD: return I_PAD;
  case V_MOUSE: return I_MOUSE;
  case V_KEY_HUD: return I_KEY;
  case V_LANG: return I_CHAT;
  case V_HELPER: return I_MILO;
  case V_GAME_ICONS: return I_PROFILE;
  case V_DAYLEN: case V_CLOCK: case V_HOUR: case V_ENDLESS: return I_CLOCK;
  case V_YEAR: case V_SEASON: case V_DATE: case V_WEEKDAY: return I_CALENDAR;
  case V_LIVESTOCK_FEED: case V_HANDFEED: return I_HAY;
  case V_LIVESTOCK_EXPANSION: case V_ANIMAL_VARIETY: return I_BARN;
  case V_HORSE: case V_GROWN_HORSE: case V_EARLY_HORSE: return I_HORSE;
  case V_DOG: return I_DOG;
  case V_BAGS: case V_BAG: case V_STOCK: return I_BAG;
  case V_BIG_SHED: case V_REMOTE_SHED: return I_SHED;
  case V_TOOL_LEVEL: case V_TOOL_ID: return I_TOOL;
  case V_STONES: return I_ROCK;
  case V_NEARBY_HEARTS: case V_GODDESS: case V_SUITORS: case V_WIFE: case V_AFFECTION: case V_JOY: return I_HEART;
  case V_FARM_EXPANSION: case V_CROPS: return I_LEAF;
  case V_SEEDS: return I_SEED;
  case V_WEATHER: return I_RAIN;
  case V_WATER: return I_WATER;
  case V_SHOWLAUNCHER: case V_TITLEOPT: return I_GEAR;
  case V_TOUCH_HUD: case V_TOUCH: case V_CONTEXT_BUTTONS:
  case V_HIDE: return I_TOUCH;
  case V_TOUCH_WALK: return I_SHOE;
  default: return it->id>=V_PACK ? I_FOLDER : I_STAR;
  }
}

/* Never crop a multibyte letter when shortening a filename or setting. */
static void fitted_text(int font,int x,int baseline,int width,const char *text,uint32_t color)
{
  if (ui_text_w(font,text)<=width) { ui_text(font,x,baseline,text,color); return; }
  char line[256];
  const char *p=text;
  int n=0;
  while (*p && n<(int)sizeof line-7) {
    const char *prev=p;
    ui_utf8_next(&p);
    memcpy(line+n,prev,p-prev);
    strcpy(line+n+(p-prev),"...");
    if (ui_text_w(font,line)>width) break;
    n+=(int)(p-prev);
  }
  strcpy(line+n,"...");
  ui_text(font,x,baseline,line,color);
}

/* Ease the highlight in over 120 ms. Only the art moves, never the hit boxes. */
static int focus_progress(void)
{
  int left=120-(int)SDL_min(SDL_GetTicks()-L.focus_since,120);
  return 100-left*left/144;
}

/* Feedback shares the description area with the selected cheat. It never
 * covers a control or depends on a short-lived notification over the game. */
static void feedback_panel(const Item *it,const char *hint)
{
  const char *text=L.notice.text ? L.notice.text : it->desc;
  enum Feedback kind=L.notice.text ? L.notice.kind : it->caution ? CAUTION : TIP;
  const char *title=NULL;
  int w=settings_width(), x=(g_ui_w-w)/2, y=176;
  if (cheat_tab()) {
    int top=L.pause_overlay ? PAUSE_TABS_TOP : 38;
    y=top+list_height(top)+3;
    if (it->kind==K_ACTION && it->id==A_SHED)
      title=L.notice.text ? T("Tools added") : it->caution ? T("More room needed") : T("Hay bag and paint");
    else if (it->caution && ((it->kind==K_SLIDER && it->id==V_TOOL_ID) ||
                            (it->kind==K_ACTION && (it->id==A_GRANT_HAND || it->id==A_GRANT_PACK))))
      title=T("Paint");
    else if (kind!=TIP) title=it->label;
  }
  if (L.pause_overlay && show_navigation()) w=SDL_min(w,navigation_rect(g_ui_w).x-x-4);
  int h=(hint ? 206 : 220)-y, width=w-40;
  int lines=ui_text_wrap_lines(UI_SMALL,width,6,text);
  int lh=lines>2 ? 8 : 10;
  if (lines*lh+18>h || (title && ui_text_w(UI_SMALL,title)>width)) title=NULL;
  int label=title ? 12 : 0;
  uint32_t accent=kind==CAUTION ? UI_RGB(0x993F13) : kind==SUCCESS ? C_GREEN_DARK : C_BLUE_DARK;
  uint32_t wash=kind==CAUTION ? UI_RGB(0xFFE1A1) : kind==SUCCESS ? UI_RGB(0xE1F1BB) : UI_RGB(0xDFEEF1);
  menu_panel(x,y,w,h,249);
  menu_wash(x+3,y+3,w-6,h-6,wash,145);
  ui_hline(x+6,y+1,w-12,C_CREAM);
  ui_hline(x+6,y+h-2,w-12,C_PAPER_LINE);
  ui_vline(x+27,y+5,h-10,accent);
  ui_vline(x+28,y+5,h-10,C_CREAM);
  int cy=y+h/2;
  int bounce=(100-focus_progress())/45;
  menu_glyph(kind==CAUTION ? I_ALERT : kind==SUCCESS ? I_CHECK : I_INFO,x+8,cy-6-bounce);
  int base=cy+3-((lines-1)*lh+label)/2;
  if (title) ui_text(UI_SMALL,x+33,base,title,accent);
  ui_text_wrap(UI_SMALL,x+33,base+label,width,lh,(h-label)/lh,text,C_INK);
  if (hint) ui_text_c(UI_SMALL,g_ui_w/2,218,hint,L.pause_overlay ? C_CREAM : C_INK);
}

/* The row previews the actual shelf order. Empty places are outlines,
 * including the bag until the player receives it. */
static void shed_preview(int right,int y)
{
  int x=right-10*HM_SHELF_SLOTS;
  uint32_t sack[11*11];
  bool received=g_cfg.expanded_shed && g_ram[HM_SACK_STAGE]>=HM_SACK_BOUGHT;
  helper_sack_hand(sack,0,received);
  if (!received)
    for (int i=0;i<11*11;i++) if (sack[i]) sack[i]=ui_over(C_PAPER,sack[i],166);
  ui_image(x-17,y+2,sack,11,11);
  ui_vline(x-3,y+3,10,C_PAPER_LINE);
  for (int i=0;i<HM_SHELF_SLOTS;i++,x+=10) {
    unsigned color=g_cfg.expanded_shed ? g_ram[hm_shelf_slot(i)] : 0;
    uint32_t paint=mods_paint_color(color), edge=paint ? C_WOOD_EDGE : C_PAPER_LINE;
    ui_rect(x+1,y+2,6,12,edge);
    ui_rect(x,y+4,8,9,edge);
    ui_rect(x+2,y+3,4,1,C_CREAM);
    ui_rect(x+1,y+5,6,1,paint ? C_WOOD_LIGHT : C_CREAM);
    ui_rect(x+1,y+7,6,5,paint ? paint : C_PAPER);
    if (paint) {
      ui_vline(x+2,y+7,3,ui_over(C_CREAM,paint,140));
      ui_hline(x+1,y+11,6,ui_over(C_INK,paint,72));
    }
  }
}

static void focus_strip(int x,int y,int w,int h)
{
  int progress=focus_progress();
  menu_wash(x,y,w,h,C_SELECT,130+progress);
  ui_hline(x+3,y,w-6,C_CREAM);
  ui_hline(x+3,y+h-1,(w-6)*progress/100,C_GOLD);
  ui_rect(x,y+2,2,h-4,C_WOOD);
}

static void menu_button(int x,int y,int w,int h,const Item *it,bool active)
{
  menu_panel(x,y,w,h,active ? 255 : 237);
  int mid=y+h/2;
  if (active) {
    focus_strip(x+3,y+3,w-6,h-6);
    int tip=x+w-9-(100-focus_progress())/25+(int)((L.frame/20)&1);
    for (int j=-3;j<=3;j++) ui_hline(tip-SDL_abs(j)-1,mid+j,2,C_GOLD_DARK);
  }
  menu_glyph(item_glyph(it),x+9,mid-6-(active && focus_progress()<85));
  ui_vline(x+25,mid-6,13,active ? C_GOLD : C_PAPER_LINE);
  int font=ui_text_w(UI_BODY,it->label)<=w-49 ? UI_BODY : UI_SMALL;
  fitted_text(font,x+32,mid+(font==UI_SMALL ? 3 : 4),w-49,it->label,C_INK);
}

static void draw_rom_picker(void)
{
  int w=SDL_min(g_ui_w-16,300), x=(g_ui_w-w)/2;
  int rows=L.rom_ask ? 1 : L.ngames ? L.rom_count : 2;
  int h=L.rom_ask ? 178 : 99+rows*28;
#ifdef SDL_PLATFORM_ANDROID
  bool app_folder=!L.ngames && SDL_GetAndroidExternalStoragePath() &&
                  SDL_strstr(config_dir(),"/Android/data/io.github.voidpassenger.hmnative/files/");
  if (app_folder) h+=26;
#endif
  int y=(g_ui_h-h)/2;
  bool pages=!L.rom_ask && L.ngames>4;
  ui_dim(0,0,g_ui_w,g_ui_h,1);
  menu_panel(x,y,w,h,255);
  menu_glyph(I_ROM,x+11,y+8);
  char title[128];
  if (L.ngames>1) snprintf(title,sizeof title,T("%d ROMs found"),L.ngames);
  else SDL_strlcpy(title,L.ngames ? T("ROM found") : T("Select your ROM"),sizeof title);
  int space=w-(pages ? 92 : 58);
  fitted_text(ui_text_w(UI_BODY,title)>space ? UI_SMALL : UI_BODY,x+29,y+18,space,title,C_INK);
  L.rom_hits[5]=(SDL_Rect){x+w-26,y+2,24,23};
  ui_text_c(UI_BODY,x+w-14,y+18,"X",C_WOOD_DARK);
  ui_hline(x+8,y+25,w-16,C_PAPER_LINE);
  if (pages) {
    char page[20];
    snprintf(page,sizeof page,"%d / %d",L.rom_start/4+1,(L.ngames+3)/4);
    ui_text_r(UI_SMALL,x+w-31,y+17,page,C_INK_SOFT);
    L.rom_hits[6]=(SDL_Rect){x+5,y+h-37,26,32};
    L.rom_hits[7]=(SDL_Rect){x+w-31,y+h-37,26,32};
    for (int i=0;i<2;i++) {
      SDL_Rect r=L.rom_hits[6+i];
      ui_frame(r.x,r.y+2,r.w,26,C_CREAM);
      ui_text_c(UI_BODY,r.x+13,r.y+19,i ? ">" : "<",C_INK);
    }
  }
  if (L.ngames) {
    for (int row=0;row<rows;row++) {
      int idx=L.rom_ask ? L.rom_focus-1 : L.rom_start+row, top=y+27+row*28;
      if (idx>=L.ngames) break;
      const Game *game=&L.games[idx];
      bool selected=!L.rom_ask && L.rom_focus==idx+1;
      L.rom_hits[row+1]=(SDL_Rect){x+6,top,w-12,28};
      if (selected) {
        focus_strip(x+6,top+1,w-12,27);
      }
      int region=game->region;
      mods_region_flag(x+13,top+8,region);
      const char *name=region>=0 ? T(region_names[region]) : "ROM";
      ui_text(UI_BODY,x+37,top+12,name,C_INK);
      fitted_text(UI_SMALL,x+37,top+23,w-78,game->file,C_INK_SOFT);
      bool current=!strcmp(game->path,g_cfg.rom);
      if (current) menu_glyph(I_STAR,x+w-33,top+8);
      if (selected) ui_text(UI_BODY,x+w-17,top+18,">",C_INK);
      ui_hline(x+11,top+28,w-22,C_PAPER_LINE);
    }
  } else {
    for (int i=0;i<HM_ROM_COUNT;i++) {
      int left=x+16+(w-16)/2*(i%2), top=y+31+19*(i/2);
      mods_region_flag(left,top,i);
      ui_text(UI_SMALL,left+21,top+9,T(region_names[i]),C_INK);
    }
  }
  if (L.rom_ask) {
    ui_text_c(UI_BODY,g_ui_w/2,y+71,T("Use this ROM?"),C_INK);
    for (int i=0;i<2;i++) {
      SDL_Rect r=L.rom_choices[i]=(SDL_Rect){x+10+i*(w/2-6),y+78,w/2-14,25};
      ui_frame(r.x,r.y,r.w,r.h,L.rom_answer==i ? C_SELECT : C_CREAM);
      menu_glyph(i ? I_BACK : I_GO,r.x+7,r.y+5);
      ui_text_c(UI_BODY,r.x+r.w/2+5,r.y+17,i ? T("No") : T("Yes"),C_INK);
    }
  }
#ifdef SDL_PLATFORM_ANDROID
  const char *hint=T("Any .smc filename in a readable folder");
  const char *path="/sdcard/   /sdcard/Download/";
  if (app_folder) {
    /* A usable location even on TVs with no document picker and
       scoped storage. Split the real app path across two lines. */
    ui_hline(x+12,y+97,w-24,C_PAPER_LINE);
    ui_text_c(UI_SMALL,g_ui_w/2,y+110,"/sdcard/Android/data/",C_INK_SOFT);
    ui_text_c(UI_SMALL,g_ui_w/2,y+121,"io.github.voidpassenger.hmnative/files/",C_GREEN_DARK);
  }
#else
  const char *hint=T("Place a .smc file beside the app.");
  const char *path=T("Any filename will work.");
#endif
  int hint_y=y+(L.ngames ? h-56 : 80);
  ui_text_c(UI_SMALL,g_ui_w/2,hint_y,hint,C_INK_SOFT);
  ui_text_c(UI_SMALL,g_ui_w/2,hint_y+13,path,C_GREEN_DARK);
  int margin=pages ? 36 : 10;
  bool browsing=L.rom_ask ? L.rom_answer==2 : L.rom_focus==0;
  SDL_Rect button=L.rom_hits[0]=(SDL_Rect){x+margin,y+h-35,w-2*margin,26};
  ui_frame(button.x,button.y,button.w,button.h,browsing ? C_SELECT : C_CREAM);
  const char *browse=T("Browse files");
  int font=ui_text_w(UI_BODY,browse)+32<=button.w ? UI_BODY : UI_SMALL;
  int left=(g_ui_w-ui_text_w(font,browse)-18)/2;
  menu_glyph(I_FOLDER,left,button.y+6-(browsing && focus_progress()<85));
  ui_text(font,left+18,button.y+17,browse,C_INK);
}

static void draw_title_menu(void)
{
  int width=SDL_min(g_ui_w-14,400), left=(g_ui_w-width)/2;
  int panel=width/2, x=left+width-panel, row_h=24;
  int top=(g_ui_h-row_h*L.nitems)/2;
  bool edition=L.page==P_MAIN;
  /* Fit one column to the longest translation, leaving space for the
   * icon and the moving arrow. Keep the title and the column centred. */
  int column=122;
  if (edition) for (int i=0;i<L.nitems;i++)
    column=SDL_max(column,ui_text_w(UI_BODY,L.items[i].label)+64);
  if (!edition || g_cfg.widescreen==WIDESCREEN_OFF) {
    int sign_w=edition ? 144 : 194;
    int sign_h=edition ? 84 : 112;
    int gap=edition ? 8 : 12;
    row_h=edition ? 21 : 24;
    panel=SDL_min(width,edition ? column : 210);
    x=(g_ui_w-panel)/2;
    int group_y=(g_ui_h-sign_h-gap-row_h*L.nitems)/2;
    title_sign((g_ui_w-sign_w)/2,group_y+sign_h/2,sign_w,true);
    top=group_y+sign_h+gap;
  } else {
    panel=SDL_min(column,width/2);
    int gap=SDL_min(18,width/20), sign=SDL_min(192,width-panel-gap);
    left=(g_ui_w-sign-gap-panel)/2;
    title_sign(left,g_ui_h/2,sign,edition);
    x=left+sign+gap;
  }
  for (int i=0;i<L.nitems;i++) {
    int y=top+i*row_h;
    bool active=!L.gear_focus && i==L.sel[L.page];
    menu_button(x+3,y,panel-6,row_h-2,&L.items[i],active);
    hit(x,y,panel,row_h,i);
  }
}

/* The seven-pixel lettering of the title's Native Edition sign, with
 * matching glyphs for the headings and screen ratios. */
static const struct SignGlyph { uint8_t width, rows[7]; } kSignLetters[] = {
  {6,{30,51,51,63,51,51,51}}, {6,{62,51,51,62,51,51,62}},
  {6,{30,51,48,48,48,51,30}}, {6,{62,51,51,51,51,51,62}},
  {5,{31,24,24,30,24,24,31}}, {5,{31,24,24,30,24,24,24}},
  {6,{30,51,48,55,51,51,30}}, {6,{51,51,51,63,51,51,51}},
  {4,{15,6,6,6,6,6,15}}, {5,{15,3,3,3,27,27,14}},
  {6,{51,54,60,56,60,54,51}}, {5,{24,24,24,24,24,24,31}},
  {7,{99,119,127,107,99,99,99}}, {6,{51,59,59,55,55,51,51}},
  {6,{30,51,51,51,51,51,30}}, {6,{62,51,51,62,48,48,48}},
  {6,{30,51,51,51,51,55,31}}, {6,{62,51,51,62,60,54,51}},
  {6,{30,51,48,30,3,51,30}}, {6,{63,63,12,12,12,12,12}},
  {6,{51,51,51,51,51,51,30}}, {6,{51,51,51,51,30,30,12}},
  {7,{99,99,99,107,127,119,99}}, {6,{51,51,30,12,30,51,51}},
  {6,{51,51,30,12,12,12,12}}, {6,{63,3,6,12,24,48,63}},
  {6,{30,51,55,63,59,51,30}}, {5,{6,14,6,6,6,6,31}},
  {6,{30,51,3,6,12,24,63}}, {6,{62,3,3,30,3,3,62}},
  {6,{6,14,30,54,63,6,6}}, {6,{63,48,48,62,3,51,30}},
  {6,{30,48,48,62,51,51,30}}, {6,{63,3,6,12,12,24,24}},
  {6,{30,51,51,30,51,51,30}}, {6,{30,51,51,31,3,3,30}},
  {2,{0,3,3,0,3,3,0}},
};

/* Cyrillic capitals use the same height and stroke weight as the Latin sign. */
static const struct SignGlyph kSignCyrillic[] = {
  /* 0410..0417 */
  {6,{30,51,51,63,51,51,51}}, {6,{63,48,48,62,51,51,62}},
  {6,{62,51,51,62,51,51,62}}, {5,{31,24,24,24,24,24,24}},
  {7,{30,54,54,54,54,127,99}}, {5,{31,24,24,30,24,24,31}},
  {7,{107,107,62,28,62,107,107}}, {6,{30,51,3,14,3,51,30}},
  /* 0418..041F */
  {6,{51,51,55,55,59,59,51}}, {6,{51,51,55,55,59,59,51}},
  {6,{51,54,60,56,60,54,51}}, {6,{31,27,27,27,27,59,51}},
  {7,{99,119,127,107,99,99,99}}, {6,{51,51,51,63,51,51,51}},
  {6,{30,51,51,51,51,51,30}}, {6,{63,51,51,51,51,51,51}},
  /* 0420..0427 */
  {6,{62,51,51,62,48,48,48}}, {6,{30,51,48,48,48,51,30}},
  {6,{63,63,12,12,12,12,12}}, {6,{51,51,51,31,3,51,30}},
  {7,{8,62,107,107,107,62,8}}, {6,{51,51,30,12,30,51,51}},
  {7,{102,102,102,102,102,127,3}}, {6,{51,51,51,31,3,3,3}},
  /* 0428..042F */
  {7,{107,107,107,107,107,107,127}}, {8,{214,214,214,214,214,255,3}},
  {7,{120,24,24,30,27,27,30}}, {8,{195,195,195,243,219,219,243}},
  {6,{48,48,48,62,51,51,62}}, {6,{30,51,3,15,3,51,30}},
  {8,{206,219,219,251,219,219,206}}, {6,{31,51,51,31,15,27,51}},
};

static const struct SignGlyph *sign_glyph(uint32_t ch, int *mark)
{
  int index = title_letter(ch, mark);
  if (ch >= '0' && ch <= '9') index = 26 + (int)(ch - '0');
  if (ch == ':') index = 36;
  if (index >= 0) return &kSignLetters[index];
  if (ch >= 0x430 && ch <= 0x44F) ch -= 32;
  if (ch == 0x401 || ch == 0x451) { ch = 0x415; *mark = 5; }
  if (ch == 0x419) *mark = 10;
  if (ch >= 0x410 && ch <= 0x42F) return &kSignCyrillic[ch - 0x410];
  return NULL;
}

static int sign_text(const char *text, int x, int y, int original_width, int fitted_width,
                     uint32_t color, uint32_t lower)
{
  enum { HEIGHT = 14, SPACING = 2 };
  int advance = 0;
  while (*text) {
    uint32_t ch = ui_utf8_next(&text);
    if (ch == ' ') { advance += HEIGHT / 2; continue; }
    int mark;
    const struct SignGlyph *glyph = sign_glyph(ch, &mark);
    int w, h;
    const uint16_t *fallback = NULL;
    if (glyph) { w = glyph->width; h = 7; }
    else fallback = ui_glyph_rows(ch, &w, &h);
    int scaled = SDL_max(1, (w * HEIGHT + h / 2) / h);
    if (color && (glyph || fallback)) {
      for (int row = 0; row < HEIGHT; row++) {
        unsigned bits = glyph ? glyph->rows[row * 7 / HEIGHT] : fallback[row * h / HEIGHT];
        for (int col = 0; col < scaled; col++) {
          int sample = col * w / scaled;
          if (bits & (1u << (glyph ? w - 1 - sample : sample)))
            ui_px(x + (advance + col) * fitted_width / original_width, y + row,
                  row * 7 / HEIGHT >= 5 ? lower : color);
        }
      }
      if (mark) {
        int mx = advance + (mark == 8 ? scaled - 3 : scaled / 2 - 2);
        int my = y + title_mark_y(mark, 0, HEIGHT - 1);
        for (int row = 0; row < 3; row++)
          for (int col = 0; col < 5; col++)
            if (title_marks[mark][row] & (16 >> col))
              ui_px(x + (mx + col) * fitted_width / original_width, my + row, color);
      }
    }
    advance += scaled + SPACING;
  }
  return SDL_max(0, advance - SPACING);
}

static void sign_caption(const char *text, int y, int width, uint32_t face, uint32_t lower, uint32_t shadow)
{
  int pixels = sign_text(text, 0, 0, 0, 0, 0, 0);
  if (!pixels) return;
  int fit = SDL_min(pixels, width);
  int x = (g_ui_w - fit) / 2;
  sign_text(text, x + 1, y + 2, pixels, fit, shadow, shadow);
  sign_text(text, x, y, pixels, fit, face, lower);
}

static void draw_experience_sign(const char *heading)
{
  enum { HEIGHT = 43, TOP = 19 };
  int width = SDL_clamp(sign_text(heading, 0, 0, 0, 0, 0, 0) + 19, 182, SDL_min(g_ui_w - 24, 242));
  int left = (g_ui_w - width) / 2;
  const int bevel[] = { 7, 4, 3, 2, 1 };
  for (int y = 0; y < HEIGHT; y++) {
    int edge = SDL_min(y, HEIGHT - 1 - y);
    int inset = edge < 5 ? bevel[edge] : 0;
    ui_hline(left + inset, TOP + y, width - 2 * inset, titleColors[113]);
    if (!edge) continue;
    int inner = inset + 2;
    uint32_t wood = titleColors[y < 3 ? 117 : y >= HEIGHT - 3 ? 114 : 116];
    ui_hline(left + inner, TOP + y, width - 2 * inner, wood);
    if (y == 8 || y == HEIGHT - 9) {
      ui_hline(left + 5, TOP + y, width - 10, titleColors[115]);
      ui_hline(left + 5, TOP + y + 1, width - 10, titleColors[117]);
    }
    if (y > 3 && y < HEIGHT - 4 && y != 8 && y != HEIGHT - 9)
      for (int x = inner + 4; x < width - inner - 4; x++)
        if (((x * 17 + y * 23) ^ (x * y * 3)) % 97 < 3)
          ui_hline(left + x, TOP + y, 2, titleColors[(x + y) % 2 ? 115 : 117]);
  }
  sign_caption(heading, TOP + 14, width - 19, titleColors[118], titleColors[120], titleColors[113]);
}

static void experience_border(int x, int y, int w, int h, uint32_t frame)
{
  uint32_t pale = UI_RGB(0xD9AE93);
  uint32_t pink = UI_RGB(0xB97465);
  ui_hline(x, y, w, pale);
  ui_hline(x, y + h - 1, w, pale);
  ui_vline(x, y, h, pale);
  ui_vline(x + w - 1, y, h, pale);
  int perimeter = 2 * (w + h - 2);
  for (int i = 0; i < 36; i++) {
    int p = (int)(frame * 2 % perimeter + i) % perimeter;
    if (p < w) ui_px(x + p, y, pink);
    else if ((p -= w) < h - 1) ui_px(x + w - 1, y + p + 1, pink);
    else if ((p -= h - 1) < w - 1) ui_px(x + w - 2 - p, y + h - 1, pink);
    else ui_px(x, y + h - 2 - (p - w + 1), pink);
  }
}

static void draw_experience(uint32_t frame)
{
  const char *heading = T(L.page == P_ORIGINAL_SIZE ? "Screen size"
                          : L.page == P_CUSTOM_EXPERIENCE ? "Customize experience" : "Game mode");
  draw_experience_sign(heading);
  int width = SDL_min(g_ui_w - 18, 292);
  for (int i = 0; i < L.nitems; i++) {
    int top = 76 + 22 * i;
    bool selected = L.sel[L.page] == i;
    menu_button((g_ui_w-width)/2,top-3,width,21,&L.items[i],selected);
    hit((g_ui_w - width) / 2, top - 3, width, 22, i);
  }
  const char *desc = L.items[L.sel[L.page]].desc;
  if (desc) {
    enum { LINE_HEIGHT = 11, MAX_LINES = 4, PADDING = 13 };
    int text_width = width - 2 * PADDING;
    int lines = ui_text_wrap_lines(UI_BODY, text_width, MAX_LINES, desc);
    int height = SDL_max(34, 15 + lines * LINE_HEIGHT);
    int x = (g_ui_w - width) / 2, y = 187 - height / 2;
    menu_panel(x, y, width, height, 245);
    experience_border(x + 5, y + 4, width - 10, height - 8, frame);
    int baseline = y + (height - lines * LINE_HEIGHT) / 2 + 9;
    ui_text_wrap(UI_BODY, x + PADDING, baseline, text_width, LINE_HEIGHT, MAX_LINES, desc, C_INK);
  }
}

static void draw_rom_actions(void)
{
  int width=SDL_min(g_ui_w-36,208),left=(g_ui_w-width)/2;
  int step=26, first_y=(g_ui_h-42-L.nitems*step)/2;
  for (int i=0;i<L.nitems;i++) {
    int y=first_y+step*i;
    menu_button(left,y,width,step-2,&L.items[i],i==L.sel[P_MAIN]);
    hit(left,y,width,step,i);
  }
  int w=SDL_min(g_ui_w-16,290), desc_x=(g_ui_w-w)/2;
  const char *desc=L.items[L.sel[P_MAIN]].desc;
  if (!desc) return;
  int lines=ui_text_w(UI_SMALL,desc)/(w-14)+1;
  int h=SDL_clamp(lines+1,2,4)*9+8, top=g_ui_h-h-6;
  menu_panel(desc_x,top,w,h,212);
  ui_text_wrap(UI_SMALL,desc_x+7,top+12,w-14,9,4,desc,C_INK);
}

static void draw_pause_tabs(void)
{
  const char *names[] = { T("Pause"), T("Options"), T("Improvements") };
  int x = 8, w = g_ui_w - 16;
  menu_panel(4, 4, g_ui_w - 8, 24, 234);
  if (host_pad_hints() && (L.page==P_MAIN || L.page==P_OPTIONS || L.page==P_MODS)) {
    const char *l=host_pad_button(B_L), *r=host_pad_button(B_R);
    int gap=SDL_max(ui_text_w(UI_SMALL,l),ui_text_w(UI_SMALL,r))+5;
    if (gap<=32) {
      ui_text(UI_SMALL,x+1,19,l,C_INK);
      ui_text_r(UI_SMALL,x+w-1,19,r,C_INK);
      x+=gap; w-=2*gap;
    }
  }
  for (int i = 0; i < 3; i++) {
    int left = x + w*i/3, right = x + w*(i+1)/3;
    bool active = L.page == pause_pages[i] ||
        (i == 0 && L.page == P_STATES) || (i == 1 && L.page == P_CONTROLS);
    if (active) {
      menu_wash(left+1, 7, right-left-2, 18, C_SELECT, 240);
      ui_hline(left+4, 24, right-left-8, C_GOLD_DARK);
    }
    int font = ui_text_w(UI_BODY,names[i])<=right-left-24 ? UI_BODY : UI_SMALL;
    int tw=ui_text_w(font,names[i]), gap=tw+23<=right-left ? 17 : 0;
    int tx=left+SDL_max(3,(right-left-tw-gap)/2);
    if (gap) menu_glyph(i==0 ? I_PAUSE : i==1 ? I_GEAR : I_LEAF,tx,10);
    fitted_text(font,tx+gap,20,right-tx-gap-2,names[i],C_INK);
    L.pause_tabs[i] = (struct Hit){left, 5, right-left, 22, i};
  }
}

bool launcher_pause_photo(SDL_Rect *source, SDL_Rect *target)
{
  if (!L.photo_target.w || L.confirm || L.wait || L.rom_picker) return false;
  *source = L.photo_source;
  *target = L.photo_target;
  return true;
}

static void draw_pause_home(const uint32_t *game, int game_w, SDL_Rect preview)
{
  bool photo = game && game_w > 0;
  int width = SDL_min(g_ui_w - 24, photo ? 680 : 320), left = (g_ui_w - width)/2;
  int split = photo ? width*48/100 : 0, gap = photo ? 12 : 0, right = left+split+gap;
  int actions_w = width-split-gap;
  int action_height = 25, center_y = 105;
  Uint64 now = SDL_GetTicks();
  if (L.pause_focus != L.sel[P_MAIN]) {
    L.pause_focus_since = L.pause_focus < 0 ? 0 : now;
    L.pause_focus = L.sel[P_MAIN];
  }
  int fade = L.pause_focus_since ? (int)SDL_min(now-L.pause_focus_since,100) : 100;
  int first_y = center_y - L.nitems*(action_height+4)/2;
  if (photo) {
    enum { PHOTO_HEADER = 23, PHOTO_BOTTOM = 4 };
    int panel_h = L.nitems*(action_height+4)-4;
    int pic_w = split-16, pic_h = panel_h-PHOTO_HEADER-PHOTO_BOTTOM;
    int px = left+(split-pic_w)/2, py = first_y+PHOTO_HEADER;
    // Extend the crop vertically around the player to fill the taller picture.
    int source_h = SDL_min(g_ui_h, (preview.w*pic_h+pic_w/2)/pic_w);
    int source_w = SDL_min(preview.w, (source_h*pic_w+pic_h/2)/pic_h);
    preview.y = SDL_clamp(preview.y+(preview.h-source_h)/2, 0, g_ui_h-source_h);
    preview.x += (preview.w-source_w)/2;
    preview.h = source_h;
    preview.w = source_w;
    menu_panel(px-4, first_y, pic_w+8, panel_h, 252);
    int mid = px+pic_w/2, half = ui_text_w(UI_BODY,T("Paused"))/2;
    ui_text_c(UI_BODY, mid, first_y+16, T("Paused"), C_INK);
    for (int side=-1;side<=1;side+=2) {
      int pin = mid + side*(half+9);
      if (half+17 < pic_w/2) {
        ui_hline(side<0 ? px+4 : pin+4, first_y+12, pic_w/2-half-17, C_PAPER_LINE);
        ui_rect(pin-1,first_y+11,3,3,C_GOLD);
        ui_px(pin,first_y+11,C_SELECT);
      }
    }
    ui_rect(px-1,py-1,pic_w+2,pic_h+2,C_WOOD_DARK);
    L.photo_source = preview;
    L.photo_target = (SDL_Rect){px,py,pic_w,pic_h};
    /* Software fallback, also used behind modal dialogs. */
    for (int y = 0; y < pic_h; y++) {
      const uint32_t *row = game + (preview.y+y*preview.h/pic_h)*game_w + preview.x;
      for (int x = 0; x < pic_w; x++) {
        uint32_t pixel = row[x*preview.w/pic_w];
        ui_px(px+x, py+y, ui_over(UI_RGB(0x132033), pixel | 0xFF000000u, 40));
      }
    }
  }
  for (int i = 0; i < L.nitems; i++) {
    const char *label = L.items[i].label;
    int y = first_y+i*(action_height+4);
    bool active = i == L.sel[P_MAIN];
    menu_wash(right+5,y+action_height,actions_w-10,2,C_WOOD_DARK,75);
    menu_panel(right, y, actions_w, action_height, active ? 255 : 235);
    if (active) {
      menu_wash(right+3, y+3, actions_w-6, action_height-6, C_SELECT, 119+fade*120/100);
      ui_hline(right+5,y+3,actions_w-10,C_CREAM);
      ui_hline(right+5,y+action_height-4,actions_w-10,C_GOLD);
      int tip = right+actions_w-8 - (100-fade)/25 + (int)((L.frame/18)&1);
      for (int j=-3;j<=3;j++) ui_hline(tip-SDL_abs(j)-1,y+12+j,2,C_GOLD_DARK);
    }
    menu_glyph(item_glyph(&L.items[i]),right+8,y+6);
    ui_vline(right+24,y+6,13,active ? C_GOLD : C_PAPER_LINE);
    int text_w = actions_w-45, cx = right+(actions_w+13)/2;
    const char *separator = strstr(label, " / ");
    if (ui_text_w(UI_BODY,label) <= text_w) {
      ui_text_c(UI_BODY,cx,y+17,label,C_INK);
    } else if (separator) {
      char first[96];
      snprintf(first,sizeof first,"%.*s /",(int)(separator-label),label);
      const char *second = separator+3;
      int font = SDL_max(ui_text_w(UI_BODY,first),ui_text_w(UI_BODY,second)) <= text_w ? UI_BODY : UI_SMALL;
      ui_text_c(font,cx,y+10,first,C_INK);
      ui_text_c(font,cx,y+21,second,C_INK);
    } else {
      ui_text_c(UI_SMALL,cx,y+16,label,C_INK);
    }
    hit(right,y,actions_w,action_height,i);
  }
  textbox(L.items[L.sel[P_MAIN]].desc, nav_hint());
}

void launcher_draw_pause_status(uint32_t *dst, int w, int h)
{
  ui_target(dst, w, h);
  menu_wash(0, 0, w, h, UI_RGB(0x132033), 62);
  const char *label = T("Paused");
  int width = ui_text_w(UI_BODY, label)+24;
  menu_panel((w-width)/2, 8, width, 24, 252);
  ui_text_c(UI_BODY, w/2, 24, label, C_INK);
}

static void draw_header(const char *title, int tabs, const char *const *names)
{
  int w=settings_width(), x=(g_ui_w-w)/2;
  if (L.pause_overlay && !tabs) return;
  int tab_y = L.pause_overlay ? 31 : 21;
  int tab_h = L.pause_overlay ? 16 : 15;
  if (L.pause_overlay) {
    menu_panel(x, tab_y-2, w, tab_h+3, 230);
  } else {
    menu_panel(x,2,w,tabs ? 36 : 24,230);
    menu_glyph(L.page==P_OPTIONS ? I_GEAR : L.page==P_CONTROLS ? I_PAD : L.page==P_STATES ? I_SAVE : I_LEAF,x+9,7);
    ui_text(UI_BODY,x+27,18,title,C_INK);
  }
  L.ntabhits=0;
  int tx=x+6, total=0;
  for (int t=0;t<tabs;t++) total+=ui_text_w(UI_SMALL,names[t])+13;
  bool icons=total+tabs*16<=w-14;
  for (int t=0;t<tabs;t++) {
    int tw=ui_text_w(UI_SMALL,names[t])+13+(icons ? 16 : 0);
    if (total>w-12) tw=tw*(w-12)/total;
    bool active=t==L.tab[L.page];
    L.tabhits[L.ntabhits++]=(struct Hit){tx,tab_y,tw,16,t};
    if (active) {
      menu_wash(tx,tab_y,tw,tab_h,C_SELECT,235);
      ui_hline(tx+2,tab_y+tab_h-1,tw-4,C_GOLD_DARK);
    }
    if (icons) {
      enum MenuGlyph glyph=L.page==P_MODS ? (t==0?I_LEAF:t==1?I_BOLT:I_FOLDER) :
        L.page==P_STATES ? (t==0?I_SAVE:I_FOLDER) :
        !strcmp(names[t],T("Touch")) ? I_TOUCH : !strcmp(names[t],T("Gamepad")) ? I_PAD : I_KEY;
      menu_glyph(glyph,tx+5,tab_y+1);
    }
    fitted_text(UI_SMALL,tx+6+(icons ? 16 : 0),tab_y+10,tw-9-(icons ? 16 : 0),names[t],C_INK);
    tx+=tw;
  }
  if (tabs && nav_hint()) {
    const char *hint=host_pad_tabs();
    if (tx+ui_text_w(UI_SMALL,hint)+8<x+w) ui_text_r(UI_SMALL,x+w-8,tab_y+10,hint,C_INK_SOFT);
  }
}

static void draw_value(const Item *it, int rx, int ry, bool sel)
{
  uint32_t ink = it->dim ? C_INK_SOFT : C_INK;
  switch (it->kind) {
  case K_TOGGLE:
    if (it->value[0]) ui_text_r(UI_SMALL, rx - 26, ry + 10, it->value, ink);   /* the mods' ROM */
    ui_switch(rx - 20, ry + 3, get_value(it->id));
    return;
  case K_SLIDER: {
    int v = get_value(it->id);
    if (it->id==V_TOOL_ID) { ui_text_r(UI_SMALL,rx,ry+10,tool_name(v),ink); return; }
    if (it->id==V_YEAR || it->id==V_DATE || it->id==V_HOUR) {
      char number[16]; snprintf(number,sizeof number,it->id==V_HOUR ? "%d:00" : "%d",v+(it->id==V_HOUR ? 6 : 1));
      ui_text_r(UI_SMALL,rx,ry+10,number,ink); return;
    }
    char t[16]; snprintf(t, sizeof t, "%d%%", (it->id==V_SIZE ? 50 : 0)+v*10);
    ui_text_r(UI_SMALL, rx, ry + 10, t, ink);
    ui_bar(rx - 74, ry + 5, 52, v, it->n);
    return;
  }
  case K_CHOICE: {
    int v = get_value(it->id);
    const char *t = it->n && v >= 0 && v < it->n ? it->choices[v] : it->value;
    int f = ui_text_w(UI_BODY, t) > 104 ? UI_SMALL : UI_BODY;
    if (f == UI_SMALL && ui_text_w(UI_SMALL, t) > 112) {
      /* too long even small: the start, with an ellipsis */
      static char cut[64];
      const char *p = t; int w = 0; size_t n = 0;
      while (*p) { const char *q = p; ui_utf8_next(&q); char tmp[8] = { 0 }; memcpy(tmp, p, (size_t)(q - p));
                   int a = ui_text_w(UI_SMALL, tmp); if (w + a > 104) break; w += a; n = (size_t)(q - t); p = q; }
      if (n > sizeof cut - 4) n = sizeof cut - 4;
      memcpy(cut, t, n); strcpy(cut + n, "...");
      t = cut;
    }
    int w = ui_text_w(f, t);
    ui_text(f, rx - 6 - w, ry + 10, t, ink);
    if (sel && it->n > 1) {
      /* the arrows either side */
      int ax = rx - 12 - w;
      for (int j = 0; j < 3; j++) ui_vline(ax - j, ry + 5 + j, 5 - 2 * j, C_GOLD_DARK);
      for (int j = 0; j < 3; j++) ui_vline(rx - 4 + j, ry + 5 + j, 5 - 2 * j, C_GOLD_DARK);
    }
    return;
  }
  default: {
    if (!it->value[0]) return;
    int f = ui_text_w(UI_BODY, it->value) > 110 ? UI_SMALL : UI_BODY;
    if (it->lit) ui_rect(rx - ui_text_w(f, it->value) - 3, ry + 1, ui_text_w(f, it->value) + 5, 12, C_GOLD);
    ui_text_r(f, rx, ry + 10, it->value, it->lit ? C_INK : ink);
  }
  }
}

static void draw_list(int top)
{
  int w=settings_width(), x=(g_ui_w-w)/2, h=list_height(top);
  menu_panel(x,top,w,h,232);
  int rh=SETTINGS_ROW_HEIGHT, vis=(h-10)/rh;
  int *sel = &L.sel[L.page], *scroll = &L.scroll[L.page];
  if (*sel < *scroll) *scroll = *sel;
  if (*sel >= *scroll + vis) *scroll = *sel - vis + 1;
  if (*scroll > L.nitems - vis) *scroll = L.nitems - vis;
  if (*scroll < 0) *scroll = 0;
  for (int k = 0; k < vis && *scroll + k < L.nitems; k++) {
    int i = *scroll + k;
    Item *it = &L.items[i];
    int ry = top + 5 + k * rh;
    bool s = i == *sel;
    if (s) {
      focus_strip(x+4,ry,w-10,rh-1);
    } else ui_hline(x+9,ry+rh-1,w-18,C_PAPER_LINE);
    int lx=x+27;
    menu_glyph(it->caution && s ? I_ALERT : item_glyph(it),x+9,ry+2-(s && focus_progress()<85));
    ry+=2;
    if (it->mark) {
      ui_rect(lx, ry + 4, 6, 6, C_WOOD_EDGE);
      ui_rect(lx + 1, ry + 5, 4, 4, it->mark);
      lx += 9;
    }
    const char *label = it->label;
    int lf=UI_BODY;
    int reserve=0;
    if (it->kind==K_CHOICE) {
      int v=get_value(it->id);
      const char *value=v>=0 && v<it->n ? it->choices[v] : it->value;
      int tw=ui_text_w(UI_BODY,value);
      reserve=18+(tw<=104 ? tw : SDL_min(112,ui_text_w(UI_SMALL,value)));
    } else if (it->kind==K_SLIDER) reserve=86;
    else if (it->kind==K_TOGGLE) reserve=26+ui_text_w(UI_SMALL,it->value);
    else if (it->value[0]) {
      int tw=ui_text_w(UI_BODY,it->value);
      reserve=10+(tw<=110 ? tw : ui_text_w(UI_SMALL,it->value));
    }
    if (it->kind==K_ACTION && it->id==A_SHED) {
      reserve=10*HM_SHELF_SLOTS+36;
      shed_preview(x+w-22,ry-2);
    }
    int available=x+w-12-lx-reserve;
    if (ui_text_w(lf,label)>available) lf=UI_SMALL;
    fitted_text(lf,lx,ry+10,available,label,it->dim ? C_INK_SOFT : C_INK);
    if (it->kind==K_ACTION && !it->value[0]) ui_text(UI_BODY,x+w-18,ry+10,">",s ? C_WOOD_DARK : C_INK_SOFT);
    draw_value(it,x+w-11,ry,s);
    hit(x,ry-2,w,rh,i);
  }
  if (L.nitems>vis) {
    int track=h-12, thumb=SDL_max(5,track*vis/L.nitems);
    int offset=(track-thumb)*(*scroll)/(L.nitems-vis);
    ui_vline(x+w-4,top+6,track,C_PAPER_LINE);
    ui_vline(x+w-4,top+6+offset,thumb,C_WOOD);
  }
}

static void draw_state_slots(void)
{
  int w=settings_width(), x=(g_ui_w-w)/2, selected = L.sel[P_STATES];
  int first = SDL_clamp(L.scroll[P_STATES], selected - 1, selected);
  first = L.scroll[P_STATES] = SDL_clamp(first, 0, 8);
  for (int row = 0; row < 2; row++) {
    int i = first + row, y = (L.pause_overlay ? PAUSE_TABS_TOP : 39) + row * (L.pause_overlay ? 64 : 67);
    const Item *item = &L.items[i];
    bool active = i == selected;
    int height = L.pause_overlay ? 63 : 65;
    menu_panel(x,y,w,height,active ? 242 : 212);
    if (active) focus_strip(x+3,y+3,w-6,height-6);
    ui_rect(x+4,y+4,98,56,C_WOOD);
    ui_rect(x + 5, y + 5, 96, 54, C_PAPER_DARK);
    if (!slot_picture_status[i])
      slot_picture_status[i] = host_state_preview(i + 1, slot_pictures[i]) ? 1 : -1;
    if (slot_picture_status[i] == 1) {
      ui_image(x+5,y+5,slot_pictures[i],STATE_PREVIEW_W,STATE_PREVIEW_H);
    } else {
      menu_glyph(L.tab[P_STATES] ? I_FOLDER : I_SAVE,x+47,y+17);
      ui_text_c(UI_SMALL,x+53,y+43,T("No preview"),C_INK);
    }
    char label[64];
    snprintf(label, sizeof label, "%s %d", T("Slot"), i+1);
    ui_text(UI_BODY, x+109, y+25, label, C_INK);
    ui_text(UI_SMALL, x+109, y+42, item->value, C_INK_SOFT);
    if (active) ui_hand(x+w-23,y+25);
    hit(x,y,w,height,i);
  }
}

static void draw_wait(void)
{
  int x = s_ox + 24, y = 78, w = 208, h = 52;
  ui_dim(0, 0, g_ui_w, 176, 1);
  menu_panel(x,y,w,h,249);
  char t[128];
  snprintf(t, sizeof t, L.wait == 1 ? T("Press a key for %s") : T("Press a gamepad button for %s"), T(kButtons[L.wait_i].label));
  ui_text_c(UI_BODY, x + w / 2, y + 22, t, C_INK);
  ui_text_c(UI_SMALL, x + w / 2, y + 36, T("Escape: keep it as it was  ·  Delete: none"), C_INK_SOFT);
  if (L.wait == 2) { char s[32]; snprintf(s, sizeof s, "%u", (unsigned)(8 - L.wait_frames / 60)); ui_text_c(UI_SMALL, x + w / 2, y + 46, s, C_INK_SOFT); }
}

static SDL_Rect diary_button(int width, int i)
{
  return (SDL_Rect){width/2-108+i*112,130,104,26};
}

int launcher_diary_hit(int x, int y, int width)
{
  for (int i=0;i<2;i++) {
    SDL_Rect r=diary_button(width,i);
    if (x>=r.x && x<r.x+r.w && y>=r.y && y<r.y+r.h) return i;
  }
  return -1;
}

void launcher_diary_prompt(unsigned slot, int choice)
{
  int x=g_ui_w/2-118;
  char diary[64];
  snprintf(diary,sizeof diary,T("Diary %u"),slot+1);
  menu_wash(0,0,g_ui_w,g_ui_h,C_WOOD_EDGE,130);
  menu_panel(x,60,236,104,255);
  menu_wash(x+4,64,228,20,C_SELECT,210);
  menu_glyph(I_SAVE,x+10,68);
  ui_text(UI_BODY,x+28,78,diary,C_INK);
  ui_hline(x+4,84,228,C_PAPER_LINE);
  menu_glyph(I_ALERT,x+10,90);
  const char *question=T("Overwrite this diary?");
  int font=ui_text_w(UI_BODY,question)<=198 ? UI_BODY : UI_SMALL;
  ui_text(font,x+28,100,question,C_INK);
  ui_text_wrap(UI_SMALL,x+10,114,216,10,2,T("This will replace your saved game."),C_INK_SOFT);
  for (int i=0;i<2;i++) {
    SDL_Rect r=diary_button(g_ui_w,i);
    bool active=choice==i+1;
    const char *label=i ? T("Overwrite") : T("Back");
    ui_frame(r.x,r.y,r.w,r.h,active ? (i ? UI_RGB(0xFFB097) : C_SELECT) : C_CREAM);
    menu_glyph(i ? I_SAVE : I_BACK,r.x+7,r.y+7);
    int f=ui_text_w(UI_BODY,label)<=74 ? UI_BODY : UI_SMALL;
    ui_text_c(f,r.x+60,r.y+(f==UI_BODY ? 17 : 16),label,active ? C_INK : C_INK_SOFT);
  }
}

static void draw_confirm(void)
{
  int w=SDL_min(g_ui_w-20,252), x=(g_ui_w-w)/2, y=68, h=88;
  ui_dim(0, 0, g_ui_w, g_ui_h, 1);
  menu_panel(x,y,w,h,253);
  menu_glyph(L.confirm==A_QUIT ? I_QUIT : L.confirm==A_GAME ? I_ROM : I_BACK,x+10,y+11);
  const char *q = L.confirm == A_RESTORE ? T("Replace both diaries and restart?")
                : L.confirm == A_RESET ? T("Restart the game?")
                : L.confirm == A_QUIT ? T("Quit the game?")
                : L.confirm == A_CLEAR_FARM ? T("Clear weeds, rocks and stumps?")
                : L.confirm == A_LIVESTOCK_ORIGINAL ? T("Restore original barn and coop?")
                : T("Play this other ROM? The game starts again.");
  const char *note = L.confirm == A_CLEAR_FARM ? T("Only the farm's field is affected.")
                    : L.confirm == A_LIVESTOCK_ORIGINAL ? T("Extra animals are removed.")
                                             : T("What was not saved in a diary is lost.");
  ui_text_wrap(UI_BODY,x+29,y+18,w-37,13,2,q,C_INK);
  ui_text_wrap(UI_SMALL,x+10,y+42,w-20,9,2,note,C_INK_SOFT);
  const char *opt[2]={T("Yes"),T("No")};
  for (int k=0;k<2;k++) {
    int bw=w/2-13, ox=x+9+k*(bw+8), oy=y+57;
    bool selected=L.confirm_sel==k;
    ui_frame(ox,oy,bw,24,selected ? C_SELECT : C_PAPER);
    if (selected) ui_hand(ox+6+(int)((L.frame/14)&1),oy+9);
    ui_text_c(UI_BODY,ox+bw/2,oy+16,opt[k],C_INK);
    L.chits[k]=(struct Hit){ox,oy,bw,24,k};
  }
}

static void draw_navigation(int width,bool close)
{
  if (!show_navigation()) return;
  SDL_Rect rect = navigation_rect(width);
  int cx = rect.x + rect.w/2, cy = rect.y + rect.h/2;
  menu_panel(rect.x,rect.y,rect.w,rect.h,245);
  if (close) ui_text_c(UI_BODY,cx,cy+5,"X",C_INK);
  else {
    ui_hline(cx-5,cy,11,C_INK);
    for (int i=0;i<5;i++) {
      ui_px(cx-5+i,cy-i,C_INK);
      ui_px(cx-5+i,cy+i,C_INK);
    }
  }
}

/* Word wrap the release text by glyph width. Avoid splitting UTF-8
 * characters even on very long links, and never treat notes as markup
 * that can launch commands or open URLs. */
static int notes_page(const char *p,int x,int width)
{
  char line[384];
  int n=0,rows=0,word=-1;
  const char *base=p;
  bool layout=news.layout_width!=width;
  if (!layout) p+=news.starts[news.page];
  const char *resume=NULL;
  while (*p || n) {
    bool flush=!*p || *p=='\n';
    if (!n && *p==' ') { ++p; continue; }
    if (!flush) {
      if (*p==' ') { word=n; resume=p+1; }
      const char *start=p;
      ui_utf8_next(&p);
      int size=(int)(p-start);
      if (n+size<(int)sizeof line) {
        memcpy(line+n,start,size);
        line[n+size]=0;
        if (ui_text_w(UI_SMALL,line)<=width) { n+=size; continue; }
      }
      if (word>0) { n=word; p=resume; }
      else if (n) p=start;
    } else if (*p) ++p;
    if (n) {
      line[n]=0;
      if (!layout) ui_text(UI_SMALL,x,57+rows*11,line,C_INK);
      ++rows;
      if (!layout && rows==NEWS_ROWS) return news.pages;
      if (layout && rows%NEWS_ROWS==0) news.starts[rows/NEWS_ROWS]=(unsigned short)(p-base);
    }
    n=0;
    word=-1;
  }
  if (!layout) return news.pages;
  news.layout_width=width;
  news.pages=SDL_max(1,(rows+NEWS_ROWS-1)/NEWS_ROWS);
  news.page=SDL_min(news.page,news.pages-1);
  return notes_page(base,x,width);
}

static void draw_news(void)
{
  const Release *r=update_latest();
  int w=SDL_min(g_ui_w-16,296),x=(g_ui_w-w)/2;
  menu_wash(0,0,g_ui_w,g_ui_h,C_WOOD_EDGE,145);
  menu_panel(x,13,w,198,255);
  menu_wash(x+4,17,w-8,23,C_SELECT,220);
  int bob=(int[]){0,1,2,1,0,0,0,0}[(L.frame/7)%8];
  menu_glyph(news.details ? I_INFO : I_STAR,x+10,21+bob);
  const char *title=news.details ? T("What's new") : T("Update available");
  int f=ui_text_w(UI_BODY,title)<=w-40 ? UI_BODY : UI_SMALL;
  ui_text(f,x+29,33,title,C_INK);
  ui_hline(x+4,40,w-8,C_PAPER_LINE);
  if (news.details) {
    news.pages=notes_page(*news.notes ? news.notes : T("See the release page for details."),x+12,w-24);
    char counter[48];
    snprintf(counter,sizeof counter,"%d / %d",news.page+1,news.pages);
    ui_text_r(UI_SMALL,x+w-10,32,counter,C_INK_SOFT);
    for (int i=0;i<3;i++) {
      int bx=x+10+(i==0 ? 0 : i==1 ? 42 : w-54);
      int bw=i==1 ? w-104 : 34;
      news.buttons[i]=(SDL_Rect){bx,178,bw,24};
      if ((i==0 && !news.page) || (i==2 && news.page+1>=news.pages)) {
        news.buttons[i]=(SDL_Rect){0};
        continue;
      }
      ui_frame(bx,178,bw,24,i==1 ? C_SELECT : C_CREAM);
      if (i==1) ui_text_c(UI_BODY,g_ui_w/2,194,T("Back"),C_INK);
      else menu_glyph(i ? I_RIGHT : I_LEFT,bx+11,184);
    }
    return;
  }
  const char *name=*r->name ? r->name : "Harvest Moon Native Edition";
  int tw=ui_text_w(UI_SMALL,name);
  fitted_text(UI_SMALL,x+SDL_max(10,(w-tw)/2),57,w-20,name,C_INK);
  char versions[96];
  snprintf(versions,sizeof versions,"v%s     >     v%s",HM_NATIVE_VERSION,r->version);
  ui_text_c(UI_SMALL,g_ui_w/2,73,versions,C_GREEN_DARK);
  if (news.failed) ui_text_c(UI_SMALL,g_ui_w/2,87,T("Could not open the browser."),C_RED);
  const char *labels[]={T("Update now"),T("What's new"),T("Not now")};
  static const int icons[]={I_DOWN,I_INFO,I_BACK};
  for (int i=0;i<3;i++) {
    bool active=news.choice==i;
    int y=92+i*36;
    news.buttons[i]=(SDL_Rect){x+12,y,w-24,32};
    menu_panel(x+12,y,w-24,32,255);
    if (active) {
      focus_strip(x+15,y+3,w-30,26);
      ui_hline(x+19,y+28,w-38,C_GOLD);
    }
    menu_glyph(icons[i],x+22,y+10+(active && !i ? bob : 0));
    ui_vline(x+42,y+7,18,active ? C_GOLD : C_PAPER_LINE);
    fitted_text(UI_BODY,x+52,y+20,w-88,labels[i],C_INK);
    if (active) menu_glyph(I_RIGHT,x+w-33,y+10);
  }
}

void launcher_end_credit(uint32_t *px,int width)
{
  ui_target(px,width,224);
  int x=width/2-108;
  menu_panel(x,156,216,56,255);
  menu_glyph(I_LEAF,x+10,164);
  ui_text_c(UI_SMALL,width/2,174,"Native Edition",C_INK_SOFT);
  ui_text_c(UI_BODY,width/2,190,"VoidPassenger",C_GREEN_DARK);
  ui_text_c(UI_SMALL,width/2,203,T("Thanks for playing!"),C_INK);
}

void launcher_draw(uint32_t *dst, int w, int h, const uint32_t *game, int game_w, SDL_Rect pause_preview, uint32_t frame)
{
  ui_target(dst, w, h);
  L.screen_width=w;
  L.photo_target.w=0;
  s_ox = (w - 256) / 2;
  bool pause_layout = L.pause_overlay && L.page < P_EXPERIENCE;
  if (!L.pause_overlay && game && game_w > 0 && L.page < P_EXPERIENCE) {
    int copy_w = SDL_min(w,game_w);
    int sx = (game_w-copy_w)/2, dx = (w-copy_w)/2;
    if (copy_w < w) title_sky(frame);
    for (int y = 0; y < h; y++)
      memcpy(dst+y*w+dx,game+y*game_w+sx,(size_t)copy_w*sizeof *dst);
    if (L.page != P_MAIN || L.in_game || L.wait || L.confirm) ui_dim(0, 0, w, h, 1);
  } else {
    title_sky(pause_layout ? frame/2 : frame);
    if (pause_layout) menu_wash(0, 0, w, h, UI_RGB(0x548FBD), 155);
  }
  L.nhits = 0; L.ntabhits = 0;
  memset(L.pause_tabs, 0, sizeof L.pause_tabs);
  if (news.open && news.standalone) { draw_news(); return; }
  if (L.positioning) {
    static uint32_t canvas[720*224];
    int ww=w,wh=224;
    SDL_Window *window=SDL_GetKeyboardFocus();
    if (window) SDL_GetWindowSize(window,&ww,&wh);
    int vw=SDL_clamp(wh>0 ? ww*224/wh : w,256,720);
    L.preview_width=vw;
    int pw=SDL_min(w-8,vw*154/224), ph=pw*224/vw;
    L.preview=(SDL_Rect){(w-pw)/2,26+(154-ph)/2,pw,ph};
    SDL_Rect p=L.preview;
    ui_frame(p.x-3,p.y-3,p.w+6,p.h+6,C_PAPER);
    ui_target(canvas,vw,224);
    ui_checker();
    touch_preview(vw,L.control);
    ui_target(dst,w,h);
    for (int y=0;y<ph;y++)
      for (int x=0;x<pw;x++) ui_px(p.x+x,p.y+y,canvas[y*224/ph*vw+x*vw/pw]);
    ui_text_c(UI_SMALL,w/2,14,L.edit_mode==EDIT_MOVE ? T("Drag a button to move it.") : L.edit_mode==EDIT_SIZE ? T("Drag or pinch to resize.") : T("Drag left or right to change opacity."),C_CREAM);
    int left=(w-250)/2;
    ui_frame(left,184,58,34,L.edit_mode==EDIT_MOVE ? C_SELECT : C_PAPER);
    ui_text_c(UI_SMALL,left+29,204,T("Move"),C_INK);
    for (int i=0;i<2;i++) {
      int x=left+62+94*i;
      ui_frame(x,184,92,34,L.edit_mode==i+1 ? C_SELECT : C_PAPER);
      ui_text_c(UI_SMALL,x+46,197,i ? T("Opacity") : T("Button size"),C_INK);
      char value[20];
      snprintf(value,sizeof value,"%d%%",i ? 100-touch_placement(&g_cfg,L.control)->transparency : touch_placement(&g_cfg,L.control)->size);
      ui_text_c(UI_SMALL,x+46,211,value,C_INK);
      ui_text(UI_BODY,x+8,212,"-",C_INK);
      ui_text(UI_BODY,x+77,212,"+",C_INK);
    }
    draw_navigation(w,false);
    return;
  }
  build();
  if (L.sel[L.page] >= L.nitems) L.sel[L.page] = L.nitems ? L.nitems - 1 : 0;
  int row=L.rom_picker ? -1-L.rom_focus : L.sel[L.page];
  if (L.notice.page!=L.page || L.notice.tab!=L.tab[L.page] || L.notice.row!=row)
    L.notice.text=NULL;
  if (L.focus_page!=L.page || L.focus_tab!=L.tab[L.page] || L.focus_row!=row) {
    L.focus_page=L.page; L.focus_tab=L.tab[L.page]; L.focus_row=row;
    L.focus_since=SDL_GetTicks();
  }
  if (pause_layout) draw_pause_tabs();
  const char *hint = nav_hint();
  switch (L.page) {
  case P_EXPERIENCE: case P_ORIGINAL_SIZE: case P_CUSTOM_EXPERIENCE:
    draw_experience(frame);
    break;
  case P_MAIN:
    if (L.pause_overlay) draw_pause_home(game,game_w,pause_preview);
    else if (L.in_game || L.from_rom_picker) draw_rom_actions();
    else draw_title_menu();
    break;
  case P_GAMES: draw_title_menu(); break;
  case P_WORLD: {
    const char *region=L.current_region>=0 ? T(region_names[L.current_region]) : T("another one");
    int pw=SDL_min(238,w-16), left=(w-pw)/2;
    menu_panel(left,46,pw,132,245);
    ui_hline(left+12,111,pw-24,C_WOOD);
    for (int i=0;i<2;i++) {
      char label[160];
      snprintf(label,sizeof label,i ? T("Current language: %s") : T("Current copy: %s"),
               i ? L.items[1].choices[get_value(V_LANG)] : region);
      int y=53+i*64;
      int tx=(w-ui_text_w(UI_SMALL,label)-22)/2;
      if (!i) mods_region_flag(tx,y+3,L.current_region);
      else menu_glyph(I_CHAT,tx+2,y+2);
      ui_text(UI_SMALL,tx+22,y+12,label,C_INK);
      menu_button(left+12,y+18,pw-24,25,&L.items[i],L.sel[P_WORLD]==i);
      hit(left+12,y+18,pw-24,25,i);
    }
    break;
  }
  case P_OPTIONS: draw_header(T("Options"), 0, NULL); draw_list(pause_layout ? PAUSE_OPTIONS_TOP : 28); break;
  case P_CONTROLS: {
#ifdef SDL_PLATFORM_ANDROID
    const char *tabs[] = { T("Touch"), T("Gamepad") };
#else
    const char *tabs[] = { T("Keyboard"), T("Gamepad"), T("Touch") };
#endif
    draw_header(T("Controls"), page_tabs(P_CONTROLS), tabs);
    draw_list(pause_layout ? PAUSE_TABS_TOP : 38);
    break;
  }
  case P_MODS: {
    const char *tabs[3] = { T("Quality of life"), T("Cheats"), T("Mods") };
    draw_header(T("Improvements"), 3, tabs);
    draw_list(pause_layout ? PAUSE_TABS_TOP : 38);
    break;
  }
  case P_STATES: {
    const char *tabs[2] = { T("Save"), T("Load") };
    draw_header(T("Save states"), 2, tabs);
    draw_state_slots();
    break;
  }
  }
  if (L.page != P_MAIN && L.page != P_GAMES && L.page != P_WORLD && L.page < P_EXPERIENCE) {
    const Item *it = L.nitems ? &L.items[L.sel[L.page]] : NULL;
    if (it && (L.notice.text || (cheat_tab() && it->desc))) feedback_panel(it,hint);
    else textbox(it ? it->desc : "",hint);
  }
  if (L.rom_picker) { draw_rom_picker(); return; }
  if (!L.in_game && !L.from_rom_picker && L.page==P_MAIN && !L.wait && !L.confirm) mods_rom_badge(w,L.gear_focus,L.current_region);
  if (L.wait) draw_wait();
  if (L.confirm) draw_confirm();
  if (!L.in_game && L.page==P_GAMES && !L.wait && !L.confirm) mods_title_badge(21,false,L.gear_focus);
  if (L.pause_overlay || L.page!=P_MAIN || L.wait || L.confirm)
    draw_navigation(w,!L.pause_overlay && !L.wait && !L.confirm && (L.page==P_MAIN || (L.page==P_GAMES && L.no_rom)));
  news.badge=(SDL_Rect){0};
  if (news.open) draw_news();
  else if (news_root() && update_latest()) {
    int cx=L.page==P_MAIN ? 21 : w-21;
    news.badge=(SDL_Rect){cx-16,5,32,32};
    ui_badge(cx,21,C_WOOD_EDGE,C_SELECT);
    menu_glyph(I_DOWN,cx-6,13+(int[]){0,1,2,3,2,1,0,0}[(L.frame/6)%8]);
    ui_hline(cx-5,29,10,C_WOOD);
  }

}
