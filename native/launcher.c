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
#include "romfile.h"
#include "mods.h"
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

enum { P_MAIN, P_GAMES, P_OPTIONS, P_CONTROLS, P_MODS, P_STATES, P_WORLD, NPAGES };
enum { K_ACTION, K_TOGGLE, K_CHOICE, K_SLIDER, K_KEY, K_PAD };
enum {
  A_PLAY = 1, A_GAMES, A_OPTIONS, A_CONTROLS, A_MODS, A_STATES, A_RESET, A_QUIT, A_BROWSE,
  A_BACKUP, A_RESTORE, A_DEFAULT_OPTIONS, A_DEFAULT_KEYS, A_DEFAULT_PAD, A_HOTKEYS, A_PADHELP, A_PACKDIR, A_PACKHELP,
  A_POSITION, A_RESTORE_TOUCH,
  A_GRANT_HAND,A_GRANT_PACK,A_SHED,A_BERRIES,A_DATE,A_TIME,A_UPGRADE,A_CLEAR_FARM,
  A_GAME = 100, A_SLOT = 200,
};
enum {
  V_FULLSCREEN = 1, V_SCALE, V_PICTURE, V_VSYNC, V_WIDESCREEN, V_SPRITES, V_VOLUME, V_FF, V_LANG,
  V_SHOWLAUNCHER, V_FASTTEXT, V_DAYLEN, V_PAUSE, V_TITLEOPT, V_ENDLESS, V_MONEY, V_STAMINA,
  V_HANDFEED, V_CLOCK, V_STOCK, V_BAGS, V_WEATHER, V_PADSEL, V_CROPS, V_SEEDS, V_MOUSE, V_CONTEXT_BUTTONS, V_TOUCH_WALK, V_REMOTE_SHED, V_BAG, V_TOUCH, V_SECOND, V_WIFE, V_CLOTHES, V_FILTER, V_ZOOM,
  V_TOUCH_HUD, V_KEY_HUD, V_PAD_HUD, V_CONTROL, V_SIZE, V_TRANSPARENCY, V_HIDE, V_DOG, V_HORSE,
  V_WATER,V_LIVESTOCK_FEED,V_AFFECTION,V_JOY,V_SHIPMENTS,V_WALLS, V_TOOL_ID,V_HOUR,V_YEAR,V_SEASON,V_WEEKDAY,V_DATE,
  V_BORDER_BACKGROUND,
  V_GODDESS, V_SUITORS, V_NEARBY_HEARTS, V_GOLD_TOOLS, V_EARLY_HORSE, V_GROWN_HORSE, V_OPEN_MOUNTAIN_PATH,
  V_PACK = 1000,          /* + the mod's place (modpack.c) */
};

typedef struct {
  int kind, id;
  const char *label, *desc;
  const char *choices[TOUCH_BUTTON_COUNT];
  int n;                  /* choices; a slider's top */
  char value[96];         /* the right-hand text (keys, buttons, games) */
  bool lit, dim;
  uint32_t mark;          /* a coloured dot before the label (games), 0 none */
} Item;

typedef struct {
  char path[1024], file[256], title[24];
  uint32_t size, crc;
  int verdict;            /* 2 / 3 / 4 the known ROMs (USA / Europe / Japan), 1 another Harvest Moon, 0 another game, -1 unreadable,
                             -2 a compressed file (.zip, .7z, .rar, .gz): to extract first */
} Game;

static struct {
  bool positioning,gear_focus;
  bool from_rom_picker;
  int current_region;
  Uint64 rom_notice_until;
  SDL_Rect rom_notice_ok;
  enum { EDIT_MOVE, EDIT_SIZE, EDIT_OPACITY } edit_mode;
  struct { bool down; SDL_FingerID id; float x,y; } contact[2];
  float origin_x,origin_y,spacing;
  int center_x,center_y,initial_value;
  bool dirty;
  int screen_width;
  SDL_Rect preview;
  int control, preview_width;
  bool in_game;
  int page, tab[NPAGES], sel[NPAGES], scroll[NPAGES];
  int wait;               /* 1 a key, 2 a pad button, for button wait_i */
  int wait_i;
  uint32_t wait_frames;
  int confirm, confirm_sel;   /* an A_* asking yes / no */
  int confirm_arg;
  Game picked_game;
  Game games[40];
  int ngames;
  bool no_rom;            /* the ROM page is open because there is none yet: Quit on it, and nothing to go back to */
  int slot;
  uint32_t frame;
  Item items[48];
  int nitems;
  struct Hit { int x, y, w, h, i; } hits[48];
  int nhits;
  struct Hit tabhits[4];  /* the header's tabs (a click or a tap there) */
  int ntabhits;
  struct { int x, y, w, h, v; } chits[2];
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
enum { KNOWN_CRC = 0xF829129Eu,          /* Harvest Moon (USA), 2 MB */
       KNOWN_CRC_EUROPE = 0xD54E1452u,    /* Harvest Moon (Europe), 2 MB: played through src/romver.c */
       KNOWN_CRC_JAPAN = 0xD10C3CFAu };   /* Bokujou Monogatari (Japan), 2 MB: the same, its title in kana */

static void inspect(Game *g)
{
  const char *b = strrchr(g->path, '/'), *b2 = strrchr(g->path, '\\');
  if (b2 > b) b = b2;
  snprintf(g->file, sizeof g->file, "%s", b ? b + 1 : g->path);
  g->verdict = -1; g->title[0] = 0; g->size = 0; g->crc = 0;
  bool zipped;
  uint8_t *rom = romfile_read(g->path, &g->size, &zipped);
  if (!rom) { if (zipped) g->verdict = -2; return; }
  g->crc = crc32(rom, g->size);
  int k = 0;
  for (int i = 0; i < 21; i++) { uint8_t c = rom[0x7FC0 + i]; g->title[k++] = (c >= 32 && c < 127) ? (char)c : ' '; }
  while (k && g->title[k - 1] == ' ') k--;
  g->title[k] = 0;
  if (g->crc == KNOWN_CRC_JAPAN) snprintf(g->title, sizeof g->title, "BOKUJOU MONOGATARI");   /* (its own is in kana) */
  g->verdict = g->crc == KNOWN_CRC ? 2 : g->crc == KNOWN_CRC_EUROPE ? 3 : g->crc == KNOWN_CRC_JAPAN ? 4 : !strncmp(g->title, "HARVEST MOON", 12) ? 1 : 0;
  free(rom);
}
static const char *verdict_text(int v)
{
  return v == 2 ? T("Harvest Moon (USA): checked, ready to play.")
       : v == 3 ? T("Harvest Moon (Europe): checked, ready to play.")
       : v == 4 ? T("Bokujou Monogatari (Japan): checked, ready to play.")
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
static bool have_rom(void) { return g_cfg.rom[0] && launcher_rom_ok(g_cfg.rom, NULL, 0); }
static void add_game(const char *path)
{
  if (L.ngames == (int)(sizeof L.games / sizeof L.games[0])) return;
  for (int i = 0; i < L.ngames; i++) if (!strcmp(L.games[i].path, path)) return;
  Game *g = &L.games[L.ngames];
  snprintf(g->path, sizeof g->path, "%s", path);
  inspect(g);
  if (g->verdict == -1) return;
  for (int i = 0; i < L.ngames; i++)             /* the same file reached two ways */
    if (L.games[i].crc == g->crc && !strcmp(L.games[i].file, g->file)) return;
  L.ngames++;
}
static void scan_dir(const char *dir)
{
  static const char *pats[] = { "*.sfc", "*.smc", "*.zip", "*.7z" };
  for (int p = 0; p < 4; p++) {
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
static void scan_games(void)
{
  L.ngames = 0;
  if (g_cfg.rom[0]) add_game(g_cfg.rom);
  for (int i = 0; i < g_cfg.ngames; i++) add_game(g_cfg.games[i]);
  const char *base = config_dir();
  scan_dir(base);
  char roms[1100]; snprintf(roms, sizeof roms, "%sroms", base);
  scan_dir(roms);
  char *cwd = SDL_GetCurrentDirectory();          /* and where it was started from */
  if (cwd && strcmp(cwd, base)) scan_dir("");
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
  case V_BAGS: return c->bags;
  case V_WEATHER: return c->weather;
  case V_PADSEL: return host_gamepad_current();
  case V_TOUCH: return c->touch;
  case V_WIFE: return c->wife_help;
  case V_CLOTHES: return c->wife_clothes;
  case V_ZOOM: return c->zoom;
  case V_FILTER: return c->filter;
  case V_GODDESS: return c->goddess;
  case V_SUITORS: return c->male_suitors;
  case V_NEARBY_HEARTS: return c->nearby_hearts;
  case V_GOLD_TOOLS: return c->gold_tools;
  case V_EARLY_HORSE: return c->early_horse;
  case V_GROWN_HORSE: return c->grown_horse;
  case V_OPEN_MOUNTAIN_PATH: return c->open_mountain_path;
  case V_SECOND: return c->second_screen;
  }
  if (id >= V_PACK) { const ModPack *m = modpack_get(id - V_PACK); return m && m->on; }
  return 0;
}
static void set_value(int id, int v)
{
  Config *c = &g_cfg;
  switch (id) {
  case V_DOG: c->hide_dog=!v; config_save(); return;
  case V_HORSE: c->hide_horse=!v; config_save(); return;
  case V_TRANSPARENCY: c->touch_transparency=100-v*10; config_save(); return;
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
  case V_DAYLEN: c->day_length = v; break;
  case V_PAUSE: c->pause_menu = v; break;
  case V_TITLEOPT: c->title_options = v; break;
  case V_ENDLESS: c->endless = v; break;
  case V_CROPS: c->walk_crops = v; break;
  case V_SEEDS: c->single_seed = v; break;
  case V_MOUSE: c->mouse = v; break;
  case V_TOUCH_WALK: c->touch_walk=v; break;
  case V_CONTEXT_BUTTONS: c->context_buttons = v; break;
  case V_REMOTE_SHED: c->remote_tool_shed = v; break;
  case V_BAG: c->crop_bag = v; break;
  case V_HANDFEED: c->hand_feed = v; break;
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
  case V_BAGS: c->bags = v; break;
  case V_WEATHER: c->weather = v; break;
  case V_PADSEL: host_gamepad_select(v); return;
  case V_TOUCH: c->touch = v; break;
  case V_WIFE: c->wife_help = v; break;
  case V_CLOTHES: c->wife_clothes = v; break;
  case V_ZOOM: c->zoom = v; break;
  case V_FILTER: c->filter = v; break;
  case V_GODDESS: c->goddess = v; break;
  case V_SUITORS: c->male_suitors = v; break;
  case V_NEARBY_HEARTS: c->nearby_hearts = v; break;
  case V_GOLD_TOOLS: c->gold_tools = v; break;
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
  static const char *const kRom[] = { "USA", "Europe", "Japan" };
  char roms[120] = "";
  int nroms = 0, last = 0;
  for (int v = 0; v < 3; v++) if (m->roms >> v & 1) { nroms++; last = v; }
  for (int v = 0, k = 0; v < 3; v++)
    if (m->roms >> v & 1) {
      snprintf(roms + strlen(roms), sizeof roms - strlen(roms), "%s%s", k == 0 ? "" : v == last ? T(" and ") : ", ", T(kRom[v]));
      k++;
    }
  if (c->routines) ADD(T("Only for the %s ROM."), T(kRom[0]));   /* a code mod: the routines are the USA ROM's */
  else ADD(T(nroms > 1 ? "For the %s ROMs." : m->roms_stated ? "For the %s ROM." : "For the %s ROM (assumed)."), roms);
  if (!r->fits) {
    ADD(" ");
    ADD(T("Not applied: this ROM is %s."), r->version >= 0 && r->version < 3 ? T(kRom[r->version]) : T("another one"));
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
    if (L.in_game) {
      add(K_ACTION, A_PLAY, T("Back to the game"), T("Close this menu and go on playing."));
      add(K_ACTION, A_STATES, T("Save states"), (host_show_button_hints() ? T("Ten slots that keep the game exactly as it is, apart from the diaries. Also F1-F10 to load and Shift+F1-F10 to save.") : T("Save or load a moment of the game.")));
      add(K_ACTION, A_RESET, T("Restart"), T("Start the game again from its first screen (as the console's RESET button). Diaries saved in the game are kept."));
    } else if (L.from_rom_picker) {
      add(K_ACTION, A_GAMES, T("Back"), T("Select your ROM"));
    } else {
      add(K_ACTION, A_PLAY, T("Play"), T("Start Harvest Moon with your ROM."));
    }
    add(K_ACTION, A_OPTIONS, T("Options"), T("Window, full screen, the picture, widescreen, sound, fast forward and language."));
    add(K_ACTION, A_CONTROLS, T("Controls"), T("The keys and the gamepad's buttons. Connect a gamepad (USB or Bluetooth) at any time: it appears here."));
    add(K_ACTION, A_MODS, T("Improvements"), T("Fast text, longer days, a pause menu with a crop bag, walking through crops, your wife's help, an endless game and cheats."));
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
  case P_OPTIONS:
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
           3, T("Black"), T("Parchment"), T("Forest green"));
    choice(V_SPRITES, "Sprites", "Without limit: no flicker when many things share a line. Console: its limit of 32 sprites a line, as on the SNES.",
           2, T("Without limit"), T("As the console"));
    add(K_SLIDER, V_VOLUME, T("Volume"), T("The sound's volume."))->n = 10;
    choice(V_FF, host_show_button_hints() ? "Fast forward (Tab)" : "Fast forward", host_show_button_hints() ? "How fast the game goes while Tab (or the gamepad's right trigger) is held. The music speeds up with it." : "Choose the fast-forward speed.",
           4, "×2", "×3", "×4", "×6");
    language_choice("Language");
    toggle(V_SHOWLAUNCHER, "Show this menu at start", host_show_button_hints() ? "Off: the game starts at once with the chosen ROM (this menu is still on Escape)." : "Open the menu before playing.");
    add(K_ACTION, A_BACKUP, T("Back up diaries"), T("Export the current ROM's diaries to a .srm file."))->dim = !L.in_game;
    add(K_ACTION, A_RESTORE, T("Restore diaries"), T("Import a .srm file and restart the game."))->dim = !L.in_game;
    add(K_ACTION, A_DEFAULT_OPTIONS, T("Default options"), T("Put every option on this page back as it first was."));
    break;
  case P_CONTROLS:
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
      add(K_ACTION, A_HOTKEYS, T("Other keys"), T("Tab: fast forward · M: pause menu · Esc: this menu · F11 / Alt+Enter: full screen · F1-F10: load a state · Shift+F1-F10: save one."));
      toggle(V_MOUSE, "Mouse controls", "Left click next to you uses the tool there, left click farther walks there, right click talks or picks up. The keyboard and the pad still work.");
    } else if (L.tab[P_CONTROLS] == 1) {
      toggle(V_PAD_HUD, "Gameplay icons", "Show the clock, portrait, tools and animals during play.");
      int n = host_gamepad_count();
      Item *it = add(K_CHOICE, V_PADSEL, T("Gamepad"), n ? T("The gamepad that plays. Left / right: another one, when more are connected.")
                                                          : T("No gamepad connected. Plug one in (USB) or pair it (Bluetooth): it appears here at once."));
      it->n = n;
      for (int i = 0; i < n && i < 8; i++) it->choices[i] = host_gamepad_name(i);
      if (!n) snprintf(it->value, sizeof it->value, "%s", T("(none)"));
      if (!host_show_button_hints()) break;
      for (int i = 0; i < NBUTTONS; i++) {
        Item *b = add(K_PAD, i, T(kButtons[i].label), T("A / Enter: press the new button on the gamepad (Escape keeps the old one, Delete leaves it empty)."));
        snprintf(b->value, sizeof b->value, "%s", c->pad[i] == SDL_GAMEPAD_BUTTON_INVALID ? T("(none)") : host_gamepad_label(c->pad[i]));
        b->lit = c->pad[i] != SDL_GAMEPAD_BUTTON_INVALID && host_gamepad_down(c->pad[i]);
        b->dim = !n;
      }
      add(K_ACTION, A_DEFAULT_PAD, T("Default buttons"), T("The SNES layout: A on the right, B below, X above, Y on the left; shoulders L / R."));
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
      if (!c->context_buttons) toggle(V_TOUCH_HUD, "Gameplay icons", "Show the clock, portrait, tools and animals during play.");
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
  case P_MODS:
    if (L.tab[P_MODS] == 0) {
      toggle(V_FASTTEXT, "Fast text", "Dialogue is written 4 times faster, as if you held A all the time.");
      choice(V_DAYLEN, "Longer days", "The game clock runs slower. Normally a day (6:00 to 18:00) lasts 3 real minutes.",
             5, T("Off"), T("1.5x (4.5 minutes)"), T("2x (6 minutes)"), T("3x (9 minutes)"), T("4x (12 minutes)"));
      toggle(V_REMOTE_SHED, "Remote tool shed", "Take out or store tools from the inventory menu anywhere.");
      toggle(V_GOLD_TOOLS, "Maximum tool upgrades", "Upgrade the sickle, hoe, hammer and axe to gold, and replace the watering can with the sprinkler. Upgrades stay in the diary.");
      toggle(V_PAUSE, "Pause menu (Harvest Moon 64 style)", "Open the inventory by tapping the player portrait.");
      toggle(V_NEARBY_HEARTS, "Nearby hearts", "Show affection above nearby marriage candidates during play.");
      toggle(V_BAG, "Crop bag", "Store up to ten matching items in each of nine slots.");
      toggle(V_HANDFEED, "Hand feeding", "In the barn, with fodder from the silo in your hands, press A facing a grown cow: she eats it from your hand and is fed for the day; her trough stays empty.");
      toggle(V_ENDLESS, "Endless game", "The game no longer stops after Year 3: you watch the ending, then wake up on Summer 30 and keep farming through Year 4, 5 and beyond.");
      toggle(V_CROPS, "Walk through crops", "Crops on the farm no longer block your way, so you can reach the middle of a 3x3 patch to water it. They sway as you pass.");
      toggle(V_WIFE, "Your wife helps", "Married, with her ten hearts: talk to her twice in a day and she offers to help on the farm for a day, three or a week. Mornings, she feeds the animals and waters the crops (half of the work at most), then goes to her own midday chores.");
      toggle(V_CLOTHES, "Her old clothes some days", "Married: some days (one in two) your wife wears the clothes she wore before the wedding, wherever she is.");
      toggle(V_SEEDS, "One seed at a time", "A seed bag is 9 seeds: each use sows only the tile in front of you, in any order you like. The bag and the stamina go at the 9th seed.");
      choice(V_WIDESCREEN, "Widescreen", "4:3: original picture. 16:9: wider picture. Without limit: follows your screen. Map edges and small rooms keep their original limits.",
           3, "4:3", "16:9", T("Without limit"));
    } else if (L.tab[P_MODS] == 1) {
      toggle(V_MONEY, "Infinite money", "Keeps your money at the most the game allows: 9,999,990 G.");
      toggle(V_STAMINA, "Infinite stamina", "Your stamina is always topped up: you never get tired.");
      toggle(V_CLOCK, "Stop the clock", "Time does not pass during the day. Going to bed still moves on to the next day.");
      toggle(V_STOCK, "Infinite lumber and fodder", "Keeps the lumber and the fodder in the silo at 999 (the game's maximum).");
      toggle(V_BAGS, "Infinite seeds and feed", "Seed and feed bags you already have are refilled to 99.");
      add(K_TOGGLE,V_WATER,T("Unlimited water"),NULL);
      add(K_TOGGLE,V_LIVESTOCK_FEED,T("Full feed troughs"),NULL);
      add(K_TOGGLE,V_AFFECTION,T("Maximum hearts"),NULL);
      add(K_TOGGLE,V_JOY,T("Maximum happiness"),NULL);
      add(K_TOGGLE,V_SHIPMENTS,T("999 of each crop shipped"),NULL);
      add(K_TOGGLE,V_WALLS,T("Walk through walls"),NULL);
      toggle(V_EARLY_HORSE, "Early horse encounter", "Find the foal when you enter the crossroads after the introduction, in any season. Your date stays the same.");
      toggle(V_GROWN_HORSE, "Adult horse with saddlebags", "Grow your horse and equip its saddlebags as soon as you own it. The change stays in the diary.");
      toggle(V_OPEN_MOUNTAIN_PATH, "Open the mountain path", "Clear the rock that blocks the mountain path before the earthquake.");
      choice(V_WEATHER, "Weather", "Choose the weather of ordinary days. Festivals are left alone.",
             4, T("As the game"), T("Always sunny"), T("Always rain (waters your crops; snow in winter)"), T("No hurricanes or storms"));
      if (L.in_game && hm_diary_loaded(g_ram)) {
        add(K_ACTION,A_CLEAR_FARM,T("Clear farm debris"),
            T("Remove weeds, rocks and stumps from the farm. Fences and crops stay in place."));
        add(K_ACTION,A_UPGRADE,T("Upgrade house overnight"),NULL)->dim=(hm_rd16(g_ram,HM_FLAGS_64)&0x80)!=0;
        add(K_ACTION,A_SHED,T("Fill tool shed"),NULL);
        add(K_ACTION,A_BERRIES,T("Ten power berries"),NULL);
        add(K_SLIDER,V_TOOL_ID,T("Tool"),NULL)->n=26;
        add(K_ACTION,A_GRANT_HAND,T("Equip in hand"),NULL);
        add(K_ACTION,A_GRANT_PACK,T("Equip in backpack"),NULL);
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
      toggle(V_SUITORS, "Male suitors", "Five men of the town can be courted as the girls are: Eve's fan, a carpenter, Ann's father and the two shipping workers. Talk to them and give them things; at five hearts someone comes to the farm with his heart event; ask him to dance at the festivals; at ten hearts show him the Blue Feather. Then the wedding, his days on the farm, a baby brought by the Harvest Sprites, and the ending with him.");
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
      static const char *const kRegion[] = { "USA", "EUR", "JPN" };   /* the ROM column */
      for (int v = 0; v < 3; v++)
        if (m->roms >> v & 1)
          snprintf(it->value + strlen(it->value), sizeof it->value - strlen(it->value), "%s%s", it->value[0] ? " " : "", kRegion[v]);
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
static void go(int page)
{
  L.page = page;
  if (page == P_WORLD) {
    uint32_t size=0;
    uint8_t *rom=romfile_read(L.in_game ? host_rom() : g_cfg.rom,&size,NULL);
    L.current_region=hm_rom_identify(rom,size);
    free(rom);
    L.sel[page]=0;
  }
  if (page == P_GAMES) scan_games();
  if (L.sel[page] < 0) L.sel[page] = 0;
  if (page == P_GAMES) {
    L.sel[page] = 0;
    L.no_rom = !have_rom();
  }
}
static void confirm(int what, int arg) { L.confirm = what; L.confirm_arg = arg; L.confirm_sel = 1; }

static void choose_game(void)
{
  Game *g = &L.picked_game;
  if (g->verdict < 1) { host_toast(verdict_text(g->verdict)); return; }
  bool changed = strcmp(g->path, g_cfg.rom) != 0;
  if (L.in_game && changed && strcmp(g->path, host_rom())) { confirm(A_GAME, 0); return; }
  snprintf(g_cfg.rom, sizeof g_cfg.rom, "%s", g->path);
  config_save();
  L.no_rom = false;
  L.page = P_MAIN;
  if (!L.in_game) L.sel[P_MAIN] = 0;   /* on Play */
}

static void activate(Item *it, int dir)
{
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
  case A_CLEAR_FARM: confirm(A_CLEAR_FARM, 0); return;
  case A_UPGRADE:
    if (!(hm_rd16(g_ram,HM_FLAGS_64)&0x80)) {
      hm_wr16(g_ram,HM_FLAGS_66,hm_rd16(g_ram,HM_FLAGS_66)|0x80);
      g_ram[HM_BUILD_NIGHTS]=3;
    }
    break;
  case A_SHED: cheat_fill_shed(); break;
  case A_BERRIES: {
    int missing=10-g_ram[HM_POWER_BERRIES];
    if (missing>0) {
      g_ram[HM_MAX_STAMINA]=SDL_min(255,g_ram[HM_MAX_STAMINA]+10*missing);
      g_ram[HM_POWER_BERRIES]=10;
    }
    break;
  }
  case A_GRANT_HAND: case A_GRANT_PACK: cheat_equip_tool(grant_tool,id==A_GRANT_PACK); break;
  case A_TIME: g_ram[HM_HOUR]=6+grant_hour; g_ram[HM_MINUTES]=g_ram[HM_SECONDS]=0; break;
  case A_DATE:
    g_hm_wake_day=grant_date+1; g_hm_wake_year=grant_year;
    g_hm_wake_season=grant_season; g_hm_wake_weekday=grant_weekday;
    host_toast(T("Set wake-up date")); break;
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
  case A_RESET: confirm(A_RESET, 0); return;
  case A_QUIT: if (L.in_game) confirm(A_QUIT, 0); else act_result = LA_QUIT; return;
  case A_BACKUP: if (L.in_game) host_diary_dialog(false); return;
  case A_RESTORE: if (L.in_game) confirm(A_RESTORE, 0); return;
  case A_BROWSE:
    L.rom_notice_until=SDL_GetTicks()+5000;
    L.rom_notice_ok=(SDL_Rect){0};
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
  L.gear_focus=false; L.from_rom_picker=false; L.rom_notice_until=0;
  L.positioning=false;
  L.in_game = in_game;
  if (in_game && hm_diary_loaded(g_ram)) {
    grant_hour=SDL_clamp(g_ram[HM_HOUR]-6,0,12);
    grant_tool=SDL_clamp(g_ram[HM_TOOL_SELECTED],0,26);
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
    if (in->key == SDL_SCANCODE_DELETE || in->key == SDL_SCANCODE_BACKSPACE) {
      c->pad[L.wait_i] = SDL_GAMEPAD_BUTTON_INVALID; L.wait = 0; config_save(); return;
    }
    if (in->pad_button < 0) return;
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

int launcher_update(const UiInput *in)
{
  L.frame++;
  act_result = LA_NONE;
  if (L.rom_notice_until) {
    SDL_Point point={in->mouse_x,in->mouse_y};
    if (SDL_GetTicks()>=L.rom_notice_until || in->accept ||
        (in->click && SDL_PointInRect(&point,&L.rom_notice_ok))) {
      L.rom_notice_until=0;
      host_rom_dialog();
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
            (L.page==P_MAIN || (L.page==P_GAMES && !have_rom()));
  bool rom_corner=L.page==P_MAIN && !L.in_game && !L.from_rom_picker;
  bool gear=!L.in_game && !L.wait && !L.confirm && !L.positioning &&
            (rom_corner || (!MOBILE_MENU && L.page==P_GAMES));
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
  bool nav=MOBILE_MENU && (!root || L.page!=P_MAIN) && in->click && in->mouse_x>=L.screen_width-26 && in->mouse_x<L.screen_width-2 &&
           in->mouse_y>=2 && in->mouse_y<23;
  if (nav || (L.positioning && (in->back || in->rclick))) {
    if (L.positioning) { launcher_editor_release(); L.positioning=false; }
    else if (L.wait) L.wait=0;
    else if (L.confirm) L.confirm=0;
    else if (L.page==P_WORLD && L.in_game) return LA_PLAY;
    else if (!root) L.page=P_MAIN;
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
        if (in->mouse_moved) L.confirm_sel = L.chits[k].v;
        if (in->click) yes = L.chits[k].v == 0;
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
      host_toast(T(count < 0 ? "Try again when you can move freely."
                  : count == 0 ? "The farm is already clear." : "Farm debris cleared."));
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
  build();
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
  if (!L.in_game && (L.page == P_GAMES || L.page == P_MAIN) && !in->touch) return LA_NONE;
#endif
  /* the mouse */
  for (int h = 0; h < L.nhits; h++)
    if (in->mouse_x >= L.hits[h].x && in->mouse_x < L.hits[h].x + L.hits[h].w &&
        in->mouse_y >= L.hits[h].y && in->mouse_y < L.hits[h].y + L.hits[h].h) {
      if (in->mouse_moved || in->click) *sel = L.hits[h].i;
      if (in->click && L.hits[h].i < L.nitems) activate(&L.items[L.hits[h].i], 0);
    }
  if (in->wheel && L.nitems) {
    int top = L.page == P_OPTIONS ? 28 : 38;
    int visible = L.page == P_STATES ? 2 : (174 - top - 10) / SETTINGS_ROW_HEIGHT;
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
  if ((L.in_game || L.from_rom_picker) && L.page==P_MAIN) {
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
    if (L.page == P_GAMES && !have_rom()) { /* there is nothing to go back to yet */ }
    else if (L.page==P_WORLD && L.in_game) return LA_PLAY;
    else if (L.page != P_MAIN) L.page=P_MAIN;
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
  if (!host_show_button_hints()) return NULL;
  static char line[160];
  SDL_GamepadButton choose = g_cfg.pad[0], back = g_cfg.pad[1];   /* kButtons: A, then B */
  if (host_gamepad_current() < 0 || choose == SDL_GAMEPAD_BUTTON_INVALID || back == SDL_GAMEPAD_BUTTON_INVALID)
    return T("A / Enter: choose  ·  B / Esc: back  ·  < >: change");
  const char *c = host_gamepad_label(choose), *b = host_gamepad_label(back);
  if (strlen(c) > 8 || strlen(b) > 8) return T("A / Enter: choose  ·  B / Esc: back  ·  < >: change");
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
      unsigned sx = (x - s_ox + frame / 2) & 511;
      g_ui_px[y * g_ui_w + x] = titleColors[title_pixel(sky, 64, sx, y + 1)];
    }
}

/* First 26 atlas entries are capitals, the next 26 are lowercase. */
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
  return -1;
}

static void title_mark(int kind, int x, int y, uint32_t fill)
{
  /* Five pixel masks: grave, acute, circumflex, tilde, diaeresis; then cedilla. */
  static const unsigned masks[][3] = {{0,0,0},{12,6,0},{6,12,0},{4,10,0},{9,22,0},{10,0,0},{4,2,12}};
  for (int pass = 0; pass < 2; pass++) for (int row = 0; row < 3; row++) {
    for (int col = 0; col < 5; col++) if (masks[kind][row] & (16 >> col)) {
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
      if (mark) title_mark(mark,x+scaled/2-2,y+(mark == 6 ? bottom : top-3),fill);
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
  return SDL_min(g_ui_w-8,344);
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

static void textbox(const char *desc,const char *hint)
{
  int w=settings_width(), x=(g_ui_w-w)/2;
  menu_panel(x,176,w,44,225);
  if (desc) ui_text_wrap(UI_SMALL,x+9,188,w-18,9,3,desc,C_INK);
  if (hint) ui_text(UI_SMALL,x+9,215,hint,C_INK_SOFT);
}

static void draw_title_menu(void)
{
  int width=SDL_min(g_ui_w-14,400), left=(g_ui_w-width)/2;
  int panel=width/2, x=left+width-panel, row_h=24;
  int top=(g_ui_h-row_h*L.nitems)/2;
  bool edition=L.page==P_MAIN;
  if (!edition || g_cfg.widescreen==WIDESCREEN_OFF) {
    int sign_w=edition ? 144 : 194;
    int sign_h=edition ? 84 : 112;
    int gap=edition ? 8 : 12;
    row_h=edition ? 21 : 24;
    panel=SDL_min(width,210);
    x=(g_ui_w-panel)/2;
    int group_y=(g_ui_h-sign_h-gap-row_h*L.nitems)/2;
    title_sign((g_ui_w-sign_w)/2,group_y+sign_h/2,sign_w,true);
    top=group_y+sign_h+gap;
  } else {
    title_sign(left,g_ui_h/2,width-panel,edition);
  }
  for (int i=0;i<L.nitems;i++) {
    int y=top+i*row_h;
    bool active=!L.gear_focus && i==L.sel[L.page];
    const char *label=L.items[i].label;
    int font=15, text_width=launcher_title_text(label,font,0,0,0,false);
    while (font>8 && text_width>panel-12) {
      font--;
      text_width=launcher_title_text(label,font,0,0,0,false);
    }
    int text_x=x+(panel-text_width)/2;
    launcher_title_text(label,font,text_x,y+(row_h-font)/2,titleColors[active ? 0x29 : 0x7d],true);
    hit(x,y,panel,row_h,i);
  }
}

static void draw_pause_actions(void)
{
  int widths[48];
  bool vertical = g_cfg.widescreen == WIDESCREEN_OFF;
  int widest = 0;
  for (int i=0;i<L.nitems;i++) {
    widths[i]=ui_text_w(UI_SMALL,L.items[i].label)+14;
    widest=SDL_max(widest,widths[i]);
  }
  int row_h=21, x=4, y=1, list_width=0;
  if (vertical) {
    list_width=SDL_min(g_ui_w-24,SDL_max(120,widest));
    x=(g_ui_w-list_width)/2;
    y=SDL_max(6,(g_ui_h-54-L.nitems*row_h)/2);
    menu_panel(x-4,y-4,list_width+8,L.nitems*row_h+8,238);
  } else {
    /* Wrap complete actions on a narrow viewport so touch users can always
     * see and activate every entry, including resume and quit. */
    int rows=1, used=0, available=g_ui_w-8;
    for (int i=0;i<L.nitems;i++) {
      if (used && used+widths[i]>available) { rows++; used=0; }
      used+=widths[i];
    }
    int bottom=rows*row_h+3;
    menu_wash(0,0,g_ui_w,bottom,C_PAPER,238);
    ui_hline(0,bottom-1,g_ui_w,C_WOOD);
  }
  for (int i=0;i<L.nitems;i++) {
    int w=vertical ? list_width : widths[i];
    if (!vertical && x>4 && x+w>g_ui_w-4) { x=4; y+=row_h; }
    bool active=i==L.sel[P_MAIN];
    if (active) {
      static const int inset[]={4,2,1,1};
      for (int row=0;row<row_h;row++) {
        int edge=SDL_min(row,row_h-1-row);
        int dx=edge<4 ? inset[edge] : 0;
        int rim=edge==0 ? w-2*dx : edge<=4 ? SDL_max(1,inset[edge-1]-dx) : 1;
        ui_hline(x+dx,y+row,w-2*dx,C_GOLD_DARK);
        if (edge) ui_hline(x+dx+rim,y+row,w-2*(dx+rim),C_SELECT);
      }
    }
    if (vertical) ui_text(UI_SMALL,x+8,y+13,L.items[i].label,C_INK);
    else ui_text_c(UI_SMALL,x+w/2,y+13,L.items[i].label,C_INK);
    hit(x,y,w,row_h,i);
    if (vertical) y+=row_h;
    else x+=w;
  }
  int w=SDL_min(g_ui_w-16,290), left=(g_ui_w-w)/2;
  const char *desc=L.items[L.sel[P_MAIN]].desc;
  int lines=ui_text_w(UI_SMALL,desc)/(w-14)+1;
  int h=SDL_clamp(lines+1,2,4)*9+8, top=g_ui_h-h-6;
  menu_panel(left,top,w,h,212);
  ui_text_wrap(UI_SMALL,left+7,top+12,w-14,9,4,desc,C_INK);
}

static void draw_header(const char *title, int tabs, const char *const *names)
{
  int w=settings_width(), x=(g_ui_w-w)/2;
  menu_panel(x,2,w,tabs ? 36 : 24,230);
  ui_text(UI_BODY,x+10,18,title,C_INK);
  L.ntabhits=0;
  int tx=x+6;
  for (int t=0;t<tabs;t++) {
    int tw=ui_text_w(UI_SMALL,names[t])+13;
    bool active=t==L.tab[L.page];
    L.tabhits[L.ntabhits++]=(struct Hit){tx,21,tw,16,t};
    if (active) {
      menu_wash(tx,21,tw,15,C_SELECT,235);
      ui_hline(tx+2,35,tw-4,C_GOLD_DARK);
    }
    ui_text_c(UI_SMALL,tx+tw/2,31,names[t],C_INK);
    tx+=tw;
  }
  if (tabs && host_show_button_hints()) {
    const char *hint=T("L / R  tabs");
    if (tx+ui_text_w(UI_SMALL,hint)+8<x+w) ui_text_r(UI_SMALL,x+w-8,31,hint,C_INK_SOFT);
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
  int w=settings_width(), x=(g_ui_w-w)/2, h=174-top;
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
      menu_wash(x+4,ry,w-10,rh-1,C_SELECT,235);
      ui_rect(x+4,ry+2,2,rh-5,C_GOLD_DARK);
    } else ui_hline(x+9,ry+rh-1,w-18,C_PAPER_LINE);
    int lx=x+10;
    ry+=2;
    if (it->mark) {
      ui_rect(lx, ry + 4, 6, 6, C_WOOD_EDGE);
      ui_rect(lx + 1, ry + 5, 4, 4, it->mark);
      lx += 9;
    }
    const char *label = it->label;
    int lf=UI_BODY;
    int reserve=it->kind==K_CHOICE ? 125 : it->kind==K_SLIDER ? 91 :
                it->kind==K_TOGGLE ? 28 : it->value[0] ? ui_text_w(UI_SMALL,it->value)+20 : 0;
    if (ui_text_w(lf,label)>w-(lx-x)-reserve-10) lf=UI_SMALL;
    ui_text(lf,lx,ry+10,label,it->dim ? C_INK_SOFT : C_INK);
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
    int i = first + row, y = 39 + row * 67;
    const Item *item = &L.items[i];
    bool active = i == selected;
    menu_panel(x,y,w,65,active ? 242 : 212);
    if (active) ui_vline(x+2,y+6,53,C_GOLD_DARK);
    ui_rect(x + 5, y + 5, 96, 54, C_PAPER_DARK);
    if (!slot_picture_status[i])
      slot_picture_status[i] = host_state_preview(i + 1, slot_pictures[i]) ? 1 : -1;
    if (slot_picture_status[i] == 1) {
      ui_image(x+5,y+5,slot_pictures[i],STATE_PREVIEW_W,STATE_PREVIEW_H);
    } else {
      ui_text_c(UI_SMALL, x+53, y+33, T("No preview"), C_INK);
    }
    char label[64];
    snprintf(label, sizeof label, "%s %d", T("Slot"), i+1);
    ui_text(UI_BODY, x+109, y+25, label, C_INK);
    ui_text(UI_SMALL, x+109, y+42, item->value, C_INK_SOFT);
    if (active) ui_hand(x+w-23,y+25);
    hit(x,y,w,65,i);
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

static void draw_confirm(void)
{
  int x = s_ox + 28, y = 70, w = 200, h = 66;
  ui_dim(0, 0, g_ui_w, g_ui_h, 1);
  menu_panel(x,y,w,h,249);
  const char *q = L.confirm == A_RESTORE ? T("Replace both diaries and restart?")
                : L.confirm == A_RESET ? T("Restart the game?")
                : L.confirm == A_QUIT ? T("Quit the game?")
                : L.confirm == A_CLEAR_FARM ? T("Clear weeds, rocks and stumps?")
                : T("Play this other ROM? The game starts again.");
  const char *note = L.confirm == A_CLEAR_FARM ? T("Only the farm's field is affected.")
                                             : T("What was not saved in a diary is lost.");
  ui_text_wrap(UI_BODY, x + 10, y + 18, w - 20, 13, 2, q, C_INK);
  ui_text(UI_SMALL, x + 10, y + 42, note, C_INK_SOFT);
  const char *opt[2] = { T("Yes"), T("No") };
  for (int k = 0; k < 2; k++) {
    int ox = x + 50 + k * 70, oy = y + 46;
    bool s = L.confirm_sel == k;
    if (s) { ui_rect(ox - 4, oy, 50, 14, C_SELECT); ui_hand(ox - 2 + (int)((L.frame / 10) & 1), oy + 4); }
    ui_text(UI_BODY, ox + 10, oy + 11, opt[k], C_INK);
    L.chits[k].x = ox - 4; L.chits[k].y = oy; L.chits[k].w = 50; L.chits[k].h = 14; L.chits[k].v = k;
  }
}

static void draw_navigation(int width,bool close)
{
  if (!MOBILE_MENU) return;
  int x=width-25;
  menu_panel(x,3,22,18,245);
  if (close) ui_text_c(UI_BODY,x+11,16,"X",C_INK);
  else {
    ui_hline(x+6,11,11,C_INK);
    for (int i=0;i<5;i++) {
      ui_px(x+6+i,11-i,C_INK);
      ui_px(x+6+i,11+i,C_INK);
    }
  }
}

void launcher_draw(uint32_t *dst, int w, int h, const uint32_t *game, uint32_t frame)
{
  ui_target(dst, w, h);
  L.screen_width=w;
  s_ox = (w - 256) / 2;
  if (game) {
    memcpy(dst, game, (size_t)w * h * 4);
    if (L.page!=P_MAIN || L.wait || L.confirm) ui_dim(0, 0, w, h, 1);
  } else {
    title_sky(frame);
  }
  L.nhits = 0; L.ntabhits = 0;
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
  const char *hint = nav_hint();
  switch (L.page) {
  case P_MAIN:
    if (L.in_game || L.from_rom_picker) draw_pause_actions();
    else draw_title_menu();
    break;
  case P_GAMES: draw_title_menu(); break;
  case P_WORLD: {
    const char *region=L.current_region==HM_ROM_USA ? "USA" : L.current_region==HM_ROM_EUROPE ? "EUR" : L.current_region==HM_ROM_JAPAN ? "JPN" : "?";
    int pw=SDL_min(238,w-16), left=(w-pw)/2;
    menu_panel(left,46,pw,132,245);
    ui_hline(left+12,111,pw-24,C_WOOD);
    for (int i=0;i<2;i++) {
      char label[160];
      snprintf(label,sizeof label,i ? T("Current language: %s") : T("Current copy: %s"),
               i ? L.items[1].choices[get_value(V_LANG)] : region);
      int y=53+i*64;
      ui_text_c(UI_SMALL,w/2,y+12,label,C_INK);
      ui_frame(left+12,y+18,pw-24,25,L.sel[P_WORLD]==i ? C_SELECT : C_PAPER);
      ui_text_c(UI_BODY,w/2,y+35,L.items[i].label,C_INK);
      hit(left+12,y+18,pw-24,25,i);
    }
    break;
  }
  case P_OPTIONS: draw_header(T("Options"), 0, NULL); draw_list(28); break;
  case P_CONTROLS: {
#ifdef SDL_PLATFORM_ANDROID
    const char *tabs[] = { T("Touch"), T("Gamepad") };
#else
    const char *tabs[] = { T("Keyboard"), T("Gamepad"), T("Touch") };
#endif
    draw_header(T("Controls"), page_tabs(P_CONTROLS), tabs);
    draw_list(38);
    break;
  }
  case P_MODS: {
    const char *tabs[3] = { T("Quality of life"), T("Cheats"), T("Mods") };
    draw_header(T("Improvements"), 3, tabs);
    draw_list(38);
    break;
  }
  case P_STATES: {
    const char *tabs[2] = { T("Save"), T("Load") };
    draw_header(T("Save states"), 2, tabs);
    draw_state_slots();
    break;
  }
  }
  if (L.page != P_MAIN && L.page != P_GAMES && L.page != P_WORLD) {
    const Item *it = L.nitems ? &L.items[L.sel[L.page]] : NULL;
    textbox(it ? it->desc : "", hint);
  }
  if (L.rom_notice_until) {
    const char *message=T("Supported ROMs: Harvest Moon (USA or Europe) and Bokujou Monogatari (Japan).");
    const int line_height=10, max_lines=5;
    int pw=SDL_min(w-16,252), x=(w-pw)/2;
    int lines=ui_text_wrap_lines(UI_SMALL,pw-24,max_lines,message);
    int ph=62+lines*line_height, y=(h-ph)/2;
    menu_panel(x,y,pw,ph,255);
    ui_text_c(UI_BODY,w/2,y+16,T("Select your ROM"),C_INK);
    ui_text_wrap(UI_SMALL,x+12,y+30,pw-24,line_height,max_lines,message,C_INK);
    Uint64 now=SDL_GetTicks();
    unsigned seconds=now<L.rom_notice_until ? (unsigned)((L.rom_notice_until-now+999)/1000) : 0;
    char countdown[96];
    snprintf(countdown,sizeof countdown,T("Opening in %u s"),seconds);
    ui_text_c(UI_SMALL,w/2,y+33+lines*line_height,countdown,C_INK);
    SDL_Rect ok={w/2-30,y+37+lines*line_height,60,20};
    L.rom_notice_ok=ok;
    ui_frame(ok.x,ok.y,ok.w,ok.h,C_SELECT);
    ui_text_c(UI_BODY,w/2,ok.y+15,"OK",C_INK);
    return;
  }
  if (!L.in_game && !L.from_rom_picker && L.page==P_MAIN && !L.wait && !L.confirm) mods_rom_badge(w,L.gear_focus);
  if (L.wait) draw_wait();
  if (L.confirm) draw_confirm();
  if (!L.in_game && (!MOBILE_MENU && L.page==P_GAMES) && !L.wait && !L.confirm) mods_title_badge(21,false,L.gear_focus);
  if (L.page!=P_MAIN || L.wait || L.confirm) draw_navigation(w,!L.wait && !L.confirm && (L.page==P_MAIN || (L.page==P_GAMES && !have_rom())));

}
