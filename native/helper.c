/* Guest house visitor. The scene lives in WRAM so quick saves resume it.
 * Hiring, weekly assignments and earned tools survive a diary save. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hm_decomp.h"
#include "hm_ram.h"
#include "hm_vars.h"
#include "farm_extension.h"
#include "native.h"
#include "mods.h"
#include "config.h"
#include "ui.h"
#include "i18n.h"
#include "textbox.h"
#include "helper.h"
#include "suitors.h"
#include "host.h"
#include "launcher.h"
#include "ppu.h"
extern Ppu *g_ppu;

enum { IDLE, OFFER, ESCORT, PORCH, ENTER, WORK, REPORT, APPROACH, BEDTIME, ASLEEP, MEET, BREAKFAST, DEPART };
enum { MILO_START=-11, MILO_STOP=104, MILO_GATE=7, MILO_MEET=136 };
enum { FIELD, EGGS, MILK, CLEAR, BRUSH_MILK, JOBS };
enum { DESK_X = 184, DESK_Y = 136, PLAYER_GAP_X = 14, PLAYER_GAP_Y = 16 };

/* Dialog input is polled separately. Consume the closing press until release. */
static bool wait_release;
/* Input comes after drawing. Hold the trip for one frame so the dialogue
 * captures Milo facing the player instead of midway through a step. */
static bool work_talk_pending;

static bool inside(void)
{
  return g_ram[HM_MAP_ID] == HM_COTTAGE_ROOM && g_ram[HM_COTTAGE_INSIDE];
}

static bool outside(void)
{
  return g_ram[HM_MAP_ID] < 4 && g_ram[HM_MAP_TILES + HM_COTTAGE_DOOR] == 0xC6;
}

/* Same shipping ledger and units as items.c. Do not set the player's
 * one-frame "shipped" flag or their held item could be counted too. */
static void ship(unsigned item)
{
  uint32_t price = hm_bus_rd8(g_ram, hm_rom_at(0x819FDE) + 2 * hm_base_item(item) + 1);
  if (item == HM_BROWN_EGG_ITEM) price += HM_BROWN_EGG_PREMIUM;
  uint32_t total = hm_rd16(g_ram, HM_SHIPPING_MONEY) + price;
  hm_wr16(g_ram, HM_SHIPPING_MONEY, (uint16_t)total);
  if (total > 65535) g_ram[HM_SHIPPING_MONEY + 2]++;
}

/* Trip state is in the quick save. Each stop is checked again on arrival:
 * a player may harvest, milk or collect eggs while the helper is walking. */
enum {
  WX = HM_HELPER_JOB + 1, WY = WX + 2, CURSOR = WY + 2,
  PHASE = CURSOR + 2, FACE, STRIDE, WAIT, CARGO, WORKED, WORK_DAY, SIDE, NEXT_X, NEXT_Y, ACTION, BRUSH_FIRST, HITS, BAG_GRASS, BAG_FEED
};
_Static_assert(BAG_FEED < 0x1FC00, "helper WRAM");
enum { LEAVE, TO_DOOR, COLLECT, DELIVER, TO_EXIT, HOME, ARRIVE, OUTSIDE_DOOR, ENTER_ROOM, IN_ROOM, EXIT_ROOM, OUT_ROOM, ENTER_HOME, DROP, FEED, FIND_OWNER, VISIT_ROOM, LEAVE_VISIT };
enum { SAID_GOODNIGHT = HM_HELPER_DONE+1, CHAT, BLOCKED, DURATION, TARGET_X, TARGET_Y, TARGET_TILE, VISITOR_X, VISITOR_Y, JUMP_LEFT, SKIPPED, PROGRESS };
_Static_assert(PROGRESS < HM_EXTRA_EVENTS, "helper daily state");
enum { HOUSE_PATH = 136, THRESHOLD = 14, DOOR_HOLD = 5 };
static void invite(int choice)
{
  g_ram[HM_HELPER_STATUS]=choice==0 ? HM_HELPER_HIRED : HM_HELPER_DECLINED;
  g_ram[HM_HELPER_STEP]=choice==0 ? ESCORT : DEPART;
  g_ram[HM_HELPER_TICK]=g_ram[SIDE]=g_ram[VISITOR_X]=0;
  if (!choice) {
    g_ram[PHASE]=g_ram[BLOCKED]=g_ram[JUMP_LEFT]=0;
    g_ram[VISITOR_X]=MILO_GATE;
    g_ram[VISITOR_Y]=FARM_GUEST_ROW;
    hm_wr16(g_ram,CURSOR,0);
    if (!g_ram[HM_SACK_STAGE])
      hm_wr16(g_ram,HM_SACK_DATE,hm_farm_day(g_ram)+1);
    textbox_reply("May I stay in the house out back, if you don't mind?");
  }
}

static bool closing(void) { return g_ram[HM_HOUR]>=17 || g_ram[HM_HOUR]<6; }
static const int dx4[] = {0,0,1,-1}, dy4[] = {1,-1,0,0};

static int room(int job) { return job == EGGS ? 0x28 : job == MILK ? 0x27 : 0; }
static int door_x(int job)
{
  return job == MILK ? 20 : 28 + (hm_livestock_expanded(g_ram) ? HM_LIVESTOCK_COOP_SHIFT / 16 : 0);
}
static int exit_y(int job) { return job == MILK ? 22 : 12; }
static void place(int x, int y)
{
  hm_wr16(g_ram, WX, x*16+8);
  hm_wr16(g_ram, WY, y*16+8);
  g_ram[JUMP_LEFT]=0;
  g_ram[NEXT_X] = x;
  g_ram[NEXT_Y] = y;
  g_ram[STRIDE] = 0;
}

static uint8_t *plot(unsigned x, unsigned y, unsigned level)
{
  int extra = hm_farm_extension_index(level,x,y);
  if (extra >= 0)
    return g_ram + (outside() ? hm_farm_live_offset(level) : hm_farm_saved_offset(level)) + extra;
  return g_ram + (outside() ? HM_MAP_TILES : HM_FARM_TILES) + y*64+x;
}

static uint32_t props(void)
{
  return hm_rd16(g_ram, HM_TILE_PROPS) | (uint32_t)g_ram[HM_TILE_PROPS_BANK] << 16;
}

/* A moving cow can straddle two cells. Approach the nearest exposed
 * side of its body, including when the trough blocks the opposite side. */
enum { FEED_DISPENSER = 2, OWNER_FRONT, OWNER_NEAR, SHIP_ABOVE, LIVESTOCK_SILL, LARGE_DEBRIS, BAG_CAPACITY = 12 };

/* The walkable recess next to each regular trough is under its timber
 * canopy. Feed from the exposed floor, one tile further into the aisle. */
static int stall_side(unsigned n)
{
  bool left=hm_livestock_expanded(g_ram) ? (n/5)&1 : n>=6;
  return left ? -1 : 1;
}

static bool at_target(int x,int y,int tx,int ty,int reach,unsigned n)
{
  if (reach==LIVESTOCK_SILL) return y==ty && (x==tx || x==tx+1);
  if (reach==SHIP_ABOVE) {
    /* Only throw down into the bin. A hen can sleep on the usual
     * square, or the player can stand there for the entire shift. */
    return (y==ty && x>=tx && x<=tx+2) ||
           (y==ty-1 && x>=tx && x<=tx+1);
  }
  if (reach==OWNER_FRONT || reach==OWNER_NEAR) {
    int dx=x*16+8-(int)hm_rd16(g_ram,HM_PLAYER_X);
    int dy=y*16+8-(int)hm_rd16(g_ram,HM_PLAYER_Y);
    int dir=g_ram[HM_PLAYER_DIRECTION]&3;
    if (reach==OWNER_FRONT)
      return dx*dx4[dir]+dy*dy4[dir]>=16 && dx*dx4[dir]+dy*dy4[dir]<=31 &&
             abs(dx*dy4[dir]-dy*dx4[dir])<=8;
    return (abs(dx)>=PLAYER_GAP_X || abs(dy)>=PLAYER_GAP_Y) &&
           abs(dx)<=24 && abs(dy)<=24 && abs(dx)+abs(dy)<=34;
  }
  if (reach && g_ram[HM_HELPER_STEP]==WORK && g_ram[PHASE]==FEED) {
    if (reach==FEED_DISPENSER) {
      /* Both rows of the chute (tile F1) dispense feed. The expanded
       * barn has a second one on the left, so search both aisles. */
      if (g_ram[HM_HELPER_JOB]==EGGS) return x==2 && (y==6 || y==7);
      if (y!=10 && y!=11) return false;
      return hm_livestock_expanded(g_ram) ? x==2 || x==HM_BARN_ROOM_TILES-3 : x==13;
    }
    /* The coop rail occupies row three. Throw from the aisle rather
     * than walking into the rail or the cow standing in its stall. */
    if (g_ram[HM_HELPER_JOB]==EGGS) {
      if (x==tx && y==ty+2) return true;
      /* If a hen is roosting in the way, toss from the adjacent opening. */
      return y==ty+2 && ((g_ram[HITS] && abs(x-tx)==1) ||
                          (g_ram[HITS]>=6 && abs(x-tx)==2));
    }
    if (n>=hm_livestock_limit(g_ram))
      return abs(x-tx)+abs(y-ty)==1 || (g_ram[HITS]>=3 && abs(x-tx)==1 && abs(y-ty)==1);
    int gap=(x-tx)*stall_side(n);
    /* Exhaust the closer feeding positions before reaching over a cow. */
    if (gap<2 || gap>3) return false;
    if (y==ty) return gap==2 || g_ram[HITS];
    /* A pair of cows can seal the whole row. Try the neighbouring
     * opening only after the straight approach has failed. */
    if (abs(y-ty)==1) return g_ram[HITS]>=gap+1;
    /* A resting cow can block both adjacent spots. Use the next
     * opening on this side of the rail, within the throw animation. */
    return g_ram[HITS]>=6 && abs(y-ty)==2;
  }
  if (reach && g_ram[HM_HELPER_STEP]==WORK && g_ram[HM_HELPER_JOB]==MILK &&
      g_ram[PHASE]==COLLECT) {
    if (n<hm_livestock_limit(g_ram)) {
      uint8_t *cow=g_ram+hm_cow_record(n);
      int ax=hm_rd16(cow,COW_X), ay=hm_rd16(cow,COW_Y);
      if (g_ram[HM_MAP_ID]==HM_BARN_MAP && ax && ay && ax/16==tx && ay/16==ty) {
        int dx=abs(x*16+8-ax), dy=abs(y*16+8-ay);
        return (dx<=25 && dy<=12) || (dx<=12 && dy<=22);
      }
    }
  }
  /* Reach a nest from the corner if a hen is standing in front. */
  if (reach && g_ram[HM_HELPER_STEP]==WORK && g_ram[HM_HELPER_JOB]==EGGS &&
      g_ram[PHASE]==COLLECT && (g_ram[HITS] || g_ram[DURATION]))
    return abs(x-tx)<=1 && abs(y-ty)<=1;
  /* One yield per stump or boulder, with all four quarters reachable. */
  if (reach==LARGE_DEBRIS)
    return abs(x-SDL_clamp(x,tx,tx+1))+abs(y-SDL_clamp(y,ty,ty+1))==1;
  return abs(x-tx)+abs(y-ty)<=reach;
}

static bool milkable(uint8_t *cow);

static bool product_position(int job,unsigned index,int *x,int *y)
{
  uint16_t px,py;
  hm_animal_home(g_ram,job==MILK,index,&px,&py);
  if (job==EGGS) {
    if (!hm_hen_egg(g_ram,index)) return false;
  } else {
    uint8_t *cow=g_ram+hm_cow_record(index);
    if (!milkable(cow)) return false;
    unsigned ax=hm_rd16(cow,COW_X), ay=hm_rd16(cow,COW_Y);
    if (g_ram[HM_MAP_ID]==HM_BARN_MAP && ax && ax<1024 && ay && ay<512) { px=ax; py=ay; }
  }
  *x=px/16;
  *y=py/16;
  return true;
}

enum { NEAREST_PRODUCT=-1, NEAREST_FEED=-2, NO_PRODUCT=0xFFFF };

static unsigned feed_stock(bool cow)
{
  if (!cow && g_ram[HM_FEED_CHICKS_N]) return HM_FEED_CHICKS_N;
  if (hm_rd16(g_ram,HM_STORED_GRASS)) return HM_STORED_GRASS;
  return cow && g_ram[HM_FEED_COW_N] ? HM_FEED_COW_N : 0;
}

static int bag_count(void) { return g_ram[BAG_GRASS]+g_ram[BAG_FEED]; }
static bool uses_sack(void) { return hm_helper_has_sack(g_ram); }

/* Return unused portions to their original stores, including when the
 * player fills a trough first, cancels the job or goes to bed early. */
void helper_return_feed(void)
{
  if (g_ram[HM_HELPER_STEP]!=WORK || !bag_count() || bag_count()>BAG_CAPACITY) return;
  unsigned store=g_ram[HM_HELPER_JOB]==MILK ? HM_FEED_COW_N : HM_FEED_CHICKS_N;
  unsigned grass=hm_rd16(g_ram,HM_STORED_GRASS)+g_ram[BAG_GRASS];
  unsigned feed=g_ram[store]+g_ram[BAG_FEED];
  if (g_ram[BAG_GRASS]) hm_wr16(g_ram,HM_STORED_GRASS,grass>999 ? 999 : grass);
  if (g_ram[BAG_FEED]) g_ram[store]=feed>99 ? 99 : feed;
  g_ram[BAG_GRASS]=g_ram[BAG_FEED]=0;
}

static unsigned hens_to_feed(void)
{
  unsigned hens=0;
  for (unsigned i=0;i<hm_chicken_slots(g_ram);i++) {
    uint8_t *h=g_ram+hm_chicken_record(i);
    if ((h[0]&9)==9 && h[CHICKEN_MAP]==HM_COOP_MAP) hens++;
  }
  return hens>g_ram[HM_CHICKENS_FED] ? hens-g_ram[HM_CHICKENS_FED] : 0;
}

/* Hens share portions. Cows have individual stalls, including maternity. */
static uint32_t empty_boxes(bool cow)
{
  if (!bag_count() && !feed_stock(cow)) return 0;
  uint32_t full=hm_feed_bits(g_ram,cow), wanted=0;
  if (cow) {
    for (unsigned i=0;i<hm_livestock_limit(g_ram);i++) {
      uint8_t *c=g_ram+hm_cow_record(i);
      if ((c[0]&9)==9 && c[COW_MAP]==HM_BARN_MAP)
        wanted|=1u<<hm_cow_trough(g_ram,i,c[0]);
    }
    return wanted & ~(full | mods_hand_fed());
  }
  return hens_to_feed() ? ((1u<<hm_livestock_limit(g_ram))-1)&~full : 0;
}

static void box_position(bool cow,unsigned n,int *x,int *y)
{
  hm_trough_position(cow,hm_livestock_expanded(g_ram),n,x,y);
  *x/=16;
  *y/=16;
}

static bool fence(unsigned tile)
{
  return tile==0xA6 || tile==HM_WOOD_FENCE_TILE || tile==HM_REINFORCED_FENCE_TILE;
}

/* Animals can idle for 256 frames before attempting a step. Allow several
 * movement cycles for a herd to clear a one-tile passage. */
static bool retry_product(bool visible)
{
  /* Keep collecting before feeding, even if a hen blocks the shipping
   * aisle for a whole idle cycle. Still bound waits for sealed nests. */
  if (++g_ram[HITS]>(visible ? 180 : 40)) return false;
  hm_wr16(g_ram,CURSOR,NO_PRODUCT);
  g_ram[WAIT]=16;
  g_ram[DURATION]=0;
  return true;
}

static bool animal_position(bool cow,unsigned i,bool farm,bool live,int map,int w,int h,int *ax,int *ay)
{
  const uint8_t *animal=g_ram+(cow ? hm_cow_record(i) : hm_chicken_record(i));
  int where=animal[cow ? COW_MAP : CHICKEN_MAP];
  if (!(animal[0]&1) || (farm ? where>=4 : where!=map)) return false;
  *ax=hm_rd16(animal,cow ? COW_X : CHICKEN_X);
  *ay=hm_rd16(animal,cow ? COW_Y : CHICKEN_Y);
  const uint8_t *slot=g_ram+hm_event_address(hm_livestock_event(cow,i));
  if (live && (slot[SLOT_IN_USE]&1) && hm_rd16(slot,SLOT_X) && hm_rd16(slot,SLOT_Y)) {
    *ax=hm_rd16(slot,SLOT_X);
    *ay=hm_rd16(slot,SLOT_Y);
  }
  if (!farm && (!live || !*ax || !*ay || *ax>=w*16 || *ay>=h*16)) {
    uint16_t x,y;
    hm_animal_home(g_ram,cow,i,&x,&y);
    *ax=x; *ay=y;
  }
  return *ax && *ay;
}

/* From the paving at y=376 the player takes 18 steps, pauses at
 * y=358 for the map animation and walks the final 12 pixels in 8 frames. */
enum { ROOM_OPEN=20, ROOM_CROSS=28, ROOM_TRIP=ROOM_CROSS+1+DOOR_HOLD, ROOM_OUT=30, ROOM_INSIDE=12 };
static int room_walk(int phase,int tick)
{
  if (phase==OUT_ROOM) return tick>=ROOM_OUT ? 0 : ROOM_OUT-tick;
  int frame=tick;
  if (frame<=18) return frame;
  if (frame<=ROOM_OPEN) return 18;
  return frame>=ROOM_CROSS ? 30 : 18+(frame-ROOM_OPEN)*3/2;
}

static int room_position(int phase,int tick,int *x,int *y)
{
  int n=phase==IN_ROOM ? ROOM_INSIDE-tick : tick;
  if (n<0) n=0;
  if (n>ROOM_INSIDE) n=ROOM_INSIDE;
  /* Centre on the mat without turning sideways or walking under the wall. */
  int lane=hm_rd16(g_ram,WX)==136 ? 1 : -1;
  *x=128+lane*(g_ram[BLOCKED] ? 8 : SDL_max(0,8-n));
  *y=exit_y(g_ram[HM_HELPER_JOB])*16+8+(n<8 ? n/2 : 4);
  return phase==IN_ROOM ? 1 : 0;
}

static bool walking_on_farm(void)
{
  int phase=g_ram[PHASE], job=g_ram[HM_HELPER_JOB];
  return g_ram[HM_HELPER_STEP]!=WORK || job==FIELD || job==CLEAR ||
         phase==TO_DOOR || phase==HOME || phase==FIND_OWNER;
}

static int work_room(void)
{
  int phase=g_ram[PHASE];
  if (phase==VISIT_ROOM || phase==LEAVE_VISIT) return g_ram[TARGET_TILE];
  return room(g_ram[HM_HELPER_JOB]);
}

static bool work_visible(int phase)
{
  if (phase==LEAVE || phase==ARRIVE) return inside();
  if (walking_on_farm() || phase==ENTER_ROOM || phase==OUT_ROOM ||
      phase==ENTER_HOME || phase==OUTSIDE_DOOR) return outside();
  return g_ram[HM_MAP_ID]==work_room();
}

/* Only an actor drawn on this map needs a full foreground mask. The
   cottage and scripted wedding sprites have their own masks in hw.c. */
bool helper_on_map(void)
{
  if (!config_helper_ready()) return false;
  int step=g_ram[HM_HELPER_STEP];
  if (step==WORK) return work_visible(g_ram[PHASE]);
  return helper_visit_active() || (outside() && (step==PORCH || step==ENTER));
}

static int background_steps(void) { return hm_livestock_expanded(g_ram) ? 6 : 4; }

unsigned helper_workroom_divisor(void)
{
  /* Indoors the player sees each walking and tool animation frame. Give
   * those frames the same in-game work time as the unattended simulation. */
  return config_helper_ready() && g_ram[HM_HELPER_STATUS]==HM_HELPER_HIRED &&
      g_ram[HM_HELPER_STEP]==WORK && work_visible(g_ram[PHASE]) ? background_steps() : 1;
}

/* A moving obstacle can enter an edge after the search. Allow a step
 * away from an overlap, never a step deeper into it. */
static bool approaching(int x,int y,int nx,int ny,int ax,int ay,int rx,int ry)
{
  return abs(nx-ax)<rx && abs(ny-ay)<ry &&
         abs(nx-ax)+abs(ny-ay)<abs(x-ax)+abs(y-ay);
}

/* Use the same footprint for wandering animals and the player's input.
 * Reserve the landing while the helper is airborne. */
static bool helper_footprint(int *x,int *y)
{
  /* Reserve the mat through the whole crossing, including the frames
   * behind the lintel. A runner can otherwise reach the trigger while
   * the helper is still stepping out. */
  int step=g_ram[HM_HELPER_STEP];
  if (outside() && (step==ENTER || step==PORCH ||
      (step==WORK && (g_ram[PHASE]==ENTER_HOME || g_ram[PHASE]==OUTSIDE_DOOR)))) {
    *x=HM_COTTAGE_X; *y=HM_COTTAGE_Y;
    return true;
  }
  if (step==ESCORT && outside()) {
    *x=hm_rd16(g_ram,WX); *y=hm_rd16(g_ram,WY);
    return true;
  }
  if (g_ram[HM_HELPER_STEP]!=WORK) return false;
  int phase=g_ram[PHASE];
  if (phase==IN_ROOM || phase==EXIT_ROOM) {
    if (g_ram[HM_MAP_ID]!=room(g_ram[HM_HELPER_JOB])) return false;
    room_position(phase,g_ram[HM_HELPER_TICK],x,y);
    return true;
  }
  if (phase==ENTER_ROOM || phase==OUT_ROOM) {
    if (!outside()) return false;
    *x=hm_rd16(g_ram,WX);
    *y=hm_rd16(g_ram,WY)-room_walk(phase,g_ram[HM_HELPER_TICK]);
    return true;
  }
  if (phase!=TO_DOOR && phase!=COLLECT && phase!=DELIVER && phase!=DROP &&
      phase!=FEED && phase!=TO_EXIT && phase!=HOME &&
      phase!=FIND_OWNER && phase!=VISIT_ROOM && phase!=LEAVE_VISIT) return false;
  if (walking_on_farm() ? !outside() : g_ram[HM_MAP_ID]!=work_room()) return false;
  *x=g_ram[JUMP_LEFT] ? g_ram[NEXT_X]*16+8 : hm_rd16(g_ram,WX);
  *y=g_ram[JUMP_LEFT] ? g_ram[NEXT_Y]*16+8 : hm_rd16(g_ram,WY);
  return true;
}

bool helper_obstacle(int *x,int *y)
{
  if (!config_helper_ready()) return false;
  if (inside() && g_ram[HM_HELPER_STATUS]==HM_HELPER_HIRED && g_ram[HM_HELPER_STEP]==IDLE) {
    *x=DESK_X; *y=DESK_Y;
    return true;
  }
  return helper_footprint(x,y);
}

static bool in_visitor_lane(int x,int y)
{
  int row=FARM_GUEST_Y;
  return (x<152 && y>=row-12 && y<row+28) || (abs(x-136)<16 && y>=372 && y<row-12);
}

static bool greeting(int step)
{
  return step==APPROACH || step==MEET || step==OFFER || step==DEPART || step==ESCORT;
}

bool helper_visit_active(void)
{
  return config_helper_ready() && outside() && greeting(g_ram[HM_HELPER_STEP]);
}

/* Keep both the walk to the gate and the return trip clear. The farmer
 * walks down from the porch before following Milo back through the gate. */
bool helper_visit_lane(int x,int y)
{
  return (x<156 && abs(y-FARM_GUEST_Y)<18) ||
         (abs(x-MILO_MEET)<18 && y>=332 && y<=FARM_GUEST_Y) ||
         hm_cottage_approach(x,y);
}

static bool farm_pet(int horse,int *x,int *y)
{
  const uint8_t *slot=g_ram+(horse ? HM_HORSE_EVENT_SLOT : HM_DOG_EVENT_SLOT);
  if (!(slot[SLOT_IN_USE]&1) || (slot[SLOT_FLAGS]&0x41)!=1 ||
      !(hm_rd16(g_ram,HM_FLAGS_68)&(horse ? 0x100 : 0x80)) ||
      (hm_rd16(g_ram,HM_GAME_STATE)&(horse ? 0x10 : 0x800)) ||
      !hm_pet_on_map(g_ram,horse)) return false;
  *x=hm_rd16(slot,SLOT_X);
  *y=hm_rd16(slot,SLOT_Y);
  return true;
}

static bool pet_in_way(int x,int y,int nx,int ny)
{
  for (int horse=0;horse<=1;horse++) {
    int ax,ay;
    if (farm_pet(horse,&ax,&ay) && approaching(x,y,nx,ny,ax,ay,horse ? 16 : 14,14)) return true;
  }
  return false;
}

static bool blocks_wanderer(int x,int y,int dx,int dy)
{
  int hx,hy;
  int step=g_ram[HM_HELPER_STEP];
  if (helper_visit_active()) {
    if (helper_visit_lane(x+dx,y+dy) && !helper_visit_lane(x,y)) return true;
    if (step!=ESCORT)
      return approaching(x,y,x+dx,y+dy,(int16_t)hm_rd16(g_ram,WX),FARM_GUEST_Y,15,14);
  }
  if (hm_inventor_scene(g_ram)) {
    /* Keep roaming animals out of the visitor's lane and the gate. */
    return in_visitor_lane(x+dx,y+dy) && !in_visitor_lane(x,y);
  }
  return helper_footprint(&hx,&hy) && approaching(x,y,x+dx,y+dy,hx,hy,15,12);
}

/* The crew are event actors, not solid map tiles. Keep their feet and
   the stroke of the saw clear in both route planning and live movement. */
static bool crew_bounds(int slot,int *x,int *y,int *radius)
{
  const uint8_t *actor=g_ram+hm_event_address(slot);
  if (!(actor[SLOT_IN_USE]&1)) return false;
  *x=hm_rd16(actor,SLOT_X);
  *y=hm_rd16(actor,SLOT_Y);
  if (!*x || !*y) return false;
  uint32_t pc=hm_rom_usa(hm_rd24(actor,SLOT_SCRIPT));
  bool saw=pc>=0xb39313 && pc<0xb3933d;
  /* Keep a full row below the blade, so the follower's hat clears it. */
  if (saw) { *x+=6; *y+=5; }
  *radius=saw ? 26 : 16;
  return true;
}

static bool obstructed(int x,int y,int nx,int ny)
{
  bool farm=walking_on_farm();
  int map=g_ram[HM_MAP_ID];
  if (farm ? !outside() : map!=work_room()) return false;
  if (farm && pet_in_way(x,y,nx,ny)) return true;
  if (farm) for (int i=9;i<=10;i++) {
    int ax,ay,radius;
    if (crew_bounds(i,&ax,&ay,&radius) && approaching(x,y,nx,ny,ax,ay,radius,19)) return true;
  }
  if (g_ram[HM_HELPER_STEP]==WORK || g_ram[HM_HELPER_STEP]==ESCORT) {
    int px=hm_rd16(g_ram,HM_PLAYER_X), py=hm_rd16(g_ram,HM_PLAYER_Y);
    int dir=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
    int ahead=hm_rd16(g_ram,HM_PLAYER_ACTION)==3 ? 33 : 0;
    /* Keep the landing clear while the player is airborne. */
    for (int i=0;i<=ahead;i++,px+=dx4[dir],py+=dy4[dir])
      if (approaching(x,y,nx,ny,px,py,PLAYER_GAP_X,PLAYER_GAP_Y)) return true;
  }
  for (int cow=0;cow<=1;cow++) {
    if (!farm && map!=(cow ? HM_BARN_MAP : HM_COOP_MAP)) continue;
    unsigned count=cow ? hm_livestock_limit(g_ram) : hm_chicken_slots(g_ram);
    for (unsigned i=0;i<count;i++) {
      int ax,ay;
      if (animal_position(cow,i,farm,true,map,16*g_ram[HM_MAP_WIDTH],32,&ax,&ay) &&
          approaching(x,y,nx,ny,ax,ay,cow ? 15 : 12,12)) return true;
    }
  }
  return false;
}

/* Scripted walks use clear ground even with crop walking enabled.
 * A0 also marks roofs. Only the opening below the farmhouse is a gate. */
static bool escort_ground(int x,int y,unsigned tile)
{
  return tile==1 || tile==2 || tile==0xA8 || tile==0xFF ||
         (tile==0xA0 && (x==7 || x==8) && y>=23 && y<=25);
}

/* Search only at tile boundaries, so changes to fences and gates take effect
 * on the next step. Walk between rows of plants without trampling them. */
static bool search_route(int x, int y, int tx, int ty, int reach, bool farm, bool avoid_player, bool jumps)
{
  enum { SIZE = HM_FARM_MAX_COLS * HM_FARM_MAX_ROWS };
  static int16_t prev[SIZE], queue[SIZE];
  unsigned level = hm_farm_extension_active(g_ram);
  int map=farm ? 0 : work_room();
  bool live=farm ? outside() : g_ram[HM_MAP_ID]==map;
  uint32_t properties=props();
  if (!live) {
    if (farm) level=hm_prepare_farm_extension(g_ram);
    uint32_t table=hm_rom_at(0x82B294)+map*3;
    properties=hm_bus_rd16(g_ram,table) | (uint32_t)hm_bus_rd8(g_ram,table+2)<<16;
  }
  int w=farm ? hm_farm_cols(level) : !hm_livestock_expanded(g_ram) ||
        (map!=HM_COOP_MAP && map!=HM_BARN_MAP) ? 16 :
        map==HM_BARN_MAP ? HM_BARN_ROOM_TILES : HM_COOP_ROOM_TILES;
  int h=farm ? hm_farm_rows(level) : map==HM_BARN_MAP ? 32 : 16;
  if (w < 1 || h < 1 || w*h > SIZE || x >= w || y >= h) return false;
  /* The first reachable work position in this breadth-first search
   * minimizes walking distance, even when pens split the aisle. */
  struct { int x,y; unsigned index; } targets[HM_LIVESTOCK_LIMIT+HM_BARN_MATERNITY_STALLS];
  int count_targets=0;
  if (reach==NEAREST_FEED) {
    bool cow=map==HM_BARN_MAP;
    uint32_t mask=empty_boxes(cow);
    for (unsigned i=0;mask;i++,mask>>=1) {
      if (!(mask&1)) continue;
      box_position(cow,i,&targets[count_targets].x,&targets[count_targets].y);
      targets[count_targets++].index=i;
    }
    if (!count_targets) return false;
  } else if (reach==NEAREST_PRODUCT) {
    int job=g_ram[HM_HELPER_JOB];
    unsigned limit=job==EGGS ? hm_chicken_slots(g_ram) : hm_livestock_limit(g_ram);
    for (unsigned i=0;i<limit;i++)
      if (product_position(job,i,&targets[count_targets].x,&targets[count_targets].y))
        targets[count_targets++].index=i;
    if (!count_targets) return false;
  }
  memset(prev, -1, w*h*sizeof *prev);
  if (avoid_player && live) {
    int px=hm_rd16(g_ram,HM_PLAYER_X), py=hm_rd16(g_ram,HM_PLAYER_Y);
    for (int row=py/16-1;row<=py/16+1;row++)
      for (int col=px/16-1;col<=px/16+1;col++)
        if (row>=0 && row<h && col>=0 && col<w &&
            abs(col*16+8-px)<PLAYER_GAP_X && abs(row*16+8-py)<PLAYER_GAP_Y)
          prev[row*w+col]=-2;
  }
  if (farm) {
    /* The top row of the cottage is a pass-behind tile (A0). Keep the
     * path on the ground even on the saved farm and on jump landings.
     * A worker saved behind the roof can still step north out of it. */
    for (int row=HM_COTTAGE_ROW;row<HM_COTTAGE_ROW+HM_COTTAGE_H;row++)
      for (int col=HM_COTTAGE_COL;col<HM_COTTAGE_COL+HM_COTTAGE_W;col++)
        prev[row*w+col]=-2;
    for (int horse=0;live && horse<=1;horse++) {
      int ax,ay;
      if (!farm_pet(horse,&ax,&ay)) continue;
      for (int row=ay/16-1;row<=ay/16+1;row++)
        for (int col=ax/16-1;col<=ax/16+1;col++)
          if (row>=0 && row<h && col>=0 && col<w &&
              abs(col*16+8-ax)<(horse ? 16 : 14) && abs(row*16+8-ay)<14)
            prev[row*w+col]=-2;
    }
  }
  if (farm && live) for (int i=9;i<=10;i++) {
    int ax,ay,radius;
    if (!crew_bounds(i,&ax,&ay,&radius)) continue;
    for (int row=ay/16-1;row<=ay/16+1;row++)
      for (int col=ax/16-2;col<=ax/16+2;col++)
        if (row>=0 && row<h && col>=0 && col<w &&
            abs(col*16+8-ax)<radius && abs(row*16+8-ay)<19)
          prev[row*w+col]=-2;
  }
  /* Do not double back into the follower when a chicken changes lanes. */
  if (farm && g_ram[HM_HELPER_STEP]==ESCORT && g_ram[PHASE] && g_ram[SIDE]<=4) {
    int col=g_ram[VISITOR_X], row=g_ram[VISITOR_Y];
    unsigned trail=hm_rd16(g_ram,CURSOR);
    for (unsigned i=0;i<g_ram[SIDE];i++,trail>>=2) {
      if (col>=0 && col<w && row>=0 && row<h) prev[row*w+col]=-2;
      col+=dx4[trail&3]; row+=dy4[trail&3];
    }
  }
  /* Mark animal footprints once per search. Off-screen rooms use the
   * saved positions, or the stall if placement is still pending. */
  for (int cow=0;cow<=1;cow++) {
    if (!farm && map!=room(cow ? MILK : EGGS)) continue;
    unsigned count=cow ? hm_livestock_limit(g_ram) : hm_chicken_slots(g_ram);
    for (unsigned i=0;i<count;i++) {
      int ax,ay;
      if (!animal_position(cow,i,farm,live,map,w,h,&ax,&ay)) continue;
      int radius=cow ? 15 : 12;
      for (int row=ay/16-1;row<=ay/16+1;row++)
        for (int col=ax/16-1;col<=ax/16+1;col++)
          if (row>=0 && row<h && col>=0 && col<w &&
              abs(col*16+8-ax)<radius && abs(row*16+8-ay)<12)
            prev[row*w+col]=-2;
    }
  }
  int start = y*w+x, tail = 1;
  queue[0] = prev[start] = start;
  for (int head=0; head<tail; head++) {
    int cur = queue[head], cx = cur%w, cy = cur/w;
    bool found=false;
    if (reach==NEAREST_PRODUCT || reach==NEAREST_FEED) {
      for (int k=0;k<count_targets;k++) {
        int fx=targets[k].x, fy=targets[k].y;
        unsigned stall=targets[k].index;
        if (!at_target(cx,cy,fx,fy,1,stall)) {
          /* Don't cross to the far aisle just because a cow is standing
           * at the rail. Toss from the next clear spot on the same side. */
          if (reach!=NEAREST_FEED || map!=HM_BARN_MAP || stall>=hm_livestock_limit(g_ram)) continue;
          int step=stall_side(stall);
          if (cy!=fy || cx!=fx+3*step || prev[fy*w+fx+2*step]!=-2) continue;
          if (!g_ram[HITS]) g_ram[HITS]=1;
        }
        hm_wr16(g_ram,CURSOR,stall);
        found=true;
        break;
      }
    } else found=at_target(cx,cy,tx,ty,reach,hm_rd16(g_ram,CURSOR));
    if (found) {
      while (prev[cur] != start) cur = prev[cur];
      g_ram[NEXT_X] = cur%w;
      g_ram[NEXT_Y] = cur/w;
      return true;
    }
    for (int d=0; d<4; d++) {
      int nx = cx+dx4[d], ny = cy+dy4[d], next = ny*w+nx;
      if (nx<0 || ny<0 || nx>=w || ny>=h || prev[next]!=-1) continue;
      unsigned tile=farm ? *plot(nx,ny,level) :
        live ? g_ram[HM_MAP_TILES+ny*16*g_ram[HM_MAP_WIDTH]+nx] :
               hm_livestock_room_tile(g_ram,map,nx,ny);
      bool crossing=farm && nx==HM_COTTAGE_LANE && ny==HM_COTTAGE_FENCE_ROW &&
                    !dx4[d] && (tile==HM_WOOD_FENCE_TILE || tile==HM_REINFORCED_FENCE_TILE);
      if (farm && !crossing && (g_ram[HM_HELPER_STEP]==ESCORT || g_ram[HM_HELPER_STEP]==APPROACH ||
                   g_ram[HM_HELPER_STEP]==IDLE) && !escort_ground(nx,ny,tile)) continue;
      /* A jump is a straight two-cell edge, never a turn on top of a
       * fence. Validate the landing just like a normal walking step. */
      if (farm && fence(tile)) {
        if (!jumps && !crossing) continue;
        nx+=dx4[d]; ny+=dy4[d]; next=ny*w+nx;
        if (nx<0 || ny<0 || nx>=w || ny>=h || prev[next]!=-1) continue;
        tile=*plot(nx,ny,level);
        if (fence(tile) || (crossing && !escort_ground(nx,ny,tile))) continue;
      }
      /* Test the whole landing footprint, including jumps next to the shed. */
      if (farm && g_hm_big_shed && (hm_shed_side(nx*16+2,ny*16+8) ||
                                    hm_shed_side(nx*16+14,ny*16+8))) continue;
      if ((tile>=0xC0 && tile<=0xCF) || (hm_bus_rd8(g_ram,properties+tile*4+2)&31)) {
        if (!farm || tile<0x1E || tile>=0x70 || !g_cfg.walk_crops) continue;
      }
      prev[next] = cur;
      queue[tail++] = next;
    }
  }
  return false;
}

static bool find_route(int x, int y, int tx, int ty, int reach, bool farm, bool avoid_player)
{
  /* A fence shortcut must not win over an open gate. If the player
   * temporarily occupies the only aisle, wait for it to clear instead
   * of jumping back and forth as they move. */
  if (farm && g_ram[HM_HELPER_STEP]==WORK &&
      (g_ram[PHASE]==TO_DOOR || g_ram[PHASE]==HOME || g_ram[PHASE]==FIND_OWNER)) {
    if (search_route(x,y,tx,ty,reach,true,avoid_player,false)) return true;
    if (avoid_player && search_route(x,y,tx,ty,reach,true,false,false)) return false;
  }
  return search_route(x,y,tx,ty,reach,farm,avoid_player,true);
}

static bool route(int x, int y, int tx, int ty, int reach, bool farm)
{
  return find_route(x,y,tx,ty,reach,farm,false);
}

static int facing(int dx, int dy)
{
  return dx ? (dx>0 ? 2 : 3) : (dy<0 ? 1 : 0);
}

static bool walk(int tx, int ty, int reach)
{
  int x = hm_rd16(g_ram,WX), y = hm_rd16(g_ram,WY);
  if (!g_ram[JUMP_LEFT] && x%16==8 && y%16==8) {
    g_ram[BLOCKED]=0;
    int dx = tx-x/16, dy = ty-y/16;
    if (at_target(x/16,y/16,tx,ty,reach,hm_rd16(g_ram,CURSOR))) {
      if (reach && g_ram[HM_HELPER_STEP]==WORK && g_ram[HM_HELPER_JOB]==MILK &&
          g_ram[PHASE]==COLLECT && hm_rd16(g_ram,CURSOR)<hm_livestock_limit(g_ram)) {
        uint8_t *cow=g_ram+hm_cow_record(hm_rd16(g_ram,CURSOR));
        if (g_ram[HM_MAP_ID]==HM_BARN_MAP && hm_rd16(cow,COW_X) && hm_rd16(cow,COW_Y)) {
          dx=hm_rd16(cow,COW_X)-x;
          dy=hm_rd16(cow,COW_Y)-y;
          if (abs(dy)>abs(dx)) dx=0;
        }
      }
      if (reach==LARGE_DEBRIS) {
        dx=SDL_clamp(x/16,tx,tx+1)-x/16;
        dy=SDL_clamp(y/16,ty,ty+1)-y/16;
      }
      g_ram[FACE] = facing(dx,dy);
      g_ram[STRIDE] = 0;
      return true;
    }
    bool farm=walking_on_farm();
    /* Detour around the player on the front path. A player blocking the
     * only exit is temporary, so wait there instead of cancelling the job. */
    bool passing=g_ram[HM_HELPER_STEP]==WORK || g_ram[HM_HELPER_STEP]==ESCORT;
    if (!find_route(x/16,y/16,tx,ty,reach,farm,passing)) {
      if (g_ram[HM_HELPER_STEP]==WORK && !reach && route(x/16,y/16,tx,ty,reach,farm)) {
        g_ram[STRIDE]=0;
        return false;
      }
      /* An enclosed plot must not trap the helper for the rest of the day. */
      g_ram[STRIDE]=0;
      g_ram[BLOCKED]=1;
      return false;
    }
  }
  int distance=abs(g_ram[NEXT_X]*16+8-x)+abs(g_ram[NEXT_Y]*16+8-y);
  if (distance==32) {
    if (obstructed(x,y,g_ram[NEXT_X]*16+8,g_ram[NEXT_Y]*16+8)) {
      g_ram[STRIDE]=0;
      return false;
    }
    g_ram[JUMP_LEFT]=32;
  }
  int d = facing(g_ram[NEXT_X]*16+8-x,g_ram[NEXT_Y]*16+8-y);
  if (!g_ram[JUMP_LEFT] && obstructed(x,y,x+dx4[d],y+dy4[d])) {
    g_ram[STRIDE]=0;
    if (distance<16) {
      g_ram[NEXT_X]-=dx4[d];
      g_ram[NEXT_Y]-=dy4[d];
    }
    return false;
  }
  if (g_ram[JUMP_LEFT]) g_ram[JUMP_LEFT]--;
  g_ram[FACE] = d;
  g_ram[STRIDE]=g_ram[STRIDE]%64+1;
  hm_wr16(g_ram,WX,x+dx4[d]);
  hm_wr16(g_ram,WY,y+dy4[d]);
  return false;
}

static void redraw(const HmRegs *regs, int x, int y, uint8_t tile)
{
  HmRegs r = *regs;
  r.d = 0;
  r.a = hm_bus_rd8(g_ram,props()+tile*4);
  r.x = 16*x+8;
  r.y = 16*y+8;
  hm_ChangeMapTile(g_ram,&r);
}

static bool farm_job(int job) { return job==FIELD || job==CLEAR; }

/* The originals may be out on loan. Remember completed upgrades even when
 * their tools temporarily leave the player's inventory. */
static void sync_tools(void)
{
  unsigned earned = g_ram[HM_SHED_ITEMS+2]&31;
  for (unsigned i=0;i<5;i++) {
    unsigned id=0x11+i;
    if (g_ram[HM_TOOL_SELECTED]==id || g_ram[HM_TOOL_BACKPACK]==id) earned|=1u<<i;
    for (unsigned k=0;k<9;k++)
      if (g_hm_bag[k]==(0x80|id)) earned|=1u<<i;
  }
  g_ram[HM_HELPER_TOOLS] |= earned;
}

static int tool_id(int tool)
{
  int bit = tool==0x10 ? 4 : tool-1;
  if (bit>=0 && bit<5 && (g_ram[HM_HELPER_TOOLS]&(1<<bit))) return 0x11+bit;
  return tool;
}

static int debris(int x, int y, unsigned level)
{
  int t=*plot(x,y,level);
  if (t==3) return 1;
  if (t==4) return 3;
  if (t!=9 && t!=13) return 0;
  /* Only the top left quarter owns the yield. Never erase a neighbouring
   * player tile if an event or a building has replaced part of the object. */
  if (*plot(x+1,y,level)!=t+1 || *plot(x,y+1,level)!=t+2 ||
      *plot(x+1,y+1,level)!=t+3) return 0;
  return t==9 ? 4 : 3;
}

/* Same effect sprites as toolused.c. These are cosmetic, never pickable
 * objects. Keep a whole sickle sweep independent of the farmer's actions. */
enum { CUT_GRASS=0xb7, CUT_STUMP=0xb8, BREAK_ROCK=0xc8, BREAK_BOULDER=0xc9, CHIP=0xcb };
typedef struct { int x,y,id,age; } ToolEffect;
static ToolEffect tool_effects[9];

static void tool_effect(int x,int y,int id)
{
  ToolEffect *oldest=tool_effects;
  for (int i=0;i<9;i++) {
    if (!tool_effects[i].id) { oldest=tool_effects+i; break; }
    if (tool_effects[i].age>oldest->age) oldest=tool_effects+i;
  }
  *oldest=(ToolEffect){x,y,id,0};
}

static void clear_debris(const HmRegs *regs,int x,int y,unsigned level,int tool,bool visible)
{
  bool big=*plot(x,y,level)>=9;
  for (int j=0;j<=(int)big;j++)
    for (int i=0;i<=(int)big;i++)
      *plot(x+i,y+j,level)=2;
  if (visible) {
    HmRegs r=*regs;
    r.d=0; r.x=x*16+8; r.y=y*16+8;
    r.a=big ? 0x0D : 0x0E;
    hm_ChangeMapTile(g_ram,&r);
    int offset=big ? 16 : 8;
    tool_effect(x*16+offset,y*16+offset,tool==1 ? CUT_GRASS :
                tool==4 ? CUT_STUMP : big ? BREAK_BOULDER : BREAK_ROCK);
  }
  if (tool==1) return;
  unsigned at = tool==4 ? HM_STORED_WOOD : HM_STORED_STONE;
  unsigned total=hm_rd16(g_ram,at)+(big ? 6 : 1);
  hm_wr16(g_ram,at,total>HM_STOCK_MAX ? HM_STOCK_MAX : total);
}

static unsigned crop_counter(int t)
{
  if (g_ram[HM_SEASON]>=2) return 0;
  switch (t & 0xFE) {
    case 0x38: return HM_SHIPPED_TOMATOES;
    case 0x52: return HM_SHIPPED_CORN;
    case 0x60: return HM_SHIPPED_POTATOES;
    case 0x6E: return HM_SHIPPED_TURNIPS;
    default: return 0;
  }
}

static bool milkable(uint8_t *cow)
{
  return cow[COW_MAP]==0x27 && (cow[0]&0x79)==9 && !(cow[COW_DAILY]&2);
}

/* Animation IDs from toolanim.c and playerstate.c. */
static int job_pose(int job,int tool,int face)
{
  if (job==MILK) return 0x78+face;
  if (job==EGGS || !tool) return 0x10+face;
  switch (tool) {
    case 1: return 0x50+face;
    case 3: return 0x58+face;
    case 4: return 0x5C+face;
    case 0x11: return 0x48;
    case 0x13: return 0x84+face;
    case 0x14: return 0x80+face;
    case 0x15: return 0x47;
    default: return 0x68+face;
  }
}

static void play_action(int pose)
{
  g_ram[ACTION]=pose;
  /* Gold sickle and sprinkler stay on the last frame for nine
     single-tile updates, as in hm_UseToolInHand. */
  int extra=(pose==0x47 || pose==0x48) ? 8 : 0;
  g_ram[WAIT]=g_ram[DURATION]=mods_helper_duration(pose)+extra;
  g_ram[STRIDE]=0;
}

static bool dry_crop(uint8_t tile)
{
  return tile>=0x1e && tile<0x70 && !(tile&1) && !crop_counter(tile);
}

static bool player_working_at(int x,int y)
{
  unsigned action=hm_rd16(g_ram,HM_PLAYER_ACTION);
  return action>=4 && action!=9 && hm_rd16(g_ram,HM_TILE_IN_FRONT_X)/16==x &&
         hm_rd16(g_ram,HM_TILE_IN_FRONT_Y)/16==y;
}

/* In player state 0A the sound plays at 24, but the tile changes only
 * after the sprite list finishes. WAIT includes the held square steps.
 * Use that same clock for all directions, including off-screen work. */
static void field_contact(const HmRegs *regs,int job,bool visible)
{
  int pose=g_ram[ACTION];
  int x=g_ram[TARGET_X],y=g_ram[TARGET_Y];
  int cx=hm_rd16(g_ram,WX)/16, cy=hm_rd16(g_ram,WY)/16;
  bool area=pose==0x48 || pose==0x47;
  if (area) {
    if (g_ram[WAIT]>9) return;
    uint32_t at=hm_rom_at(0x8292FA)+4*(9-g_ram[WAIT]);
    x=cx+(int16_t)hm_bus_rd16(g_ram,at);
    y=cy+(int16_t)hm_bus_rd16(g_ram,at+2);
  } else if (pose<0x47 || g_ram[WAIT]!=1) return;
  unsigned level=visible ? hm_farm_extension_active(g_ram) : hm_prepare_farm_extension(g_ram);
  if (x<2 || x+2>=hm_farm_cols(level) || y<3 || y+4>=hm_farm_rows(level)) return;
  uint8_t *tile=plot(x,y,level);
  bool primary=x==g_ram[TARGET_X] && y==g_ram[TARGET_Y];
  if ((primary && *tile!=g_ram[TARGET_TILE]) || (visible && player_working_at(x,y))) return;
  if (job==CLEAR) {
    int tool=debris(x,y,level);
    /* Recheck the material on the last frame. A new object in the
       middle of a sweep must never turn a sickle into a hammer. */
    int expected=pose==0x48 || (pose>=0x50 && pose<=0x53) ? 1 :
                 (pose>=0x58 && pose<=0x5b) || (pose>=0x84 && pose<=0x87) ? 3 :
                 (pose>=0x5c && pose<=0x5f) || (pose>=0x80 && pose<=0x83) ? 4 : 0;
    if (!tool || tool!=expected) return;
    if (*tile>=9) {
      if (visible && (player_working_at(x+1,y) || player_working_at(x,y+1) ||
                      player_working_at(x+1,y+1))) return;
      if (pose<0x80 && ++g_ram[HITS]<6) {
        if (visible) tool_effect(SDL_clamp(cx,x,x+1)*16+8,SDL_clamp(cy,y,y+1)*16+8,CHIP);
        return;
      }
    }
    clear_debris(regs,x,y,level,tool,visible);
    if (primary) g_ram[HITS]=0;
  } else if (job==FIELD && dry_crop(*tile)) {
    ++*tile;
    if (visible) redraw(regs,x,y,*tile);
  } else return;
  if (primary) hm_wr16(g_ram,CURSOR,hm_rd16(g_ram,CURSOR)+1);
  g_ram[WORKED]=g_ram[PROGRESS]=1;
}

static void collect(const HmRegs *regs, int job, bool visible)
{
  unsigned level = farm_job(job) ? (outside() ? hm_farm_extension_active(g_ram) : hm_prepare_farm_extension(g_ram)) : 0;
  unsigned cols = hm_farm_cols(level);
  /* Field tools already acted on their contact frame. Pickups and animal
   * care still resolve at the end of the player's animation. */
  if (farm_job(job) && g_ram[ACTION]>=0x47) g_ram[DURATION]=0;
  unsigned count = farm_job(job) ? cols*hm_farm_rows(level) :
                   job==EGGS ? hm_chicken_slots(g_ram) : hm_livestock_limit(g_ram);
  if (!farm_job(job) && hm_rd16(g_ram,CURSOR)==NO_PRODUCT) {
    if (!find_route(hm_rd16(g_ram,WX)/16,hm_rd16(g_ram,WY)/16,0,0,NEAREST_PRODUCT,false,true)) {
      /* A moving herd can temporarily cut off an entire row. Retry only
       * while there is still a product, and bound waits for closed pens. */
      for (unsigned i=0;i<count;i++) {
        int x,y;
        if (!product_position(job,i,&x,&y)) continue;
        if (retry_product(visible)) return;
        break;
      }
      g_ram[PHASE]=TO_EXIT;
      return;
    }
  }
  for (unsigned i=hm_rd16(g_ram,CURSOR); i<count; i++) {
    int x,y;
    uint8_t *tile = NULL, *cow = NULL;
    int tool = 0;
    if (farm_job(job)) {
      x = i%cols; y = i/cols;
      /* Borders contain scenery bytes which can look like plant stages. */
      if (x<2 || x+2>=cols || y<3 || y+4>=hm_farm_rows(level)) continue;
      tile = plot(x,y,level);
      if (job==CLEAR) {
        tool=debris(x,y,level);
        if (!tool) continue;
      } else if (!dry_crop(*tile) && !crop_counter(*tile)) continue;
    } else {
      if (!product_position(job,i,&x,&y)) {
        hm_wr16(g_ram,CURSOR,NO_PRODUCT);
        g_ram[DURATION]=0;
        return;
      }
      if (job==MILK) cow=g_ram+hm_cow_record(i);
    }
    if (hm_rd16(g_ram,CURSOR)!=i || g_ram[TARGET_X]!=x || g_ram[TARGET_Y]!=y ||
        (tile && *tile!=g_ram[TARGET_TILE])) {
      if (farm_job(job) || hm_rd16(g_ram,CURSOR)!=i) g_ram[HITS]=0;
      g_ram[DURATION]=0;
    }
    hm_wr16(g_ram,CURSOR,i);
    if (!walk(x,y,job==CLEAR && *tile>=9 ? LARGE_DEBRIS : 1)) {
      if (g_ram[BLOCKED]) {
        /* A cow turning at the stall entrance can briefly close the aisle. */
        if (!farm_job(job) && retry_product(visible)) return;
        if (farm_job(job)) {
          g_ram[SKIPPED]=1;
          hm_wr16(g_ram,CURSOR,i+1);
        }
        else g_ram[PHASE]=TO_EXIT;
        g_ram[HITS]=g_ram[DURATION]=0;
      }
      return;
    }
    /* Don't compete with the player picking up this tile. Idle animations
     * (including action 9) must not stall the whole job. */
    if (visible && player_working_at(x,y)) return;
    if (job==CLEAR || !g_ram[DURATION]) {
      if (closing()) { g_ram[PHASE]=farm_job(job) ? HOME : TO_EXIT; return; }
      /* Do not take a product if the shipping box cannot be reached. */
      if ((job==EGGS || job==MILK || (job==FIELD && crop_counter(*tile))) &&
          !route(hm_rd16(g_ram,WX)/16,hm_rd16(g_ram,WY)/16,
                 job==FIELD ? 8 : 1,job==FIELD ? 28 : exit_y(job)-2,job==FIELD ? 0 : SHIP_ABOVE,job==FIELD)) {
        if (farm_job(job)) {
          g_ram[SKIPPED]=1;
          hm_wr16(g_ram,CURSOR,i+1);
        }
        else if (!retry_product(visible)) g_ram[PHASE]=TO_EXIT;
        return;
      }
      if (!farm_job(job)) g_ram[HITS]=0;
      g_ram[TARGET_X]=x; g_ram[TARGET_Y]=y;
      g_ram[TARGET_TILE]=tile ? *tile : 0;
      int equipped=job==CLEAR ? tool_id(tool) : job==FIELD && !crop_counter(*tile) ? tool_id(0x10) : 0;
      if (cow && g_ram[BRUSH_FIRST] && !(cow[COW_DAILY]&1))
        play_action(0x64+g_ram[FACE]);
      else play_action(job_pose(job,equipped,g_ram[FACE]));
      return;
    }
    g_ram[DURATION]=0;
    unsigned item = 0;
    if (job==FIELD) {
      unsigned counter = crop_counter(*tile);
      if (counter) {
        item = hm_bus_rd8(g_ram,PICK_UP_ITEMS+4*(*tile)+g_ram[HM_SEASON]);
        hm_wr16(g_ram,counter,hm_rd16(g_ram,counter)+1);
        *tile = *tile<0x60 ? (*tile&0xFE)-6 : 7;
      }
      if (*tile>=0x1E) *tile |= 1;
      if (visible) redraw(regs,x,y,*tile);
    } else if (job==EGGS) {
      hm_set_hen_egg(g_ram,i,false);
      item = g_ram[hm_chicken_record(i)+CHICKEN_BREED]==HM_ISA_BROWN ? HM_BROWN_EGG_ITEM : HM_EGG_ITEM;
      if (visible) redraw(regs,x,y,0x2E);
    } else {
      if (g_ram[ACTION]>=0x64 && g_ram[ACTION]<=0x67) {
        if (!(cow[COW_DAILY]&1)) {
          cow[COW_DAILY]|=1;
          int h=cow[COW_HAPPINESS]+3;
          cow[COW_HAPPINESS]=h>255 ? 255 : h;
        }
        return;
      }
      cow[COW_DAILY] |= 2;
      int h = cow[COW_HAPPINESS];
      item = h<0x60 ? 0x15 : h<0xC0 ? 0x16 : 0x17;
    }
    if (item) {
      g_ram[CARGO]=item;
      g_ram[PHASE]=DELIVER;
      if (job==MILK) play_action(0x10+g_ram[FACE]);
    }
    g_ram[WORKED]=1;
    if (farm_job(job)) g_ram[PROGRESS]=1;
    hm_wr16(g_ram,CURSOR,farm_job(job) ? i+1 : NO_PRODUCT);
    return;
  }
  g_ram[DURATION]=0;
  /* A harvested crop or cleared stump can open the route to earlier tiles. */
  if (farm_job(job) && g_ram[SKIPPED] && g_ram[PROGRESS] && !closing()) {
    g_ram[SKIPPED]=g_ram[PROGRESS]=0;
    hm_wr16(g_ram,CURSOR,0);
    return;
  }
  g_ram[PHASE]=farm_job(job) ? HOME : TO_EXIT;
}

/* The tile update reaches the screen one frame after the feed counter. */
static int landed_hay=NO_PRODUCT;

/* Recheck after the animation. The player or spouse can fill this box
 * while the helper is approaching it. Never spend a second portion. */
static void feed(const HmRegs *regs,bool cow,bool visible)
{
  /* Older saves could have an entire load without owning a bag.
     Keep one portion in hand and put the rest back. */
  if (!uses_sack() && bag_count()>1 && bag_count()<=BAG_CAPACITY) {
    unsigned held=g_ram[BAG_GRASS] ? BAG_GRASS : BAG_FEED;
    g_ram[held]--;
    helper_return_feed();
    g_ram[held]=1;
  }
  unsigned n=hm_rd16(g_ram,CURSOR);
  uint32_t mask=empty_boxes(cow);
  if (!g_ram[DURATION] && (closing() || !mask)) {
    g_ram[PHASE]=TO_EXIT;
    return;
  }
  if (!bag_count()) {
    if (!mask || closing()) {
      g_ram[DURATION]=0;
      g_ram[PHASE]=TO_EXIT;
      return;
    }
    if (!walk(0,0,FEED_DISPENSER)) {
      if (g_ram[BLOCKED] && !retry_product(visible)) g_ram[PHASE]=TO_EXIT;
      return;
    }
    g_ram[FACE]=hm_rd16(g_ram,WX)/16==2 ? 3 : 2;
    if (!g_ram[DURATION]) { play_action(0x10+g_ram[FACE]); return; }
    g_ram[DURATION]=g_ram[HITS]=0;
    hm_wr16(g_ram,CURSOR,NO_PRODUCT);
    unsigned needed=cow ? BAG_CAPACITY : hens_to_feed();
    if (!uses_sack()) needed=1;
    for (; mask && needed && bag_count()<BAG_CAPACITY; mask&=mask-1, --needed) {
      unsigned stock=feed_stock(cow);
      if (!stock) break;
      if (stock==HM_STORED_GRASS) {
        hm_wr16(g_ram,stock,hm_rd16(g_ram,stock)-1);
        ++g_ram[BAG_GRASS];
      } else {
        --g_ram[stock];
        ++g_ram[BAG_FEED];
      }
    }
    return;
  }
  /* Re-evaluate a long route at intersections. A cow may have moved
   * away from a nearer trough since the last portion was delivered. */
  if (!g_ram[DURATION] && hm_rd16(g_ram,WX)%16==8 && hm_rd16(g_ram,WY)%16==8)
    n=NO_PRODUCT;
  if (n>=32 || !(mask & (1u<<n))) {
    g_ram[DURATION]=0;
    if (!find_route(hm_rd16(g_ram,WX)/16,hm_rd16(g_ram,WY)/16,0,0,NEAREST_FEED,false,true)) {
      if (!mask || !retry_product(visible)) g_ram[PHASE]=TO_EXIT;
      return;
    }
    n=hm_rd16(g_ram,CURSOR);
  }
  int x,y;
  box_position(cow,n,&x,&y);
  if (!walk(x,y,1)) {
    if (g_ram[BLOCKED] && !retry_product(visible)) g_ram[PHASE]=TO_EXIT;
    return;
  }
  if (!g_ram[DURATION]) {
    if (!cow) g_ram[FACE]=1;
    play_action(0x1C+g_ram[FACE]);
    return;
  }
  g_ram[DURATION]=g_ram[HITS]=0;
  hm_wr16(g_ram,CURSOR,NO_PRODUCT);
  if (!hm_fill_trough(g_ram,cow,n)) return;
  if (!g_ram[WORKED]) g_ram[WORKED]=2;
  if (g_ram[BAG_GRASS] && (cow || !g_ram[BAG_FEED])) --g_ram[BAG_GRASS];
  else --g_ram[BAG_FEED];
  if (visible) {
    HmRegs r=*regs;
    if (!uses_sack()) landed_hay=n;
    r.d=0; r.x=x*16+8; r.y=y*16+8; r.a=0x99;
    hm_ChangeMapTile(g_ram,&r);
  }
}

static bool start_scheduled_job(void);

static bool player_at_cottage_door(void)
{
  return outside() && (g_ram[HM_COTTAGE_INSIDE] ||
         (abs((int)hm_rd16(g_ram,HM_PLAYER_X)-HM_COTTAGE_X)<PLAYER_GAP_X &&
          abs((int)hm_rd16(g_ram,HM_PLAYER_Y)-HM_COTTAGE_Y)<PLAYER_GAP_Y));
}

static int house_position(int distance,int *x,int *y);
static void begin_meal(int step)
{
  g_ram[HM_HELPER_STEP]=step;
  g_ram[HM_HELPER_TICK]=g_ram[WAIT]=0;
  /* The three farmhouse eating animations include their own food. */
  g_ram[ACTION]=0x30+(g_ram[HM_DAY]+(step==BEDTIME))%3;
}

/* Fixed indoor paths still have to yield to the player. Keep the current
 * frame until the next step is free, including on the return trip. */
static bool indoor_blocked(int (*position)(int,int *,int *),int from,int to)
{
  if (!inside()) return false;
  int x,y,nx,ny;
  position(from,&x,&y);
  position(to,&nx,&ny);
  return approaching(x,y,nx,ny,hm_rd16(g_ram,HM_PLAYER_X),hm_rd16(g_ram,HM_PLAYER_Y),PLAYER_GAP_X,PLAYER_GAP_Y);
}

/* A cow can occupy one half of the barn mat. Keep the chosen side for
 * the whole crossing if centering would put Milo on top of it. */
static void start_room_crossing(int phase)
{
  int x=hm_rd16(g_ram,WX), y=hm_rd16(g_ram,WY);
  g_ram[BLOCKED]=g_ram[HM_HELPER_JOB]==MILK && obstructed(x,y,128,y+4);
  g_ram[PHASE]=phase;
}

static bool livestock_door_blocked(int phase,int tick)
{
  if (phase==IN_ROOM || phase==EXIT_ROOM) {
    if (g_ram[HM_MAP_ID]!=room(g_ram[HM_HELPER_JOB])) return false;
    int x,y,nx,ny;
    room_position(phase,tick,&x,&y);
    room_position(phase,tick+1,&nx,&ny);
    return obstructed(x,y,nx,ny);
  }
  if (!outside()) return false;
  int x=hm_rd16(g_ram,WX), y=hm_rd16(g_ram,WY);
  int py=hm_rd16(g_ram,HM_PLAYER_Y);
  if (abs(x-(int)hm_rd16(g_ram,HM_PLAYER_X))>=PLAYER_GAP_X) return false;
  int from=y-room_walk(phase,tick), to=y-room_walk(phase,tick+1);
  return abs(to-py)<PLAYER_GAP_Y && abs(to-py)<abs(from-py);
}

static void report_sick_cows(void)
{
  unsigned sick=hm_sick_cows_in_barn(g_ram);
  if (!sick) return;
  int hour=g_ram[HM_HOUR];
  const char *greeting=hour<6 || hour>=18 ? "Good evening!" :
                       hour<12 ? "Good morning!" : "Good afternoon!";
  const char *advice=sick==1 ?
    "One cow in the barn is sick. I suggest giving her some medicine." :
    "Some cows in the barn are sick. I suggest giving them some medicine.";
  char message[512];
  snprintf(message,sizeof message,"%s %s",T(greeting),T(advice));
  textbox_reply(message);
}

/* PROGRESS is used for the pending message only on milk runs. The
 * destination is always rechecked after room changes or a quick load. */
static bool visit_door(int map,int *x,int *y)
{
  if (map==HM_BARN_MAP || map==HM_COOP_MAP) {
    *x=door_x(map==HM_BARN_MAP ? MILK : EGGS); *y=23;
  } else if (map>=0x15 && map<=0x17) {
    *x=8; *y=23;
  } else if (map==0x26) {
    *x=26; *y=30;
  } else if (map==HM_COTTAGE_ROOM) {
    *x=HM_COTTAGE_X/16; *y=HM_COTTAGE_Y/16;
  } else return false;
  return true;
}

static bool owner_here(int map)
{
  return g_ram[HM_MAP_ID]==map && (map!=HM_COTTAGE_ROOM || inside());
}

static bool meet_owner(void)
{
  int px=hm_rd16(g_ram,HM_PLAYER_X), py=hm_rd16(g_ram,HM_PLAYER_Y);
  int x=hm_rd16(g_ram,WX), y=hm_rd16(g_ram,WY);
  if (!walk(px/16,py/16,OWNER_FRONT)) {
    if (!g_ram[BLOCKED] || !walk(px/16,py/16,OWNER_NEAR)) return false;
  }
  if (hm_rd16(g_ram,HM_PLAYER_ACTION)>2 || (outside() && hm_farm_morning_busy(g_ram))) return false;
  g_ram[FACE]=abs(px-x)>abs(py-y) ? facing(px-x,0) : facing(0,py-y);
  report_sick_cows();
  g_ram[PROGRESS]=0;
  return true;
}

static void visit_owner(void)
{
  int phase=g_ram[PHASE], map=g_ram[HM_MAP_ID], dx,dy;
  if (!hm_sick_cows_in_barn(g_ram)) g_ram[PROGRESS]=0;
  if (phase==FIND_OWNER) {
    if (!g_ram[PROGRESS]) { g_ram[PHASE]=HOME; return; }
    if (outside()) {
      if (meet_owner()) g_ram[PHASE]=HOME;
      return;
    }
    if (!visit_door(map,&dx,&dy) || !owner_here(map)) {
      g_ram[HM_HELPER_SICK_NOTICE]=1;
      g_ram[PROGRESS]=0;
      g_ram[PHASE]=HOME;
      return;
    }
    if (!walk(dx,dy,0)) return;
    int row=map==HM_BARN_MAP ? 22 : 12;
    if (abs((int)hm_rd16(g_ram,HM_PLAYER_X)-120)<PLAYER_GAP_X &&
        abs((int)hm_rd16(g_ram,HM_PLAYER_Y)-(row*16+8))<PLAYER_GAP_Y) return;
    g_ram[TARGET_TILE]=map;
    place(7,row);
    g_ram[FACE]=1;
    g_ram[PHASE]=VISIT_ROOM;
    return;
  }
  int room_id=g_ram[TARGET_TILE];
  if (!visit_door(room_id,&dx,&dy)) { g_ram[PHASE]=HOME; return; }
  if (room_id==HM_BARN_MAP) {
    if (!g_ram[PROGRESS] || !owner_here(room_id) || meet_owner()) g_ram[PHASE]=TO_EXIT;
    return;
  }
  if (owner_here(room_id)) {
    if (g_ram[PROGRESS]) {
      if (meet_owner()) g_ram[PHASE]=LEAVE_VISIT;
      return;
    }
    if (!walk(7,12,0)) return;
  } else if (phase==VISIT_ROOM) {
    /* The room is unloaded. Allow the return walk before reappearing. */
    int distance=abs((int)hm_rd16(g_ram,WX)-120)+abs((int)hm_rd16(g_ram,WY)-200);
    g_ram[WAIT]=distance>255 ? 255 : distance;
    g_ram[PHASE]=LEAVE_VISIT;
    return;
  }
  if (outside() && abs((int)hm_rd16(g_ram,HM_PLAYER_X)-dx*16-8)<PLAYER_GAP_X &&
      abs((int)hm_rd16(g_ram,HM_PLAYER_Y)-dy*16-8)<PLAYER_GAP_Y) return;
  place(dx,dy);
  g_ram[FACE]=0;
  g_ram[PHASE]=g_ram[PROGRESS] ? FIND_OWNER : HOME;
}

static void trip(const HmRegs *regs)
{
  int job = g_ram[HM_HELPER_JOB], phase = g_ram[PHASE];
  bool visible = farm_job(job) ? outside() : g_ram[HM_MAP_ID]==room(job);
  if (g_ram[HM_DAY]!=g_ram[WORK_DAY] || phase>LEAVE_VISIT || job>=JOBS) {
    helper_return_feed();
    g_ram[HM_HELPER_STEP] = IDLE;
    return;
  }
  if (g_ram[HM_MAP_ID]>=HM_MAP_FIRST_PICTURE || (hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000) ||
      (g_ram[HM_INPUT_STATE]!=1 && (work_visible(phase) || !(g_ram[HM_TIME_RUNNING]&1)))) return;
  if (g_ram[WAIT]) {
    if (phase==COLLECT && farm_job(job) && g_ram[DURATION]) field_contact(regs,job,visible);
    g_ram[WAIT]--;
    return;
  }
  uint8_t *tick=g_ram+HM_HELPER_TICK;
  /* Each threshold is crossed on both maps. The position changes maps only
   * after the last step into the doorway, never on arrival at the porch. */
  switch (phase) {
    case LEAVE:
      if (closing()) {
        g_ram[PHASE]=ARRIVE;
        *tick=HOUSE_PATH-*tick;
        return;
      }
      /* Let the player finish crossing before stepping out onto the mat. */
      if (indoor_blocked(house_position,*tick,*tick+1)) return;
      if (*tick==HOUSE_PATH-1 && player_at_cottage_door()) return;
      if (++*tick<HOUSE_PATH) return;
      place(HM_COTTAGE_X/16,HM_COTTAGE_Y/16);
      g_ram[PHASE]=OUTSIDE_DOOR;
      break;
    case OUTSIDE_DOOR:
      if (player_at_cottage_door()) return;
      if (++*tick<THRESHOLD+DOOR_HOLD) return;
      g_ram[PHASE]=job==MILK && g_ram[PROGRESS] ? FIND_OWNER : farm_job(job) ? COLLECT : TO_DOOR;
      break;
    case TO_DOOR:
      if (closing()) { g_ram[PHASE]=HOME; break; }
      if (!walk(door_x(job),23,0)) {
        if (g_ram[BLOCKED]) g_ram[PHASE]=HOME;
        return;
      }
      g_ram[PHASE]=ENTER_ROOM;
      break;
    case ENTER_ROOM: {
      if (livestock_door_blocked(phase,*tick)) return;
      if (*tick<ROOM_TRIP-1) { ++*tick; return; }
      int lane=7, row=exit_y(job), y=row*16+8;
      if (obstructed(120,y+16,120,y)) {
        if (obstructed(136,y+16,136,y)) return;
        lane=8;
      }
      place(lane,row);
      start_room_crossing(IN_ROOM);
      break;
    }
    case IN_ROOM:
      if (livestock_door_blocked(phase,*tick) || ++*tick<=ROOM_INSIDE) return;
      hm_wr16(g_ram,CURSOR,NO_PRODUCT);
      g_ram[PHASE]=COLLECT;
      break;
    case COLLECT:
      if (closing() && !g_ram[DURATION])
        g_ram[PHASE]=farm_job(job) ? HOME : TO_EXIT;
      else collect(regs,job,visible);
      if (!farm_job(job) && g_ram[PHASE]==TO_EXIT && !closing() &&
          !(job==EGGS && g_ram[SKIPPED])) {
        g_ram[PHASE]=FEED;
        g_ram[HITS]=g_ram[DURATION]=0;
        hm_wr16(g_ram,CURSOR,NO_PRODUCT);
      }
      break;
    case FEED:
      feed(regs,job==MILK,visible);
      if (g_ram[PHASE]==TO_EXIT) helper_return_feed();
      /* A single hen at the shipping box can strand every remaining egg.
       * Re-read the laid eggs after feeding, even if the troughs were full.
       * SKIPPED is reset per order and prevents cycling back into FEED. */
      if (job==EGGS && g_ram[PHASE]==TO_EXIT && !closing()) {
        for (unsigned i=0;i<hm_chicken_slots(g_ram);i++) {
          if (!hm_hen_egg(g_ram,i)) continue;
          g_ram[SKIPPED]=1;
          g_ram[PHASE]=COLLECT;
          g_ram[HITS]=g_ram[DURATION]=0;
          hm_wr16(g_ram,CURSOR,NO_PRODUCT);
          break;
        }
      }
      break;
    case DELIVER:
      if (!g_ram[CARGO]) { g_ram[PHASE]=COLLECT; break; }
      if (farm_job(job)) {
        if (!walk(8,28,0)) return;
      } else {
        int row=exit_y(job)-2;
        if (!walk(1,row,0)) {
          /* A blocked final square must not strand a carried product.
           * Check the alternate throw positions from the same tile. */
          if (hm_rd16(g_ram,WX)%16!=8 || hm_rd16(g_ram,WY)%16!=8 ||
              g_ram[STRIDE] || !walk(1,row,SHIP_ABOVE)) return;
        }
      }
      g_ram[FACE]=0;
      play_action(0x1C+g_ram[FACE]);
      g_ram[PHASE]=DROP;
      break;
    case DROP:
      if (g_ram[CARGO]) {
        ship(g_ram[CARGO]);
        if (visible && !hm_rd16(g_ram,HM_MAP_ANIM)) {
          HmRegs anim=*regs;
          anim.d=0;
          anim.db=0x7E;
          anim.a=job==EGGS ? 0x26 : job==MILK ? 0x25 : 0x24;
          uint16_t scratch=hm_rd16(g_ram,0x7E);
          hm_StartMapAnimation(g_ram,&anim);
          hm_wr16(g_ram,0x7E,scratch);
        }
      }
      g_ram[CARGO]=g_ram[DURATION]=0;
      g_ram[PHASE]=COLLECT;
      break;
    case FIND_OWNER:
    case VISIT_ROOM:
    case LEAVE_VISIT:
      visit_owner();
      break;
    case TO_EXIT:
      if (job==MILK && g_ram[PROGRESS] && visible) {
        g_ram[TARGET_TILE]=HM_BARN_MAP;
        g_ram[PHASE]=VISIT_ROOM;
        break;
      }
      if (!walk(7,exit_y(job),LIVESTOCK_SILL)) return;
      start_room_crossing(EXIT_ROOM);
      break;
    case EXIT_ROOM:
      if (livestock_door_blocked(phase,*tick)) return;
      if (*tick<ROOM_INSIDE) { ++*tick; return; }
      if (outside() && abs((int)hm_rd16(g_ram,HM_PLAYER_X)-door_x(job)*16-8)<PLAYER_GAP_X &&
          abs((int)hm_rd16(g_ram,HM_PLAYER_Y)-(376-ROOM_OUT))<PLAYER_GAP_Y) return;
      place(door_x(job),23);
      g_ram[PHASE]=OUT_ROOM;
      break;
    case OUT_ROOM:
      if (livestock_door_blocked(phase,*tick) || ++*tick<ROOM_OUT) return;
      g_ram[PHASE]=job==MILK && g_ram[PROGRESS] ? FIND_OWNER : HOME;
      break;
    case HOME:
      if (player_at_cottage_door() &&
          abs((int)hm_rd16(g_ram,WX)-HM_COTTAGE_X)<=16 &&
          abs((int)hm_rd16(g_ram,WY)-HM_COTTAGE_Y)<=16) return;
      if (!walk(HM_COTTAGE_X/16,HM_COTTAGE_Y/16,0)) return;
      g_ram[PHASE]=ENTER_HOME;
      break;
    case ENTER_HOME:
      if (++*tick<THRESHOLD+DOOR_HOLD) return;
      g_ram[PHASE]=ARRIVE;
      break;
    case ARRIVE:
      if (indoor_blocked(house_position,HOUSE_PATH-*tick,HOUSE_PATH-*tick-1)) return;
      if (++*tick<HOUSE_PATH) return;
      g_ram[HM_HELPER_STEP] = IDLE;
      if (closing()) { begin_meal(BEDTIME); return; }
      if (start_scheduled_job() || !inside()) return;
      g_ram[HM_HELPER_STEP] = REPORT;
      if (!g_ram[WORKED]) textbox_reply("Nothing to do right now.");
      else if (g_ram[WORKED]==2) textbox_reply("I put food in the troughs.");
      else if (job == CLEAR) textbox_reply("I cleared the land and stored the materials.");
      else if (job == FIELD) textbox_reply("I watered the crops and took the harvest to the farm shipping bin.");
      else if (job == EGGS) textbox_reply("The eggs are in the coop shipping bin.");
      else textbox_reply("The milk is in the barn shipping bin.");
      break;
  }
  if (job==MILK && (phase==COLLECT || phase==FEED) && g_ram[PHASE]==TO_EXIT) {
    g_ram[PROGRESS]=hm_sick_cows_in_barn(g_ram)!=0;
    g_ram[HM_HELPER_SICK_NOTICE]=0;
  }
  if (phase!=g_ram[PHASE]) *tick=0;
}

static void order(int job)
{
  wait_release = true;
  g_ram[BLOCKED]=g_ram[DURATION]=g_ram[JUMP_LEFT]=0;
  g_ram[SKIPPED]=g_ram[PROGRESS]=0;
  memset(g_ram+WX,0,BAG_FEED-WX+1);
  g_ram[WORK_DAY] = g_ram[HM_DAY];
  g_ram[SIDE] = hm_rd16(g_ram,HM_PLAYER_X)<DESK_X-6 ? 0 : 18;
  g_ram[BRUSH_FIRST]=job==BRUSH_MILK;
  g_ram[HM_HELPER_JOB] = job==BRUSH_MILK ? MILK : job;
  g_ram[HM_HELPER_TICK] = 0;
  g_ram[HM_HELPER_STEP] = WORK;
}

static bool want_menu, from_book;

static unsigned calendar_day(void)
{
  return hm_farm_day(g_ram);
}

static const uint8_t *today_plan(void)
{
  if (hm_rd16(g_ram,HM_HELPER_FROZEN_DAY)==calendar_day()+1)
    return g_ram+HM_HELPER_FROZEN_PLAN;
  return g_ram+HM_HELPER_PLAN+2*(g_ram[HM_WEEKDAY]%7);
}
static struct {
  int row, column, left;
  uint8_t plan[7][3];
  int choice;
  bool confirm, yes;
  uint8_t original[3];
} menu;

bool helper_cheat(bool tomorrow)
{
  if (suitors_milo_bound()) return false;
  if (!config_helper_ready() || !hm_diary_loaded(g_ram) || g_ram[HM_INPUT_STATE]!=1 ||
      (hm_rd16(g_ram,HM_GAME_STATE)&0xC0) || g_ram[HM_MAP_ID]>=HM_MAP_FIRST_PICTURE)
    return false;
  /* Keep the weekly plan and earned tools. Declined also suppresses the
   * normal spring trigger when cancelling a visit on that same day. */
  helper_return_feed();
  g_ram[HM_HELPER_STATUS]=tomorrow ? HM_HELPER_TOMORROW : HM_HELPER_DECLINED;
  memset(g_ram+HM_HELPER_STEP,0,BAG_FEED-HM_HELPER_STEP+1);
  hm_wr16(g_ram,HM_HELPER_FROZEN_DAY,0);
  g_ram[HM_HELPER_SICK_NOTICE]=0;
  memset(g_ram+HM_HELPER_TODAY,0,PROGRESS-HM_HELPER_TODAY+1);
  wait_release=true;
  want_menu=false;
  return true;
}

bool helper_menu_wanted(void)
{
  bool open = want_menu;
  want_menu = false;
  return open;
}

void helper_menu_open(void)
{
  menu.confirm=false;
  menu.row = g_ram[HM_WEEKDAY]%7;
  menu.column = 0;
  menu.choice=-1;
  /* The diary has two bytes per day. Old plans have a zero high nibble,
   * which now holds the third task. Keep the tool flags at offset 14. */
  for (int d=0;d<7;d++) {
    const uint8_t *saved=g_ram+HM_HELPER_PLAN+2*d;
    if (!from_book && d==menu.row) saved=today_plan();
    menu.plan[d][0]=saved[0]&15;
    menu.plan[d][1]=saved[1];
    menu.plan[d][2]=saved[0]>>4;
    for (int c=0;c<3;c++) if (menu.plan[d][c]>JOBS) menu.plan[d][c]=0;
  }
  memcpy(menu.original,menu.plan[menu.row],3);
}

static int task_group(int task)
{
  return task==BRUSH_MILK+1 ? MILK+1 : task;
}

static void assign_job(void)
{
  uint8_t *row=menu.plan[menu.row];
  int col=menu.column;
  /* Swap existing jobs to change priority without doing anything twice. */
  for (int i=0;i<3;i++)
    if (i!=col && menu.choice && task_group(row[i])==task_group(menu.choice))
      row[i]=row[col];
  row[col]=menu.choice;
  int used=0;
  for (int i=0;i<3;i++) if (row[i]) row[used++]=row[i];
  while (used<3) row[used++]=0;
  menu.choice=-1;
}

bool helper_menu_update(const UiInput *in)
{
  int x=in->mouse_x-menu.left, y=in->mouse_y;
  int today=g_ram[HM_WEEKDAY]%7;
  if (menu.confirm) {
    if (in->back || in->rclick) { menu.confirm=false; return false; }
    if (in->pressed&(B_LEFT|B_RIGHT|B_UP|B_DOWN)) menu.yes=!menu.yes;
    if (in->click) {
      if (x<16 || x>=240 || y<113 || y>=139) return false;
      menu.yes=x>=128;
    } else if (!in->accept) return false;
    menu.confirm=false;
    if (!menu.yes) return false;
    goto save;
  }
  if (menu.choice>=0) {
    if (in->back || in->rclick) { menu.choice=-1; return false; }
    if (in->pressed&B_UP) menu.choice=(menu.choice+JOBS)%(JOBS+1);
    if (in->pressed&B_DOWN) menu.choice=(menu.choice+1)%(JOBS+1);
    if (in->click) {
      if (x<10 || x>=246 || y<37 || y>=37+26*(JOBS+1)) { menu.choice=-1; return false; }
      menu.choice=(y-37)/26;
    } else if (!in->accept) return false;
    assign_job();
    return false;
  }
  if (in->back || in->rclick) { wait_release=true; return true; }
  if (in->pressed&B_L) menu.row=menu.row==7 ? 6 : (menu.row+6)%7;
  if (in->pressed&B_R) menu.row=menu.row==7 ? 0 : (menu.row+1)%7;
  if (in->pressed&B_UP) menu.row=(menu.row+7)%8;
  if (in->pressed&B_DOWN) menu.row=(menu.row+1)%8;
  int columns=menu.row==7 ? 2 : 3;
  if (menu.column>=columns) menu.column=columns-1;
  if (in->pressed&B_LEFT) menu.column=(menu.column+columns-1)%columns;
  if (in->pressed&B_RIGHT) menu.column=(menu.column+1)%columns;
  if (in->click) {
    if (x<6 || x>=250) return false;
    if (y>=192 && y<218) { menu.row=7; menu.column=x>=128; }
    else if (y>=36 && y<162 && x>=76 && x<247) { menu.row=(y-36)/18; menu.column=(x-76)/57; }
    else return false;
  } else if (in->pressed&B_START) { menu.row=7; menu.column=1; }
  else if (!in->accept) return false;
  if (menu.row<7) {
    while (menu.column && !menu.plan[menu.row][menu.column-1]) --menu.column;
    menu.choice=menu.plan[menu.row][menu.column];
    return false;
  }
  if (menu.column && memcmp(menu.plan[today],menu.original,3)) {
    menu.confirm=true;
    menu.yes=false;
    return false;
  }
save:
  if (menu.column) for (int d=0;d<7;d++) {
    if (d==today) {
      if (!memcmp(menu.plan[d],menu.original,3)) continue;
      if (from_book) {
        /* Preserve the active shift across repeated edits and quick saves. */
        if (today_plan()!=g_ram+HM_HELPER_FROZEN_PLAN) {
          memcpy(g_ram+HM_HELPER_FROZEN_PLAN,today_plan(),2);
          hm_wr16(g_ram,HM_HELPER_FROZEN_DAY,calendar_day()+1);
        }
      } else hm_wr16(g_ram,HM_HELPER_FROZEN_DAY,0);
    }
    g_ram[HM_HELPER_PLAN+2*d]=menu.plan[d][0] | (menu.plan[d][2]<<4);
    g_ram[HM_HELPER_PLAN+2*d+1]=menu.plan[d][1];
  }
  wait_release=true;
  return true;
}

static void job_icon(int task,int cx,int cy,int size)
{
  uint32_t art[32*32]={0};
  bool cow=task==MILK+1 || task==BRUSH_MILK+1;
  int w=cow ? 32 : 16;
  if (cow || task==EGGS+1) {
    if (!mods_livestock_sprite(cow,0,true,art,w,w)) return;
  } else if (task==FIELD+1 || task==CLEAR+1) {
    int item=0x29+tool_id(task==FIELD+1 ? 0x10 : 4);
    if (!mods_item_sprite(item,3,art) && !mods_item_sprite(item,0,art)) return;
  } else return;
  int x0=w,y0=w,x1=-1,y1=-1;
  for (int y=0;y<w;y++) for (int x=0;x<w;x++) if (art[y*w+x]) {
    if (x<x0) x0=x;
    if (y<y0) y0=y;
    if (x>x1) x1=x;
    if (y>y1) y1=y;
  }
  if (x1<x0) return;
  int span=SDL_max(x1-x0,y1-y0)+1;
  int dw=(x1-x0+1)*size/span, dh=(y1-y0+1)*size/span;
  for (int y=0;y<dh;y++) for (int x=0;x<dw;x++)
    ui_px(cx-dw/2+x,cy-dh/2+y,art[(y0+y*(y1-y0+1)/dh)*w+x0+x*(x1-x0+1)/dw]);
  if (task==BRUSH_MILK+1) {
    ui_hline(cx+size/2-4,cy+size/3,5,C_GREEN_DARK);
    ui_vline(cx+size/2-2,cy+size/3-2,5,C_GREEN_DARK);
  }
}

void helper_menu_draw(uint32_t *pixels, int width, const uint32_t *game, int game_width)
{
  static const char *const days[] = {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
  static const char *const tasks[] = {"-", "Garden", "Hens", "Cows", "Cleanup", "Cows +"};
  static const char *const details[] = {"No task", "Harvest and water", "Collect eggs and feed hens",
    "Feed and milk cows", "Clear weeds, rocks and wood", "Feed, brush and milk cows"};
  int left=menu.left=(width-256)/2;
  unsigned frame=(unsigned)(SDL_GetTicks()/16);
  ui_target(pixels,width,224);
  /* Preserve the frozen game at its native scale, even on a second screen. */
  int copy=game ? SDL_min(width,game_width) : 0;
  if (copy<width) memset(pixels,0,width*224*sizeof *pixels);
  if (copy>0) for (int y=0;y<224;y++)
    memcpy(pixels+y*width+(width-copy)/2,game+y*game_width+(game_width-copy)/2,copy*sizeof *pixels);
  launcher_menu_panel(left+2,4,252,216,248);
  bool pad_hints = host_pad_hints();
  if (pad_hints) {
    char choose[96],back[96];
    snprintf(choose,sizeof choose,"%s %s",host_pad_button(B_A),T("Select"));
    snprintf(back,sizeof back,"%s %s",host_pad_button(B_B),T("Back"));
    ui_text(UI_SMALL,left+10,18,ui_text_w(UI_SMALL,choose)<=56 ? choose : host_pad_button(B_A),C_INK);
    ui_text_r(UI_SMALL,left+246,18,ui_text_w(UI_SMALL,back)<=56 ? back : host_pad_button(B_B),C_INK);
    if (menu.choice<0) {
      ui_text(UI_SMALL,left+10,29,host_pad_button(B_L),C_INK);
      ui_text_r(UI_SMALL,left+244,29,host_pad_button(B_R),C_INK);
    }
  }
  if (menu.choice>=0) {
    ui_text_c(UI_BODY,left+128,20,T(days[menu.row]),C_INK);
    for (int i=0;i<=JOBS;i++) {
      int y=37+i*26;
      ui_rect(left+10,y,236,25,i==menu.choice?C_GOLD_DARK:C_PAPER_LINE);
      ui_rect(left+11,y+1,234,23,i==menu.choice?C_SELECT:C_CREAM);
      int lift=i==menu.choice ? (frame/20)%2 : 0;
      job_icon(i,left+24,y+12-lift,19);
      const char *label=T(details[i]);
      if (ui_text_w(UI_SMALL,label)>204)
        ui_text_wrap(UI_SMALL,left+38,y+3,202,10,2,label,C_INK);
      else ui_text_c(UI_SMALL,left+138,y+12,label,C_INK);
    }
    ui_text_c(UI_SMALL,left+128,205,T("Cancel"),C_INK_SOFT);
    return;
  }
  char title[128];
  snprintf(title,sizeof title,"%s - Milo",T("Weekly schedule"));
  ui_text_c(ui_text_w(UI_BODY,title)<=140 ? UI_BODY : UI_SMALL,left+128,15,title,C_INK);
  ui_text_c(UI_SMALL,left+42,29,T("Priority"),C_GREEN_DARK);
  for (int col=0;col<3;col++) ui_text_c(UI_SMALL,left+104+57*col,29,col==0?"1":col==1?"2":"3",C_INK);
  for (int day=0;day<7;day++) {
    int y=36+day*18;
    bool today=day==g_ram[HM_WEEKDAY]%7;
    ui_rect(left+9,y,66,17,today?C_GREEN_DARK:C_PAPER_DARK);
    ui_text_c(UI_SMALL,left+42,y+8,T(days[day]),today?C_CREAM:C_INK);
    for (int col=0;col<3;col++) {
      int x=left+76+col*57;
      int task=menu.plan[day][col];
      bool selected=day==menu.row && col==menu.column;
      ui_rect(x,y,56,17,selected?C_GOLD_DARK:C_PAPER_LINE);
      ui_rect(x+1,y+1,54,15,selected?C_SELECT:C_CREAM);
      const char *label=T(tasks[task]);
      int tw=ui_text_w(UI_SMALL,label);
      if (task && tw<=39) {
        job_icon(task,x+9,y+8-(selected ? (frame/20)%2 : 0),13);
        ui_text_c(UI_SMALL,x+35,y+8,label,C_INK);
      } else if (task) job_icon(task,x+28,y+8,15);
      else ui_text_c(UI_SMALL,x+28,y+8,"-",C_INK_SOFT);
      if (today && (!from_book || today_plan()==g_ram+HM_HELPER_PLAN+2*day) && task && (g_ram[HM_HELPER_DONE]&(1<<(task-1))))
        ui_rect(x+2,y+13,52,2,C_GREEN);
    }
  }
  if (menu.row<7) {
    int task=menu.plan[menu.row][menu.column];
    ui_rect(left+9,165,237,24,C_CREAM);
    job_icon(task,left+22,177,18);
    const char *label=T(task?details[task]:"Choose a task");
    if (ui_text_w(UI_SMALL,label)>208) ui_text_wrap(UI_SMALL,left+35,168,208,10,2,label,C_GREEN_DARK);
    else ui_text_c(UI_SMALL,left+137,177,label,C_GREEN_DARK);
  }
  for (int col=0;col<2;col++) {
    int x=left+9+col*120;
    bool selected=menu.row==7 && menu.column==col;
    ui_rect(x,192,118,22,selected?C_SELECT:col?C_GREEN_DARK:C_PAPER_DARK);
    const char *label=T(col?"Save schedule":"Cancel");
    const char *key=pad_hints ? host_pad_button(col?B_START:B_B) : "";
    int kw=ui_text_w(UI_SMALL,key)+4;
    if (kw+ui_text_w(UI_SMALL,label)>110 || !*key) kw=0;
    uint32_t ink=selected||!col?C_INK:C_CREAM;
    if (kw) ui_text(UI_SMALL,x+5,206,key,ink);
    ui_text_c(UI_SMALL,x+59+kw/2,203,label,ink);
  }
  if (menu.confirm) {
    launcher_menu_panel(left+9,78,238,68,255);
    ui_text_wrap(UI_SMALL,left+18,89,220,10,2,T(from_book ?
      "Apply today's changes next week?" : "Change today's remaining tasks?"),C_INK);
    for (int i=0;i<2;i++) {
      int x=left+16+112*i;
      ui_rect(x,113,111,25,i==menu.yes ? C_SELECT : C_CREAM);
      ui_text_c(UI_SMALL,x+55,126,T(i ? "Yes" : "No"),C_INK);
    }
  }
}

static bool start_scheduled_job(void)
{
  /* Off the farm, a conversation or event can take input away while the
   * day is still advancing. Milo can start the next shift in his house. */
  bool may_start=g_ram[HM_INPUT_STATE]==1 || (!inside() && (g_ram[HM_TIME_RUNNING]&1));
  if (g_ram[HM_HELPER_STATUS]!=HM_HELPER_HIRED ||
      g_ram[HM_MAP_ID]>=HM_MAP_FIRST_PICTURE ||
      !may_start || g_ram[HM_HOUR]<6 || g_ram[HM_HOUR]>=17 ||
      (hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000) || (outside() && hm_farm_morning_busy(g_ram))) return false;
  unsigned done=g_ram[HM_HELPER_DONE];
  unsigned count=0;
  for (unsigned bits=done;bits;bits&=bits-1) ++count;
  if (count>=3) return false;
  const uint8_t *plan=today_plan();
  for (int i=0;i<3;i++) {
    unsigned task=i==0 ? plan[0]&15 : i==1 ? plan[1] : plan[0]>>4;
    if (!task || task>JOBS || (done & (1u<<(task-1)))) continue;
    if ((task==MILK+1 || task==BRUSH_MILK+1) && (done & ((1u<<MILK)|(1u<<BRUSH_MILK)))) continue;
    g_ram[HM_HELPER_DONE] |= 1u<<(task-1);
    order(task-1);
    return true;
  }
  return false;
}

static void schedule_answer(int answer)
{
  wait_release=true;
  from_book=false;
  want_menu=answer==0;
  if (answer==1 && suitors_milo_available()) suitors_milo_chat();
}

/* Follow the aisle below the table. The player enters at (128,184). */
static int house_position(int distance, int *x, int *y)
{
  /* Keep the centre of the entry mat clear even if the player stays
   * at the spawn point. Join the centreline only at the threshold. */
  int side=g_ram[SIDE] ? 18 : 0;
  *x=DESK_X; *y=DESK_Y;
  if (distance<side) { *x-=distance; return 3; }
  *x-=side;
  if (distance<side+28) { *y+=distance-side; return 0; }
  *y=164;
  if (distance<64) { *x=212-distance; return 3; }
  *x=148;
  if (distance<104) { *y=100+distance; return 0; }
  *y=204;
  if (distance<124) { *x=252-distance; return 3; }
  *x=128; *y=80+distance;
  return 0;
}

/* The aisle beside the bed leads to the seat behind the table.
   Supper follows the same route in reverse. Distances are in pixels. */
enum {
  /* Leave one walking lane between the bed edge (64) and Milo,
     so a farmer above the pillow can get past even if Milo waits. */
  BED_X=48, BED_Y=123, AISLE_X=88, TABLE_Y=96,
  AISLE=AISLE_X-BED_X, TABLE=AISLE+BED_Y-TABLE_Y,
  SEAT=TABLE+120-AISLE_X, CORNER=TABLE+DESK_X-AISLE_X,
  MEAL_PATH=CORNER+DESK_Y-TABLE_Y
};
_Static_assert(MEAL_PATH<256,"meal walk fits in HM_HELPER_TICK");
static bool mealtime(int step) { return step==BREAKFAST || step==BEDTIME; }
static int meal_position(int tick,int *x,int *y)
{
  bool morning=g_ram[HM_HELPER_STEP]==BREAKFAST;
  int n=morning ? tick : MEAL_PATH-tick;
  int dir;
  if (n<AISLE) { *x=BED_X+n; *y=BED_Y; dir=2; }
  else if (n<TABLE) { *x=AISLE_X; *y=BED_Y-(n-AISLE); dir=1; }
  else if (n<CORNER) { *x=AISLE_X+n-TABLE; *y=TABLE_Y; dir=2; }
  else { *x=DESK_X; *y=TABLE_Y+n-CORNER; dir=0; }
  return morning ? dir : dir^1;
}

static void meal_tick(void)
{
  bool morning=g_ram[HM_HELPER_STEP]==BREAKFAST;
  uint8_t *tick=g_ram+HM_HELPER_TICK;
  if (g_ram[HM_MAP_ID]>=HM_MAP_FIRST_PICTURE ||
      (g_ram[HM_INPUT_STATE]!=1 && !(g_ram[HM_TIME_RUNNING]&1))) return;
  int rate=(morning || inside()) ? 1 : background_steps();
  while (rate--) {
    if (g_ram[WAIT]) { --g_ram[WAIT]; continue; }
    if (indoor_blocked(meal_position,*tick,*tick+1)) return;
    if (++*tick==(morning ? SEAT : MEAL_PATH-SEAT)) {
      g_ram[WAIT]=mods_helper_duration(g_ram[ACTION]);
    } else if (*tick>=MEAL_PATH) {
      *tick=0;
      g_ram[HM_HELPER_STEP]=morning ? IDLE : ASLEEP;
      return;
    }
  }
}

/* Account for two-pixel running steps and simultaneous axis inputs.
 * Leave one axis usable when approaching a corner diagonally. */
static uint16_t stopped_run;
static uint16_t avoid_helper(uint16_t pad,int dx,int dy)
{
  uint16_t original=pad;
  unsigned horizontal=dx>0 ? B_LEFT : B_RIGHT;
  unsigned vertical=dy>0 ? B_UP : B_DOWN;
  if (abs(dx)<PLAYER_GAP_X+2 && abs(dy)<PLAYER_GAP_Y+2) {
    if (dy && (abs(dx)<PLAYER_GAP_X || (dx && (pad&horizontal)))) pad &= ~vertical;
    if (dx && abs(dy)<PLAYER_GAP_Y) pad &= ~horizontal;
  }
  /* A moving helper can give back a single pixel before the next
   * running step. Resume only with room for two full strides, or as
   * soon as the player steers away from the obstruction. */
  if (original&B_B) {
    uint16_t contact=original & ~pad;
    if (abs(dx)<PLAYER_GAP_X+4 && abs(dy)<PLAYER_GAP_Y)
      contact |= stopped_run & original & horizontal;
    if (abs(dy)<PLAYER_GAP_Y+4 && abs(dx)<PLAYER_GAP_X)
      contact |= stopped_run & original & vertical;
    stopped_run=contact;
    pad &= ~contact;
  } else stopped_run=0;
  /* Running without a direction restarts the skid animation every frame. */
  if (pad!=original && !(pad&(B_UP|B_DOWN|B_LEFT|B_RIGHT))) pad &= ~B_B;
  return pad;
}

/* During the escort, VISITOR is the next center for the player, SIDE
 * counts completed edges and CURSOR packs their directions (oldest low).
 * Save the actual trail so a detour never makes the player cut a corner. */
static uint16_t follow_guide(void)
{
  int px=hm_rd16(g_ram,HM_PLAYER_X), py=hm_rd16(g_ram,HM_PLAYER_Y);
  /* The farmer waits in the right half of the gate. Old quick states
     can still start the walk at the former meeting point. */
  if (!g_ram[PHASE]) return py==FARM_GUEST_Y && px<MILO_MEET ? B_RIGHT : 0;
  int x=g_ram[VISITOR_X], y=g_ram[VISITOR_Y];
  if (g_ram[PHASE]!=1 || g_ram[SIDE]<2 || g_ram[SIDE]>4) return 0;
  bool jump=x==HM_COTTAGE_LANE && y==HM_COTTAGE_FENCE_ROW &&
            fence(g_ram[HM_MAP_TILES+y*64+x]);
  if (jump && py>16*y+8) return B_UP|B_B;
  if (jump || (px==16*x+8 && py==16*y+8)) {
    if (g_ram[SIDE]==2) return 0;
    unsigned trail=hm_rd16(g_ram,CURSOR);
    x+=dx4[trail&3]; y+=dy4[trail&3];
    g_ram[VISITOR_X]=x; g_ram[VISITOR_Y]=y;
    hm_wr16(g_ram,CURSOR,trail>>2);
    g_ram[SIDE]--;
  }
  if (x>=64 || y>=64 || !escort_ground(x,y,g_ram[HM_MAP_TILES+64*y+x])) return 0;
  int dx=x*16+8-px, dy=y*16+8-py;
  if (abs(dx)+abs(dy)>17) return 0;
  int d=facing(dx,dy);
  if (obstructed(px,py,px+dx4[d],py+dy4[d])) return 0;
  static const uint16_t buttons[]={B_DOWN,B_UP,B_RIGHT,B_LEFT};
  return buttons[d];
}

enum { BENCH_LEFT=48, BENCH_WIDTH=160 };

/* Aim at Milo himself. The collision code also reserves doorways and
 * landing tiles where he isn't standing yet. Leave those to the game. */
static bool working_in_front(int tx,int ty)
{
  int phase=g_ram[PHASE], act=hm_rd16(g_ram,HM_PLAYER_ACTION);
  if (!work_visible(phase) || g_ram[JUMP_LEFT] || hm_inventor_scene(g_ram) ||
      (g_ram[HM_HELPER_JOB]==MILK && g_ram[PROGRESS]) ||
      (hm_rd16(g_ram,HM_GAME_STATE)&0x58D2)!=0x4000 || (act>2 && act!=9) ||
      (hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000) || g_ram[HM_DOOR_STEP]) return false;
  int x,y;
  switch (phase) {
    case LEAVE: case ARRIVE: {
      int tick=g_ram[HM_HELPER_TICK];
      house_position(phase==LEAVE ? tick : HOUSE_PATH-tick,&x,&y);
      break;
    }
    case TO_DOOR: case COLLECT: case DELIVER: case FEED: case TO_EXIT: case HOME:
      x=hm_rd16(g_ram,WX);
      y=hm_rd16(g_ram,WY);
      break;
    default: return false;
  }
  return abs(x-tx)<=10 && abs(y-ty)<=10;
}

/* The host pauses the trip while the box is open. Don't start a new
 * order or change the facing, target or cargo of an action in progress. */
static void work_dialogue(void)
{
  suitors_milo_greeting();
  int phase=g_ram[PHASE], job=g_ram[HM_HELPER_JOB];
  if (phase==HOME || phase==ARRIVE || phase==TO_EXIT) {
    textbox_reply("I'm heading home to put my tools away.");
  } else if (phase==DELIVER) {
    if (job==EGGS) textbox_reply("I'm taking this egg to the shipping bin.");
    else if (job==MILK) textbox_reply("I'm taking the milk to the shipping bin.");
    else textbox_reply("I'm taking the harvest to the shipping bin.");
  } else if (job==MILK) {
    unsigned cows=g_ram[HM_COW_N];
    if (!cows) textbox_reply("I'm checking the barn. We don't have any cows yet.");
    else if (phase==FEED) {
      if (cows==1) textbox_reply("I'm feeding the cow.");
      else textbox_reply("I'm feeding the cows.");
    } else if (phase==COLLECT && g_ram[BRUSH_FIRST]) {
      if (cows==1) textbox_reply("I brush the cow before I milk her.");
      else textbox_reply("I brush each cow before milking her.");
    } else if (phase==COLLECT) {
      if (cows==1) textbox_reply("I'm milking the cow.");
      else textbox_reply("I'm milking the cows.");
    } else {
      if (cows==1) textbox_reply("I'm on my way to look after the cow in the barn.");
      else textbox_reply("I'm on my way to look after the cows in the barn.");
    }
  } else if (job==EGGS) {
    unsigned hens=g_ram[HM_CHICKEN_N];
    if (!hens) textbox_reply("I'm checking the coop. We don't have any chickens yet.");
    else if (phase==FEED) {
      if (hens==1) textbox_reply("I'm feeding the chicken.");
      else textbox_reply("I'm feeding the chickens.");
    } else if (phase==COLLECT) {
      if (hens==1) textbox_reply("I'm checking if our hen laid an egg.");
      else textbox_reply("I'm gathering the eggs the hens laid.");
    } else {
      if (hens==1) textbox_reply("I'm off to look after the chicken in the coop.");
      else textbox_reply("I'm off to look after the chickens in the coop.");
    }
  } else if (job==FIELD) {
    textbox_reply("I'll water the crops and pick whatever's ripe.");
  } else {
    textbox_reply("I'm clearing the land. I'll put the wood in storage.");
  }
  textbox_reply("To change my upcoming tasks, use the planner on my table at home.");
}

bool helper_milo_ahead(void)
{
  int hx,hy;
  if (!helper_obstacle(&hx,&hy)) return false;
  int dir=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
  int x=hm_rd16(g_ram,HM_PLAYER_X)+16*dx4[dir],y=hm_rd16(g_ram,HM_PLAYER_Y)+16*dy4[dir];
  return abs(hx-x)<=12 && abs(hy-y)<=12;
}

/* The touch prompt and the A handler must agree even when Milo is away. */
enum HelperInteraction helper_interaction(void)
{
  if (!config_helper_ready() || !mods_action_ready() || (hm_rd16(g_ram,HM_GAME_STATE)&0x830))
    return HELPER_NONE;
  if (g_ram[HM_ITEM_ON_HAND]) {
    if (suitors_milo_available() && (hm_rd16(g_ram,HM_GAME_STATE)&2) && helper_milo_ahead()) return HELPER_GIFT;
    return HELPER_NONE;
  }
  if (outside() && g_ram[HM_MAP_TILES+HM_COTTAGE_SIGN]==0xa1 &&
      g_ram[HM_MAP_TILES+HM_COTTAGE_DOOR]==0xc6) {
    int dir=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
    int x=hm_rd16(g_ram,HM_PLAYER_X)+16*dx4[dir], y=hm_rd16(g_ram,HM_PLAYER_Y)+16*dy4[dir];
    if (x/16==HM_COTTAGE_SIGN%64 && y/16==HM_COTTAGE_SIGN/64) return HELPER_SIGN;
  }
  if (g_ram[HM_HELPER_STATUS]!=HM_HELPER_HIRED) return HELPER_NONE;
  int step=g_ram[HM_HELPER_STEP];
  if (step!=IDLE && step!=WORK && !mealtime(step) && step!=ASLEEP) return HELPER_NONE;
  int px=hm_rd16(g_ram,HM_PLAYER_X), py=hm_rd16(g_ram,HM_PLAYER_Y);
  int face=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
  int tx=px+dx4[face]*16, ty=py+dy4[face]*16;
  if (step==WORK && working_in_front(tx,ty)) return HELPER_TALK;
  if (!inside()) return HELPER_NONE;
  /* The whole bed is solid. Talk from the side, pillow or footboard
   * only while facing it, leaving the nearby tool bench accessible. */
  if (step==ASLEEP && tx>=BED_X-16 && tx<BED_X+16 && ty>=96 && ty<160) return HELPER_TALK;
  /* The book lies at the front of the table. Neither the back of the
   * table nor the aisle in front of the workbench opens the schedule. */
  if (face==1 && py>=BENCH_TOP+BENCH_HEIGHT-1 && py<BENCH_TOP+BENCH_HEIGHT+16 &&
      px>=BENCH_LEFT && px<BENCH_LEFT+BENCH_WIDTH) return HELPER_TOOLS;
  if (tx>=96 && tx<144 && ty>=112 && ty<144 && face!=0) return HELPER_SCHEDULE;
  int dx=abs(px-DESK_X), dy=abs(py-DESK_Y);
  return step==IDLE && dx<=22 && dy<=22 && dx+dy<=30 ? HELPER_TALK : HELPER_NONE;
}

/* Both morning visitors meet the farmer below the gate, on the path. */
uint16_t farm_meet_pad(int target_x,int target_y)
{
  int x=hm_rd16(g_ram,HM_PLAYER_X), y=hm_rd16(g_ram,HM_PLAYER_Y);
  if (y<target_y) {
    if (x!=136) return x<136 ? B_RIGHT : B_LEFT;
    return B_DOWN;
  }
  if (y>target_y) return B_UP;
  if (x!=target_x) return x>target_x ? B_LEFT : B_RIGHT;
  return 0;
}

bool farm_guest_path_clear(void)
{
  for (int x=1;x<=8;x++)
    if (!escort_ground(x,FARM_GUEST_ROW,g_ram[HM_MAP_TILES+64*FARM_GUEST_ROW+x])) return false;
  for (int y=23;y<=25;y++)
    if (!escort_ground(8,y,g_ram[HM_MAP_TILES+64*y+8])) return false;
  int x,y;
  if (helper_footprint(&x,&y) && x<152 && y>=372 && y<452) return false;
  for (int cow=0;cow<2;cow++) {
    unsigned count=cow ? hm_livestock_limit(g_ram) : hm_chicken_slots(g_ram);
    for (unsigned i=0;i<count;i++)
      if (animal_position(cow,i,true,true,g_ram[HM_MAP_ID],64,64,&x,&y) &&
          in_visitor_lane(x,y)) return false;
  }
  return true;
}

uint16_t helper_pad(uint16_t pad)
{
  if (!config_helper_ready()) { stopped_run=0; work_talk_pending=false; return pad; }
  if (!(pad&B_B)) stopped_run=0;
  bool press = (pad & B_A) && !wait_release;
  wait_release = (pad & B_A) != 0;
  bool away = g_ram[HM_HELPER_STEP] == WORK;
  if (work_talk_pending) {
    work_talk_pending=false;
    if (away && helper_interaction()==HELPER_TALK) {
      work_dialogue();
      wait_release=true;
      return 0;
    }
  }
  int step=g_ram[HM_HELPER_STEP];
  /* A native cutscene can take control during the walk. Its input must
     reach the game even before the next helper update runs. */
  if ((greeting(step) || step==PORCH || step==ENTER) &&
      (!outside() || hm_farm_morning_busy(g_ram) || (hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000)))
    return pad;
  int hx,hy;
  if (helper_footprint(&hx,&hy)) {
    int dx=(int)hm_rd16(g_ram,HM_PLAYER_X)-hx;
    int dy=(int)hm_rd16(g_ram,HM_PLAYER_Y)-hy;
    pad=avoid_helper(pad,dx,dy);
  }
  else if (!inside() || away) stopped_run=0;
  if (step==ESCORT && outside()) {
    return follow_guide();
  }
  if (step==MEET && outside()) return farm_meet_pad(MILO_MEET,FARM_GUEST_Y);
  if (!away && step && !mealtime(step) && step!=ASLEEP && hm_diary_loaded(g_ram)) return 0;
  enum HelperInteraction target=press ? helper_interaction() : HELPER_NONE;
  if (target==HELPER_GIFT) {
    suitors_milo_gift();
    return pad & ~B_A;
  }
  if (target==HELPER_SIGN) {
    if (g_ram[HM_HELPER_STATUS]==HM_HELPER_HIRED) textbox_reply("Guest house. Milo, the farm helper, lives here.");
    else textbox_reply("Guest house. No guests are staying here.");
    return pad & ~B_A;
  }
  if (away && target==HELPER_TALK) {
    work_talk_pending=true;
    return 0;
  }
  if (!inside() || g_ram[HM_HELPER_STATUS] != HM_HELPER_HIRED || g_ram[HM_INPUT_STATE] != 1)
    return pad;
  int px = hm_rd16(g_ram, HM_PLAYER_X), py = hm_rd16(g_ram, HM_PLAYER_Y);
  if (target==HELPER_TOOLS) {
    textbox_reply("Milo's tools. To assign work, use the schedule on the table or talk to Milo.");
    return pad & ~B_A;
  }
  if (target==HELPER_SCHEDULE) {
    from_book=true;
    want_menu=true;
    return pad & ~B_A;
  }
  if (step==ASLEEP && target==HELPER_TALK) {
    switch (g_ram[CHAT]%4) {
      case 0:
        if (g_ram[HM_HELPER_DONE]) textbox_reply("I'm done for today. See you tomorrow!");
        else textbox_reply("Good night! See you in the morning.");
        break;
      case 1: textbox_reply("Just resting my eyes... Good night!"); break;
      case 2: textbox_reply("You should get some rest too. Sleep well!"); break;
      default: textbox_reply("Tomorrow's another day. Sweet dreams!"); break;
    }
    g_ram[CHAT]=(g_ram[CHAT]+1)%4;
    return pad & ~B_A;
  }
  int x=DESK_X, y=DESK_Y;
  if (away) {
    int phase=g_ram[PHASE], n=g_ram[HM_HELPER_TICK];
    if (phase!=LEAVE && phase!=ARRIVE) return pad;
    house_position(phase==LEAVE ? n : HOUSE_PATH-n,&x,&y);
  } else if (mealtime(step)) meal_position(g_ram[HM_HELPER_TICK],&x,&y);
  else if (step==ASLEEP) return pad;
  int dx=px-x, dy=py-y;
  pad=avoid_helper(pad,dx,dy);
  if (target==HELPER_TALK) {
    const char *hello[] = {"What needs doing today?", "My tools are ready!", "How can I help today?"};
    if (textbox_choice(T(hello[g_ram[CHAT]%3]),T("Weekly schedule"),suitors_milo_available() ? T("Talk") : T("Cancel"),schedule_answer))
      g_ram[CHAT]=(g_ram[CHAT]+1)%3;
    return pad & ~B_A;
  }
  return pad;
}

static void update_routine(const HmRegs *regs)
{
  if (!hm_diary_loaded(g_ram)) return;
  uint8_t *step = g_ram + HM_HELPER_STEP, *tick = g_ram + HM_HELPER_TICK;
  if (!config_helper_ready()) { helper_return_feed(); *step=IDLE; return; }
  if (greeting(*step) || *step==PORCH || *step==ENTER) {
    if (!outside()) { *step=IDLE; return; }
    if (hm_farm_morning_busy(g_ram) || (hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000)) return;
  }
  if (g_ram[HM_HELPER_STATUS]==HM_HELPER_HIRED) {
    if (g_ram[HM_INPUT_STATE]==1 && g_ram[HM_MAP_ID]<HM_MAP_FIRST_PICTURE) sync_tools();
    unsigned day = calendar_day();
    if (hm_rd16(g_ram,HM_HELPER_TODAY)!=day) {
      hm_wr16(g_ram,HM_HELPER_TODAY,day);
      g_ram[HM_HELPER_DONE]=g_ram[SAID_GOODNIGHT]=0;
      if (*step==WORK && g_ram[WORK_DAY]!=g_ram[HM_DAY]) {
        helper_return_feed();
        *step=IDLE;
      }
      if (mealtime(*step) || *step==ASLEEP || *step==IDLE) {
        *step=g_ram[HM_HOUR]<9 ? ASLEEP : IDLE;
        *tick=0;
      }
    }
    /* Loading, waking up and walking out of the farmhouse must not
       consume the whole morning routine before the first playable frame. */
    if (*step==ASLEEP && !closing()) {
      int map=g_ram[HM_MAP_ID];
      if (g_ram[HM_HOUR]==6 && ((map>=0x15 && map<=0x17) ||
          (hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000) ||
          (map<4 && (g_ram[HM_DOOR_STEP] || hm_farm_morning_busy(g_ram))))) return;
      begin_meal(BREAKFAST);
    }
    if (closing()) {
      if (*step==IDLE) begin_meal(BEDTIME);
      if (!g_ram[SAID_GOODNIGHT] && g_ram[HM_HELPER_DONE] && outside() &&
          !(hm_rd16(g_ram,HM_FLAGS_5A)&0x0400) && !hm_farm_morning_busy(g_ram) &&
          !(*step==WORK && (g_ram[WAIT] || (g_ram[HM_HELPER_JOB]==MILK &&
            (g_ram[PROGRESS] || g_ram[PHASE]==COLLECT || g_ram[PHASE]==DELIVER || g_ram[PHASE]==DROP || g_ram[PHASE]==FEED))))) {
        const char *bye[] = {"Done for today! I'll get some rest and carry on tomorrow.",
          "Time to put my tools away. See you in the morning!",
          "That's it for today. I'll get back to work tomorrow!"};
        textbox_reply(bye[day%3]);
        g_ram[SAID_GOODNIGHT]=1;
      }
    }
    if (mealtime(*step)) {
      /* A quick state may still contain the old, direct walk to bed. */
      if (g_ram[ACTION]<0x30 || g_ram[ACTION]>0x32) begin_meal(*step);
      meal_tick();
      return;
    }
    if (*step==ASLEEP) return;
    if (*step==IDLE && g_ram[HM_HELPER_SICK_NOTICE] && !closing() && g_ram[HM_INPUT_STATE]==1) {
      int x,y,map=g_ram[HM_MAP_ID];
      if (!hm_sick_cows_in_barn(g_ram)) g_ram[HM_HELPER_SICK_NOTICE]=0;
      else if (outside() || (visit_door(map,&x,&y) && owner_here(map))) {
        g_ram[HM_HELPER_SICK_NOTICE]=0;
        order(MILK);
        g_ram[PROGRESS]=1;
        return;
      }
    }
    if (*step==IDLE && start_scheduled_job()) return;
  }
  if (*step == REPORT) {
    wait_release = true;
    *step = IDLE;
    return;
  }
  if (*step == WORK) {
    /* Simulate travel, tool changes and pen work even when the player is
     * in town. Stop batching at a map boundary so every visible step plays. */
    /* Keep the walk from breakfast to the front door at normal speed
       for a farmer on the way to the cottage. */
    bool morning_walk=g_ram[PHASE]==LEAVE && g_ram[HM_HOUR]==6 && outside();
    int limit=morning_walk ? 1 : background_steps();
    for (int i=0;i<limit;i++) {
      int phase=g_ram[PHASE];
      bool visible=work_visible(phase);
      trip(regs);
      if (visible || *step!=WORK || g_ram[PHASE]!=phase) break;
    }
    return;
  }
  if (*step == ESCORT) {
    int px=hm_rd16(g_ram,HM_PLAYER_X), py=hm_rd16(g_ram,HM_PLAYER_Y);
    int x=hm_rd16(g_ram,WX), y=hm_rd16(g_ram,WY);
    /* A sealed yard or a stationary animal must not lock the controls.
     * Count consecutive stalled frames, never the length of a detour. */
    if (*tick==255 || g_ram[SIDE]>4 || g_ram[PHASE]>1) { *step=IDLE; return; }
    ++*tick;
    if (!g_ram[PHASE]) {
      if (px<MILO_MEET || py!=FARM_GUEST_Y) return;
      g_ram[VISITOR_X]=MILO_GATE;
      if (walk(MILO_GATE,FARM_GUEST_ROW,0)) g_ram[PHASE]=1;
      return;
    }
    if (g_ram[SIDE]==4) { g_ram[STRIDE]=0; return; }
    if (!walk(HM_COTTAGE_X/16,HM_COTTAGE_Y/16,0)) {
      int nx=hm_rd16(g_ram,WX), ny=hm_rd16(g_ram,WY);
      if (x==nx && y==ny) return;
      *tick=0;
      if (nx%16==8 && ny%16==8) {
        /* An animal can force walk() back to the previous center. */
        int cx=g_ram[VISITOR_X], cy=g_ram[VISITOR_Y];
        unsigned trail=hm_rd16(g_ram,CURSOR);
        for (unsigned j=0;j<g_ram[SIDE];j++) {
          int d=(trail>>(2*j))&3;
          cx+=dx4[d]; cy+=dy4[d];
        }
        if (cx==nx/16 && cy==ny/16) return;
        if (abs(cx-nx/16)+abs(cy-ny/16)!=1) { *step=IDLE; return; }
        int d=facing(nx/16-cx,ny/16-cy);
        hm_wr16(g_ram,CURSOR,trail | (d<<(2*g_ram[SIDE])));
        g_ram[SIDE]++;
      }
      return;
    }
    if (g_ram[SIDE]!=2 || px!=16*g_ram[VISITOR_X]+8 || py!=16*g_ram[VISITOR_Y]+8) return;
    hm_wr16(g_ram,HM_PLAYER_DIRECTION,1);
    hm_wr16(g_ram,HM_PLAYER_TURN,1);
    hm_wr16(g_ram,HM_ANIM_REQUEST,1);
    *step=PORCH;
    *tick=0;
  } else if (*step == PORCH) {
    if (++*tick==8) textbox_reply("Thanks! I'll unpack now. You can find me here when you need me.");
    if (*tick>=20) { *step=ENTER; *tick=0; }
  } else if (*step == ENTER) {
    if (++*tick >= THRESHOLD+DOOR_HOLD) *step = IDLE;
  } else if (*step==DEPART) {
    int x=(int16_t)hm_rd16(g_ram,WX);
    if (x<=MILO_START) { *step=IDLE; return; }
    if (pet_in_way(x,FARM_GUEST_Y,x-1,FARM_GUEST_Y)) {
      if (++*tick==255) *step=IDLE;
      return;
    }
    *tick=0;
    hm_wr16(g_ram,WX,x-1);
    g_ram[FACE]=3;
    ++g_ram[STRIDE];
  } else if (*step==APPROACH || *step==MEET) {
    if (++*tick==255) { *step=IDLE; return; }
    int px=hm_rd16(g_ram,HM_PLAYER_X), py=hm_rd16(g_ram,HM_PLAYER_Y);
    if (*step==APPROACH) {
      int x=(int16_t)hm_rd16(g_ram,WX);
      if (x<MILO_STOP) {
        if (pet_in_way(x,FARM_GUEST_Y,x+1,FARM_GUEST_Y)) { g_ram[STRIDE]=0; return; }
        *tick=0;
        hm_wr16(g_ram,WX,x+1);
        ++g_ram[STRIDE];
        return;
      }
      place(MILO_STOP/16,FARM_GUEST_ROW);
      *tick=g_ram[WAIT]=0;
      *step=MEET;
      return;
    }
    /* Never start the escort with a player stranded above the gate. */
    if (py!=FARM_GUEST_Y || px!=MILO_MEET) return;
    hm_wr16(g_ram,HM_PLAYER_DIRECTION,3);
    hm_wr16(g_ram,HM_PLAYER_TURN,3);
    hm_wr16(g_ram,HM_ANIM_REQUEST,3);
    /* Let the game commit the standing pose before the dialogue freezes it. */
    if (g_ram[WAIT]<6) { ++g_ram[WAIT]; return; }
    if (textbox_offer("Hi! I'm Milo, from the next town. I heard about your farm while looking for work. I'll help in exchange for meals and some free time.", "Can I work here?", invite))
      *step=OFFER;
  } else if (*step == IDLE && outside()) {
    if (!g_ram[HM_HELPER_STATUS] && hm_farm_day(g_ram)==HM_HELPER_FIRST_DAY)
      g_ram[HM_HELPER_STATUS] = HM_HELPER_PENDING;
    if ((!g_ram[HM_MORNING_QUEUE] || g_ram[HM_MORNING_QUEUE]==MORNING_HIRE) &&
        hm_helper_visit_due(g_ram) && !hm_farm_morning_busy(g_ram) &&
        !g_ram[HM_ITEM_ON_HAND] && !g_ram[HM_DOOR_STEP] && !(hm_rd16(g_ram, HM_WEATHER_FLAGS) & 0x4000) &&
        !closing()) {
      /* Farm entrance on the left. Stop at the path below the house,
       * then let the normal player movement code handle the approach. */
      int px=hm_rd16(g_ram,HM_PLAYER_X), py=hm_rd16(g_ram,HM_PLAYER_Y);
      if (px<110 || px>178 || py<330 || py>408 || !farm_guest_path_clear()) return;
      /* The first position is just off the map, before the walkable grid. */
      hm_wr16(g_ram,WX,(uint16_t)MILO_START);
      hm_wr16(g_ram,WY,FARM_GUEST_Y);
      g_ram[STRIDE]=g_ram[JUMP_LEFT]=g_ram[BLOCKED]=0;
      g_ram[FACE]=2;
      *step=APPROACH;
      *tick=0;
    }
  }
}

static bool player_collision(int x,int y,int nx,int ny)
{
  int hx,hy;
  if (!helper_footprint(&hx,&hy)) {
    if (!inside() || g_ram[HM_HELPER_STATUS]!=HM_HELPER_HIRED) return false;
    int step=g_ram[HM_HELPER_STEP], tick=g_ram[HM_HELPER_TICK];
    if (step==WORK) {
      if (g_ram[PHASE]!=LEAVE && g_ram[PHASE]!=ARRIVE) return false;
      house_position(g_ram[PHASE]==LEAVE ? tick : HOUSE_PATH-tick,&hx,&hy);
    } else if (mealtime(step)) meal_position(tick,&hx,&hy);
    else if (step==IDLE) { hx=DESK_X; hy=DESK_Y; }
    else return false;
  }
  return approaching(x,y,nx,ny,hx,hy,PLAYER_GAP_X,PLAYER_GAP_Y);
}

void helper_update(const HmRegs *regs)
{
  landed_hay=NO_PRODUCT;
  for (int i=0;i<9;i++) {
    ToolEffect *fx=tool_effects+i;
    if (fx->id && (!outside() || g_ram[HM_HELPER_STEP]!=WORK || ++fx->age>96)) fx->id=0;
  }
  g_hm_helper_player_collision=config_helper_ready() && hm_diary_loaded(g_ram) ? player_collision : NULL;
  bool inventor=hm_inventor_scene(g_ram);
  g_hm_helper_blocks=(config_helper_ready() || inventor) && hm_diary_loaded(g_ram) ? blocks_wanderer : NULL;
  if (inventor) return;
  if (work_talk_pending) return;
  update_routine(regs);
  if (!hm_diary_loaded(g_ram) || !outside() ||
      (hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000)) return;
  if (g_ram[HM_COTTAGE_INSIDE]) {
    /* The farmhouse animation owns the timing. Reassert its open frame
     * if the facade was redrawn during the walk. Never touch a returning
     * map until its tiles have loaded. */
    if (g_ram[HM_COTTAGE_INSIDE]==1 && g_ram[HM_DOOR_STEP] &&
        g_ram[HM_TRANSITION_MAP]==HM_COTTAGE_ROOM)
      hm_cottage_door(g_ram,regs,true);
    return;
  }
  int step=g_ram[HM_HELPER_STEP], phase=g_ram[PHASE];
  bool open=step==ENTER ||
            (step==WORK && (phase==OUTSIDE_DOOR || phase==ENTER_HOME));
  hm_cottage_door(g_ram,regs,open);
  if (step==WORK && (phase==ENTER_ROOM || phase==OUT_ROOM) && !g_ram[HM_DOOR_STEP]) {
    int tick=g_ram[HM_HELPER_TICK];
    int frame=phase==ENTER_ROOM ? tick : (tick<ROOM_OUT-12 ? ROOM_OPEN : 0);
    int job=g_ram[HM_HELPER_JOB];
    mods_helper_door(door_x(job)*16,job==EGGS,frame>=ROOM_OPEN && frame<ROOM_TRIP-1);
  }
}

/* The workbench uses the same shelf sprites as the shed. */
static uint32_t scene_pixel(uint32_t rgb)
{
  unsigned light=PPU_brightness(g_ppu);
  if (light==15) return rgb;
  unsigned r=((rgb>>16)&255)*light/15;
  unsigned g=((rgb>>8)&255)*light/15;
  unsigned b=(rgb&255)*light/15;
  return UI_RGB((r<<16)|(g<<8)|b);
}

enum SackView { SACK_BENCH, SACK_FRONT, SACK_BACK, SACK_SIDE };
static uint32_t sack_color(char c)
{
  switch (c) {
    case '#': return UI_RGB(0x3e271b);
    case 's': return UI_RGB(0x734329);
    case 'b': return UI_RGB(0xa97147);
    case 'a': return UI_RGB(0xd4a670);
    case 'w': return UI_RGB(0xf6dba1);
    case 'f': return UI_RGB(0xfff3cf);
    case 'r': return UI_RGB(0xa0381c);
    case 'k': return UI_RGB(0x794116);
    case 'j': return UI_RGB(0xd88a13);
    case 'g': return UI_RGB(0x97600f);
    case 'y': return UI_RGB(0xffc532);
    case 'H': return UI_RGB(0xfff68b);
    case 'u': return UI_RGB(0x635239);
    case 'v': return UI_RGB(0x84635a);
    case 't': return UI_RGB(0xa5847b);
    default: return 0;
  }
}

static uint32_t sack_pixel(int x,int y,enum SackView view,bool filled)
{
  /* Folded canvas lip and a stitched sheaf. Swap just the opening so
   * the grip and emblem stay still as the last portion leaves the bag. */
  static const char bench[16][17]={
    "     uuuuuu",
    "   uuvtttvvuu",
    "  uvttvvuvttvu",
    "   uvvuvttvvu",
    "  #wuuuvuuuwa#",
    "  #ffwffffwwa#",
    " #aabwwwaaaab#",
    " #wsabbbbjjsww#",
    "#abfwjwjHyjwwba#",
    " #wfwwjHyjgwab#",
    " #wfwwryjgwawb#",
    " #wfwyrrgwwwab#",
    " #awjHygrwaab#",
    "  #agygwaabas#",
    "   #bbbaaabs#",
    "    ########"
  };
  static const char empty[5][17]={
    "",
    "",
    "",
    "    #######",
    "  #wbbbsssbwa#"
  };
  static const char front[11][12]={
    "   uuuuu",
    "  uttvvtvu",
    "  uvuvtvu",
    " #ffwwwaw#",
    " #abbabba#",
    "#awjwjygwb#",
    "#fwwjyjgab#",
    "#fwwrrgwab#",
    "#awjHjrwab#",
    " #baaaabs#",
    "  #######"
  };
  static const char back[11][12]={
    "   uuuuu",
    " uvtvvttu",
    "  uvtvuvu",
    " #wfffwwa#",
    " #ababbba#",
    "#abfawwwab#",
    "#fwawwwawb#",
    "#fwwwwwaab#",
    "#awawwaabb#",
    " #baaabbs#",
    "  #######"
  };
  static const char side[11][12]={
    "   uuuu",
    "  uvtvtvu",
    "  uvutvu",
    " #wfffwa#",
    " #wabbba#",
    "#abfwajyk#",
    " #wfwakjk#",
    " #wwawrrk#",
    " #awaajyk#",
    "  #ababs#",
    "   #####"
  };
  static const char smallEmpty[3][12]={
    "",
    "   #####",
    "  #bsssb#"
  };
  const char *row;
  if (view==SACK_BENCH) row=!filled && y<5 ? empty[y] : bench[y];
  else if (!filled && y<3) row=smallEmpty[y];
  else row=view==SACK_FRONT ? front[y] : view==SACK_BACK ? back[y] : side[y];
  return sack_color(row[x]);
}

/* Keep the same folded cuff and base in each facing. The hay moves
 * with the mouth of the bag, leaving the lower grip anchored. */
void helper_sack_equipped(uint32_t *icon,int dir,bool full)
{
  static const char hay[5][SACK_SIZE+1]={
    "     uuuuuuuu",
    "   uuvvtttvvuu",
    "  uvttvvvuvttvuu",
    "  #uvvuvtttvvvu#",
    "  #ffwuuvvuuwfa#"
  };
  static const char empty[5][SACK_SIZE+1]={
    "", "      #####",
    "    ##bbsss##",
    "   #absssssba#",
    "  #ffwaabbawff#"
  };
  static const char body[3][13][SACK_SIZE+1]={
    {
      "  #fffwwwwwwwab#",
      "  #awffffffwaba#",
      " #bbaaaaaaaaabb#",
      "#wa#wwwwkjykw#aw#",
      " #awwwkkHyHgwwwb#",
      " #fwjkjHyjggwaab#",
      "#wfwyHjyjggwwwaab#",
      "#awwwjrrrgwwwawbb#",
      "#bwwyjHgrwwwaaaas#",
      " #ayHjggwwwaabba#",
      " #bagwwwaaabbabs#",
      "  #sbbbaaaabbbs#",
      "   ############"
    },{
      "  #fffwwwwwwwab#",
      "  #awffffffwaba#",
      " #bbaaaaaaaaabb#",
      "#wa#waawwwaaw#aw#",
      " #awwawwwwwawwwb#",
      " #fwaawwwwwwawwb#",
      "#wfwawwwwwwwawaab#",
      "#awwwwwwwwwwaaabb#",
      "#bwwwwwwwwawaaaas#",
      " #awwwwwwaaaabba#",
      " #baawwaaabbabs#",
      "  #sbbbaaaabbbs#",
      "   ############"
    },{
      "  #afffwwwwwaab#",
      "  #wawfffffwbaa#",
      "  #babbaaaababb#",
      " #wabwawwwwb#aw#",
      " #awbabwwwkHygb#",
      " #fwwbwwwjyHjgb#",
      " #fwwbwwkyjggab#",
      " #wwwawwrrgwwab#",
      " #bwwawjygrwaab#",
      " #aawwkygwaaabs#",
      "  #bwaaaaababs#",
      "   #sbaaaaabs#",
      "    #########"
    }
  };
  for (int y=0;y<SACK_SIZE;y++) {
    const char *row=y<5 ? (full ? hay[y] : empty[y]) : body[dir<2 ? dir : 2][y-5];
    for (int x=0;x<SACK_SIZE;x++) icon[y*SACK_SIZE+x]=sack_color(row[dir==3 ? SACK_SIZE-1-x : x]);
  }
}

static void overlay_item(uint32_t *sprite,const uint32_t *item,int ox,int oy)
{
  for (int i=0;i<HELPER_FRAME*HELPER_FRAME;i++) if (item[i]) {
    int u=i%HELPER_FRAME+ox,v=i/HELPER_FRAME+oy;
    if ((unsigned)u<HELPER_FRAME && (unsigned)v<HELPER_FRAME)
      sprite[v*HELPER_FRAME+u]=item[i];
  }
}

/* Loose hay uses the two synchronized farmer and item tracks. The item
   origin is two pixels below the farmer's, as in hm_PutItemDown. */
static bool bundle_frame(uint32_t *item,int elapsed,int *x,int *y)
{
  bool landing=landed_hay!=NO_PRODUCT;
  bool carrying=landing || bag_count()>0, active=landing || g_ram[DURATION]!=0;
  if (!carrying && !active) return false;
  int dir=g_ram[FACE]&3;
  int animation=active ? (carrying ? 6 : 2)+dir : 1;
  if (landing) elapsed=16;
  if (!mods_helper_item_frame(0x1a,animation,elapsed,item)) return false;
  *y+=2;
  /* Keep the native origin through the release. Move only the item
     for longer throws, including the stalls three squares away. */
  if (active && carrying && elapsed>=12) {
    int tx,ty;
    unsigned n=landing ? landed_hay : hm_rd16(g_ram,CURSOR);
    bool cow=g_ram[HM_HELPER_JOB]==MILK;
    if (n>=hm_livestock_limit(g_ram)+(cow ? HM_BARN_MATERNITY_STALLS : 0)) return false;
    box_position(cow,n,&tx,&ty);
    /* Line up the bundle with the hay drawn on tile 0x99. */
    int dx=tx*16+7-(int)hm_rd16(g_ram,WX);
    int dy=ty*16+6-(int)hm_rd16(g_ram,WY);
    int flight=SDL_min(elapsed-12,4);
    *x+=(dx-18*dx4[dir])*flight/4;
    *y+=(dy-(dir==1 ? -30 : dir==0 ? 4 : -11))*flight/4;
  }
  return true;
}

/* The two actors use the same two-handed poses. The first 12 frames of
 * 1C..1F hold the sack overhead, then the hands lower over four frames.
 * Only loose feed leaves the sack. Its arc ends at the actual box, even
 * on an angled approach or when a cow blocks the nearest feeding point. */
void helper_sack_frame(uint32_t *sprite,int dir,int elapsed,enum SackMotion motion,bool full)
{
  enum { W=HELPER_FRAME, C=W/2 };
  int dx=dx4[dir],dy=dy4[dir];
  int x=0,y=-25;
  if (motion==BAG_LOAD) {
    int lift=SDL_clamp(elapsed-12,0,8);
    x=dx*(8-lift)*13/8;
    y+=(8-lift)*(15+dy*6)/8;
    full=elapsed>=10;
  } else if (motion==BAG_THROW) {
    /* The sack stays with the raised hands. Settle it just before
       lowering the arms, without dragging it through the face. */
    int lower=SDL_clamp(elapsed-11,0,4);
    x=dx*lower;
    y+=dy<0 ? -lower/2 : lower/2;
    full=elapsed<10 || full;
  }
  uint32_t icon[SACK_SIZE*SACK_SIZE];
  helper_sack_equipped(icon,dir,full);
  for (int j=0;j<SACK_SIZE;j++) for (int i=0;i<SACK_SIZE;i++) {
    uint32_t pixel=icon[SACK_SIZE*j+i];
    if (!pixel) continue;
    int tip=motion==BAG_THROW && elapsed>=8 && elapsed<=12 ? (SACK_SIZE-1-j)*dx/5 : 0;
    sprite[(C+y+j-SACK_SIZE/2)*W+C+x+i-SACK_SIZE/2+tip]=pixel;
  }
}

bool helper_hay_throw(uint32_t hay[256],int dir,int elapsed,int target_dx,int target_dy,int *x,int *y)
{
  if (elapsed<9) return false;
  uint32_t bundle[256];
  if (!mods_item_sprite(0x1a,1,bundle)) return false;
  /* Use the carried fodder and its live palette. The bundle opens up
     on the way down, reaching the loose item's anchor at the trough. */
  int t=SDL_min(elapsed-8,8), side=dx4[dir]*3;
  int size=t+8;
  /* Stay between the bag and the selected box, even at the boundary
     between two slots. A side throw passes under the stall timber. */
  *x=side+(target_dx-side)*t/8-8;
  int rise=side ? 29 : 32;
  int arc=side ? 1 : 3;
  *y=-rise+(target_dy+rise)*t/8-arc*t*(8-t)/4-8;
  memset(hay,0,256*sizeof *hay);
  int offset=(16-size)/2;
  for (int j=0;j<size;j++) for (int i=0;i<size;i++) {
    int u=(2*i+1)*8/size, v=(2*j+1)*8/size;
    /* The loose bundle's rightward animation mirrors the carried art. */
    hay[(j+offset)*16+i+offset]=bundle[v*16+(dir==2 ? 15-u : u)];
  }
  return true;
}

void helper_sack_hand(uint32_t *icon,int dir,bool full)
{
  enum SackView view=dir==0 ? SACK_FRONT : dir==1 ? SACK_BACK : SACK_SIDE;
  for (int y=0;y<11;y++) for (int x=0;x<11;x++)
    icon[y*11+x]=sack_pixel(dir==3 ? 10-x : x,y,view,full);
}

void helper_sack_icon(uint32_t *icon,bool full)
{
  for (int i=0;i<256;i++) icon[i]=sack_pixel(i%16,i/16,SACK_BENCH,full);
}

static void workbench(uint32_t *pixels, int width)
{
  /* Open ledger, stitched cover and ribbon on the dining table. */
  if (g_ram[HM_HELPER_STATUS]==HM_HELPER_HIRED) {
    for (int y=0;y<13;y++) for (int x=0;x<20;x++) {
      int px=width/2-18+x, py=119+y;
      if (native_sprite_at(px,py)) continue;
      int u=x<10 ? x : 19-x;
      uint32_t c=UI_RGB(0x50221a);
      if (u && y && y<12) c=UI_RGB(0x99402a);
      if (u>=2 && y>=1 && y<=9) {
        c=u==9 || y==9 ? UI_RGB(0xc6965d) : UI_RGB(0xffefbd);
        if (u>=3 && u<=7 && (y==3 || y==5 || y==7)) c=UI_RGB(0xaf784b);
      }
      if (x==12 && y>=6) c=UI_RGB(0xcc3324);
      pixels[py*width+px]=scene_pixel(c);
    }
  }
  static const uint8_t tools[] = {0x10,1,2,3,4,0x0E,0x0F};
  int x0=(width-256)/2+BENCH_LEFT;
  for (int y=0;y<BENCH_HEIGHT;y++) {
    for (int x=0;x<BENCH_WIDTH;x++) {
      uint32_t c=0x421909;
      int noise=(x*13+y*3+(x/4)*7)%17;
      if (x>0 && x<BENCH_WIDTH-1 && y>0 && y<24) {
        if (y<17) c=noise<3?0x8e4920:noise<8?0xaa622d:0xbf7942;
        else if (y==17) c=0xe6a359;
        else if (y==18 || y==21) c=0x743015;
        else if (y==19 || y==20) c=noise<5?0x9b441b:0xb55d28;
        if (y==1) c=0x7c3818;
        if (y>=19 && (x==3 || x==BENCH_WIDTH-4)) c=0xebae5a;
        if (y==2 || y==16) c=0xd6914c;
        if (y>=19 && y<=22 && (x%40==39 || x%40==0)) c=0x421909;
        if (y==19 && (x%40==19 || x%40==20)) c=0xf4ba63;
      }
      if (!native_sprite_at(x0+x,BENCH_TOP+y))
        pixels[(BENCH_TOP+y)*width+x0+x]=scene_pixel(UI_RGB(c));
    }
  }
  if (!config_helper_ready() || g_ram[HM_HELPER_STATUS]!=HM_HELPER_HIRED) return;
  int slots=SDL_arraysize(tools)+1;
  for (int k=0;k<slots;k++) {
    bool sack=k==slots-1;
    if (sack && !uses_sack()) continue;
    int id=sack ? 0 : tool_id(tools[k]);
    if (g_ram[HM_HELPER_STEP]==WORK) {
      int job=g_ram[HM_HELPER_JOB];
      if ((sack && (job==EGGS || job==MILK)) ||
          (job==FIELD && id==tool_id(0x10)) || (job==MILK && (id==0x0E || (id==0x0F && g_ram[BRUSH_FIRST]))) ||
          (!sack && job==CLEAR && (tools[k]==1 || tools[k]==3 || tools[k]==4))) continue;
    }
    uint32_t icon[256];
    if (sack) {
      helper_sack_icon(icon,false);
    } else if (!mods_item_sprite(0x29+id,3,icon) && !mods_item_sprite(0x29+id,0,icon)) continue;
    for (int y=0;y<16;y++)
      for (int x=0;x<16;x++)
        if (icon[y*16+x]) {
          int col=x0+(2*k+1)*BENCH_WIDTH/(2*slots)-8+x;
          int at=(BENCH_TOP+1+y)*width+col;
          if (!native_sprite_at(col,BENCH_TOP+y+2)) pixels[at+width]=scene_pixel(UI_RGB(0x653217));
          if (!native_sprite_at(col,BENCH_TOP+y+1)) pixels[at]=scene_pixel(icon[y*16+x]);
        }
  }
}

/* A travelling pack, separate from the feed sack. The bedroll sits above
 * the leather flap. Use the actual pose (including its jump displacement)
 * to keep the straps at the shoulders, with the gloves in front. */
static void travel_pack(uint32_t *sprite,unsigned pose)
{
  enum { W=HELPER_FRAME, C=W/2 };
  static const char back[][12]={
    ".#########.",
    "#LLsLLLsLL#",
    "#ttsTTTstt#",
    ".#########.",
    ".#yooooor#.",
    ".#rooyoor#.",
    ".#sr#l#rs#.",
    ".#os#y#so#.",
    ".#orrrrro#.",
    "..#sssss#..",
    "...#####..."
  };
  static const char side[][8]={
    "..###..",
    ".#LLt#.",
    ".#tTt#.",
    ".#TT#..",
    "#yooo#.",
    "#royrs#",
    "#sos#s#",
    "#yrr#s#",
    "#rrrss#",
    ".#sss#.",
    "..###.."
  };
  static const char straps[][10]={
    "#r.....r#",
    "#y.....y#",
    ".r#...#r.",
    ".y#...#y.",
    "..r...r.."
  };
  int top=0;
  while (top<C && !sprite[top*W+C]) ++top;
  if (top==C) return;
  int dir=pose&3;
  bool profile=dir>=2, left=dir==3;
  int y0=top+(dir ? 8 : 12);
  for (int y=0;y<(dir ? 11 : 5);y++) {
    const char *row=profile ? side[y] : dir ? back[y] : straps[y];
    for (int x=0;row[x];x++) {
      int dx=profile ? x-10 : x-(dir ? 5 : 4);
      uint32_t *dest=&sprite[(y0+y)*W+C+(left ? -dx-1 : dx)];
      if (profile && dx>=-5 && *dest) continue;
      switch (row[x]) {
      case '#': *dest=UI_RGB(0x38241C); break;
      case 's': *dest=UI_RGB(0x72341C); break;
      case 'r': *dest=UI_RGB(0xAB5020); break;
      case 'o': *dest=UI_RGB(0xDB772B); break;
      case 'y': *dest=UI_RGB(0xFFC354); break;
      case 'l': *dest=UI_RGB(0xFFF0A0); break;
      case 'T': *dest=UI_RGB(0x236059); break;
      case 't': *dest=UI_RGB(0x58A898); break;
      case 'L': *dest=UI_RGB(0xB8E8C8); break;
      }
    }
  }
}

static void paint_helper(uint32_t *pixels,int width,const uint32_t *sprite,int stride,int x,int y,
                         int first_col,int top,int bottom,bool behind_cover,bool player_in_front,int player_x)
{
  for (int j=top;j<bottom;j++)
    for (int i=first_col;i<stride;i++)
      if ((unsigned)(x+i)<(unsigned)width && (unsigned)(y+j)<224 && sprite[j*stride+i] &&
          !(behind_cover && native_actor_cover_at(x+i,y+j)) &&
          !(player_in_front && abs(x+i-player_x)<16 && native_sprite_at(x+i,y+j)))
        pixels[(y+j)*width+x+i]=native_actor_color(x+i,y+j,sprite[j*stride+i]);
}

void helper_draw(uint32_t *pixels, int width)
{
  /* The map ID changes before the old picture fades. Never paint the
   * new room's benches or actor over the previous background. */
  bool cottage=hm_cottage_picture(g_ram);
  if (!g_ppu || PPU_forcedBlank(g_ppu) || !PPU_brightness(g_ppu) ||
      (!cottage && (hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000))) return;
  if (cottage) workbench(pixels,width);
  if (!config_helper_ready()) return;
  int step = g_ram[HM_HELPER_STEP], tick = g_ram[HM_HELPER_TICK];
  int x, y, pose = 0;
  int cargo=0, elapsed=0, door=0;
  if (step == WORK && g_ram[PHASE] != LEAVE && g_ram[PHASE] != ARRIVE) {
    int phase = g_ram[PHASE], job = g_ram[HM_HELPER_JOB];
    bool farm = walking_on_farm();
    if (!work_visible(phase)) return;
    x = hm_rd16(g_ram,WX); y = hm_rd16(g_ram,WY);
    int dir=g_ram[FACE]&3;
    elapsed=g_ram[STRIDE];
    pose=dir+(elapsed ? 4 : 0);
    /* Livestock doors have an extra tile of paving before the sill. */
    if (phase==ENTER_ROOM || phase==OUT_ROOM) {
      door=y-24;
      if (phase==ENTER_ROOM && tick>ROOM_CROSS) return;
      y-=room_walk(phase,tick);
      pose=phase==ENTER_ROOM ? 5 : 4;
      elapsed=tick;
    }
    if (phase==ENTER_HOME || phase==OUTSIDE_DOOR) door=y-8;
    if (phase==ENTER_HOME) { y-=tick; pose=5; elapsed=tick; }
    if (phase==OUTSIDE_DOOR) { y=door+8+tick-THRESHOLD-DOOR_HOLD; pose=4; elapsed=tick; }
    if (phase==IN_ROOM || phase==EXIT_ROOM) {
      pose=4+room_position(phase,tick,&x,&y);
      elapsed=tick;
    }
    if (phase==DELIVER && g_ram[WAIT]) {
      pose=g_ram[ACTION]; elapsed=g_ram[DURATION]-g_ram[WAIT];
    } else if (phase==DELIVER) {
      cargo=g_ram[CARGO];
      pose=(elapsed ? 0x28 : 0x14)+dir;
    }
    if (phase==FEED) {
      if (g_ram[DURATION]) {
        elapsed=g_ram[DURATION]-g_ram[WAIT];
        pose=g_ram[ACTION];
      } else if (bag_count()) {
        pose=(elapsed ? 0x28 : 0x14)+dir;
      }
    }
    if (farm && g_ram[JUMP_LEFT]) {
      pose=(cargo ? 0x20 : 0x0C)+dir;
      elapsed=32-g_ram[JUMP_LEFT];
    }
    if ((phase==COLLECT || phase==DROP) && g_ram[DURATION]) {
      pose=g_ram[ACTION]; elapsed=g_ram[DURATION]-g_ram[WAIT];
      if (phase==DROP) cargo=g_ram[CARGO];
    }
  } else if (cottage && g_ram[HM_HELPER_STATUS] == HM_HELPER_HIRED) {
    x = DESK_X; y = DESK_Y;
    if (step == WORK) {
      int dir=house_position(g_ram[PHASE]==LEAVE ? tick : HOUSE_PATH-tick,&x,&y);
      pose=(g_ram[PHASE]==LEAVE ? dir : dir^1)+4; elapsed=tick;
    } else if (mealtime(step)) {
      pose=meal_position(tick,&x,&y)+4; elapsed=tick;
      if (g_ram[WAIT]) {
        pose=g_ram[ACTION];
        elapsed=mods_helper_duration(pose)-g_ram[WAIT];
      }
    } else if (step==ASLEEP) {
      x=BED_X; y=BED_Y;
    }
  } else if (outside() && step!=WORK && helper_on_map()) {
    x = HM_COTTAGE_X; y = HM_COTTAGE_Y;
    if (step == ESCORT || step == OFFER || step == MEET || step == APPROACH || step == DEPART) {
      x=(int16_t)hm_rd16(g_ram,WX); y=hm_rd16(g_ram,WY);
      elapsed=g_ram[STRIDE]; pose=g_ram[FACE]+(elapsed ? 4 : 0);
      if (step==ESCORT && g_ram[JUMP_LEFT]) {
        pose=0x0C+(g_ram[FACE]&3);
        /* The native jump frame already lifts him above its shadow. */
        elapsed=32-g_ram[JUMP_LEFT];
      }
    } else if (step == ENTER) {
      door=y-8;
      y -= tick;
      pose=5; elapsed=tick;
    } else pose = tick<16 ? 0 : 1;
  } else return;
  /* Keep the exact tool and feeding poses, including items in flight. */
  if (work_talk_pending && step==WORK && g_ram[PHASE]!=FEED && !g_ram[WAIT] && !g_ram[DURATION]) {
    pose=(cargo ? 0x14 : 0)+((hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3)^1);
    elapsed=0;
  }
  int left, right;
  mods_ws_margins(&left, &right);
  /* Match the farmer's depth at every high-priority roof and chimney. */
  bool behind_cover=g_ram[HM_MAP_ID]==HM_BARN_MAP || outside();
  int first_col=(step==APPROACH || step==DEPART) ? SDL_max(0,HELPER_FRAME/2-x) : 0;
  x += mods_ws_offset(left,right)+(width-256)/2-(int16_t)mods_draw_camera_x();
  int camera=(int16_t)mods_draw_camera_y();
  bool hidden=door && y<door-6;
  if (hidden) return;
  int player_x=(int)hm_rd16(g_ram,HM_PLAYER_X)-(int16_t)mods_draw_camera_x()
               +mods_ws_offset(left,right)+(width-256)/2;
  int player_y=(int)hm_rd16(g_ram,HM_PLAYER_Y);
  bool player_in_front=player_y>y && player_y-y<40 && abs(player_x-x)<32;
  x-=HELPER_FRAME/2;
  y-=camera+HELPER_FRAME/2;
  uint32_t sprite[HELPER_FRAME*HELPER_FRAME];
  if (step==WORK && outside()) {
    for (int i=0;i<9;i++) {
      ToolEffect *fx=tool_effects+i;
      if (!fx->id) continue;
      int sx=x+fx->x-hm_rd16(g_ram,WX), sy=y+fx->y-hm_rd16(g_ram,WY);
      if (sx>=width || sy>=224 || sx+HELPER_FRAME<=0 || sy+HELPER_FRAME<=0) continue;
      if (mods_helper_effect(fx->id,fx->age,sprite))
        paint_helper(pixels,width,sprite,HELPER_FRAME,sx,sy,0,0,HELPER_FRAME,true,player_y>fx->y,player_x);
    }
  }
  if (x>=width || y>=224 || x+HELPER_FRAME<=0 || y+HELPER_FRAME<=0) return;
  if (!mods_helper_sprite(pose,elapsed,sprite)) return;
  if (step==APPROACH || step==MEET || step==OFFER || step==ESCORT ||
      step==PORCH || step==ENTER || step==DEPART)
    travel_pack(sprite,pose);
  bool feeding=step==WORK && g_ram[PHASE]==FEED;
  uint32_t hay[256];
  int hay_x,hay_y;
  bool airborne=false;
  if (feeding && uses_sack() && (bag_count() || g_ram[DURATION])) {
    bool active=g_ram[DURATION]!=0;
    int dir=g_ram[FACE]&3;
    enum SackMotion motion=!active ? BAG_CARRY : bag_count() ? BAG_THROW : BAG_LOAD;
    helper_sack_frame(sprite,dir,elapsed,motion,bag_count()>1 || !active);
    unsigned n=hm_rd16(g_ram,CURSOR);
    bool cow=g_ram[HM_HELPER_JOB]==MILK;
    if (motion==BAG_THROW && n<hm_livestock_limit(g_ram)+(cow ? HM_BARN_MATERNITY_STALLS : 0)) {
      int tx,ty;
      box_position(cow,n,&tx,&ty);
      airborne=helper_hay_throw(hay,dir,elapsed,tx*16+8-(int)hm_rd16(g_ram,WX),
                                ty*16+8-(int)hm_rd16(g_ram,WY),&hay_x,&hay_y);
    }
  }
  if (cargo) {
    uint32_t item[HELPER_FRAME*HELPER_FRAME];
    if (mods_helper_item_frame(cargo,g_ram[PHASE]==DROP ? 6 : 1,elapsed,item))
    {
      int ox=0,oy=0;
      if (g_ram[PHASE]==DROP && !farm_job(g_ram[HM_HELPER_JOB]) && g_ram[DURATION]) {
        int flight=SDL_clamp(elapsed*2-g_ram[DURATION]/2,0,g_ram[DURATION]);
        ox=(24-(int)hm_rd16(g_ram,WX))*flight/g_ram[DURATION];
        oy=((exit_y(g_ram[HM_HELPER_JOB])-2)*16+8-(int)hm_rd16(g_ram,WY))*flight/g_ram[DURATION];
      }
      overlay_item(sprite,item,ox,oy);
    }
  }
  int top=door ? door-camera-26-y : 0;
  if (top<0) top=0;
  int bottom=HELPER_FRAME;
  if (step==ASLEEP) bottom=HELPER_FRAME/2-5;
  if (cottage && mealtime(step)) {
    int from_bed=step==BREAKFAST ? tick : MEAL_PATH-tick;
    if (from_bed<16) bottom=HELPER_FRAME/2-5+from_bed;
  }
  /* Clip the walk at the inside edge of the entry mat. */
  if (cottage && step==WORK && y+bottom>208-camera) bottom=208-camera-y;
  paint_helper(pixels,width,sprite,HELPER_FRAME,x,y,first_col,top,bottom,behind_cover,player_in_front,player_x);
  /* A long throw extends past the actor canvas but remains behind
     the same foreground beams as its carrier. */
  if (airborne)
    paint_helper(pixels,width,hay,16,x+HELPER_FRAME/2+hay_x,y+HELPER_FRAME/2+hay_y,
                 0,0,16,behind_cover,player_in_front,player_x);
  if (feeding && !uses_sack() && bundle_frame(sprite,elapsed,&x,&y))
    paint_helper(pixels,width,sprite,HELPER_FRAME,x,y,0,0,HELPER_FRAME,behind_cover,player_in_front,player_x);
}
