/* pause.h — the Harvest Moon 64-style pause menu (pause.c). */
#pragma once
#include <stdint.h>
const char *tool_name(uint8_t id);
_Bool cheat_equip_tool(int id,_Bool pack);
void cheat_fill_shed(void);
void tool_icon(int x,int y,uint8_t id);
#include <stdbool.h>
#include <stdint.h>
#include <SDL3/SDL_rect.h>
#include "host.h"
void gameplay_pet_glyph(bool horse, int x, int y, int size);
enum { HUD_SIDE_INSET = 7 };
/* Reserve three rows above the action pad, even with the money display. */
static inline int hud_button_scale(int percent)
{
  int scale=(percent*105+50)/100;
  return scale>107 ? 107 : scale;
}
SDL_Rect pause_portrait_view(int width);
SDL_Rect state_portrait_view(int width);
SDL_Rect gameplay_view(int width);

bool host_gameplay_icons(void);
SDL_Rect gameplay_badge_rect(int id,int width,bool preview);
int gameplay_badge_pick(int x,int y,int width,bool preview);
void gameplay_badges_draw(uint32_t *dst,int stride,int width,int offset,bool preview);
void gameplay_icon_coords(int width,bool right,int *x,int *y);
void gameplay_corner_icons(uint32_t *dst,int width);
int gameplay_money_space(bool preview);
SDL_Rect gameplay_money_rect(int width,bool preview);
void gameplay_money_draw(uint32_t *dst,int width);
bool gameplay_hud(uint32_t *dst, int width);
bool gameplay_pet_controls(void);
uint16_t gameplay_pet_tap(int x, int y, int width);
bool gameplay_slot_tap(int x, int y, int width, uint16_t *pad);
bool pause_can_open(void);          /* a diary is loaded */
void pause_open(void);
bool pause_is_open(void);
/* u d l r (move), L R (pages), A X Y, B (close) */
void pause_action(char a);
unsigned pause_paint_controls(void);
bool pause_paint_update(const UiInput *in);
void pause_draw(uint32_t *dst, int dst_w);
/* the mouse, with mouse controls on: (mx, my) in the menu's 256 x 224
 * (-1: outside); a left click is A where it points, the right click closes */
bool pause_drag(int width,int x,int y,int phase);
void pause_mouse(int width, int mx, int my, bool moved, bool click, bool rclick, int wheel);
/* a second screen: the menu as it is now, 256 x 224 (0xFFRRGGBB), while the
 * game goes on; a touch there (action 0 down, 1 move, 2 up) */
void pause_live_render(uint32_t *dst);
void pause_live_touch(int action, int x, int y);
