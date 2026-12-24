/* launcher.h — the native build's launcher: games, options, controls,
 * gamepads and the improvements, in the look of the game (launcher.c). */
#pragma once
#include <stdint.h>
#include <stdbool.h>
enum MenuGlyph {
  I_ROM, I_FOLDER, I_GEAR, I_PAD, I_LEAF, I_SCREEN, I_SOUND, I_CLOCK, I_BOLT,
  I_CHAT, I_HEART, I_BARN, I_CALENDAR, I_TOUCH, I_KEY, I_STAR, I_PAUSE,
  I_WINDOW, I_PICTURE, I_ZOOM, I_FILTER, I_WIDTH, I_BORDER, I_SLIDERS, I_ARROW, I_COIN,
  I_GO, I_SAVE, I_BACK, I_BAG, I_QUIT, I_ALERT, I_CHECK, I_INFO, I_PROFILE, I_ENDURANCE, I_DOWN, I_LEFT, I_RIGHT, I_DOG, I_HORSE,
  I_MOUSE, I_HAY, I_SHED, I_ROCK, I_RAIN, I_WATER, I_TOOL, I_SHOE, I_MILO, I_SEED
};

void menu_glyph(enum MenuGlyph icon,int x,int y);
void launcher_menu_sky(unsigned frame);
void launcher_diary_prompt(unsigned slot, int choice);
int launcher_diary_hit(int x, int y, int width);
void launcher_menu_panel(int x,int y,int w,int h,int opacity);
int launcher_title_text(const char *label,int height,int x,int y,uint32_t fill,bool draw);
#include <stdbool.h>
#include <stdint.h>

#include "host.h"

enum LauncherAction {
  LA_NONE,
  LA_PLAY,         /* close: start the game, or go back to it */
  LA_QUIT,
  LA_RESET,        /* start the game again */
  LA_SWITCH_ROM,   /* g_cfg.rom changed while a game was going: start it */
  LA_SAVE_STATE,   /* launcher_slot() */
  LA_LOAD_STATE,
  LA_CANCEL,
  LA_CUSTOM_DIARY,
  LA_INVENTORY,
};

bool launcher_editing_touch(void);
bool launcher_editor_pointer(SDL_FingerID id,int phase,float x,float y);
void launcher_editor_release(void);
void launcher_open(bool in_game,bool open_rom);
void launcher_open_experience(void);
bool launcher_startup_update(void);
void launcher_end_credit(uint32_t *px,int width);
int launcher_update(const UiInput *in);          /* an LA_* */
int launcher_slot(void);                         /* 1..10, for LA_SAVE_STATE / LA_LOAD_STATE */
/* Draw into dst (w x 224). The frozen game picture has its own width. */
bool launcher_pause_photo(SDL_Rect *source, SDL_Rect *target);
void launcher_draw(uint32_t *dst, int w, int h, const uint32_t *game, int game_w, SDL_Rect pause_preview, uint32_t frame);
void launcher_draw_pause_status(uint32_t *dst, int w, int h);
/* is `path` a ROM this program plays? A one-line verdict in out */
bool launcher_rom_ok(const char *path, char *out, size_t n);
