/* mods.h — the recompilation's improvements, for the native build:
 * cheats, fast text, longer days, OPTIONS on the title screen, widescreen
 * and the endless game. Which are on is g_cfg (config.h). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* At every frame's end, before it is drawn. */
void mods_frame(uint8_t *ram);
/* Widescreen: the width of the picture (256, or wider while it is on) and the
 * margins to draw this frame (0 on screens that are not a map). */
int mods_field_width(void);
/* the improvements' own marks over the picture (the seeds left; px NULL:
 * only whether there are any); false: none */
uint16_t mods_title_button(int x, int y, int width);
bool mods_start_available(void);
bool mods_controls_waiting(void);
bool mods_intro_touch_only(void);
void mods_title_badge(int cx,bool back,bool focused);
bool mods_title_navigation(uint16_t *pad);
bool mods_title_corner_hit(int x,int y,int center);
bool mods_title_back(void);
bool mods_title_settings_hit(int x, int y);
bool mods_mouse_hud(uint32_t *px, int w);
bool mods_hud(uint32_t *px, int w);
/* mouse controls: the pointer on the field (-1: outside), a button (0 none,
 * 1 left, 2 right) going down or up; the buttons it presses this frame */
void mods_walk_to(int fx,int fy);
void mods_mouse(int fx, int fy, int button, bool down);
uint16_t mods_mouse_pad(uint16_t pad);
/* the crop bag: key = its key is down (Q, left trigger, middle button) */
uint16_t mods_bag_pad(uint16_t pad, bool key);
/* for the pause menu's Bag tab: the items (0 = empty) and how many; take
 * item i out when the game goes on; its 12x12 picture */
bool mods_bag_store_hand(int to);
bool mods_bag_move(int from,int to);
int mods_bag_items(uint8_t out[9]);
bool mods_bag_choose(int i);
void mods_bag_icon(int x, int y, uint8_t it);
/* an item's own sprite (case: GetItemSprite's, 1 = carried), 16 x 16, colours
 * from the game's palettes (0 = see-through); false if it has none */
bool mods_item_sprite(uint8_t it, int kase, uint32_t out[256]);
/* any sprite of the game (its first frame), centred in w x h */
bool mods_sprite(uint16_t sprite, bool flip, uint32_t *out, int w, int h);
void mods_ws_margins(int *left, int *right);
/* Screen-space displacement that centres the visible columns. */
static inline int mods_ws_offset(int left, int right) { return (left - right) / 2; }
/* the background layers kept in the 256 (a mask: 1 BG1, 2 BG2, 4 BG3, 8 BG4) */
unsigned mods_ws_clamp(void);
/* the background layers whose margins reflect the picture */
bool mods_shows_game_map(void);
unsigned mods_ws_mirror(void);
/* the intro's farm: the range BG1's camera is drawn within (false: as it is) */
bool mods_ws_bg1_camera(int *lo, int *hi);
/* Buffer capacity matches the PPU's 272 pixels per side. The selected
 * shape uses mods_ws_budget(); 16:9 needs 71 pixels per side. */
enum { WS_BUDGET = 272, WS_BUDGET_16_9 = 71 };
int mods_ws_budget(void);
/* the screen's width / height (the widescreen follows it) */
void mods_screen_aspect(float a);

/* The endless game. The host keeps a copy of the whole machine at the
 * start of each GameLoop frame while mods_endless_keep() says so, and
 * loads it back when mods_endless_restore() does (once: it then returns
 * false until the next time). */
bool mods_endless_keep(void);
bool mods_endless_restore(void);
void mods_endless_kept(bool ok);       /* the copy was (or could not be) made */
void mods_endless_restored(void);      /* it was loaded back */
void mods_reset_dog_call(void);
void mods_reset(void);                 /* a new game / ROM: forget everything */
typedef struct SaveLoadInfo SaveLoadInfo;
void mods_saveload(SaveLoadInfo *i);   /* their part of a save state (native/hw.c) */
void mods_state_loaded(bool kept);     /* a state was loaded; kept: it had their part */
