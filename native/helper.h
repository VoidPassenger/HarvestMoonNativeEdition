#pragma once
#include <stdint.h>

#include "hm_decomp.h"
#include "host.h"

bool helper_milo_ahead(void);
bool helper_on_map(void);
bool helper_obstacle(int *x,int *y);
void helper_return_feed(void);
bool helper_cheat(bool tomorrow);
bool helper_menu_wanted(void);
void helper_menu_open(void);
bool helper_menu_update(const UiInput *in);
void helper_menu_draw(uint32_t *pixels, int width, const uint32_t *game, int game_width);

void helper_update(const HmRegs *regs);
unsigned helper_workroom_divisor(void);
enum HelperInteraction { HELPER_NONE, HELPER_SCHEDULE, HELPER_TOOLS, HELPER_TALK, HELPER_SIGN, HELPER_GIFT };
enum HelperInteraction helper_interaction(void);
/* West entrance used by the farm's morning visitors. */
enum { FARM_GUEST_START=-8, FARM_GUEST_ROW=26, FARM_GUEST_Y=FARM_GUEST_ROW*16+8 };
uint16_t farm_meet_pad(int target_x,int target_y);
bool farm_guest_path_clear(void);
bool helper_visit_active(void);
bool helper_visit_lane(int x,int y);
uint16_t helper_pad(uint16_t pad);
/* Overlay the sack using the farmer's directional lift and throw poses.
   The caller supplies a HELPER_FRAME square centred at the actor's feet. */
enum { SACK_SIZE=18 };
void helper_sack_equipped(uint32_t *icon,int dir,bool full);
enum SackMotion { BAG_CARRY, BAG_LOAD, BAG_THROW };
void helper_sack_frame(uint32_t *sprite,int dir,int elapsed,enum SackMotion motion,bool full);
/* Independent 16px layer, with its top left relative to the thrower. */
bool helper_hay_throw(uint32_t hay[256],int dir,int elapsed,int target_dx,int target_dy,int *x,int *y);
void helper_sack_hand(uint32_t *icon,int dir,bool full);
void helper_sack_icon(uint32_t *icon,bool full);
void helper_draw(uint32_t *pixels, int width);
