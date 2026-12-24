/* The larger workshop, Ann's dad and the farmer's twelve-portion hay bag. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "workshop.h"
#include "hm_ram.h"
#include "hm_vars.h"
#include "native.h"
#include "mods.h"
#include "config.h"
#include "host.h"
#include "helper.h"
#include "textbox.h"
#include "i18n.h"
#include "ui.h"
#include "gamefont.h"
#include "ppu.h"
extern Ppu *g_ppu;

enum { SHED=0x26, SHOP=0x22, PRICE_G=200, PRICE=PRICE_G/10 };
enum { TO_GATE=1, WALK_IN, GREET, WALK_OUT };
enum { KEEPER_STOP=120, GREET_DELAY=30 };
static int today(void) { return hm_farm_day(g_ram); }
static bool ready(void)
{
  uint16_t state=hm_rd16(g_ram,HM_GAME_STATE), act=hm_rd16(g_ram,HM_PLAYER_ACTION);
  return g_cfg.expanded_shed && hm_diary_loaded(g_ram) && g_ram[HM_INPUT_STATE]==1 &&
         (state&0x5012)==0x4000 && !g_ram[HM_ITEM_ON_HAND] && (act<=2 || act==9) &&
         !(hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000) && !g_ram[HM_DOOR_STEP];
}

/* The horizontal counter is separate from the vertical row of tools.
   Only use an empty, reachable countertop, never replace a shop event. */
static int sale_column(void)
{
  if (!hm_sack_on_sale(g_ram)) return -1;
  for (int i=13;i>=9;i--)
    if (g_ram[HM_MAP_TILES+20*16+i]==0xa1 && g_ram[HM_MAP_TILES+21*16+i]==0xa0) return i;
  /* Even with every upgrade in stock, the end of the side shelf is free. */
  return g_ram[HM_MAP_TILES+24*16+14]==0xa1 ? 14 : -1;
}

static void buy_sack(int answer)
{
  if (answer!=0 || !hm_sack_on_sale(g_ram)) return;
  unsigned money=hm_rd24(g_ram,HM_MONEY);
  if (money<PRICE) { textbox_reply("You don't have enough money."); return; }
  hm_wr24(g_ram,HM_MONEY,money-PRICE);
  g_ram[HM_SACK_STAGE]=config_helper_ready() ? HM_SACK_GIFTED : HM_SACK_BOUGHT;
  textbox_reply("I'll leave it in your tool shed.");
}

/* Same blocking as farm event 24/01. The farmer comes down to the
   path first. The inventor walks 128 pixels each way, one per frame. */
static bool visit(uint16_t *pad)
{
  uint8_t *tick=g_ram+HM_VISIT_TICK;
  unsigned stage=g_ram[HM_SACK_STAGE];
  if (g_ram[HM_MAP_ID]>=4 || !ready() || hm_farm_morning_busy(g_ram)) { *tick=0; return false; }
  if (!*tick) {
    if (g_ram[HM_VISIT_WAIT]) { --g_ram[HM_VISIT_WAIT]; return false; }
    if (!hm_sack_visit_due(g_ram) ||
        (g_ram[HM_MORNING_QUEUE] && g_ram[HM_MORNING_QUEUE]!=MORNING_BAG)) return false;
    if (config_helper_ready() && (g_ram[HM_HELPER_STATUS]==HM_HELPER_PENDING ||
        (!g_ram[HM_HELPER_STATUS] && today()==HM_HELPER_FIRST_DAY) ||
        (g_ram[HM_HELPER_STEP] && g_ram[HM_HELPER_STATUS]!=HM_HELPER_HIRED))) return false;
    int px=hm_rd16(g_ram,HM_PLAYER_X), py=hm_rd16(g_ram,HM_PLAYER_Y);
    if (px<112 || px>=160 || py<330 || py>404 || !farm_guest_path_clear()) return false;
    *tick=TO_GATE;
    hm_wr16(g_ram,HM_VISIT_X,(uint16_t)FARM_GUEST_START);
    hm_wr16(g_ram,HM_VISIT_Y,FARM_GUEST_Y);
  }
  /* Standing through both walks takes longer than the idle timer. Keep
     the farmer watching the inventor until he has left the screen. */
  g_ram[HM_IDLE_TIMER]=0;
  if (hm_rd16(g_ram,HM_PLAYER_ACTION)==9) hm_wr16(g_ram,HM_PLAYER_ACTION,0);
  *pad=0;
  int x=(int16_t)hm_rd16(g_ram,HM_VISIT_X);
  switch (*tick) {
  case TO_GATE:
    *pad=farm_meet_pad(136,FARM_GUEST_Y+2);
    if (*pad) {
      if (++g_ram[HM_VISIT_WAIT]>=150) {
        /* Let the farmer move away if a new obstacle blocks the gate. */
        g_ram[HM_VISIT_WAIT]=60;
        *tick=0;
        *pad=0;
      }
      break;
    }
    g_ram[HM_VISIT_WAIT]=0;
    hm_wr16(g_ram,HM_PLAYER_DIRECTION,3);
    hm_wr16(g_ram,HM_PLAYER_TURN,3);
    hm_wr16(g_ram,HM_ANIM_REQUEST,3);
    *tick=WALK_IN;
    break;
  case WALK_IN:
    hm_wr16(g_ram,HM_VISIT_X,++x);
    if (x>=KEEPER_STOP) *tick=GREET;
    break;
  case GREET:
    if (++g_ram[HM_VISIT_WAIT]<=GREET_DELAY) break;
    g_ram[HM_VISIT_WAIT]=0;
    *tick=WALK_OUT;
    /* Filling the shed during the walk-in can already have granted both bags. */
    if (stage==HM_SACK_GIFTED) break;
    if (stage==HM_SACK_BOUGHT) {
      g_ram[HM_SACK_STAGE]=HM_SACK_GIFTED;
      textbox_reply("I saw Milo hauling hay and thought he could use a bag like yours. I left one at his place. My treat!");
    } else {
      g_ram[HM_SACK_STAGE]=HM_SACK_ANNOUNCED;
      hm_wr16(g_ram,HM_SACK_DATE,today());
      textbox_reply("I'm working on something that'll make feeding the animals much easier. Come by my shop in three days to see it!");
    }
    break;
  case WALK_OUT:
    hm_wr16(g_ram,HM_VISIT_X,--x);
    if (x<=FARM_GUEST_START) *tick=0;
    break;
  default:
    *tick=0;
    break;
  }
  return true;
}

struct Target { int x, y, trough; };
/* While the bag is overhead, the pending notice stores its destination.
   Quick states therefore keep both the throw and the unspent portion. */
enum { SACK_PENDING=0x80, SACK_BARN=0x40, SACK_WIDE=0x20, SACK_MISS=31 };
static bool sack_destination(int notice,struct Target *hit)
{
  bool cow=g_ram[HM_MAP_ID]==HM_BARN_MAP;
  bool wide=hm_livestock_expanded(g_ram);
  if (!(notice&SACK_PENDING) || (!cow && g_ram[HM_MAP_ID]!=HM_COOP_MAP) ||
      !!(notice&SACK_BARN)!=cow || !!(notice&SACK_WIDE)!=wide) return false;
  unsigned n=notice&31;
  if (n==SACK_MISS) {
    /* FodderIntoFeedBox checks one tile plus six pixels ahead. The
       farmer cannot turn or move while the toss animation is active. */
    int dir=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
    hit->x=hm_rd16(g_ram,HM_PLAYER_X)+22*((dir==2)-(dir==3));
    hit->y=hm_rd16(g_ram,HM_PLAYER_Y)+22*((dir==0)-(dir==1));
    hit->trough=SACK_MISS;
    return true;
  }
  if (n>=hm_livestock_limit(g_ram)+(cow ? (wide ? 2 : 1) : 0)) return false;
  hm_trough_position(cow,wide,n,&hit->x,&hit->y);
  hit->x=hit->x/16*16+8;
  hit->y=hit->y/16*16+8;
  hit->trough=n;
  return true;
}
static int packed_bag(void)
{
  for (int i=0;i<9;i++)
    if (g_hm_bag[i]==(0x80|HM_TOOL_HAY_BAG)) return i;
  return -1;
}

bool workshop_bag_stored(void)
{
  return g_ram[HM_TOOL_SELECTED]!=HM_TOOL_HAY_BAG && g_ram[HM_TOOL_BACKPACK]!=HM_TOOL_HAY_BAG &&
         packed_bag()<0;
}

/* Migrate legacy quick states without displacing either tool. The diary
   annex records the slot while the original save sees an empty slot. */
static void restore_bag(void)
{
  if (!hm_diary_loaded(g_ram)) return;
  if (g_ram[HM_SACK_WORN]) hm_restore_sack_slot(g_ram);
  if (!g_cfg.expanded_shed || g_ram[HM_SACK_STAGE]<HM_SACK_BOUGHT) {
    if (g_ram[HM_TOOL_SELECTED]==HM_TOOL_HAY_BAG) g_ram[HM_TOOL_SELECTED]=0;
    if (g_ram[HM_TOOL_BACKPACK]==HM_TOOL_HAY_BAG) g_ram[HM_TOOL_BACKPACK]=0;
  }
  if (!g_cfg.expanded_shed || !g_cfg.crop_bag || g_ram[HM_SACK_STAGE]<HM_SACK_BOUGHT) {
    int i=packed_bag();
    if (i>=0) g_hm_bag[i]=g_hm_bag_n[i]=0;
  }
}

/* A slot keeps its colour while the actual can is out. Use the same
 * check for rendering, button prompts and the pickup itself. */
static unsigned shelf_paint(int slot)
{
  unsigned color=g_ram[hm_shelf_slot(slot)];
  if (color!=g_ram[HM_PAINT_CAN]) return color;
  if (g_ram[HM_ITEM_ON_HAND]==0x36 || g_ram[HM_TOOL_SELECTED]==0x0d ||
      g_ram[HM_TOOL_BACKPACK]==0x0d || memchr(g_hm_bag,0x8d,sizeof g_hm_bag)) return 0;
  return color;
}

/* Use the same two dispensing tiles in every barn and coop. Check
 * the farmer's width at the lip, and the sign directly below the
 * chute. The sign still answers A while the bag uses Y. */
static enum WorkshopAction dispenser(int x,int y,int dx,int dy,int width)
{
  int row=g_ram[HM_MAP_ID]==HM_BARN_MAP ? 10 : 6;
  int tx=(x+dx*7)/16, ty=(y+dy*7)/16;
  if ((unsigned)tx>=(unsigned)width || (unsigned)ty>=32) return WS_NONE;
  unsigned tile=g_ram[HM_MAP_TILES+ty*width+tx];
  if (ty==row+2 && (tile==0xd4 || tile==0xd7) &&
      g_ram[HM_MAP_TILES+(row+1)*width+tx]==0xf1) return WS_LOAD_SIGN;
  /* Test the ends of one tile of reach (7..22 pixels). At most two
     cells can intersect that range. Allow six pixels for the feet. */
  int top=row*16, bottom=top+31;
  if (dx && (y<top-6 || y>bottom+6)) return WS_NONE;
  for (int dist=7;dist<=22;dist+=15) {
    tx=(x+dx*dist)/16;
    int py=dx ? SDL_clamp(y,top,bottom) : y+dy*dist;
    if ((unsigned)tx<(unsigned)width && py>=top && py<=bottom &&
        g_ram[HM_MAP_TILES+(py/16)*width+tx]==0xf1) return WS_LOAD;
  }
  return WS_NONE;
}

static enum WorkshopAction target(struct Target *hit)
{
  if (!ready() || g_ram[HM_VISIT_TICK]) return WS_NONE;
  int map=g_ram[HM_MAP_ID], dir=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
  int x=hm_rd16(g_ram,HM_PLAYER_X), y=hm_rd16(g_ram,HM_PLAYER_Y);
  int dx=(dir==2)-(dir==3), dy=(dir==0)-(dir==1);
  int tx=x/16, ty=y/16;
  hit->x=tx;
  if (map==SHOP) {
    int col=sale_column();
    if (col==14) return dir==2 && tx==13 && ty==24 ? WS_BUY : WS_NONE;
    return dir==1 && ty==21 && tx==col ? WS_BUY : WS_NONE;
  }
  if (map==SHED) {
    int slot = tx - HM_SHED_PAINT_COL;
    if (dir==0 && ty==HM_SHED_PAINT_ROW-1 && (unsigned)slot<HM_SHELF_SLOTS &&
        shelf_paint(slot)) return WS_PAINT;
    if (!dx && ty+dy==HM_SHED_BAG_ROW && g_ram[HM_SACK_STAGE]>=HM_SACK_BOUGHT) {
      if (tx==HM_SHED_BAG_COL && packed_bag()<0) return WS_BAG;
    }
    return WS_NONE;
  }
  if (g_ram[HM_TOOL_SELECTED]!=HM_TOOL_HAY_BAG || g_ram[HM_SACK_STAGE]<HM_SACK_BOUGHT ||
      (map!=HM_COOP_MAP && map!=HM_BARN_MAP) || (hm_rd16(g_ram,HM_GAME_STATE)&0x800)) return WS_NONE;
  unsigned width=g_ram[HM_MAP_WIDTH]==1 ? 16 : g_ram[HM_MAP_WIDTH]==2 ? 32 : 64;
  enum WorkshopAction load=dispenser(x,y,dx,dy,width);
  if (load!=WS_NONE) return load;
  int last=-1;
  for (int dist=7;dist<=32;dist++) {
    tx=(x+dx*dist)/16; ty=(y+dy*dist)/16;
    if ((unsigned)tx>=width || (unsigned)ty>=32) break;
    int index=ty*width+tx;
    if (last==index) continue;
    last=index;
    unsigned tile=g_ram[HM_MAP_TILES+index];
    if (!g_ram[HM_SACK_HAY]) continue;
    if (map==HM_COOP_MAP && dir!=1) continue;
    /* The original interior replaces the trough ID with the hay tile
       once filled. Don't turn another press at that box into a miss. */
    if (tile==0x2f) return WS_NONE;
    int trough=hm_livestock_expanded(g_ram) ? hm_trough_index(map,tx*16,ty*16) :
           tile>=0xe2 && tile<=0xee ? (int)tile-0xe2 : -1;
    if (trough>=0) {
      *hit=(struct Target){tx,ty,trough};
      return hm_feed_bits(g_ram,map==HM_BARN_MAP)&(1u<<trough) ? WS_NONE : WS_FEED;
    }
  }
  if (!g_ram[HM_SACK_HAY]) return WS_NONE;
  hit->trough=SACK_MISS;
  return WS_THROW;
}

enum WorkshopAction workshop_action(void)
{
  struct Target hit;
  return target(&hit);
}

uint8_t workshop_paint_color(void)
{
  struct Target hit;
  return target(&hit)==WS_PAINT ? g_ram[hm_shelf_slot(hit.x-HM_SHED_PAINT_COL)] : 0;
}
static void sack_animation(int pose)
{
  g_ram[HM_SACK_POSE]=pose;
  hm_wr16(g_ram,HM_PLAYER_ACTION,pose==SACK_PICK || pose==SACK_STORE ? 4 : 0x1c);
  hm_wr16(g_ram,HM_GAME_STATE,hm_rd16(g_ram,HM_GAME_STATE)&~0x8000);
  if (pose==SACK_FILL && g_ram[HM_SACK_HAY]==HM_SACK_CAPACITY) g_ram[HM_SACK_NOTICE]=pose;
}

/* A quick state can restore the other version of the shed, including its
   collision map. Re-enter once at a clear spot in the same aisle. */
static bool refresh_shed(void)
{
  if (g_ram[HM_MAP_ID]!=SHED || !hm_diary_loaded(g_ram) || g_ram[HM_INPUT_STATE]!=1 ||
      g_ram[HM_MAP_WIDTH]!=1 || (hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000) ||
      !g_ppu || PPU_forcedBlank(g_ppu) || PPU_brightness(g_ppu)!=15) return false;
  const uint8_t *aisle=g_ram+HM_MAP_TILES+7*16;
  bool wide = aisle[1]==0xa1 && aisle[2]==0xa0;
  bool small = aisle[1]==0xa0 && aisle[2]==0xa1;
  if (!wide && !small) return false;
  /* Older expanded states had open spaces at both ends of the shelves. */
  bool long_shelves = wide && g_ram[HM_MAP_TILES+6*16+2]==0xa1 &&
                      g_ram[HM_MAP_TILES+4*16+13]==0xa0;
  bool old_shadow=hm_rd16(g_ram,0x2000+16*64+48)==0x0414;
  if (g_cfg.expanded_shed ? long_shelves && !old_shadow : small) return false;
  unsigned x=hm_rd16(g_ram,HM_PLAYER_X), y=hm_rd16(g_ram,HM_PLAYER_Y);
  if (!g_cfg.expanded_shed && (x<56 || x>200)) x=x<56 ? 56 : 200;
  /* Check the player's whole footprint around counters and the exit. */
  if (x<7*16+6 || x>=9*16-6) {
    if (y<5*16+6 && (x>=9*16-6 || (x>=3*16-6 && x<4*16+6))) y=5*16+8;
    for (int row=6; row<=12; row+=3) {
      if (y+6 >= row*16 && y < (row+1)*16+6) {
        y = (row==12 ? row-1 : row+1)*16+8;
        break;
      }
    }
  }
  g_ram[HM_TRANSITION_MAP]=SHED;
  hm_wr16(g_ram,HM_TRANSITION_X,x);
  hm_wr16(g_ram,HM_TRANSITION_Y,y);
  hm_wr16(g_ram,HM_WEATHER_FLAGS,hm_rd16(g_ram,HM_WEATHER_FLAGS)|0x4000);
  return true;
}

/* The normal shelf pictures and pickup tiles are stamped only on entry.
 * If the shed was filled from the pause menu, restamp at the next safe
 * frame and copy just the tool rows, without fading or moving the player. */
static bool restock;
void workshop_restock(void)
{
  restock=g_ram[HM_MAP_ID]==SHED;
}

static void restock_shelves(const HmRegs *regs)
{
  if (g_ram[HM_MAP_ID]!=SHED) { restock=false; return; }
  unsigned action=hm_rd16(g_ram,HM_PLAYER_ACTION);
  if (g_ram[HM_INPUT_STATE]!=1 || (action>2 && action!=9) || g_ram[HM_ITEM_ON_HAND] ||
      (hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000) || !g_ppu || PPU_forcedBlank(g_ppu) ||
      PPU_bgTilemapAdr(g_ppu,0)!=0x6000 || hm_rd16(g_ram,0x1a)!=64) return;
  HmRegs r=*regs;
  r.d=0;
  hm_ReplaceTilesToolShed(g_ram,&r);
  for (int y=12;y<=24;y+=6)
    for (int i=0;i<64;i++)
      g_ppu->vram[0x6000+y*32+i]=hm_rd16(g_ram,0x2000+y*64+i*2);
  restock=false;
}

uint16_t workshop_pad(uint16_t pad,const HmRegs *regs)
{
  static uint16_t held,consumed;
  restore_bag();
  uint16_t press=pad&~held;
  held=pad;
  consumed&=pad;
  pad&=~consumed;
  press&=~consumed;
  int pose=g_ram[HM_SACK_POSE];
  if (pose && hm_rd16(g_ram,HM_PLAYER_ACTION)!=(pose==SACK_PICK || pose==SACK_STORE ? 4 : 0x1c)) {
    g_ram[HM_SACK_POSE]=0;
    g_ram[HM_SACK_NOTICE]=0; /* interrupted, no throw */
  }
  if ((g_ram[HM_SACK_NOTICE]&SACK_PENDING) && !g_ram[HM_SACK_POSE]) {
    int notice=g_ram[HM_SACK_NOTICE];
    g_ram[HM_SACK_NOTICE]=0;
    struct Target dest;
    /* Milo or the spouse may have served this animal in the meantime. */
    if (g_cfg.expanded_shed && g_ram[HM_SACK_HAY] && sack_destination(notice,&dest) &&
        (dest.trough==SACK_MISS || hm_fill_trough(g_ram,g_ram[HM_MAP_ID]==HM_BARN_MAP,dest.trough))) {
      if (dest.trough!=SACK_MISS) {
        HmRegs r=*regs;
        r.d=0; r.x=dest.x; r.y=dest.y; r.a=0x99;
        hm_ChangeMapTile(g_ram,&r);
      }
      g_ram[HM_SACK_HAY]--;
      if (!g_ram[HM_SACK_HAY]) g_ram[HM_SACK_NOTICE]=SACK_SERVE;
    }
  }
  /* Wait for the list's BG scroll change to reach the display before
     freezing a frame behind the host dialogue. */
  if (g_ram[HM_SACK_NOTICE]==SACK_GUIDE) {
    g_ram[HM_SACK_NOTICE]=SACK_GUIDE_OPEN;
    return 0;
  }
  if (g_ram[HM_SACK_NOTICE] && !g_ram[HM_SACK_POSE]) {
    int notice=g_ram[HM_SACK_NOTICE];
    g_ram[HM_SACK_NOTICE]=0;
    if (notice==SACK_GUIDE_OPEN && hm_sack_guide(g_ram)) {
      /* Holding confirm as the last page closes must not reopen the list. */
      consumed|=B_A|B_Y;
      textbox_reply("Take the hay bag from the middle shelf on the left. Equip it like any tool.");
      textbox_reply("Use it at the feed chute to load up to 12 portions, then at each empty trough.");
      return 0;
    }
    if (g_cfg.expanded_shed && (g_ram[HM_MAP_ID]==HM_COOP_MAP || g_ram[HM_MAP_ID]==HM_BARN_MAP)) {
      consumed|=B_A|B_Y;
      textbox_reply(notice==SACK_FILL ? "Hay bag full! 12/12" : "The hay bag is empty.");
      return 0;
    }
  }
  if (refresh_shed()) return 0;
  if (restock) restock_shelves(regs);
  if (g_ram[HM_MAP_ID]<4 && g_ram[HM_MORNING_QUEUE]==MORNING_WALK) {
    g_ram[HM_IDLE_TIMER]=0;
    return hm_rd16(g_ram,HM_PLAYER_Y)>hm_rd16(g_ram,HM_VISIT_Y) ? B_UP : 0;
  }
  if (!g_cfg.expanded_shed) { g_ram[HM_VISIT_TICK]=0; return pad; }
  if (g_ram[HM_MAP_ID]==SHED || g_ram[HM_MAP_ID]==SHOP) hm_arrange_paints(g_ram);
  if (visit(&pad)) return pad;
  if (!(press&(B_A|B_Y))) return pad;
  struct Target hit;
  enum WorkshopAction action=target(&hit);
  /* Only an explicit tool use can waste a portion. A remains available
     for talking, picking up eggs and interacting with the animals. */
  uint16_t keys=press&B_A;
  if (action==WS_THROW || action==WS_LOAD_SIGN) keys=press&B_Y;
  if (action==WS_LOAD || action==WS_FEED) keys=press&(B_A|B_Y);
  if (!keys) return pad;
  switch (action) {
  case WS_BUY: {
    char question[80];
    snprintf(question,sizeof question,T("Buy for %u G?"),(unsigned)PRICE_G);
    textbox_offer("This bag holds 12 portions of hay.",
                  question,buy_sack);
    break;
  }
  case WS_PAINT: {
    /* Use the same pickup, item sprite, sound and tool exchange as the
     * original shed. All colors share one tool, even when it is packed. */
    g_ram[HM_PAINT_CAN]=g_ram[hm_shelf_slot(hit.x-HM_SHED_PAINT_COL)];
    if (g_ram[HM_TOOL_SELECTED]==0x0d) g_ram[HM_TOOL_SELECTED]=0;
    if (g_ram[HM_TOOL_BACKPACK]==0x0d) g_ram[HM_TOOL_BACKPACK]=0;
    for (int i=0;i<9;i++) if (g_hm_bag[i]==0x8d) g_hm_bag[i]=g_hm_bag_n[i]=0;
    g_ram[HM_ITEM_ON_HAND]=0x36;
    hm_wr16(g_ram,HM_PLAYER_ACTION,4);
    break;
  }
  case WS_BAG:
    sack_animation(workshop_bag_stored() ? SACK_PICK : SACK_STORE);
    break;
  case WS_LOAD_SIGN: case WS_LOAD: {
    unsigned stock=hm_rd16(g_ram,HM_STORED_GRASS);
    if (g_ram[HM_SACK_HAY]>=HM_SACK_CAPACITY) break;
    unsigned n=HM_SACK_CAPACITY-g_ram[HM_SACK_HAY];
    if (n>stock) n=stock;
    g_ram[HM_SACK_HAY]+=n;
    hm_wr16(g_ram,HM_STORED_GRASS,stock-n);
    if (n) sack_animation(SACK_FILL);
    break;
  }
  case WS_FEED: case WS_THROW:
    g_ram[HM_SACK_NOTICE]=SACK_PENDING | hit.trough |
      (g_ram[HM_MAP_ID]==HM_BARN_MAP ? SACK_BARN : 0) | (hm_livestock_expanded(g_ram) ? SACK_WIDE : 0);
    sack_animation(SACK_SERVE);
    break;
  default: return pad;
  }
  consumed|=keys;
  return pad&~consumed;
}

enum StampLayer { SHELF_ICON, ACTOR };
static void stamp(uint32_t *pixels,int width,int x,int y,const uint32_t *pic,int size,enum StampLayer layer)
{
  int left,right;
  mods_ws_margins(&left,&right);
  int world_x=x;
  x+=mods_ws_offset(left,right)+(width-256)/2-(int16_t)mods_draw_camera_x();
  y-=(int16_t)mods_draw_camera_y();
  bool shelf = layer==SHELF_ICON && (mods_visible_map()==SHED || mods_visible_map()==SHOP);
  for (int j=0;j<size;j++) for (int i=0;i<size;i++) {
    uint32_t rgb=pic[j*size+i];
    int u=x+i,v=y+j;
    if (!rgb || (unsigned)u>=(unsigned)width || (unsigned)v>=224) continue;
    if (shelf && native_sprite_at(u,v)) continue;
    if (layer!=SHELF_ICON) {
      if (world_x+i<0 || (g_ram[HM_MAP_ID]==HM_BARN_MAP && native_actor_cover_at(u,v))) continue;
      rgb=native_actor_color(u,v,rgb);
    }
    else {
      int b=PPU_brightness(g_ppu);
      rgb=(((rgb>>16)&255)*b/15<<16)|(((rgb>>8)&255)*b/15<<8)|(rgb&255)*b/15;
    }
    pixels[v*width+u]=rgb;
  }
}

/* A tool held beyond the brim can stick out on the far side of the
 * rail when the farmer is completely underneath it. Only the thrown
 * feed should be visible in that case. */
static bool under_beam(int width)
{
  if (g_ram[HM_MAP_ID]!=HM_BARN_MAP) return false;
  int left,right;
  mods_ws_margins(&left,&right);
  int x=hm_rd16(g_ram,HM_PLAYER_X)+mods_ws_offset(left,right)+(width-256)/2-(int16_t)mods_draw_camera_x();
  int y=hm_rd16(g_ram,HM_PLAYER_Y)-(int16_t)mods_draw_camera_y();
  return native_actor_cover_at(x,y-12) && native_actor_cover_at(x,y-4);
}

/* Use the guide layer so the entry follows its cursor even with camera zoom. */
void workshop_draw(uint32_t *pixels,int width,uint32_t *dialogue)
{
  if (!g_cfg.expanded_shed || !g_ppu || PPU_forcedBlank(g_ppu) || !PPU_brightness(g_ppu)) return;
  int map=mods_visible_map(),tick=g_ram[HM_VISIT_TICK];
  if (map<0 || (map!=SHED && (hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000))) return;
  uint32_t icon[32*32];
  unsigned action=hm_rd16(g_ram,HM_PLAYER_ACTION);
  if (g_ram[HM_SACK_STAGE]>=HM_SACK_BOUGHT && !g_ram[HM_SACK_POSE] && !under_beam(width) &&
      ((action==0x1c && g_ram[HM_TOOL_BACKPACK]==HM_TOOL_HAY_BAG) ||
       (action==0x0c && g_ram[HM_TOOL_SELECTED]==HM_TOOL_HAY_BAG))) {
    helper_sack_equipped(icon,0,g_ram[HM_SACK_HAY]!=0);
    stamp(pixels,width,hm_rd16(g_ram,HM_PLAYER_X)-9-SACK_SIZE/2,
          hm_rd16(g_ram,HM_PLAYER_Y)-16-SACK_SIZE,icon,SACK_SIZE,ACTOR);
  }
  if (map<4 && tick) {
    uint32_t visitor[HELPER_FRAME*HELPER_FRAME];
    if (tick==TO_GATE) return;
    int x=(int16_t)hm_rd16(g_ram,HM_VISIT_X);
    bool leaving=tick==WALK_OUT && x<KEEPER_STOP;
    int stride=leaving ? KEEPER_STOP-x : x-FARM_GUEST_START;
    if (mods_storekeeper_sprite(stride,tick==WALK_IN || leaving,leaving ? 3 : 2,visitor))
      stamp(pixels,width,x-HELPER_FRAME/2,hm_rd16(g_ram,HM_VISIT_Y)-HELPER_FRAME/2,visitor,HELPER_FRAME,ACTOR);
  } else if (map==SHOP && sale_column()>=0) {
    int col=sale_column();
    if (col==14) {
      /* Only nine visible rows fit between the paint and the edge. */
      helper_sack_hand(icon,0,false);
      stamp(pixels,width,col*16+2,380,icon,11,SHELF_ICON);
    } else {
      helper_sack_icon(icon,false);
      /* Centre the visible cloth on the 24-pixel horizontal countertop. */
      stamp(pixels,width,col*16,314,icon,16,SHELF_ICON);
    }
  } else if ((map==HM_BARN_MAP || map==HM_COOP_MAP) &&
             ((g_ram[HM_SACK_POSE] && action==0x1c) ||
              (!g_ram[HM_SACK_POSE] && (g_ram[HM_SACK_NOTICE]&SACK_PENDING)))) {
    int dir=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
    int x=hm_rd16(g_ram,HM_PLAYER_X),y=hm_rd16(g_ram,HM_PLAYER_Y);
    /* Hold the landing in the frame between the end of the pose and
       the map update. The bag itself is already back in the pack. */
    int elapsed=16;
    if (g_ram[HM_SACK_POSE]) {
      unsigned obj=hm_rd16(g_ram,HM_PLAYER_GOBJ);
      if (obj>=GOBJ_MAX) return;
      const uint8_t *p=g_ram+HM_GAME_OBJECTS+obj*GOBJ_SIZE;
      int frame=(hm_rd16(p,GOBJ_NEXT_FRAME)-hm_rd16(p,GOBJ_FIRST_FRAME))/3-1;
      bool loading=g_ram[HM_SACK_POSE]==SACK_FILL;
      int end=loading ? 16 : 12;
      elapsed=frame>=2 ? end+4 : end+4*frame-1-p[GOBJ_TIMER];
      if (elapsed<0) return;
      if (!under_beam(width)) {
        uint32_t overlay[HELPER_FRAME*HELPER_FRAME]={0};
        helper_sack_frame(overlay,dir,elapsed,loading ? BAG_LOAD : BAG_THROW,g_ram[HM_SACK_HAY]>1);
        stamp(pixels,width,x-HELPER_FRAME/2,y-HELPER_FRAME/2,overlay,HELPER_FRAME,ACTOR);
      }
    }
    struct Target dest;
    bool throwing=sack_destination(g_ram[HM_SACK_NOTICE],&dest);
    int hx,hy;
    if (throwing && helper_hay_throw(icon,dir,elapsed,dest.x-x,dest.y-y,&hx,&hy))
      stamp(pixels,width,x+hx,y+hy,icon,16,ACTOR);
  } else if (map==SHED) {
    if (g_ram[HM_INPUT_STATE]==3) {
      if (hm_sack_guide(g_ram)) {
        ui_target(dialogue ? dialogue : pixels,width,224);
        gamefont_wrap((width-256)/2+146,48,56,T("Hay bag"),UI_RGB(0xffffff));
      }
      return;
    }
    for (int i=0;i<HM_SHELF_SLOTS;i++) {
      int color=shelf_paint(i);
      if (color && mods_can_sprite(color,icon))
        stamp(pixels,width,(HM_SHED_PAINT_COL+i)*16,HM_SHED_PAINT_ROW*16-1,icon,16,SHELF_ICON);
    }
    if (g_ram[HM_SACK_STAGE]>=HM_SACK_BOUGHT) {
      bool reach=action==4 && (g_ram[HM_SACK_POSE]==SACK_PICK || g_ram[HM_SACK_POSE]==SACK_STORE);
      if (!reach && !workshop_bag_stored()) return;
      /* The empty icon has three transparent rows above its cuff. */
      bool full=g_ram[HM_SACK_HAY]!=0;
      int shelf_x=HM_SHED_BAG_COL*16, shelf_y=HM_SHED_BAG_ROW*16-(full ? 1 : 2);
      int frame=0;
      if (reach) {
        /* Use the farmer's actual reach frames in both directions.
           Frame zero is the resting icon, including when storing it. */
        unsigned obj=hm_rd16(g_ram,HM_PLAYER_GOBJ);
        if (obj>=GOBJ_MAX) return;
        const uint8_t *p=g_ram+HM_GAME_OBJECTS+obj*GOBJ_SIZE;
        frame=(hm_rd16(p,GOBJ_NEXT_FRAME)-hm_rd16(p,GOBJ_FIRST_FRAME))/3-1;
        frame=SDL_clamp(frame,0,2);
        if (g_ram[HM_SACK_POSE]==SACK_STORE) frame=2-frame;
      }
      if (frame) {
        int hand_x=hm_rd16(g_ram,HM_PLAYER_X), hand_y=hm_rd16(g_ram,HM_PLAYER_Y)-19;
        int cx=shelf_x+8,cy=shelf_y+8;
        helper_sack_equipped(icon,0,full);
        stamp(pixels,width,cx+(hand_x-cx)*frame/2-SACK_SIZE/2,
              cy+(hand_y-cy)*frame/2-SACK_SIZE/2,icon,SACK_SIZE,ACTOR);
      } else {
        helper_sack_icon(icon,full);
        stamp(pixels,width,shelf_x,shelf_y,icon,16,SHELF_ICON);
      }
    }
  }
}
