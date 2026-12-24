/* config.h — the native build's settings (config.ini next to the program)
 * and the keys (keybinds.ini, the recompilation's own file and format). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include <SDL3/SDL.h>

enum { NBUTTONS = 12, MAX_GAMES = 16 };
/* the pads' bits as $4218/$4219 read them */
enum { B_B = 0x8000, B_Y = 0x4000, B_SELECT = 0x2000, B_START = 0x1000, B_UP = 0x0800,
       B_DOWN = 0x0400, B_LEFT = 0x0200, B_RIGHT = 0x0100, B_A = 0x0080, B_X = 0x0040,
       B_L = 0x0020, B_R = 0x0010 };
/* the buttons in the order the controls page lists them */
typedef struct { const char *ini, *label; uint16_t mask; } ButtonInfo;
extern const ButtonInfo kButtons[NBUTTONS];

enum { WEATHER_STOCK, WEATHER_SUNNY, WEATHER_RAIN, WEATHER_NO_STORMS };
enum { ENDURANCE_OFF, ENDURANCE_23, ENDURANCE_25, ENDURANCE_50, ENDURANCE_75,
       ENDURANCE_UNLIMITED, ENDURANCE_COUNT };
static inline unsigned endurance_bonus(unsigned level)
{
  static const uint8_t percent[ENDURANCE_COUNT]={0,23,25,50,75,0};
  return level<ENDURANCE_COUNT ? percent[level] : 0;
}
enum { DAY_LENGTH_OFF, DAY_LENGTH_4_5, DAY_LENGTH_6, DAY_LENGTH_9, DAY_LENGTH_12,
       DAY_LENGTH_15, DAY_LENGTH_20, DAY_LENGTH_COUNT };

enum { WIDESCREEN_OFF, WIDESCREEN_16_9, WIDESCREEN_UNLIMITED };
enum { BORDER_BLACK, BORDER_HENHOUSE, BORDER_ORCHARD, BORDER_WHEAT,
       BORDER_TILES, BORDER_STARS, BORDER_COUNT };

typedef struct {
  /* games */
  char rom[1024];                    /* the one to play */
  char games[MAX_GAMES][1024];       /* more ROM files picked by hand */
  int ngames;
  /* video and sound */
  bool fullscreen, vsync, sprite_limits, exact_pixels, smooth;
  int zoom; /* 0..3: 100%, 125%, 150%, 200% */
  int widescreen;                    /* WIDESCREEN_*; saved as 0, 1 or 2 */
  int scale;                         /* window: 1..6 times the picture */
  int filter;                        /* the picture's look: 0 plain, 1 scanlines, 2 CRT, 3 green (smooth pixels: `smooth`) */
  int volume;                        /* 0..100 */
  int ff_speed;                      /* fast forward: 2, 3, 4, 6 */
  char language[8];                  /* interface locale code, e.g. "pt-BR" */
  bool show_launcher;                /* the launcher first, at start */
  char last_seen_version[16];
  char update_skipped[32];
  int update_delay; /* launches until the next reminder, shared by all diaries */
  /* improvements (the recompilation's quality-of-life package) */
  bool fast_text, pause_menu, title_options, endless, walk_crops, single_seed, mouse, crop_bag, hand_feed, livestock_expansion, farm_helper, wife_help, wife_clothes, goddess, male_suitors;
  int farm_expansion;                 /* 0 original, 1 +15%, 2 +30% */
  bool native_paint, expanded_shed;
  bool animal_variety, restored_stone_walls, reinforced_fences;
  int endurance;                     /* ENDURANCE_* */
  int day_length;                    /* DAY_LENGTH_* */
  /* cheats */
  int tool_level;                    /* 0 off, 1 basic, 2 gold and sprinkler */
  bool money, stamina, freeze_clock, stock, infinite_stones, bags;
  bool early_horse, grown_horse, open_mountain_path;
  int weather;                       /* WEATHER_* */
  /* controls */
  char tool_order[25];
  struct TouchPlacement { int x, y, size, hidden, transparency; } placement[11];
  int touch_transparency;
  bool hide_dog, hide_horse;
  bool analog_stick;
  int touch;                         /* on-screen controls: TOUCH_AUTO, _ALWAYS, _OFF (touch.h) */
  bool second_screen;                /* a second screen (the AYN Thor's): the pause menu, live */
  /* the community's mods turned on (mods/<folder>): their folders, ';' between */
  char mods_on[2048];
  SDL_Scancode keys[NBUTTONS];
  SDL_GamepadButton pad[NBUTTONS];
  bool pad_custom;
  int pad_icons; /* 0 automatic, 1 PlayStation, 2 Xbox, 3 SNES */
  bool remote_tool_shed, context_buttons;
  bool classic_touch_hud, keyboard_hud, gamepad_hud;
  struct TouchPlacement classic_placement[3];
  int touch_size;
  struct TouchPlacement hud_placement[6];
  bool water, livestock_feed, affection, joy, shipments, walls;
  bool touch_walk;
  bool nearby_hearts;
  bool money_hud;
  bool follow_system_language;
  int border_background;
  bool helper_move_in;               /* this diary enabled Milo after starting */
} Config;

enum { TOUCH_ORIGINAL_COUNT = 11, HUD_PORTRAIT = 14, HUD_CLOCK, HUD_HAND, HUD_PACK, HUD_DOG, HUD_HORSE, TOUCH_BUTTON_COUNT };
/* Keep existing button offsets stable for the native platform modules. */
#define touch_placement(c,i) ((i)<TOUCH_ORIGINAL_COUNT ? &(c)->placement[i] : (i)<HUD_PORTRAIT ? &(c)->classic_placement[(i)-TOUCH_ORIGINAL_COUNT] : &(c)->hud_placement[(i)-HUD_PORTRAIT])

extern Config g_cfg;
extern const char *const kLangs[7];
void config_defaults(Config *c);
void config_apply_experience(Config *c, bool native, int widescreen);
void config_preview(bool active);
void config_default_keys(Config *c);
void config_default_pad(Config *c);
void config_load(void);
void config_save(void);
/* Profile bytes are shared by diary backups and the optional last part of
 * quick states. No host structs, pointers or platform key codes on disk. */
enum { DIARY_OPTIONS_BASE=0x3b00, DIARY_OPTIONS_SIZE=128 };
static inline bool config_helper_ready(void) { return g_cfg.farm_helper && !g_cfg.helper_move_in; }
void config_helper_changed(bool was_enabled, bool in_progress);
void config_diary_begin(void);
void config_diary_end(void);
void config_diary_load(uint8_t *sram,unsigned slot);
void config_diary_legacy_state(uint8_t *sram,unsigned slot);
void config_diary_write(uint8_t *sram,unsigned slot);
void config_diary_snapshot(uint8_t *bytes);
void config_diary_resume(const uint8_t *bytes);
const Config *config_device_settings(void);
const char *config_dir(void);        /* the program's folder ("" when unknown); on Android the
                                        app's own folder in the shared storage */
void config_add_game(const char *path);
