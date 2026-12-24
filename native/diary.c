/* The original two 4 KiB diaries and all existing annexes stay in place.
 * Keep the gameplay choices with each farm, even in a portable .srm. */
#include <stdint.h>
#include <string.h>
#include "config.h"

enum { HEADER=8, ORDER=24, FORMAT=1, QUICK=2 };
/* Byte order for version 1. Changing a setting's C type or reordering
 * Config must never shift another setting in a save. */
#define FARM_FIELDS(F) \
  F(fast_text,1) F(pause_menu,1) F(title_options,1) F(endless,1) \
  F(walk_crops,1) F(single_seed,1) F(mouse,1) F(crop_bag,1) F(hand_feed,1) \
  F(livestock_expansion,1) F(farm_helper,1) F(wife_help,1) F(wife_clothes,1) \
  F(goddess,1) F(male_suitors,1) F(farm_expansion,2) F(native_paint,1) \
  F(expanded_shed,1) F(animal_variety,1) F(restored_stone_walls,1) F(reinforced_fences,1) \
  F(endurance,ENDURANCE_COUNT-1) F(day_length,DAY_LENGTH_COUNT-1) \
  F(remote_tool_shed,1) F(nearby_hearts,1) F(money_hud,1) \
  F(tool_level,2) F(money,1) F(stamina,1) F(freeze_clock,1) F(stock,1) \
  F(infinite_stones,1) F(bags,1) F(early_horse,1) F(grown_horse,1) \
  F(open_mountain_path,1) F(weather,WEATHER_NO_STORMS) F(water,1) \
  F(livestock_feed,1) F(affection,1) F(joy,1) F(shipments,1) F(walls,1) \
  F(widescreen,WIDESCREEN_UNLIMITED) F(sprite_limits,1) F(smooth,1) \
  F(exact_pixels,1) F(filter,3) F(zoom,3) F(border_background,BORDER_COUNT-1) \
  F(classic_touch_hud,1) F(keyboard_hud,1) F(gamepad_hud,1) F(context_buttons,1) \
  F(touch_walk,1) F(analog_stick,1) F(second_screen,1) F(hide_dog,1) F(hide_horse,1)

#define COUNT(name,max) +1
enum { ORDER_AT = HEADER FARM_FIELDS(COUNT) };
#undef COUNT
/* Leave all version 1 offsets intact. Old profiles zeroed this spare byte. */
enum { MOVE_IN = ORDER_AT + ORDER };
_Static_assert(MOVE_IN<DIARY_OPTIONS_SIZE,"diary option capacity");

static uint8_t defaults[DIARY_OPTIONS_SIZE];
static bool active;
/* Only an actual diary load/save binds changes to disk. A new game may
 * still be cancelled, and loading a quick state must not undo a diary. */
static uint8_t *bound;
static unsigned current_slot;
static bool bound_move_in;

void config_helper_changed(bool was_enabled, bool in_progress)
{
  if (in_progress && was_enabled==g_cfg.farm_helper) return;
  g_cfg.helper_move_in=in_progress && g_cfg.farm_helper;
  bound_move_in=g_cfg.helper_move_in;
}

static uint8_t check(const uint8_t *data)
{
  uint8_t v=0;
  for (int i=0;i<DIARY_OPTIONS_SIZE;i++)
    if (i!=7) v=(uint8_t)(v*31+data[i]);
  return v;
}

static void encode(uint8_t *data,unsigned slot,uint8_t lo,uint8_t hi,bool move_in)
{
  memset(data,0,DIARY_OPTIONS_SIZE);
  memcpy(data,"HM",2);
  data[2]=FORMAT;
  data[3]=(uint8_t)slot;
  data[4]=lo;
  data[5]=hi;
  data[6]=ORDER_AT;
  int pos=HEADER;
#define PUT(name,max) data[pos++]=(uint8_t)g_cfg.name;
  FARM_FIELDS(PUT)
#undef PUT
  memcpy(data+ORDER_AT,g_cfg.tool_order,ORDER);
  data[MOVE_IN]=g_cfg.farm_helper && move_in;
  data[7]=check(data);
}

static void apply(Config *cfg,const uint8_t *data,unsigned slot,uint8_t lo,uint8_t hi)
{
  if (memcmp(data,"HM",2) || data[2]!=FORMAT || data[3]!=slot ||
      data[4]!=lo || data[5]!=hi || data[6]!=ORDER_AT || data[7]!=check(data)) return;
  unsigned seen=0;
  for (int i=0;i<ORDER;i++) {
    unsigned id=data[ORDER_AT+i]-'A';
    if (id>=ORDER || (seen&(1u<<id))) return;
    seen|=1u<<id;
  }
  int pos=HEADER;
#define VALID(name,max) if (data[pos++]>(max)) return;
  FARM_FIELDS(VALID)
#undef VALID
  pos=HEADER;
#define GET(name,max) cfg->name=data[pos++];
  FARM_FIELDS(GET)
#undef GET
  cfg->helper_move_in=cfg->farm_helper && data[MOVE_IN]==1;
  memcpy(cfg->tool_order,data+ORDER_AT,ORDER);
  cfg->tool_order[ORDER]=0;
}

static uint8_t *record(uint8_t *sram,unsigned slot)
{
  return sram+DIARY_OPTIONS_BASE+slot*DIARY_OPTIONS_SIZE;
}

void config_diary_end(void)
{
  if (active) apply(&g_cfg,defaults,QUICK,0,0);
  bound=NULL;
  active=false;
  config_preview(false);
}

void config_diary_begin(void)
{
  config_diary_end();
  encode(defaults,QUICK,0,0,false);
  active=true;
}

void config_diary_load(uint8_t *sram,unsigned slot)
{
  config_diary_begin();
  bound=sram;
  current_slot=slot;
  const uint8_t *sum=sram+slot*0x1000+0x2f;
  apply(&g_cfg,record(sram,slot),slot,sum[0],sum[1]);
  bound_move_in=g_cfg.helper_move_in;
}

void config_diary_legacy_state(uint8_t *sram,unsigned slot)
{
  config_diary_load(sram,slot);
  bound=NULL;
}

static void write_bound_options(void)
{
  const uint8_t *sum=bound+current_slot*0x1000+0x2f;
  encode(record(bound,current_slot),current_slot,sum[0],sum[1],bound_move_in);
}

void config_diary_write(uint8_t *sram,unsigned slot)
{
  if (!active) config_diary_begin();
  bound=sram;
  current_slot=slot;
  bound_move_in=g_cfg.helper_move_in;
  write_bound_options();
}

void config_diary_snapshot(uint8_t *bytes)
{
  encode(bytes,QUICK,0,0,g_cfg.helper_move_in);
}

void config_diary_resume(const uint8_t *bytes)
{
  config_diary_begin();
  if (bytes) apply(&g_cfg,bytes,QUICK,0,0);
}

/* Keep the user's .ini as the starting point for old, unprofiled games.
 * Changes to device preferences still reach the .ini during play. */
const Config *config_device_settings(void)
{
  static Config device;
  if (!active) return &g_cfg;
  /* A night without saving must not consume the arrival in the older
   * on-disk diary when the player changes an unrelated preference. */
  if (bound) write_bound_options();
  device=g_cfg;
  apply(&device,defaults,QUICK,0,0);
  return &device;
}
