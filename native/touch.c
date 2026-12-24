/*
 * touch.c — on-screen controls for touch screens, in the look of the game's
 * menus: parchment buttons with a wooden rim and a switchable directional pad.
 *
 * They are drawn at the game's own pixel size (the screen's height is 224
 * of them). Controls are anchored to the full display. Auto (the default): they show when the screen is
 * touched and hide when keys or a gamepad are used (the AYN Thor's own
 * buttons); on a phone with no gamepad they are there from the start.
 *
 * Several fingers at once. A finger that lands on the cross stays on it
 * (it may slide anywhere: the direction is from the cross's middle, eight
 * ways); one on A B X Y holds that action until release. A touch on the
 * field, with mouse controls on, is the mouse: a tap a left click, a drag
 * the left button held (walking after the finger), a long press (half a
 * second, still) a right click.
 */
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "touch.h"
#include "pause.h"
#include "mods.h"
#include "helper.h"
#include "i18n.h"
#include "textbox.h"
#include "workshop.h"
#include "config.h"
#include "ui.h"
#include "native.h"
#include "hm_decomp.h"
#include "hm_ram.h"
#include "hm_vars.h"
#include "farm_extension.h"

enum { LH = 224, LW_MAX = 720, FINGERS = 10 };
enum { E_DPAD, E_A, E_B, E_X, E_Y, E_START, E_MENU, E_BAG, E_LAUNCHER, E_FAST, E_MODE, E_L, E_R, E_SELECT, NE };
enum { R_NONE, R_DPAD, R_FACE, R_BTN, R_MENU, R_LAUNCHER, R_BAG, R_FAST, R_MODE, R_WALK, R_FIELD };
typedef struct { int x, y, w, h; } Box;            /* the round ones: (x, y) the middle, w the radius */
typedef struct {
  bool on; SDL_FingerID id; int role; uint16_t mask;
  float lx, ly, lx0, ly0;                          /* overlay pixels */
  int stick_x, stick_y;
  float wx, wy;                                    /* window pixels */
  uint64_t t0; bool moved, held, right, sampled;
} Finger;

static struct {
  bool visible;
  TouchFieldFn field;
  int lw, gx0, gx1;                                /* the overlay's width; the picture's columns */
  Box e[NE];
  Finger f[FINGERS];
  uint16_t taps;
  int request;
  uint64_t clear_at;
  uint32_t px[LW_MAX * LH];
  SDL_Texture *tex;
  int tex_w, tex_h;
  uint32_t previous[LW_MAX * LH];
  bool uploaded;
} ts;

static const uint16_t kFace[4] = { B_A, B_B, B_X, B_Y };

static bool snes_layout(void) { return !g_cfg.context_buttons && !g_cfg.classic_touch_hud; }
static const uint16_t classic_masks[]={B_L,B_R,B_SELECT};


static bool touch_walk_enabled(void)
{
#ifdef SDL_PLATFORM_ANDROID
  return g_cfg.context_buttons && g_cfg.touch_walk;
#else
  return false;
#endif
}

static bool choice_pad(void)
{
  int mode=g_ram[HM_INPUT_STATE];
  return g_cfg.context_buttons && (mode==3 || mode==5 ||
         (mode==2 && (g_ram[HM_TEXT_BOX_STATE]&0x10)));
}

static bool show_bag(void)
{
  uint8_t items[9];
  return g_cfg.crop_bag && mods_bag_items(items,NULL)>0;
}

static int control_size(int i)
{
  int scale=(g_cfg.touch_size*105+50)/100;
  if (g_cfg.context_buttons && (i==E_FAST || i==E_LAUNCHER))
    scale=hud_button_scale(g_cfg.touch_size);
  return (touch_placement(&g_cfg,i)->size*scale+50)/100;
}

int touch_overlay_width(int out_w,int out_h)
{
  return SDL_clamp(out_h>0 ? (int)lroundf((float)out_w*LH/out_h) : 256,256,LW_MAX);
}

static void layout(int out_w, int out_h, SDL_FRect game)
{
  ts.lw=touch_overlay_width(out_w,out_h);
  ts.gx0=out_w>0 ? (int)lroundf(game.x*ts.lw/out_w) : 0;
  ts.gx1=out_w>0 ? (int)lroundf((game.x+game.w)*ts.lw/out_w) : ts.lw;
  Box *e=ts.e;
  int money_space=gameplay_money_space(false);
  int pad=(33*control_size(E_DPAD)+99)/100;
  int cl=SDL_max(44,HUD_SIDE_INSET+pad);
  int radius=(12*SDL_max(SDL_max(control_size(E_A),control_size(E_B)),
                        SDL_max(control_size(E_X),control_size(E_Y)))+99)/100;
  int gap=SDL_max(21,(3*radius+3)/2);
  int cr=ts.lw-1-HUD_SIDE_INSET-radius-gap;
  /* Keep the diamond clear of the two tool/pet rows. Start and Select
     occupy the bottom row only in the traditional SNES layout. */
  int top=7+(85*hud_button_scale(g_cfg.touch_size)+99)/100+money_space;
  int cy=g_cfg.context_buttons ? SDL_max(132,top+radius+gap+2) : 127;
  cy=SDL_min(cy,LH-1-HUD_SIDE_INSET-gap-radius);
  int mode=(7*control_size(E_MODE)+99)/100;
  e[E_MODE]=snes_layout() ? (Box){cl+pad,126+pad+mode,7,0} :
                            (Box){cl-22,201,7,0};
  e[E_DPAD]=(Box){cl,126,33,0};
  e[E_A]=(Box){cr+gap,cy,12,0};
  e[E_B]=(Box){cr,cy+gap,12,0};
  e[E_X]=(Box){cr,cy-gap,12,0};
  e[E_Y]=(Box){cr-gap,cy,12,0};
  e[E_MENU]=(Box){cl-16,49,12,0};
  int bag=(12*control_size(E_BAG)+99)/100;
  int bag_x=cr-radius-bag-6;
  e[E_BAG]=(Box){bag_x,SDL_min(171,cy+radius+bag+4),12,0};
  if (g_cfg.context_buttons) {
    /* The action pad can be lower when all three HUD rows are visible. */
    e[E_BAG].x=SDL_min(bag_x,cr-gap-radius-bag-3);
    e[E_BAG].y=cy+gap;
  }
  int fast=(12*control_size(E_FAST)+99)/100;
  int menu=(12*control_size(E_LAUNCHER)+99)/100;
  int fast_x=ts.lw-1-HUD_SIDE_INSET-fast;
  int menu_x=fast_x-fast-menu-3;
  int row=HUD_SIDE_INSET+SDL_max(fast,menu);
  int shoulder=(12*SDL_max(control_size(E_L),control_size(E_R))+99)/100;
  e[E_L]=(Box){cl,HUD_SIDE_INSET+shoulder,12,0};
  e[E_R]=(Box){cr,HUD_SIDE_INSET+shoulder+money_space,12,0};
  if (snes_layout() && !touch_placement(&g_cfg,E_R)->hidden) {
    fast_x=cr-shoulder-fast-4;
    menu_x=fast_x-fast-menu-3;
    row=SDL_max(row,HUD_SIDE_INSET+shoulder);
  }
  e[E_LAUNCHER]=(Box){menu_x,row+money_space,12,0};
  e[E_FAST]=(Box){fast_x,row+money_space,12,0};
  int start_x=cr;
  if (g_cfg.context_buttons) {
    int start=(24*control_size(E_START)+99)/100;
    /* Keep Start below the cluster on short screens, above it when there
       isn't room for the shortcut, a bag and a full-height action pad. */
    int start_y=201;
    if (cy+gap+radius+4>=start_y-(8*control_size(E_START)+99)/100) {
      start_x=SDL_max(ts.lw/2,e[E_BAG].x-bag-start-5);
      if (start_x+start+3>=e[E_BAG].x-bag) {
        start_x=ts.lw/2;
        start_y=HUD_SIDE_INSET+money_space+(8*control_size(E_START)+99)/100;
      }
    }
    e[E_START]=(Box){start_x,start_y,24,8};
  } else e[E_START]=(Box){start_x,201,24,8};
  e[E_SELECT]=(Box){cl-6,201,24,8};
  SDL_Rect money=gameplay_money_rect(ts.lw,false);
  for (int i=0; i<NE; i++) {
    const struct TouchPlacement *p=touch_placement(&g_cfg,i);
    int rx=(e[i].w*control_size(i)+99)/100;
    int ry=(i==E_START || i==E_SELECT) ? (8*control_size(i)+99)/100 : rx;
    if (p->x>=0) e[i].x=p->x*(ts.lw-1)/1000;
    if (p->y>=0) e[i].y=p->y*(LH-1)/1000;
    e[i].x=SDL_clamp(e[i].x,rx+HUD_SIDE_INSET,ts.lw-1-rx-HUD_SIDE_INSET);
    e[i].y=SDL_clamp(e[i].y,ry+HUD_SIDE_INSET,LH-1-ry-HUD_SIDE_INSET);
    SDL_Rect rect={e[i].x-rx,e[i].y-ry,2*rx+1,2*ry+1};
    if (SDL_HasRectIntersection(&rect,&money)) e[i].y=money_space+HUD_SIDE_INSET+ry;
  }
}

static bool control_hit(int i,float x,float y)
{
  const struct TouchPlacement *p=touch_placement(&g_cfg,i);
  if (p->hidden) return false;
  const Box *b=&ts.e[i];
  float dx=(x-b->x)*100/control_size(i), dy=(y-b->y)*100/control_size(i);
  if (i==E_START || i==E_SELECT) return fabsf(dx)<=27 && fabsf(dy)<=11;
  int r=b->w+(i>=E_MENU && i!=E_MODE ? 1 : 6);
  return dx*dx+dy*dy<=r*r;
}
/* One finger owns the moving base until release. Layout always starts at home. */
static void follow_stick(void)
{
  for (int i=0;i<FINGERS;i++) {
    if (ts.f[i].on && ts.f[i].role==R_DPAD) {
      ts.e[E_DPAD].x=ts.f[i].stick_x;
      ts.e[E_DPAD].y=ts.f[i].stick_y;
      break;
    }
  }
}

enum ActionIcon { HIDDEN, CLASSIC, TALK, HAND, GIFT, BOOT, TOOL, CAST, REEL, ACCEPT, BACK, DIARY,
                  SPRING_IN, SPRING_OUT, BUY, SCHEDULE, MOUNT, DISMOUNT, FEED, SHIP, INCUBATE, PAINT, SWAP, JUMP, SLEEP,
                  TAKE_SACK, STORE_SACK, LOAD_SACK, THROW_HAY, TAKE_PAINT, TOOLS, TAKE_TOOL, PICKUP, DROP,
                  TAKE_HAY, TAKE_EGG, TAKE_DOG, SET_DOG, TAKE_HEN, WATCH, CALENDAR, TAKE_FENCE,
                  MILK_COW, BRUSH_PET, REFILL, WATER, SOW, CURE, RING, DRINK, CHOOSE_PAINT };

static bool horse_space(int px,int py,int dx,int dy,bool mounting);

static enum ActionIcon facing_object(int px, int py, int dx, int dy, bool carrying,
                                     bool counter_in_front)
{
  if (hm_rd16(g_ram,HM_FLAGS_60)&0x4000) return carrying ? DROP : HIDDEN;
  int reach = counter_in_front ? 12 : 16;
  for (unsigned i=0; i<hm_event_count(g_ram); i++) {
    const uint8_t *slot=g_ram+hm_event_address(i);
    if (!(slot[SLOT_IN_USE]&1) || !(slot[SLOT_FLAGS]&1) || (slot[SLOT_FLAGS]&0x40)) continue;
    int sx=hm_rd16(slot,SLOT_X)-px, sy=hm_rd16(slot,SLOT_Y)-py;
    int ahead=sx*dx+sy*dy;
    if (ahead<0 || abs(sx*dy-sy*dx)>12) continue;
    /* The first day's introductions at a counter require approaching the
     * person. Later, the original event reach can extend across the counter. */
    if (counter_in_front ? ahead>reach : abs(ahead-reach)>12) continue;
    if (slot==g_ram+HM_DOG_EVENT_SLOT) return carrying ? DROP : TAKE_DOG;
    if (slot==g_ram+HM_HORSE_EVENT_SLOT) {
      if (carrying) return DROP;
      if (g_ram[HM_HORSE_AGE]!=0x15 || (hm_rd16(g_ram,HM_GAME_STATE)&4)) return HIDDEN;
      return horse_space(px,py,dx,dy,true) ? MOUNT : HIDDEN;
    }
    if ((i>=COW_SLOT0 && i<CHICKEN_SLOT0) ||
        (i>=HM_BASE_EVENT_SLOTS && i<HM_EXTRA_HEN_SLOT)) return carrying ? DROP : TALK;
    if (i>=CHICKEN_SLOT0) return carrying ? DROP : TAKE_HEN;
    return carrying && g_ram[HM_ITEM_ON_HAND] ? GIFT : TALK;
  }
  return carrying ? DROP : HIDDEN;
}

/* Read the same map as GetTileContent, including both extended farm axes. */
static unsigned touch_tile(int x,int y)
{
  if (x<0 || y<0 || (hm_rd16(g_ram,HM_FLAGS_5C)&8)) return 0;
  unsigned expanded=hm_farm_extension_active(g_ram);
  int col=x/16, row=y/16;
  if (expanded) return hm_farm_extension_bounds(expanded,col,row) ? hm_farm_current_tile(g_ram,col,row) : 0;
  int width=g_ram[HM_MAP_WIDTH]==1 ? 16 : g_ram[HM_MAP_WIDTH]==2 ? 32 : 64;
  if (col>=width || row>=64) return 0;
  return g_ram[HM_MAP_TILES+row*width+col];
}

static unsigned target_tile(int x,int y,unsigned dir)
{
  unsigned type=touch_tile(x,y);
  if (g_ram[HM_MAP_ID]<4 && type==HM_REINFORCED_FENCE_TILE) type=HM_WOOD_FENCE_TILE;
  uint32_t table=hm_rd24(g_ram,HM_TILE_PROPS);
  unsigned sides=hm_bus_rd8(g_ram,table+4*type+3);
  if ((sides&(1u<<dir)) && (sides&(16u<<(g_ram[HM_SEASON]&3)))) return type;
  return hm_bus_rd8(g_ram,table+4*type+2)&0x80 ? 0 : type;
}

/* Preview the horse script's two collision probes without running them:
 * CollideEventObjects would overwrite the live slots' pressed flags.
 * Mount checks the ground 13px ahead and objects 32px ahead. Dismount
 * tries the two perpendicular sides, with both probes at 16px. */
static bool landing_clear(int px,int py,int dx,int dy,int dist,int object_dist,bool horse)
{
  int dir=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
  if (!(hm_rd16(g_ram,HM_FLAGS_5C)&8)) for (int side=-6;side<=6;side+=12) {
    int x=px+(dist+6)*dx+side*dy, y=py+(dist+6)*dy+side*dx;
    unsigned raw=touch_tile(x,y), tile=raw;
    if (g_ram[HM_MAP_ID]<4 && tile==HM_REINFORCED_FENCE_TILE) tile=HM_WOOD_FENCE_TILE;
    uint32_t props=hm_rd24(g_ram,HM_TILE_PROPS)+4*tile;
    unsigned collision=hm_bus_rd8(g_ram,props+2), sides=hm_bus_rd8(g_ram,props+3);
    bool applies=(sides&(1u<<dir)) && (sides&(16u<<(g_ram[HM_SEASON]&3)));
    if (!applies && (collision&0x80)) continue;
    if (horse && applies && tile>=0xc0 && tile<0xd0) return false;
    if (g_hm_walk_walls || (g_hm_crops_passable && g_ram[HM_MAP_ID]<4 && raw>=0x1e && raw<=0x6f)) continue;
    if (collision&(1 | ((x&8)?4:2) | ((y&8)?16:8))) return false;
  }
  if (hm_rd16(g_ram,HM_FLAGS_60)&0x4000) return true;
  dist=object_dist;
  for (unsigned i=0;i<hm_event_count(g_ram);i++) {
    const uint8_t *slot=g_ram+hm_event_address(i);
    if (!slot[SLOT_IN_USE] || (slot[SLOT_IN_USE]&2)) continue;
    if (abs((int)hm_rd16(slot,SLOT_X)-px-dist*dx)<=12 &&
        abs((int)hm_rd16(slot,SLOT_Y)-py-dist*dy)<=12) return false;
  }
  return true;
}

static bool horse_space(int px,int py,int dx,int dy,bool mounting)
{
  return landing_clear(px,py,dx,dy,mounting ? 13 : 16,mounting ? 32 : 16,true);
}

static bool dog_space(int px,int py,int dx,int dy,int dir)
{
  if (!(hm_rd16(g_ram,HM_FLAGS_60)&0x4000)) {
    for (unsigned i=0;i<hm_event_count(g_ram);i++) {
      const uint8_t *slot=g_ram+hm_event_address(i);
      if (!slot[SLOT_IN_USE] || (slot[SLOT_IN_USE]&2)) continue;
      if (abs((int)hm_rd16(slot,SLOT_X)-px-16*dx)<=12 &&
          abs((int)hm_rd16(slot,SLOT_Y)-py-16*dy)<=12) return false;
    }
  }
  static const int offsets[]={7,26,16};
  for (int i=0;i<3;i++) {
    unsigned tile=target_tile(px+dx*offsets[i],py+dy*offsets[i],dir);
    if (tile==0xff || (hm_bus_rd8(g_ram,hm_rd24(g_ram,HM_TILE_PROPS)+4*tile+2)&31)) return false;
    if (i==2 && (tile==0xe1 || (tile>=0xc0 && tile<0xd0))) return false;
  }
  return true;
}

/* Items land at different distances from the 7px interaction point.
 * Use the same ranges as ItemLands, FodderIntoFeedBox and special_place. */
static enum ActionIcon carried_action(int px,int py,int dx,int dy,unsigned dir)
{
  unsigned item=hm_base_item(g_ram[HM_ITEM_ON_HAND]), map=g_ram[HM_MAP_ID];
  if (map!=HM_BARN_MAP && map!=HM_COOP_MAP && map>=4) return HIDDEN;
  if (item==0x1a && (map==HM_BARN_MAP || map==HM_COOP_MAP)) {
    if (mods_hand_feed_target()>=0) return FEED;
    int x=px+dx*22, y=py+dy*22;
    unsigned tile=target_tile(x,y,dir);
    int trough=hm_livestock_expanded(g_ram) ? hm_trough_index(map,x,y) :
               tile>=0xe2 && tile<=0xee ? (int)tile-0xe2 : -1;
    if (trough>=0 && !(hm_feed_bits(g_ram,map==HM_BARN_MAP)&(1u<<trough))) return FEED;
  }
  if (g_ram[HM_HOUR]<17 && target_tile(px+dx*32,py+dy*32,dir)==0xf2 &&
      hm_bus_rd8(g_ram,HM_ROM(0x819fde)+2*item+1)) return SHIP;
  if (map==HM_COOP_MAP && item==HM_EGG_ITEM && target_tile(px+dx*16,py+dy*16,dir)==0xf7) {
    bool occupied=hm_livestock_expanded(g_ram) ?
      (hm_coop_incubators(g_ram)&(1u<<hm_coop_incubator_row(py+dy*16)))!=0 :
      (hm_rd16(g_ram,HM_FLAGS_6E)&0x2000)!=0;
    if (!occupied) return INCUBATE;
  }
  return HIDDEN;
}

static enum ActionIcon facing_action(uint16_t state)
{
  switch (workshop_action()) {
    case WS_NONE: case WS_THROW: case WS_LOAD_SIGN: break;
    case WS_BUY: return BUY;
    case WS_PAINT: return TAKE_PAINT;
    case WS_BAG: return workshop_bag_stored() ? TAKE_SACK : STORE_SACK;
    case WS_LOAD: return g_ram[HM_SACK_HAY]<HM_SACK_CAPACITY && hm_rd16(g_ram,HM_STORED_GRASS) ? LOAD_SACK : HIDDEN;
    case WS_FEED: return FEED;
  }
  static const int dx[]={0,0,1,-1}, dy[]={1,-1,0,0};
  unsigned dir=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
  int px=hm_rd16(g_ram,HM_PLAYER_X), py=hm_rd16(g_ram,HM_PLAYER_Y);
  if (state&0x0800) return dog_space(px,py,dx[dir],dy[dir],dir) ? SET_DOG : HIDDEN;
  if (state&0x0010)
    return horse_space(px,py,dy[dir],dx[dir],false) ||
           horse_space(px,py,-dy[dir],-dx[dir],false) ? DISMOUNT : HIDDEN;
  bool carrying=(state&2)!=0;
  if (carrying) {
    if (helper_interaction()==HELPER_GIFT) return GIFT;
    enum ActionIcon drop=carried_action(px,py,dx[dir],dy[dir],dir);
    if (drop!=HIDDEN) return drop;
  } else {
    enum HelperInteraction helper=helper_interaction();
    if (helper==HELPER_SIGN) return DIARY;
    if (helper==HELPER_SCHEDULE) return SCHEDULE;
    if (helper==HELPER_TOOLS) return TOOLS;
    if (helper==HELPER_TALK) return TALK;
    if (mods_at_paint_shelf()) return CHOOSE_PAINT;
  }
  int tx=px+dx[dir]*7, ty=py+dy[dir]*7;
  if (hm_rd16(g_ram,HM_FLAGS_5C)&8) return carrying ? DROP : HIDDEN;
  unsigned type=touch_tile(tx,ty);
  if (g_ram[HM_MAP_ID]<4 && type==HM_REINFORCED_FENCE_TILE) type=HM_WOOD_FENCE_TILE;
  uint32_t table=hm_rd24(g_ram,HM_TILE_PROPS);
  uint32_t props=table+4*type;
  unsigned sides=hm_bus_rd8(g_ram,props+3), flags=hm_bus_rd8(g_ram,props+1);
  unsigned collision=hm_bus_rd8(g_ram,props+2), season=g_ram[HM_SEASON]&3;
  bool day_one=!(hm_rd16(g_ram,HM_FLAGS_68)&1);
  bool solid=(collision&1) || (collision&((tx&8) ? 4 : 2)) || (collision&((ty&8) ? 16 : 8));
  if ((collision&0x80) && (!(sides&(1u<<dir)) || !(sides&(16u<<season)))) type=0;
  if (carrying) return facing_object(px,py,dx[dir],dy[dir],true,day_one && solid);
  if (hm_rd16(g_ram,HM_FLAGS_60)&6) return type==0xf5 ? SPRING_OUT : HIDDEN;
  if (type>=0xf0) {
    if (!(flags&1)) return HIDDEN;
    switch (hm_bus_rd8(g_ram,props)) {
    case 0x02: return hm_rd16(g_ram,HM_STORED_WOOD)>=2 ? TAKE_FENCE : HIDDEN;
    case 0x0f: case 0x12: case 0x13: return WATCH;
    case 0x10: return (hm_rd16(g_ram,HM_FLAGS_6E)&0x10) ||
                      hm_rd16(g_ram,HM_PLAYER_TILE_1)!=hm_rd16(g_ram,HM_PLAYER_TILE_2) ? HIDDEN : SLEEP;
    case 0x15: return hm_rd16(g_ram,HM_STORED_GRASS) ? TAKE_HAY : HIDDEN;
    case 0x53: return TAKE_EGG;
    case 0x1e: return CALENDAR;
    case 0x40: case 0x54: case 0x55: case 0x57:
    case 0x14: case 0x26: case 0x2d: case 0x33: case 0x36: case 0x3f: return DIARY;
    case 0x1d: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f: case 0x50: return TAKE_FENCE;
    case 0x2e: return day_one ? HIDDEN : BUY;  /* the livestock counter opens after the introduction */
    case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2b: case 0x2c:
    case 0x2f: case 0x30: case 0x31: case 0x32: case 0x34:
    case 0x37: case 0x38: case 0x39: case 0x3a: case 0x3b: case 0x3c:
    case 0x3d: case 0x3e: return g_ram[HM_MAP_ID]==0x26 ? TAKE_TOOL : BUY;
    case 0x51: case 0x52: return DRINK;
    case 0x41: return SPRING_IN;
    case 0x01: case 0x03: case 0x05: case 0x08: case 0x09: case 0x0a: case 0x0b:
    case 0x0c: case 0x0d: case 0x0e: case 0x16: case 0x17: case 0x18: case 0x19:
    case 0x1a: case 0x1b: case 0x1c: case 0x1f: case 0x20: case 0x21: case 0x22:
    case 0x23: case 0x24: case 0x25: case 0x56: return HIDDEN;
    default: return HAND;
    }
  }
  if (type>=0xe0) return HIDDEN;
  if (type>=0xd0) return DIARY;
  if (type>=0xc0) return hm_door_has_notice(g_ram,props) ? DIARY : HIDDEN;
  if (season>=2 && ((type&~1u)==0x38 || (type&~1u)==0x52 || (type&~1u)==0x60 || (type&~1u)==0x6e))
    return HIDDEN;
  if (type && (flags&0x80)) {
    unsigned item=hm_bus_rd8(g_ram,PICK_UP_ITEMS+4*type+season);
    if (g_ram[HM_MAP_ID]==0x26) return TAKE_TOOL;
    if (hm_base_item(item)==HM_EGG_ITEM) return TAKE_EGG;
    if (type==HM_WOOD_FENCE_TILE) return TAKE_FENCE;
    return (item>=0x44 && item<=0x56) || (item>=0x1b && item<=0x1d) ? BUY : PICKUP;
  }
  unsigned ground_collision=type ? collision : hm_bus_rd8(g_ram,table+2);
  if (ground_collision&1) return HIDDEN;  /* PressAOnTile stops before checking event objects */
  return facing_object(px,py,dx[dir],dy[dir],false,day_one && solid);
}

/* Preview the footprint of the equipped tool without running the tool
 * routines, which also write the live tile, collision and animation state. */
static enum ActionIcon tool_action(void)
{
  unsigned tool=g_ram[HM_TOOL_SELECTED], map=g_ram[HM_MAP_ID];
  int dir=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
  int dx=(dir==2)-(dir==3), dy=(dir==0)-(dir==1);
  int px=hm_rd16(g_ram,HM_PLAYER_X), py=hm_rd16(g_ram,HM_PLAYER_Y);
  int x=px+16*dx, y=py+16*dy;
  if (tool==HM_TOOL_HAY_BAG) {
    enum WorkshopAction action=workshop_action();
    if (action==WS_LOAD_SIGN && g_ram[HM_SACK_HAY]<HM_SACK_CAPACITY && hm_rd16(g_ram,HM_STORED_GRASS))
      return LOAD_SACK;
    return action==WS_THROW ? THROW_HAY : HIDDEN;
  }
  if (tool==9 || tool==10 || tool==14 || tool==15) {
    for (unsigned i=0;i<hm_event_count(g_ram);i++) {
      const uint8_t *s=g_ram+hm_event_address(i);
      bool cow=(i>=COW_SLOT0 && i<CHICKEN_SLOT0) || (i>=HM_BASE_EVENT_SLOTS && i<HM_EXTRA_HEN_SLOT);
      if (!cow) continue;
      if (!(s[SLOT_IN_USE]&1) || !(s[SLOT_FLAGS]&1) || (s[SLOT_FLAGS]&0x40) ||
          abs((int)hm_rd16(s,SLOT_X)-x)>12 || abs((int)hm_rd16(s,SLOT_Y)-y)>12) continue;
      /* The first cow in reach receives the input. Do not offer a spent
       * daily action or use up a bottle on an ineligible animal. */
      const uint8_t *rec=g_ram+hm_cow_record(hm_livestock_index(true,i));
      unsigned status=rec[ANIMAL_STATUS], daily=rec[COW_DAILY];
      if (!(status&1) || (tool==14 && ((status&0x78)!=8 || (daily&2))) ||
          (tool==15 && (daily&1)) || (tool==9 && (status&0x28)!=0x28) ||
          (tool==10 && ((status&0xc8)!=8 || (daily&0x80) ||
           g_ram[HM_COW_N]>=hm_livestock_limit(g_ram) || hm_cow_maternity_available(g_ram)<0)))
        return HIDDEN;
      return tool==14 ? MILK_COW : tool==15 ? BRUSH_PET : tool==9 ? CURE : TOOL;
    }
    return HIDDEN;
  }
  if (tool==0x19 || tool==0x1a) {
    if (map!=(tool==0x19 ? HM_COOP_MAP : HM_BARN_MAP)) return HIDDEN;
    x+=dx*6; y+=dy*6;
    unsigned tile=target_tile(x,y,dir);
    int trough=hm_livestock_expanded(g_ram) ? hm_trough_index(map,x,y) :
               tile>=0xe2 && tile<=0xee ? (int)tile-0xe2 : -1;
    return trough>=0 && !(hm_feed_bits(g_ram,map==HM_BARN_MAP)&(1u<<trough)) ? FEED : HIDDEN;
  }
  if (tool==0x0b) return RING;
  if (tool==0x0d) {
    if (map>=4) return HIDDEN;
    unsigned t=target_tile(x,y,dir);
    if (t==0xc3 || (t>=0xe2 && t<=0xe4)) return PAINT;
    if (dir==1 && g_hm_choose_paint && g_ram[HM_PAINT_CAN] && g_ram[HM_PAINT_CAN]<=HM_PAINT_COLORS) {
      for (int i=0;i<HM_PAINT_SECTION_COUNT;i++) {
        HmPaintRect front=hm_paint_building_rect(g_ram,i);
        if (x>=front.x0 && x<front.x1 && y>=front.y1-16 && y<front.y1+8) return PAINT;
      }
      if ((hm_rd16(g_ram,HM_FLAGS_64)&0x80) && x>=0x60 && x<0xd0 && y>=0x130 && y<0x150) return PAINT;
    }
    return HIDDEN;
  }
  bool seeds=(tool>=5 && tool<=8) || tool==12;
  bool water=tool==0x10 || tool==0x15;
  unsigned base=tool&15;
  if (!water && !seeds && tool>0x14) return TOOL;
  unsigned bit=seeds ? 32 : water ? 16 : 1u<<(base-1);
  bool area=tool==0x11 || tool==0x15 || (seeds && !g_hm_single_seed);
  int count=area ? 9 : tool==0x12 ? 6 : 1;
  for (int i=0;i<count;i++) {
    int tx=x+16*i*dx, ty=y+16*i*dy;
    if (area) {
      uint32_t at=HM_ROM(0x8292fa)+i*4;
      tx=px+16*(int16_t)hm_bus_rd16(g_ram,at);
      ty=py+16*(int16_t)hm_bus_rd16(g_ram,at+2);
    }
    unsigned t=target_tile(tx,ty,dir);
    if (tool==0x10) {
      if (map>=0x10 && map<0x14) return t==0xf0 || t==0xf4 ? REFILL : HIDDEN;
      if (map>=4 && map<0x3d) return HIDDEN;
      if (t==0xf0 || (t>=0xf9 && t<=0xfd)) return REFILL;
    }
    if (t && t<0xa0 && (hm_bus_rd8(g_ram,hm_rd24(g_ram,HM_TILE_PROPS)+4*t+1)&bit))
      return seeds ? SOW : water ? WATER : TOOL;
  }
  return HIDDEN;
}

static bool tv_no_touch, tv_device;
void touch_tv_mode(int capabilities)
{
  tv_device=capabilities!=0;
  tv_no_touch=capabilities==1;
}

static enum ActionIcon context_icon(int i)
{
  int mode=g_ram[HM_INPUT_STATE];
  if (mode!=1) {
    if (i==E_A && (mode==3 || mode==5 || (mode==2 && (g_ram[HM_TEXT_BOX_STATE]&0x3d)))) return ACCEPT;
    if (i==E_B && (mode==3 || mode==5)) return BACK;
    return HIDDEN;
  }
  uint16_t state=hm_rd16(g_ram,HM_GAME_STATE), action=hm_rd16(g_ram,HM_PLAYER_ACTION);
  if (!mods_action_ready()) return HIDDEN;
  if (action==0x11 || action==0x12) return i==E_Y ? REEL : HIDDEN;
  if (action==0xf) return i==E_Y ? CAST : HIDDEN;
  if (i==E_A) return facing_action(state);
  if (state&0x20) return HIDDEN;
  if (i==E_B) {
    int dir=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
    int dx=(dir==2)-(dir==3), dy=(dir==0)-(dir==1);
    int x=hm_rd16(g_ram,HM_PLAYER_X), y=hm_rd16(g_ram,HM_PLAYER_Y);
    unsigned tile=target_tile(x+7*dx,y+7*dy,dir);
    unsigned props=hm_bus_rd8(g_ram,hm_rd24(g_ram,HM_TILE_PROPS)+4*tile+2);
    if ((state&0x800) || !(props&0x60)) return BOOT;
    int dist=(props&0x20) ? 28 : 33;
    if (!landing_clear(x,y,dx,dy,dist,32,false)) return BOOT;
    if (g_hm_helper_player_collision)
      for (int j=0;j<dist;j++,x+=dx,y+=dy)
        if (g_hm_helper_player_collision(x,y,x+dx,y+dy)) return BOOT;
    return JUMP;
  }
  if (i==E_X && !(state&0x812) && g_ram[HM_TOOL_BACKPACK]!=g_ram[HM_TOOL_SELECTED] &&
      (!host_gameplay_icons() || touch_placement(&g_cfg,HUD_PACK)->hidden)) return SWAP;
  if (i!=E_Y || (state&0x812)) return HIDDEN;
  if (!g_ram[HM_TOOL_SELECTED] || (hm_rd16(g_ram,HM_FLAGS_60)&0x8000)) return HIDDEN;
  return tool_action();
}

static enum ActionIcon face_icon(int i,bool preview)
{
  if (!g_cfg.context_buttons) return CLASSIC;
  if (preview) return i==E_A ? TALK : i==E_B ? BOOT : i==E_Y ? TOOL : CLASSIC;
  return context_icon(i);
}

static int face_at(float x, float y)
{
  for (int i = 0; i < 4; i++) if (face_icon(E_A+i,false)!=HIDDEN && control_hit(E_A + i,x,y)) return i;
  return -1;
}
static uint16_t dpad_dir(float x, float y)
{
  float dx = x - ts.e[E_DPAD].x, dy = y - ts.e[E_DPAD].y;
  float dead=(g_cfg.analog_stick ? 4 : 6)*control_size(E_DPAD)/100.f;
  if (dx * dx + dy * dy < dead*dead) return 0;                    /* the middle: nothing */
  float ax = fabsf(dx), ay = fabsf(dy);
  uint16_t m = 0;
  if (ax > ay * 0.42f) m |= dx < 0 ? B_LEFT : B_RIGHT;        /* eight ways */
  if (ay > ax * 0.42f) m |= dy < 0 ? B_UP : B_DOWN;
  return m;
}

/* Map both touch and the remote to the native dialog controls. The
 * shed guide has an explicit Exit row and no B handler in ListInputs. */
static uint16_t confirm_page(void)
{
  if (g_ram[HM_INPUT_STATE]==2 && (g_ram[HM_TEXT_BOX_STATE]&0x3d)==1) {
    hm_reveal_page=true;
    return 0;
  }
  return B_A;
}

uint16_t touch_back(void)
{
  if (g_ram[HM_INPUT_STATE]==3) {
    g_ram[HM_ARROW_PLACE]=11;
    return B_A;
  }
  if (g_ram[HM_INPUT_STATE]==2) {
    unsigned box=g_ram[HM_TEXT_BOX_STATE];
    if (box&0x10) return 0; /* never confirm an answer with Back */
    return confirm_page();
  }
  return B_B;
}

/* what a finger landing at (x, y) does */
static void land(Finger *f)
{
  float x = f->lx, y = f->ly;
  f->role = R_NONE; f->mask = 0;
  if (mods_intro_touch_only() || mods_controls_waiting()) return;
  if (ts.visible) {
    if (!choice_pad() && !touch_walk_enabled() && control_hit(E_MODE,x,y)) {
      f->role = R_MODE;

      return;
    }
    int k = face_at(x, y);
    if (k >= 0) {
      f->role = R_FACE;
      f->mask = !g_cfg.context_buttons ? kFace[k] : k==0 ? confirm_page() :
                kFace[k]==B_B ? touch_back() : kFace[k];
      return;
    }
    if (snes_layout()) {
      for (int i=E_L;i<=E_SELECT;i++) if (control_hit(i,x,y)) {
        f->role=R_BTN; f->mask=classic_masks[i-E_L]; return;
      }
    }
    if (mods_start_available() && control_hit(E_START,x,y)) { f->role = R_BTN; f->mask = B_START; return; }
    if (show_bag() && control_hit(E_BAG,x,y)) { f->role = R_BAG; return; }
    if (control_hit(E_LAUNCHER,x,y)) { f->role = R_LAUNCHER; ts.request = 2; return; }
    if (control_hit(E_FAST,x,y)) { f->role = R_FAST; return; }
    Box *pad=&ts.e[E_DPAD];
    float dx=x-pad->x, dy=y-pad->y;
    float reach=pad->w*control_size(E_DPAD)/100.f;
    float capture_radius=reach*1.8f;
    bool near=!g_cfg.placement[E_DPAD].hidden &&
              dx*dx+dy*dy<=capture_radius*capture_radius;
    if ((!touch_walk_enabled() || choice_pad()) && (control_hit(E_DPAD,x,y) || near)) {
      for (int i=0;i<FINGERS;i++)
        if (ts.f[i].on && ts.f[i].role==R_DPAD) return;
      if (near && dx*dx+dy*dy>reach*reach) {
        int radius=(int)ceilf(reach)+HUD_SIDE_INSET;
        pad->x=SDL_clamp((int)lroundf(x),radius,ts.lw-1-radius);
        pad->y=SDL_clamp((int)lroundf(y),radius,LH-1-radius);
      }
      f->stick_x=pad->x; f->stick_y=pad->y;
      f->role=R_DPAD; f->mask=dpad_dir(x,y);
      return;
    }
  }
  if (touch_walk_enabled() && g_ram[HM_INPUT_STATE]==1 && x>=ts.gx0 && x<ts.gx1 && ts.field) {
    f->role=R_WALK;
    ts.field(f->wx,f->wy,3,true);
    return;
  }
  if (g_cfg.mouse && ts.field && x >= ts.gx0 && x < ts.gx1) {
    f->role = R_FIELD;
    ts.field(f->wx, f->wy, 0, false);
  }
}

static Finger *finger(SDL_FingerID id, bool make)
{
  for (int i = 0; i < FINGERS; i++) if (ts.f[i].on && ts.f[i].id == id) return &ts.f[i];
  if (!make) return NULL;
  for (int i = 0; i < FINGERS; i++)
    if (!ts.f[i].on) { memset(&ts.f[i], 0, sizeof ts.f[i]); ts.f[i].on = true; ts.f[i].id = id; return &ts.f[i]; }
  return NULL;
}

/* The HUD, OK and the picker share the same action list. Never overwrite
 * the open picker's bindings with those of the next rendered frame. */
typedef struct { enum ActionIcon icon; uint16_t key; } TvAction;
static TvAction picker[3], pending;
static int picker_count;
static bool picker_shortcuts;

static const char *action_label(enum ActionIcon icon)
{
  static const char *const labels[]={
    [TALK]="Talk", [HAND]="Interact", [GIFT]="Give", [ACCEPT]="Confirm", [BACK]="Back",
    [CAST]="Cast", [REEL]="Reel in", [DIARY]="Read", [BUY]="Buy", [BOOT]="Run / walk",
    [SCHEDULE]="Weekly schedule", [MOUNT]="Mount", [DISMOUNT]="Dismount",
    [FEED]="Feed", [SHIP]="Ship", [INCUBATE]="Incubate", [PAINT]="Apply paint", [CHOOSE_PAINT]="Choose paint", [TAKE_PAINT]="Take paint",
    [SWAP]="Switch tool", [JUMP]="Jump", [SLEEP]="Sleep",
    [TAKE_SACK]="Take hay bag", [STORE_SACK]="Store hay bag", [LOAD_SACK]="Fill hay bag",
    [THROW_HAY]="Throw hay",
    [SPRING_IN]="Get in", [SPRING_OUT]="Get out", [TOOLS]="Milo's tools", [TAKE_TOOL]="Take tool",
    [PICKUP]="Pick up", [DROP]="Put down", [TAKE_HAY]="Take hay", [TAKE_EGG]="Collect egg",
    [TAKE_DOG]="Pick up dog", [SET_DOG]="Put dog down", [TAKE_HEN]="Pick up chicken",
    [WATCH]="Watch TV", [CALENDAR]="Calendar", [TAKE_FENCE]="Take fence", [MILK_COW]="Milk cow",
    [BRUSH_PET]="Brush animal", [REFILL]="Fill watering can", [WATER]="Water", [SOW]="Sow seeds",
    [CURE]="Give medicine", [RING]="Ring bell", [DRINK]="Buy drink"
  };
  if (icon==TOOL) return tool_name(g_ram[HM_TOOL_SELECTED]);
  return T(labels[icon] ? labels[icon] : "Interact");
}

static int tv_actions(TvAction out[3],bool shortcuts)
{
  if (shortcuts) {
    if (!mods_action_ready()) return 0;
    int n=0;
    out[n++]=(TvAction){DIARY,B_START};
    if (!(hm_rd16(g_ram,HM_GAME_STATE)&0x832) && g_ram[HM_TOOL_BACKPACK]!=g_ram[HM_TOOL_SELECTED])
      out[n++]=(TvAction){SWAP,B_X};
    out[n++]=(TvAction){BOOT,TV_RUN_TOGGLE};
    return n;
  }
  int n=0;
  const int controls[]={E_A,E_B,E_Y};
  const uint16_t keys[]={B_A,B_B,B_Y};
  for (int i=0;i<3;i++) {
    enum ActionIcon icon=context_icon(controls[i]);
    if (icon!=HIDDEN && icon!=BOOT && icon!=BACK) out[n++]=(TvAction){icon,keys[i]};
  }
  return n;
}
static void tv_choose(int choice)
{
  if (choice>=0 && choice<picker_count) pending=picker[choice];
  picker_count=0;
}
bool touch_tv_picker(void (*callback)(int)) { return callback==tv_choose; }

uint16_t touch_tv_take(void)
{
  TvAction a=pending;
  pending=(TvAction){0};
  if (!a.key || host_pad_active()) return 0;
  TvAction available[3];
  int n=tv_actions(available,picker_shortcuts);
  for (int i=0;i<n;i++)
    if (available[i].key==a.key && available[i].icon==a.icon) return a.key;
  return 0;
}

uint16_t touch_tv_select(bool shortcuts)
{
  if (host_pad_active() || picker_count) return 0;
  if (mods_intro_touch_only()) return B_START;
  if (g_ram[HM_INPUT_STATE]!=1 || !hm_diary_loaded(g_ram)) return confirm_page();
  int n=tv_actions(picker,shortcuts);
  if (!n) return 0;
  if (n==1) return picker[0].key;
  const char *choices[3];
  for (int i=0;i<n;i++)
    choices[i]=picker[i].key==B_START ? T("Inventory") : action_label(picker[i].icon);
  if (n==2 ? textbox_choice(T("Choose an action"),choices[0],choices[1],tv_choose)
           : textbox_three_choices(choices[0],choices[1],choices[2],tv_choose)) {
    picker_count=n;
    picker_shortcuts=shortcuts;
  }
  return 0;
}

void touch_invalidate_texture(void) { ts.uploaded=false; }

void touch_init(bool show_at_start, TouchFieldFn field)
{
  ts.field = field;
  ts.visible = g_cfg.touch == TOUCH_ALWAYS || (g_cfg.touch == TOUCH_AUTO && show_at_start);
}

void touch_event(const SDL_Event *ev, int win_w, int win_h, int out_w, int out_h, SDL_FRect game)
{
  if (tv_no_touch || (tv_device && host_pad_active())) return;
  if (ev->type != SDL_EVENT_FINGER_DOWN && ev->type != SDL_EVENT_FINGER_MOTION &&
      ev->type != SDL_EVENT_FINGER_UP && ev->type != SDL_EVENT_FINGER_CANCELED) return;
  if (ev->tfinger.touchID == SDL_MOUSE_TOUCHID) return;            /* the mouse, as a finger: not here */
  layout(out_w, out_h, game);
  follow_stick();
  bool down = ev->type == SDL_EVENT_FINGER_DOWN;
  Finger *f = finger(ev->tfinger.fingerID, down);
  if (!f) return;
  f->lx = ev->tfinger.x * ts.lw; f->ly = ev->tfinger.y * LH;
  f->wx = ev->tfinger.x * win_w; f->wy = ev->tfinger.y * win_h;
  uint64_t now = SDL_GetTicks();
  if (down) {
    if (g_cfg.touch != TOUCH_OFF && !ts.visible) ts.visible = true;
    f->lx0 = f->lx; f->ly0 = f->ly; f->t0 = now;
    land(f);
    return;
  }
  if (ev->type == SDL_EVENT_FINGER_MOTION) {
    float dx = f->lx - f->lx0, dy = f->ly - f->ly0;
    if (dx * dx + dy * dy > 36.0f) f->moved = true;
    switch (f->role) {
    case R_WALK:
      if (f->moved && g_ram[HM_INPUT_STATE]==1) ts.field(f->wx,f->wy,3,true);
      break;
    case R_DPAD: f->mask = dpad_dir(f->lx, f->ly); break;
    case R_FIELD:
      if (f->moved && !f->held && !f->right) { f->held = true; ts.field(f->wx, f->wy, 1, true); }
      else ts.field(f->wx, f->wy, 0, false);
      break;
    default: break;
    }
    return;
  }
  /* Commit a short tap on release so holding only hides the switch. */
  if (f->role==R_MODE && ev->type==SDL_EVENT_FINGER_UP && !f->moved &&
      control_hit(E_MODE,f->lx,f->ly)) {
    if (now-f->t0>=650) g_cfg.placement[E_MODE].hidden=1;
    else g_cfg.analog_stick=!g_cfg.analog_stick;
    config_save();
  }
  /* up, or taken away by the system */
  /* Some phones deliver both edges before the next game tick. Keep one
   * press for actions and choices, never for drags or cancelled fingers. */
  if (ev->type==SDL_EVENT_FINGER_UP && !f->sampled &&
      (f->role==R_FACE || f->role==R_BTN || (f->role==R_DPAD && choice_pad())))
    ts.taps|=f->mask;
  if (f->role == R_FIELD) {
    if (f->held) ts.field(f->wx, f->wy, 1, false);
    else if (!f->right && ev->type == SDL_EVENT_FINGER_UP) { ts.field(f->wx, f->wy, 1, true); ts.field(f->wx, f->wy, 1, false); }
    ts.clear_at = now + 700;
  }
  f->on = false;
}

void touch_frame(void)
{
  uint64_t now = SDL_GetTicks();
  bool field_down = false;
  for (int i = 0; i < FINGERS; i++) {
    Finger *f = &ts.f[i];
    if (f->on && f->role==R_MODE && !f->moved && now-f->t0>=650) {
      g_cfg.placement[E_MODE].hidden=1;
      f->role=R_NONE;
      config_save();
    }
    if (!f->on || f->role != R_FIELD) continue;
    field_down = true;
    if (!f->moved && !f->held && !f->right && now - f->t0 >= 500) {   /* a long press: the right button */
      f->right = true;
      ts.field(f->wx, f->wy, 2, true);
      ts.field(f->wx, f->wy, 2, false);
    }
  }
  if (ts.clear_at && now >= ts.clear_at && !field_down) {
    ts.clear_at = 0;
    if (ts.field) ts.field(-1, -1, 0, false);
  }
}

static uint16_t held_pad(void)
{
  uint16_t m = 0;
  for (int i = 0; i < FINGERS; i++)
    if (ts.f[i].on && (ts.f[i].role == R_DPAD || ts.f[i].role == R_FACE || ts.f[i].role == R_BTN)) m |= ts.f[i].mask;
  return m;
}
uint16_t touch_pad(void)
{
  uint16_t pad=held_pad()|ts.taps;
  ts.taps=0;
  for (int i=0;i<FINGERS;i++) if (ts.f[i].on) ts.f[i].sampled=true;
  return pad;
}
static bool role_held(int role)
{
  for (int i = 0; i < FINGERS; i++) if (ts.f[i].on && ts.f[i].role == role) return true;
  return false;
}
bool touch_bag(void) { return role_held(R_BAG); }
bool touch_fast(void) { return role_held(R_FAST); }
int touch_request(void) { int r = ts.request; ts.request = 0; return r; }
void touch_input_seen(uint16_t pad)
{
  if (!pad || g_cfg.touch != TOUCH_AUTO || !ts.visible) return;
  for (int i = 0; i < FINGERS; i++) if (ts.f[i].on) return;
  ts.visible = false;
}
void touch_release_all(void)
{
  for (int i = 0; i < FINGERS; i++) ts.f[i].on = false;
  ts.taps=0;
  ts.request = 0;
}
bool touch_visible(void) { return !tv_no_touch && !(tv_device && host_pad_active()) && ts.visible && g_cfg.touch != TOUCH_OFF && !mods_intro_touch_only() && !mods_controls_waiting(); }

/* ── Drawing ───────────────────────────────────────────────────────────── */
static void disc(int cx, int cy, int r, uint32_t c)
{
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++)
      if (x * x + y * y <= r * r + r) ui_px(cx + x, cy + y, c);
}
/* A capsule made of two semicircles and a straight middle. */
static void capsule(int x,int y,int w,int h,uint32_t color)
{
  int r = (w<h ? w : h)/2;
  disc(x+r,y+r,r,color);
  disc(x+w-1-r,y+h-1-r,r,color);
  if (w>h) ui_rect(x+r,y,w-2*r,h,color);
  if (h>w) ui_rect(x,y+r,w,h-2*r,color);
}

static void cross_surface(int cx,int cy,int arm,int reach,uint32_t color)
{
  capsule(cx-reach,cy-arm,2*reach+1,2*arm+1,color);
  capsule(cx-arm,cy-reach,2*arm+1,2*reach+1,color);
}

static void cross(const Box *b, uint16_t held)
{
  int cx=b->x, cy=b->y;
  disc(cx,cy,31,C_WOOD_EDGE);
  disc(cx,cy,29,C_PAPER);
  disc(cx,cy,5,C_PAPER_DARK);
  for (int k=0; k<5; k++) {
    ui_hline(cx-k,cy-24+k,2*k+1,(held&B_UP) ? C_GOLD : C_WOOD_DARK);
    ui_hline(cx-k,cy+24-k,2*k+1,(held&B_DOWN) ? C_GOLD : C_WOOD_DARK);
    ui_vline(cx-24+k,cy-k,2*k+1,(held&B_LEFT) ? C_GOLD : C_WOOD_DARK);
    ui_vline(cx+24-k,cy-k,2*k+1,(held&B_RIGHT) ? C_GOLD : C_WOOD_DARK);
  }
}

static void stick(const Box *b)
{
  int cx=b->x, cy=b->y;
  disc(cx,cy,31,C_WOOD_EDGE);
  disc(cx,cy,29,C_PAPER);
  disc(cx,cy,22,C_PAPER_DARK);
  for (int i=0; i<FINGERS; i++) {
    if (!ts.f[i].on || ts.f[i].role!=R_DPAD) continue;
    float dx=(ts.f[i].lx-ts.e[E_DPAD].x)*100/control_size(E_DPAD);
    float dy=(ts.f[i].ly-ts.e[E_DPAD].y)*100/control_size(E_DPAD);
    float length=sqrtf(dx*dx+dy*dy);
    float scale=length>19 ? 19/length : 1;
    cx+=(int)lroundf(dx*scale);
    cy+=(int)lroundf(dy*scale);
    break;
  }
  ui_badge(cx,cy,C_WOOD_EDGE,C_PAPER);
  ui_hline(cx-4,cy-6,7,C_CREAM);
}

static void system_button(const Box *b,bool held,const char *label)
{
  capsule(b->x,b->y,b->w+1,b->h+1,C_WOOD_EDGE);
  capsule(b->x+2,b->y+2,b->w-3,b->h-3,held ? C_PAPER_DARK : C_PAPER);
  ui_text_c(UI_SMALL,b->x+b->w/2,b->y+b->h-5,label,C_WOOD_EDGE);
}
static void art(int x, int y, const char *const *rows, int n, uint32_t ink, uint32_t fill)
{
  for (int j = 0; j < n; j++)
    for (int i = 0; rows[j][i]; i++)
      if (rows[j][i] == '#') ui_px(x + i, y + j, ink);
      else if (rows[j][i] == 'c') ui_px(x + i, y + j, fill);
}
/* An ivory dial with a wooden rim, four hour marks and a pixel pictogram. */
static void shortcut_dial(const Box *b, bool held)
{
  ui_badge(b->x,b->y,C_WOOD_EDGE,held ? C_PAPER_DARK : C_PAPER);
  for (int side=-1; side<=1; side+=2) {
    ui_rect(b->x+side*9-1,b->y-1,2,3,C_WOOD_LIGHT);
    ui_rect(b->x-1,b->y+side*9-1,3,2,C_WOOD_LIGHT);
  }
}
static void icon_menu(const Box *b, bool held)     /* the pause menu: its grid of slots */
{
  shortcut_dial(b,held);
  int x = b->x - 7, y = b->y - 4;
  for (int j = 0; j < 2; j++)
    for (int i = 0; i < 3; i++) {
      ui_rect(x + i * 5, y + j * 5, 4, 4, C_INK);
      ui_rect(x + i * 5 + 1, y + j * 5 + 1, 2, 2, j ? C_WOOD_LIGHT : C_PAPER_DARK);
    }
}
static void icon_bag(const Box *b, bool held)      /* the crop bag: a sack */
{
  static const char *sack[10] = { "...##...", "..#cc#..", "...##...", "..#cc#..", ".#cccc#.",
                                  "#cccccc#", "#cccccc#", "#cccccc#", ".#cccc#.", "..####.." };
  shortcut_dial(b,held);
  art(b->x-4,b->y-5, sack, 10, C_INK, C_WOOD_LIGHT);
}
static void icon_launcher(const Box *b, bool held) /* the launcher: three lines */
{
  shortcut_dial(b,held);
  static const char *book[] = {
    ".####..####.", "######.#####", "#cccc##cccc#", "#cccc##cccc#",
    "#cccc##cccc#", "#cccc##cccc#", "######.#####", ".####..####."
  };
  art(b->x-6,b->y-4,book,8,C_WOOD_EDGE,C_WOOD_LIGHT);
}
static void icon_fast(const Box *b, bool held)     /* fast forward: two arrows */
{
  shortcut_dial(b,held);
  static const char *arrows[] = {
    "#.....#.....","##....##....","#c#...#c#...","#cc#..#cc#..","#ccc#.#ccc#.",
    "#cc#..#cc#..","#c#...#c#...","##....##....","#.....#....."
  };
  art(b->x-5,b->y-4,arrows,9,C_WOOD_EDGE,C_GOLD);
}

/* Draw the object the action will use. The pickup table is indexed by
 * the tile seven pixels ahead. Egg colour instead belongs to the nest. */
static uint8_t action_item(enum ActionIcon icon)
{
  if (icon==DROP) return g_ram[HM_ITEM_ON_HAND];
  if (icon==TAKE_HAY) return 0x1a;
  if (icon==TAKE_FENCE) return 0x57;
  int dir=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
  int x=hm_rd16(g_ram,HM_PLAYER_X)+7*((dir==2)-(dir==3));
  int y=hm_rd16(g_ram,HM_PLAYER_Y)+7*((dir==0)-(dir==1));
  unsigned tile=touch_tile(x,y);
  if (icon==TAKE_EGG) {
    for (unsigned i=0;i<hm_chicken_slots(g_ram);i++) {
      if (!hm_hen_egg(g_ram,i)) continue;
      uint16_t nx,ny;
      hm_animal_home(g_ram,false,i,&nx,&ny);
      if (x/16==nx/16 && (!hm_livestock_expanded(g_ram) || y/16==ny/16))
        return g_ram[hm_chicken_record(i)+CHICKEN_BREED]==HM_ISA_BROWN ? HM_BROWN_EGG_ITEM : HM_EGG_ITEM;
    }
    return HM_EGG_ITEM;
  }
  if (tile>=0xc0) return 0;
  return hm_bus_rd8(g_ram,PICK_UP_ITEMS+4*tile+(g_ram[HM_SEASON]&3));
}

static void action_art(enum ActionIcon icon,int x,int y)
{
  if (icon==TOOL || icon==MILK_COW || icon==BRUSH_PET || icon==WATER || icon==SOW ||
      icon==RING || icon==CURE || icon==REFILL) {
    tool_icon(x-8,y-8,g_ram[HM_TOOL_SELECTED] ? g_ram[HM_TOOL_SELECTED] : 1);
    if (icon==REFILL) {
      ui_rect(x+4,y-7,3,5,UI_RGB(0x257daf));
      ui_hline(x+3,y-4,5,UI_RGB(0x65d5ef));
    }
    return;
  }
  if (icon==TAKE_DOG || icon==SET_DOG || icon==TAKE_HEN || icon==TAKE_HAY ||
      icon==TAKE_EGG || icon==TAKE_FENCE || icon==PICKUP || icon==DROP || icon==TAKE_TOOL) {
    uint32_t sprite[256]={0};
    bool shown;
    if (icon==TAKE_DOG || icon==SET_DOG) shown=mods_pet_portrait(false,sprite);
    else if (icon==TAKE_HEN) shown=mods_livestock_sprite(false,0,true,sprite,16,16);
    else {
      uint8_t it=action_item(icon);
      if (icon==TAKE_TOOL && it>=0x2a && it<=0x43) {
        tool_icon(x-10,y-8,it-0x29);
        shown=true;
      } else shown=mods_item_sprite(it,1,sprite);
    }
    if (shown) {
      for (int i=0;i<256;i++) if (sprite[i]) ui_px(x-10+i%16,y-8+i/16,sprite[i]);
    } else action_art(HAND,x-3,y);
    bool down=icon==SET_DOG || icon==DROP;
    int sign=down ? 1 : -1;
    uint32_t ink=down ? UI_RGB(0xb3371b) : C_GREEN_DARK;
    ui_rect(x+6,y-3,2,7,ink);
    for (int j=0;j<3;j++) ui_hline(x+6-j,y+sign*(4-j),2+2*j,ink);
    return;
  }
  if (icon==CHOOSE_PAINT) icon=PAINT;
  if (icon==TAKE_PAINT) {
    uint32_t can[256];
    if (mods_can_sprite(workshop_paint_color(),can)) {
      for (int i=0;i<256;i++) if (can[i]) ui_px(x-8+i%16,y-8+i/16,can[i]);
      return;
    }
    icon=PAINT;
  }
  if (icon==THROW_HAY) {
    uint32_t hay[256];
    if (mods_item_sprite(0x1a,1,hay)) {
      for (int i=0;i<256;i++) if (hay[i]) ui_px(x-10+i%16,y-6+i/16,hay[i]);
      ui_rect(x+1,y-8,8,2,C_GOLD);
      ui_rect(x+7,y-8,2,8,C_GOLD);
      for (int i=0;i<8;i++) ui_px(x+7-i,y-7+i,C_GOLD);
      return;
    }
    icon=FEED;
  }
  if (icon==TAKE_SACK || icon==STORE_SACK || icon==LOAD_SACK) {
    uint32_t bag[16*16];
    helper_sack_icon(bag,g_ram[HM_SACK_HAY]!=0);
    for (int v=0;v<16;v++) for (int u=0;u<16;u++)
      if (bag[v*16+u]) ui_px(x-10+u,y-8+v,bag[v*16+u]);
    int sign=icon==TAKE_SACK ? -1 : 1;
    uint32_t ink=icon==STORE_SACK ? UI_RGB(0xb3371b) : UI_RGB(0x167039);
    ui_rect(x+6,y-4,2,9,ink);
    for (int i=0;i<3;i++) ui_hline(x+6-i,y+sign*(4-i),2+2*i,ink);
    return;
  }
  if (icon==MOUNT || icon==DISMOUNT) {
    uint32_t horse[16*16];
    if (mods_pet_portrait(true,horse)) {
      for (int v=0;v<16;v++) for (int u=0;u<16;u++)
        if (horse[v*16+u]) ui_px(x-11+u,y-8+v,horse[v*16+u]);
    }
    int sign=icon==MOUNT ? -1 : 1;
    uint32_t color=icon==MOUNT ? UI_RGB(0x177038) : UI_RGB(0xc43c24);
    ui_rect(x+5,y+(sign<0 ? -1 : -5),3,7,color);
    for (int k=0;k<4;k++) ui_hline(x+6-k,y+sign*(5-k),2*k+1,color);
    return;
  }
  if (icon==SCHEDULE) {
    ui_rect(x-7,y-4,15,10,C_WOOD_EDGE);
    ui_rect(x-6,y-5,6,9,C_CREAM);
    ui_rect(x+1,y-5,6,9,C_CREAM);
    for (int side=-1;side<=1;side+=2) {
      ui_hline(x+4*side-3,y-6,6,C_WOOD_EDGE);
      for (int row=-3;row<=1;row+=2) ui_hline(x+4*side-2,y+row,4,C_WOOD_LIGHT);
    }
    ui_rect(x+2,y,2,7,UI_RGB(0xc43c24));
    return;
  }
  static const char *const shapes[][11]={
    [TOOLS]={"..#####....",".##ccc#..##",".#.###..##.","...#c#.##..","...#c###...","...###c#...","..###.##...",".###...##..","###.....##.","##.......##"},
    [WATCH]={"..#.....#..","...#...#...","....###....","###########","#cccccc#cc#","#cccccc####","#cccccc#cc#","###########","..#.....#.."},
    [CALENDAR]={"..#.....#..","###########","#c#ccccc#c#","###########","#ccccccccc#","#c##c##c#c#","#ccccccccc#","#c##c##c#c#","#ccccccccc#","###########"},
    [DRINK]={".#######...",".#ccccc###.",".#######c#.",".#ccccc#c#.",".#ccccc#c#.",".#ccccc###.",".#ccccc#...",".#######..."},
    [SLEEP]={"#..........","#..##......","#.#cc######","#..##ccccc#","###########","#ccccccccc#","###########","#.........#"},
    [FEED]={".....#.....","...#c#c#...","...##c##...","..#cc#cc#..","...##c##...","...#c#c#...","###########","#ccccccccc#",".#ccccccc#.","..#######.."},
    [SHIP]={".....#.....",".....#.....","...#####...","....###....",".....#.....","###.....###","#c#######c#","#ccccccccc#",".#cc###cc#.",".#########."},
    [INCUBATE]={"....###....","...#ccc#...","..#ccccc#..","..#ccccc#..","..#ccccc#..","#..#ccc#..#","#c#######c#",".#ccccccc#.","..#######.."},
    [PAINT]={"...#####...","..#.....#..",".#########.",".#ccccccc#.",".###ccc###.",".#cc#c#cc#.",".#cc###cc#.",".#ccccccc#.",".#########."},
    [SWAP]={".......#...","........#..",".#########.","........#..",".......#...","...#.......","..#........",".#########.","..#........","...#......."},
    [JUMP]={"....###....","...#ccc#...","..#c###c#..",".#c#...#c#.","#c#....####","##......##.",".....##....","....#cc#...","....#cc#...","....####..."},
    [DIARY]={".########..",".#cccccc##.",".#c####c##.",".#cccccc##.",".#c###cc##.",".#cccccc##.",".#########.",".#ccccccc#.",".#########."},
    [SPRING_IN]={".....#.....",".....#.....","...#c#c#...","....#c#....",".....#.....","...........",".##..##..##","#cc##cc##c#",".#########."},
    [SPRING_OUT]={".......####",".......#cc#","......##cc#",".....##c###","....##c##.#","...##c##..#","...####...#","..........#","##..##..###"},
    [BUY]={".....#.....","...#####...","..#cc#cc#..","..#cc#.....","...#####...",".....#cc#..","..#cc#cc#..","...#####...",".....#....."},
    [TALK]={"..########.","##cccccccc#","#ccccccccc#","#c#cc#cc#c#","#ccccccccc#",".###cc####.","...#c#.....","...##......"},
    [HAND]={"....##.....","..###c###..","..#c#c#c###","..#cccccc#c","#.#ccccccc#","#c#ccccccc#",".#ccccccc#.","..#ccccc#..","...#####..."},
    [GIFT]={"..##..##...",".#cc##cc#..","..######...","###########","#ccc###ccc#","###########",".#cc###cc#.",".#cc###cc#.",".#########."},
    [BOOT]={".######....",".#cccc#....",".#c##c#....",".#cccc#....",".#ccc#.....","#ccccc####.","#ccccccccc#","###########"},
    [CAST]={".......###.",".....##..#.","....#....#.","...#.....#.","..#......#.",".#.......#.","##.......c.","#........#."},
    [REEL]={".....#.....","....###....","...##c##...",".....#.....",".....#.....","..##.#.....",".#cc###....","..####....."},
    [ACCEPT]={".........##","........##.",".......##..",".##...##...","..##.##....","...###.....","....#......"},
    [BACK]={"....##.....","...##......","..##.......",".#########.","..##.......","...##......","....##....."}
  };
  if ((unsigned)icon>=SDL_arraysize(shapes)) return;
  const char *const *rows=shapes[icon];
  int count=0; while (rows[count]) count++;
  uint32_t fill=icon==GIFT || icon==FEED || icon==DRINK ? C_GOLD : icon==PAINT || icon==WATCH ? UI_RGB(0x56bdb5) :
                icon==SHIP ? UI_RGB(0xe36941) : icon==INCUBATE ? C_CREAM : C_WOOD_LIGHT;
  art(x-5,y-count/2,rows,count,C_WOOD_EDGE,fill);
}

/* Keep the remote prompt in screen coordinates even when the field is
 * zoomed. The OK key belongs to the entire list when there are choices. */
static void remote_card(int width,int top,const TvAction *actions,int n)
{
  const char *labels[3];
  int font=UI_BODY, widest=0;
  for (int i=0;i<n;i++) {
    labels[i]=action_label(actions[i].icon);
    if (ui_text_w(font,labels[i])>width-90) font=UI_SMALL;
  }
  for (int i=0;i<n;i++) widest=SDL_max(widest,ui_text_w(font,labels[i]));
  int w=widest+64, h=8+20*n, left=width-12-w;
  ui_frame(left,top,w,h,C_PAPER);
  int mid=top+h/2;
  disc(left+15,mid,10,C_WOOD_EDGE);
  disc(left+15,mid,9,C_GREEN_DARK);
  disc(left+15,mid-1,8,C_GREEN);
  ui_text_c(UI_SMALL,left+15,mid+3,"OK",C_CREAM);
  ui_vline(left+29,top+5,h-10,C_PAPER_LINE);
  for (int i=0;i<n;i++) {
    int cy=top+14+20*i;
    if (i) ui_hline(left+34,cy-10,w-41,C_PAPER_LINE);
    action_art(actions[i].icon,left+44,cy);
    ui_text(font,left+56,cy+(font==UI_BODY ? 5 : 3),labels[i],C_INK);
  }
}

void touch_tv_hint(uint32_t *pixels,int width)
{
  if (host_pad_active() || mods_intro_touch_only() || mods_controls_waiting() ||
      !hm_diary_loaded(g_ram) || picker_count) return;
  TvAction actions[3];
  int n=tv_actions(actions,false);
  if (!n) return;
  ui_target(pixels,width,LH);
  bool dialogue=g_ram[HM_INPUT_STATE]!=1;
  bool low=(int)hm_rd16(g_ram,HM_PLAYER_Y)-(int16_t)hm_rd16(g_ram,HM_CAMERA_Y)>LH-22-20*n;
  remote_card(width,dialogue || low ? 42 : LH-20-20*n,actions,n);
}

void touch_tv_dialog(uint32_t *pixels,int width,unsigned controls)
{
  if (!controls || picker_count) return;
  ui_target(pixels,width,LH);
  const TvAction confirm={ACCEPT,B_A};
  int y=controls&DIALOG_TOP ? LH-58 : 10;
  remote_card(width,y,&confirm,1);
  if (controls&DIALOG_CANCEL) {
    int w=ui_text_w(UI_SMALL,T("Back"))+31;
    ui_frame(width-12-w,y+29,w,19,C_PAPER);
    action_art(BACK,width-w,y+38);
    ui_text(UI_SMALL,width+10-w,y+41,T("Back"),C_INK);
  }
}

/* Larger rows, the same symbols as the touch HUD and immediate selection. */
int touch_tv_hit(int width,int count,int x,int y)
{
  int top=195-count*28;
  if (abs(x-width/2)>94 || y<top || y>=195) return -1;
  return (y-top)/28;
}
void touch_tv_draw(int width,int count,int selected,const char *const *labels)
{
  int x=width/2-100, top=195-count*28;
  ui_frame(x,top-26,200,count*28+48,C_PAPER);
  ui_text_c(UI_BODY,width/2,top-9,T("Choose an action"),C_INK);
  for (int i=0;i<count;i++) {
    int y=top+i*28;
    ui_frame(x+6,y,188,25,i==selected ? C_SELECT : C_CREAM);
    action_art(picker[i].icon,x+21,y+12);
    ui_vline(x+35,y+5,15,C_WOOD_LIGHT);
    ui_text(ui_text_w(UI_BODY,labels[i])<=134 ? UI_BODY : UI_SMALL,x+43,y+16,labels[i],C_INK);
    if (i==selected) for (int j=0;j<5;j++) ui_vline(x+181+j,y+8+j,9-2*j,C_GREEN_DARK);
  }
  ui_text_c(UI_SMALL,width/2,209,T("OK to select   Back to cancel"),C_INK_SOFT);
}

static void control_art(int i,int x,int y,bool pressed,uint16_t held,bool preview)
{
  Box b={x,y,12,0};
  static const char *const letters[]={"A","B","X","Y"};
  switch (i) {
  case E_DPAD: if (g_cfg.analog_stick && (preview || !choice_pad())) stick(&b); else cross(&b,held); break;
  case E_MODE:
    disc(x,y,7,C_WOOD_EDGE);
    disc(x,y,6,pressed ? C_PAPER_DARK : C_PAPER);
    if (g_cfg.analog_stick) cross_surface(x,y,1,4,C_WOOD_DARK);
    else { disc(x,y,3,C_WOOD_EDGE); disc(x,y,2,C_WOOD_LIGHT); }
    break;
  case E_L: case E_R:
    shortcut_dial(&b,pressed);
    ui_text_c(UI_BODY,x,y+5,i==E_L ? "L" : "R",C_WOOD_EDGE);
    break;
  case E_SELECT: case E_START:
    b=(Box){x-24,y-8,48,16};
    system_button(&b,pressed,i==E_START ? "START" : "SELECT");
    break;
  case E_MENU: icon_menu(&b,pressed); break;
  case E_BAG: icon_bag(&b,pressed); break;
  case E_LAUNCHER: icon_launcher(&b,pressed); break;
  case E_FAST: icon_fast(&b,pressed); break;
  default:
    shortcut_dial(&b,pressed);
    enum ActionIcon icon=face_icon(i,preview);
    if (icon==CLASSIC) ui_text_c(UI_BODY,x,y+5,letters[i-E_A],C_WOOD_EDGE);
    else if (icon!=HIDDEN) action_art(icon,x,y);
  }
}

static bool control_shown(int i,bool preview)
{
  if (!preview && ((i==E_DPAD && touch_walk_enabled() && !choice_pad()) ||
      (i==E_MODE && (touch_walk_enabled() || choice_pad())))) return false;
  return (i<E_L || snes_layout()) && !touch_placement(&g_cfg,i)->hidden && i!=E_MENU && (i!=E_BAG || (preview ? g_cfg.crop_bag : show_bag()));
}

SDL_Point touch_notice_position(int out_w, int out_h, SDL_FRect game, int field_w, int width, int height)
{
  int bottom = LH - height - 5;
  int center = (field_w - width) / 2;
  SDL_Point best = {center, bottom};
  if (!touch_visible() || g_cfg.touch_transparency == 100 || out_h <= 0 || game.h <= 0 || out_w <= 0) return best;
  layout(out_w, out_h, game);
  follow_stick();
  SDL_Rect box[NE];
  int count = 0;
  for (int i = 0; i < NE; i++) {
    if (!control_shown(i, false) || touch_placement(&g_cfg, i)->transparency == 100 ||
        (i >= E_A && i <= E_Y && face_icon(i, false) == HIDDEN)) continue;
    const Box *b = &ts.e[i];
    int rx = b->w * control_size(i) / 100 + 2;
    int ry = i == E_START || i == E_SELECT ? 8 * control_size(i) / 100 + 2 : rx;
    box[count++] = (SDL_Rect){b->x - rx, b->y - ry, 2 * rx + 1, 2 * ry + 1};
  }
  float sx = (float)ts.lw / out_w, sy = (float)LH / out_h;
  int w = (int)ceilf(game.w * width * sx / field_w);
  SDL_Rect notice = {0, 0, w, (int)ceilf(game.h * height * sy / LH)};
  int best_overlap = INT_MAX;
  for (int y = bottom; y >= 5; y--) {
    notice.y = (int)lroundf((game.y + game.h * y / LH) * sy);
    for (int offset = 0; offset <= SDL_max(0, center - 4); offset += 2) {
      for (int direction = 0; direction < (offset ? 2 : 1); direction++) {
        int x = center + (direction ? -offset : offset);
        notice.x = (int)lroundf((game.x + game.w * x / field_w) * sx);
        int overlap = 0;
        for (int i = 0; i < count; i++) {
          SDL_Rect intersection;
          if (SDL_GetRectIntersection(&notice, &box[i], &intersection)) overlap += intersection.w * intersection.h;
        }
        if (overlap < best_overlap) {
          best = (SDL_Point){x, y};
          best_overlap = overlap;
        }
        if (!overlap) return best;
      }
    }
  }
  return best;
}

static int preview_field=256;

void touch_center(int i,int *x,int *y)
{
  if (i>=HUD_PORTRAIT) {
    SDL_Rect r=gameplay_badge_rect(i,preview_field,true);
    *x=r.x+r.w/2; *y=r.y+r.h/2;
    return;
  }
  *x=ts.e[i].x;
  *y=ts.e[i].y;
}

void touch_move(int i,int x,int y)
{
  if (i>=HUD_PORTRAIT) {
    SDL_Rect r=gameplay_badge_rect(i,preview_field,true);
    struct TouchPlacement *p=touch_placement(&g_cfg,i);
    x=SDL_clamp(x,r.w/2+HUD_SIDE_INSET,preview_field-r.w+r.w/2-HUD_SIDE_INSET);
    y=SDL_clamp(y,r.h/2+HUD_SIDE_INSET,LH-r.h+r.h/2-HUD_SIDE_INSET);
    p->x=(x*1000+(preview_field-1)/2)/(preview_field-1);
    p->y=(y*1000+(LH-1)/2)/(LH-1);
    return;
  }
  const Box *b=&ts.e[i];
  int rx=(b->w*control_size(i)+99)/100;
  int ry=(i==E_START || i==E_SELECT) ? (8*control_size(i)+99)/100 : rx;
  struct TouchPlacement *p=touch_placement(&g_cfg,i);
  p->x=(SDL_clamp(x,rx+HUD_SIDE_INSET,ts.lw-1-rx-HUD_SIDE_INSET)*1000+(ts.lw-1)/2)/(ts.lw-1);
  p->y=(SDL_clamp(y,ry+HUD_SIDE_INSET,LH-1-ry-HUD_SIDE_INSET)*1000+(LH-1)/2)/(LH-1);
}

int touch_pick(int x,int y)
{
  if (g_cfg.context_buttons) {
    int id=gameplay_badge_pick(x,y,preview_field,true);
    if (id>=0) return id;
  }
  for (int i=NE-1;i>=0;i--) if (control_shown(i,true) && control_hit(i,x,y)) return i;
  return -1;
}

static void stamp_control(const uint32_t *stamp,int cx,int cy,int size,int alpha)
{
  uint32_t *target=g_ui_px;
  int w=g_ui_w,h=g_ui_h;
  int radius=(32*size+50)/100;
  for (int y=-radius;y<=radius;y++)
    for (int x=-radius;x<=radius;x++) {
      int sx=32+(int)lroundf(x*100.f/size), sy=32+(int)lroundf(y*100.f/size);
      if ((unsigned)sx>=65 || (unsigned)sy>=65 || !stamp[sy*65+sx]) continue;
      if ((unsigned)(cx+x)>=(unsigned)w || (unsigned)(cy+y)>=(unsigned)h) continue;
      uint32_t *at=&target[(cy+y)*w+cx+x];
      *at=ui_over(stamp[sy*65+sx],*at,alpha);
    }
}

/* Host dialogs get release clicks on the menu canvas. Use the same geometry
 * for drawing and input, keeping the original text and choices tappable. */
typedef struct { int x,y,element; uint16_t key; } DialogButton;

static int dialog_buttons(DialogButton *out,int width,unsigned controls,int *size)
{
  if (!controls) return 0;
  /* A cross above the palette must leave the swatches and title exposed. */
  *size=SDL_clamp((105*g_cfg.touch_size+50)/100,90,(controls&DIALOG_PALETTE) ? 125 : 140);
  int radius=(12*(*size)+99)/100, gap=2*radius+5, margin=radius+8;
  bool horizontal=controls&DIALOG_HORIZONTAL, vertical=controls&DIALOG_VERTICAL;
  bool sides=(width-240)/2>=margin+(horizontal && vertical ? 2*gap : gap)+radius+5;
  int bottom=controls&DIALOG_TOP ? 200 : controls&DIALOG_PALETTE ? 96 : 147;
  int y=sides ? 135 : SDL_min(149,bottom-radius-3);
  int count=0;
  out[count++]=(DialogButton){width-margin,y,E_A,B_A};
  if (controls&DIALOG_CANCEL) out[count++]=(DialogButton){width-margin-gap,y,E_B,B_B};
  if (horizontal && vertical) {
    /* A compact cross for paint colors and quantities. */
    gap=(gap*3+3)/4;
    if (controls&DIALOG_TOP) y=149;
    else if (!sides) y=SDL_max(y-gap,radius+gap+HUD_SIDE_INSET);
  }
  if (horizontal) {
    out[count++]=(DialogButton){margin,y,E_DPAD,B_LEFT};
    out[count++]=(DialogButton){margin+(vertical ? 2*gap : gap),y,E_DPAD,B_RIGHT};
  }
  if (vertical) {
    int x=margin+(horizontal ? gap : 0);
    out[count++]=(DialogButton){x,y-gap,E_DPAD,B_UP};
    out[count++]=(DialogButton){x,y+(horizontal ? gap : 0),E_DPAD,B_DOWN};
  }
  return count;
}

void touch_dialog_input(UiInput *in,int width,unsigned controls)
{
  if (tv_no_touch || !controls || !in->click) return;
  DialogButton buttons[6];
  int size, count=dialog_buttons(buttons,width,controls,&size);
  int radius=(12*size+99)/100+2;
  for (int i=0;i<count;i++) {
    DialogButton b=buttons[i];
    int dx=in->mouse_x-b.x, dy=in->mouse_y-b.y;
    if (dx*dx+dy*dy>radius*radius || touch_placement(&g_cfg,b.element)->hidden) continue;
    in->mouse_moved=in->click=false;
    in->mouse_x=in->mouse_y=-1;
    in->pressed|=b.key;
    in->held|=b.key;
    in->accept=b.key==B_A;
    in->back=b.key==B_B;
    return;
  }
}

void touch_dialog_draw(uint32_t *pixels,int width,unsigned controls,uint16_t pressed)
{
  if (tv_no_touch || !controls) return;
  DialogButton buttons[6];
  int size, count=dialog_buttons(buttons,width,controls,&size);
  for (int i=0;i<count;i++) {
    DialogButton b=buttons[i];
    const struct TouchPlacement *p=touch_placement(&g_cfg,b.element);
    if (p->hidden) continue;
    uint32_t stamp[65*65]={0};
    ui_target(stamp,65,65);
    shortcut_dial(&(Box){32,32,12,0},(pressed & b.key)!=0);
    if (b.key==B_A || b.key==B_B) action_art(b.key==B_A ? ACCEPT : BACK,32,32);
    else {
      int dx=(b.key==B_RIGHT)-(b.key==B_LEFT),dy=(b.key==B_DOWN)-(b.key==B_UP);
      for (int k=0;k<6;k++) for (int j=-k;j<=k;j++)
        ui_px(32+(3-k)*dx+j*dy,32+(3-k)*dy+j*dx,C_WOOD_EDGE);
    }
    ui_target(pixels,width,LH);
    int alpha=255*(100-g_cfg.touch_transparency)*(100-p->transparency)/10000;
    stamp_control(stamp,b.x,b.y,size,alpha);
  }
}

/* Composite straight-alpha pixels, including over the opaque sidebars. */
static void draw_controls(bool preview)
{
  static const int roles[]={R_DPAD,R_FACE,R_FACE,R_FACE,R_FACE,R_BTN,R_MENU,R_BAG,R_LAUNCHER,R_FAST,R_MODE};
  uint16_t held=held_pad();
  for (int i=0;i<NE;i++) {
    if (!control_shown(i,preview) || (i==E_START && !preview && !mods_start_available())) continue;
    if (i>=E_A && i<=E_Y && face_icon(i,preview)==HIDDEN) continue;
    bool pressed=i>=E_A && i<=E_Y ? (held & kFace[i-E_A])!=0 : i>=E_L ? (held&classic_masks[i-E_L])!=0 : i==E_START ? (held&B_START)!=0 : role_held(roles[i]);
    unsigned alpha=255*(100-g_cfg.touch_transparency)*
                   (100-touch_placement(&g_cfg,i)->transparency)/10000;
    if (!alpha) continue;
    int size=control_size(i), cx=ts.e[i].x, cy=ts.e[i].y;
    if (size==100 && alpha==255) { control_art(i,cx,cy,pressed,held,preview); continue; }
    uint32_t stamp[65*65]={0};
    uint32_t *target=g_ui_px;
    int w=g_ui_w,h=g_ui_h;
    ui_target(stamp,65,65);
    control_art(i,32,32,pressed,held,preview);
    ui_target(target,w,h);
    stamp_control(stamp,cx,cy,size,alpha);
  }
}

void touch_preview(int width,int selected)
{
  layout(width,LH,(SDL_FRect){0,0,width,LH});
  draw_controls(true);
  preview_field=width;
  if (g_cfg.context_buttons) gameplay_badges_draw(g_ui_px,width,preview_field,0,true);
  if (selected>=HUD_PORTRAIT) {
    int x,y; touch_center(selected,&x,&y); ui_hand(x-8,y);
  } else if (selected>=0 && control_shown(selected,true)) ui_hand(ts.e[selected].x-8,ts.e[selected].y);
}

int touch_shortcut_rows(void)
{
  return touch_visible() && (!g_cfg.placement[E_LAUNCHER].hidden || !g_cfg.placement[E_FAST].hidden);
}

void touch_draw(SDL_Renderer *r, int out_w, int out_h, SDL_FRect game,bool show_icons)
{
  bool remote=tv_device && !host_pad_active() && !touch_visible();
  if ((!touch_visible() && !show_icons && !remote) || out_h <= 0) return;
  layout(out_w, out_h, game);
  follow_stick();
  int lw = ts.lw;
  memset(ts.px, 0, sizeof(uint32_t) * (size_t)lw * LH);
  ui_target(ts.px, lw, LH);
  if (show_icons) gameplay_corner_icons(ts.px,lw);
  if (touch_visible()) draw_controls(false);
  if (show_icons) gameplay_money_draw(ts.px,lw);
  if (remote) touch_tv_hint(ts.px,lw);

  if (g_cfg.filter == 3) {
    for (int y=0; y<LH; y++)
      for (int x=0; x<lw; x++) {
        uint32_t *pixel = &ts.px[y*lw+x];
        if (*pixel) *pixel = ui_green_pixel(*pixel,x,y);
      }
  }
  int factor = g_cfg.smooth ? 4 : 1;
  int tw = lw*factor, th = LH*factor;
  if (!ts.tex || ts.tex_w != tw || ts.tex_h != th) {
    SDL_DestroyTexture(ts.tex);
    ts.tex = SDL_CreateTexture(r,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,tw,th);
    if (!ts.tex) return;
    SDL_SetTextureBlendMode(ts.tex,SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(ts.tex,g_cfg.smooth ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    ts.tex_w = tw;
    ts.tex_h = th;
    ts.uploaded = false;
  }
  size_t bytes = (size_t)lw*LH*sizeof(uint32_t);
  if (!ts.uploaded || memcmp(ts.previous,ts.px,bytes)) {
    bool updated;
    if (g_cfg.smooth) {
      static uint32_t *scaled;
      static size_t capacity;
      if (capacity < bytes*20) {
        uint32_t *next = SDL_realloc(scaled,bytes*20);
        if (!next) return;
        scaled = next;
        capacity = bytes*20;
      }
      uint32_t *out = scaled + lw*LH*4;
      UiRegion area=ui_scale4x_changed(ts.px,ts.uploaded ? ts.previous : NULL,lw,LH,scaled,out,true);
      SDL_Rect changed={area.x,area.y,area.w,area.h};
      updated = !area.w || SDL_UpdateTexture(ts.tex,&changed,out,area.w*4);
    } else {
      updated = SDL_UpdateTexture(ts.tex,NULL,ts.px,tw*4);
    }
    if (!updated) return;
    memcpy(ts.previous,ts.px,bytes);
    ts.uploaded = true;
  }
  SDL_FRect dst = { 0, 0, (float)out_w, (float)out_h };
  SDL_RenderTexture(r, ts.tex, NULL, &dst);
}
