/* mods.h — the recompilation's improvements, for the native build:
 * cheats, fast text, longer days, OPTIONS on the title screen, widescreen
 * and the endless game. Which are on is g_cfg (config.h). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* At every frame's end, before it is drawn. */
void mods_frame(uint8_t *ram);
struct HmRegs;
void mods_grow_horse(uint8_t *ram, const struct HmRegs *regs);
/* Widescreen: the width of the picture (256, or wider while it is on) and the
 * margins to draw this frame (0 on screens that are not a map). */
int mods_field_width(void);
/* the improvements' own marks over the picture (the seeds left; px NULL:
 * only whether there are any); false: none */
uint16_t mods_title_button(int x, int y, int width);
bool mods_start_available(void);
bool mods_controls_waiting(void);
bool mods_action_ready(void);
bool mods_intro_touch_only(void);
void mods_title_badge(int cx,bool back,bool focused);
bool mods_title_navigation(uint16_t *pad, bool *open_rom);
bool mods_title_rom_available(void);
bool mods_rom_badge_hit(int x,int y,int width);
void mods_rom_badge(int width,bool focused,int region);
void mods_region_flag(int x,int y,int region);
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
bool mods_bag_store_hand(int to);
bool mods_bag_move(int from,int to);
/* for the pause menu's Bag tab: the items of the places (0 = empty), how
 * many of each (counts: NULL, or 1-10 each) and how many places are used;
 * one of place i out when the game goes on; its 12x12 picture */
int mods_bag_items(uint8_t out[9], uint8_t counts[9]);
bool mods_bag_choose(int i);
/* the place the bag key works on: chosen with the menu's cursor (-1 none);
 * the one it takes out of now (the chosen one, else the last; -1 empty) */
void mods_bag_select(int i);
int mods_bag_selected(void);
/* all that place i holds into the shipping box, when the game goes on
 * (as the bag key held there): OK, or why not */
enum { BAG_SHIP_OK, BAG_SHIP_EMPTY, BAG_SHIP_NO_PRICE, BAG_SHIP_NOT_HERE };
int mods_bag_ship(int i);
bool mods_bag_add(uint8_t it);         /* tests: one into the bag, as Q would */
/* hand feeding: A with fodder in hand, facing a grown cow in the barn */
uint16_t mods_feed_pad(uint16_t pad);
bool mods_at_paint_shelf(void);
int mods_hand_feed_target(void);
bool mods_choose_owned_paint(void (*answer)(int));
unsigned mods_paint_choice(int choice);
uint32_t mods_paint_color(unsigned color);
const char *mods_paint_color_name(unsigned color);
/* the barn troughs' bits (as $0932) of the cows fed by hand today: they
 * count as fed at night, their troughs stay empty */
uint32_t mods_hand_fed(void);
void mods_bag_icon(int x, int y, uint8_t it);
/* an item's own sprite (case: GetItemSprite's, 1 = carried), 16 x 16, colours
 * from the game's palettes (0 = see-through); false if it has none */
bool mods_can_sprite(uint8_t color,uint32_t out[256]);
bool mods_item_sprite(uint8_t it, int kase, uint32_t out[256]);
/* Actor and item tracks share a square canvas anchored at the feet. */
enum { HELPER_FRAME = 96 };
bool mods_storekeeper_sprite(unsigned elapsed,bool walking,int dir,uint32_t out[HELPER_FRAME*HELPER_FRAME]);
void mods_helper_door(unsigned left, bool coop, bool open);
unsigned mods_helper_duration(unsigned pose);
bool mods_helper_effect(unsigned sprite,unsigned elapsed,uint32_t *out);
bool mods_helper_item_frame(uint8_t item, unsigned animation, unsigned elapsed, uint32_t *out);
bool mods_helper_sprite(unsigned pose, unsigned elapsed, uint32_t *out);
/* any sprite of the game (its first frame), centred in w x h */
bool mods_sprite(uint16_t sprite, bool flip, uint32_t *out, int w, int h);
bool mods_livestock_sprite(bool cow, unsigned index, bool adult, uint32_t *out, int w, int h);
void mods_livestock_oam(const uint8_t *ram);
bool mods_pet_portrait(bool horse, uint32_t out[16 * 16]);
const char *mods_stone_notice(void);
int mods_reinforce_fences(void);
int mods_clear_farm(void);  /* obstacles removed, or -1 while the map cannot be edited */
bool mods_schedule_livestock_work(void);
bool mods_restore_livestock(void);
bool mods_fill_livestock(bool cows);
const char *mods_test_hen_name(unsigned index);
void mods_request_livestock_plot(void);
/* BG1 and the player in the picture currently on screen. */
int mods_draw_camera_x(void);
int mods_draw_camera_y(void);
void mods_view_player(int *x,int *y);
void mods_ws_margins(int *left, int *right);
/* Screen-space displacement that centres the visible columns. */
static inline int mods_ws_offset(int left, int right) { return (left - right) / 2; }
/* the background layers kept in the 256 (a mask: 1 BG1, 2 BG2, 4 BG3, 8 BG4) */
unsigned mods_ws_clamp(void);
/* the background layers whose margins reflect the picture */
bool mods_shows_game_map(void);
int mods_visible_map(void);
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
void mods_bag_saveload(SaveLoadInfo *i);   /* the crop bag's part, after theirs */
void mods_bag_counts_saveload(SaveLoadInfo *i);   /* how many of each in the bag, after it */
void mods_feed_saveload(SaveLoadInfo *i);          /* the cows fed by hand today, after it */
/* a state was loaded; kept: it had their part; bag: the bag's; counts: the
 * bag's counts; fed: the cows fed by hand */
void mods_state_loaded(bool kept, bool bag, bool counts, bool fed);
