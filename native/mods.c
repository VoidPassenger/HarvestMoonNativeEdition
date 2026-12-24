/* mods.c — the recompilation's improvements, on the native build (see
 * mods.h). Ported from HarvestMoonSNESRecomp (hm_cheats.c, hm_qol.c,
 * hm_title.c, hm_widescreen.c, hm_endless.c); the rules are theirs:
 *   - act at frame boundaries, only once a diary is loaded
 *     (hm_diary_loaded: the farm block is all zero before that);
 *   - only write values the game itself can produce (the caps of its own
 *     Add* routines), so a diary saved with a cheat on stays valid with it
 *     off;
 *   - with a feature off, nothing of it runs and the game is untouched. */
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ppu.h"
#include "saveload.h"
#include "hm_decomp.h"
#include "hm_ram.h"
#include "hm_vars.h"
#include "farm_extension.h"
#include "native.h"
#include "config.h"
#include "mods.h"
#include "helper.h"
#include "workshop.h"
#include "ui.h"
#include "host.h"
#include "i18n.h"
#include "wife.h"
#include "pause.h"
#include "touch.h"
#include "launcher.h"
#include "goddess.h"
#include "textbox.h"
#include "suitors.h"

extern Ppu *g_ppu;

void mods_grow_horse(uint8_t *ram, const HmRegs *regs)
{
  if (!g_cfg.grown_horse || !hm_diary_loaded(ram) || ram[HM_INPUT_STATE] != 1 ||
      ram[HM_MAP_ID] >= HM_MAP_FIRST_PICTURE || !(hm_rd16(ram,HM_FLAGS_68)&0x0100) ||
      (hm_rd16(ram,HM_GAME_STATE)&0x0010) || (hm_rd16(ram,HM_WEATHER_FLAGS)&0x6000)) return;

  uint8_t *slot = ram + HM_HORSE_EVENT_SLOT;
  bool replace_foal = ram[HM_HORSE_AGE] != 0x15 && hm_pet_on_map(ram,true);
  /* If the foal is here, upgrade its live object and its saved age together. */
  if (replace_foal && (!(slot[SLOT_IN_USE]&1) || (slot[SLOT_FLAGS]&0x43) != 1)) return;

  ram[HM_HORSE_AGE] = 0x15;
  hm_wr16(ram,HM_FLAGS_64,hm_rd16(ram,HM_FLAGS_64)|0x0100);  /* saddlebags delivered */
  if (!replace_foal) return;
  int x = hm_rd16(slot,SLOT_X), y = hm_rd16(slot,SLOT_Y);
  HmRegs r = *regs;
  r.a = 0x17; r.db = 0x7e; r.pb = 0x84;
  hm_FreeEventSlot(ram,&r);
  r.a = 0x17; r.x = 0; r.y = 0x10;
  hm_StartEventScriptLong(ram,&r);
  hm_wr16(slot,SLOT_X,x);
  hm_wr16(slot,SLOT_Y,y);
  ram[HM_HORSE_TIMER] = 0;
}

/* ── Cheats (hm_cheats.c) ────────────────────────────────────────────── */
/* A diary or quick state can open with the cheat already selected and
 * construction underway. Warn once when control returns to the player. */
static bool s_stone_notice;
const char *mods_stone_notice(void)
{
  s_stone_notice=true;
  return T("Wait for the carpenter to finish the lumber stack.");
}

static void cheats_frame(uint8_t *ram)
{
  const Config *c = &g_cfg;
  bool loaded=hm_diary_loaded(ram);
  bool unlimited=c->stamina || c->endurance==ENDURANCE_UNLIMITED;
  g_hm_endurance=loaded ? (unlimited ? HM_UNLIMITED_STAMINA : endurance_bonus(c->endurance)) : 0;
  if (loaded && ram[HM_STAMINA_RATE]!=g_hm_endurance) {
    ram[HM_STAMINA_RATE]=(uint8_t)g_hm_endurance;
    ram[HM_STAMINA_FRACTION]=0;
  }
  g_hm_freeze_clock=loaded && c->freeze_clock;
  g_hm_walk_walls=loaded && c->walls;
  g_hm_early_horse=loaded && c->early_horse;
  bool stones=loaded && c->reinforced_fences && c->infinite_stones;
  if (!stones || !ram[HM_FENCE_UPGRADE] || ram[HM_FENCE_UPGRADE]==HM_FENCE_FINISHED)
    s_stone_notice=false;
  else if (!s_stone_notice && ram[HM_INPUT_STATE]==1 && ram[HM_MAP_ID]<HM_MAP_FIRST_PICTURE &&
           !(hm_rd16(ram,HM_WEATHER_FLAGS)&0x4000))
    host_toast(mods_stone_notice());
  if (!loaded) return;
  if (c->money && hm_rd24(ram, HM_MONEY) != HM_MONEY_MAX) hm_wr24(ram, HM_MONEY, HM_MONEY_MAX);
  if (g_hm_endurance==HM_UNLIMITED_STAMINA && ram[HM_MAX_STAMINA]) {
    ram[HM_CURRENT_STAMINA]=ram[HM_MAX_STAMINA];
    ram[HM_EXHAUSTION]=0;
    hm_wr16(ram,HM_GAME_STATE,hm_rd16(ram,HM_GAME_STATE)&~0x0008);
  }
  if (c->stock) {
    if (hm_rd16(ram, HM_STORED_WOOD) < HM_STOCK_MAX) hm_wr16(ram, HM_STORED_WOOD, HM_STOCK_MAX);
    if (hm_rd16(ram, HM_STORED_GRASS) < HM_STOCK_MAX) hm_wr16(ram, HM_STORED_GRASS, HM_STOCK_MAX);
  }
  if (stones && ram[HM_FENCE_UPGRADE]==HM_FENCE_FINISHED &&
      hm_rd16(ram,HM_STORED_STONE)<HM_STOCK_MAX)
    hm_wr16(ram,HM_STORED_STONE,HM_STOCK_MAX);
  if (c->bags) {
    /* only bags the player has (a zero count: the bag is not owned) */
    static const uint32_t bags[] = { HM_SEEDS_GRASS_N, HM_SEEDS_CORN_N, HM_SEEDS_TOMATO_N, HM_SEEDS_POTATO_N,
                                     HM_SEEDS_TURNIP_N, HM_FEED_COW_N, HM_FEED_CHICKS_N };
    for (size_t i = 0; i < sizeof bags / sizeof bags[0]; i++)
      if (ram[bags[i]] != 0 && ram[bags[i]] < 99) ram[bags[i]] = 99;
  }
  if (c->water) ram[HM_CAN_WATER]=20;
  if (c->livestock_feed) {
    ram[HM_COWS_FED]=ram[HM_CHICKENS_FED]=12;
    hm_wr16(ram,HM_COW_TROUGHS,0xfff);
    hm_wr16(ram,HM_CHICKEN_TROUGHS,0xfff);
    if (hm_livestock_expanded(ram)) {
      hm_wr16(ram, HM_COW_TROUGHS, 0xffff);
      hm_wr16(ram, HM_CHICKEN_TROUGHS, 0xffff);
      hm_wr16(ram, HM_EXTRA_FEED, 0x3f);
      hm_wr16(ram, HM_EXTRA_FEED + 2, 0x0f);
      ram[HM_COWS_FED] = ram[HM_CHICKENS_FED] = HM_LIVESTOCK_LIMIT;
    }
  }
  if (c->affection) for (int i=0;i<5;i++) hm_wr16(ram,HM_HEARTS_BASE+2*i,999);
  if (c->joy) hm_wr16(ram,HM_HAPPINESS,999);
  if (c->shipments) for (int addr=HM_SHIPPED_CORN;addr<=HM_SHIPPED_POTATOES;addr+=2)
    if (hm_rd16(ram,addr)<999) hm_wr16(ram,addr,999);
  if (c->weather != WEATHER_STOCK) {
    uint8_t w = ram[HM_WEATHER_TOMORROW];
    bool ordinary = w == HM_WEATHER_SUNNY || w == HM_WEATHER_RAIN || w == HM_WEATHER_SNOW ||
                    w == HM_WEATHER_HURRICANE || w == HM_WEATHER_THUNDER;
    if (ordinary) {                    /* festivals and the fair are left alone */
      uint8_t want = w;
      if (c->weather == WEATHER_SUNNY) want = HM_WEATHER_SUNNY;
      else if (c->weather == WEATHER_RAIN) want = ram[HM_SEASON] == 3 ? HM_WEATHER_SNOW : HM_WEATHER_RAIN;
      else if (w == HM_WEATHER_HURRICANE || w == HM_WEATHER_THUNDER) want = HM_WEATHER_SUNNY;
      ram[HM_WEATHER_TOMORROW] = want;
    }
  }
}

/* ── Fast text and longer days (hm_qol.c) ────────────────────────────── */
static void qol_frame(uint8_t *ram)
{
  /* Fast text uses the same tick as holding A in the original dialogue. */
  if (g_cfg.fast_text && ram[HM_TEXT_TICK] < 4) ram[HM_TEXT_TICK] = 4;
  static const unsigned rates[DAY_LENGTH_COUNT] = {
    HM_CLOCK_UNIT, HM_CLOCK_UNIT*2/3, HM_CLOCK_UNIT/2, HM_CLOCK_UNIT/3,
    HM_CLOCK_UNIT/4, HM_CLOCK_UNIT/5, HM_CLOCK_UNIT*3/20
  };
  unsigned length=(unsigned)g_cfg.day_length;
  g_hm_clock_rate=length<DAY_LENGTH_COUNT ? rates[length] : HM_CLOCK_UNIT;
  g_hm_workroom_clock=config_helper_ready() || g_cfg.livestock_expansion;
  g_hm_workroom_divisor=helper_workroom_divisor();
}

static uint16_t vram(uint32_t w) { return g_ppu->vram[w & 0x7fff]; }
static bool title_menu_active(void)
{
  return g_ram[HM_INTRO_STAGE] == 5 && g_ram[HM_MAP_ID] == 0x5c && mods_intro_touch_only();
}
/* ── Walking through the crops ──────────────────────────────────────────
 * The collision (src/collision.c, g_hm_crops_passable) lets the player
 * through the crop tiles of the farm (maps 0-3, types 1E..6F). Here the
 * plants move: when the player steps into a crop's tile, and again when
 * the player steps out of it, the plant sways (its top leans to one side
 * and back, a little less each time; the bottom row stays put). While the
 * player stands in it, it stays still, under the player's sprite.
 * How: for a moment the plant is drawn as a host object of the picture chip
 * over its own tile: the soil that was under the plant (the tile's nearest
 * soil pixels, so the texture goes on) and the plant, leaning. The soil
 * around it is the picture chip's own and never moves. Which pixels are the
 * plant: the tile's colours that are not brown soil (the game's tilled-soil
 * tiles, the tile-change table $81:B363 entries 17 / 18, say which browns).
 * Nothing of the game's memory is written; when the sway is over the
 * objects go and the map is as the game drew it. */
#define BG1_WRAM_MAP    0x02000u
#define TILE_CHANGES    HM_ROM(0x81B363)   /* in another version, where it has them (src/romver.c) */
#define TILE_GRAPHICS   HM_ROM(0xA6A096)
enum { SWAYS = 4, SWAY_FRAMES = 32, SWAY_M = 3, SWAY_W = 16 + 2 * SWAY_M };
typedef struct { bool on; int tx, ty, age, dir, amp; } Sway;   /* amp: percent */
static Sway s_sway[SWAYS];
static struct {
  int last_tx, last_ty;
  bool shown;
  uint16_t back[SWAYS][16 * SWAY_W];
  PpuExtraObject obj[SWAYS];
} s_crops = { -1, -1 };

static bool crop_type(uint8_t t) { return t >= 0x1E && t <= 0x6F; }
static uint8_t farm_type(int tx, int ty)
{
  return hm_farm_current_tile(g_ram, tx, ty);
}
/* a 16x16 tile from its four BG1 tilemap entries: colours (0 = see-through) */
static void tile16(const uint16_t e[4], uint16_t out[256])
{
  uint32_t chars = PPU_bgTileAdr(g_ppu, 0);
  for (int q = 0; q < 4; q++) {
    unsigned t = e[q] & 0x3ff, pal = (e[q] >> 10) & 7;
    bool hf = e[q] & 0x4000, vf = e[q] & 0x8000;
    uint32_t base = chars + t * 16u;
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 8; x++) {
        int sx = hf ? 7 - x : x, sy = vf ? 7 - y : y, b = 7 - sx;
        uint16_t p01 = vram(base + sy), p23 = vram(base + 8 + sy);
        int ci = ((p01 >> b) & 1) | ((p01 >> (8 + b)) & 1) << 1 | ((p23 >> b) & 1) << 2 | ((p23 >> (8 + b)) & 1) << 3;
        out[((q >> 1) * 8 + y) * 16 + (q & 1) * 8 + x] = ci ? (uint16_t)(0x8000 | g_ppu->cgram[pal * 16 + ci]) : 0;
      }
  }
}
/* the tile's entries in the game's copy of the whole BG1 map ($7E:2000) */
static void map_entries(int tx, int ty, uint16_t e[4])
{
  int cell = hm_farm_extension_index(hm_farm_extension_active(g_ram), tx, ty);
  if (cell >= 0) {
    for (unsigned q = 0; q < 4; q++)
      e[q] = hm_rd16(g_ram, HM_FARM_EXTENSION_PICTURE + cell * 8 + q * 2);
    return;
  }
  uint8_t wc = g_ram[HM_MAP_WIDTH];
  unsigned w = wc == 1 ? 32 : wc == 2 ? 64 : 128;          /* entries per row */
  for (int q = 0; q < 4; q++) {
    unsigned r = (unsigned)ty * 2 + (q >> 1), c = (unsigned)tx * 2 + (q & 1);
    e[q] = hm_rd16(g_ram, BG1_WRAM_MAP + (r * w + c) * 2);
  }
}
/* the entries of a tile change ($81:B363: graphics at $A6:A096 + offset,
 * rows $40 bytes apart) */
static void change_entries(int change, uint16_t e[4])
{
  uint32_t src = TILE_GRAPHICS + hm_bus_rd16(g_ram, TILE_CHANGES + 6u * change);
  e[0] = hm_bus_rd16(g_ram, src);        e[1] = hm_bus_rd16(g_ram, src + 2);
  e[2] = hm_bus_rd16(g_ram, src + 0x40); e[3] = hm_bus_rd16(g_ram, src + 0x42);
}
/* how far (pixels) row `row` of the plant leans at this age */
static int lean(const Sway *s, int row)
{
  static const int8_t wave[SWAY_FRAMES] = {   /* the top row, in quarter pixels */
    4, 7, 9, 10, 10, 8, 5, 1, -3, -6, -8, -8, -6, -3, 0, 3, 5, 6, 5, 3, 1, -1, -3, -3, -2, -1, 0, 1, 1, 0, 0, 0 };
  int q = wave[s->age] * s->dir * s->amp * (15 - row);     /* the bottom row stays put */
  return (q >= 0 ? q + 3000 : q - 3000) / 6000;            /* / 100 / 15 rows / 4, rounded */
}
/* the sprite slot drawn last (behind every other sprite) and first: with
 * OAM priority rotation on, the first slot is the OAM address's */
static uint8_t slot_first(void) { return (uint8_t)(PPU_objPriority(g_ppu) ? (g_ppu->oamaddl & 0xfe) >> 1 : 0); }
static uint8_t slot_last(void) { return (uint8_t)((slot_first() + 127) & 127); }

/* is this colour of a crop tile soil (and not plant)? The tile's own soil
 * is the tilled soil's colours, a shade or two off (the tile's palette), and
 * brown (red over green) */
static bool soil_like(uint16_t c, const uint16_t soil[2][256])
{
  int b = (c >> 10) & 31, g = (c >> 5) & 31, r = c & 31;
  if (r <= g) return false;
  for (int v = 0; v < 2; v++)
    for (int i = 0; i < 256; i++) {
      uint16_t d = soil[v][i];
      if (!d) continue;
      int db = ((d >> 10) & 31) - b, dg = ((d >> 5) & 31) - g, dr = (d & 31) - r;
      if (db >= -1 && db <= 1 && dg >= -1 && dg <= 1 && dr >= -1 && dr <= 1) return true;
    }
  return false;
}

/* the object of sway k (one, at obj[*n]): over the tile, the soil that was
 * under the plant (the tile's own nearest soil pixel in the row, so the
 * texture goes on) and the plant, leaning. The soil that is not under the
 * plant is left to the picture chip: it never moves. The player's sprite
 * stays in front of all of it. */
static bool sway_draw(int k, int *n)
{
  const Sway *s = &s_sway[k];
  if (!crop_type(farm_type(s->tx, s->ty))) return false;
  uint16_t e[4], soil_e[4], plant[256], soil[2][256];
  map_entries(s->tx, s->ty, e);
  tile16(e, plant);
  for (int v = 0; v < 2; v++) { change_entries(0x17 + v, soil_e); tile16(soil_e, soil[v]); }
  bool is_plant[256];
  for (int i = 0; i < 256; i++) is_plant[i] = plant[i] && !soil_like(plant[i], soil);

  /* the plant's dark outline and shading are close to the soil's browns: a
   * pixel with most of its neighbours in the plant is in the plant too */
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 16; x++) {
      int i = y * 16 + x, m = 0;
      if (!plant[i] || is_plant[i]) continue;
      for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
          int yy = y + dy, xx = x + dx;
          if ((dy || dx) && yy >= 0 && yy < 16 && xx >= 0 && xx < 16 && is_plant[yy * 16 + xx]) m++;
        }
      if (m >= 5) is_plant[i] = true;
    }
  uint16_t *back = s_crops.back[k];
  memset(back, 0, sizeof s_crops.back[k]);
  for (int y = 0; y < 16; y++)                                /* soil where the plant was */
    for (int x = 0; x < 16; x++) {
      if (!is_plant[y * 16 + x]) continue;
      uint16_t c = 0;
      for (int d = 1; d < 16 && !c; d++) {
        if (x - d >= 0 && plant[y * 16 + x - d] && !is_plant[y * 16 + x - d]) c = plant[y * 16 + x - d];
        else if (x + d < 16 && plant[y * 16 + x + d] && !is_plant[y * 16 + x + d]) c = plant[y * 16 + x + d];
      }
      back[y * SWAY_W + SWAY_M + x] = c ? c : soil[0][y * 16 + x];
    }
  for (int y = 0; y < 16; y++) {                              /* the plant, leaning */
    int d = lean(s, y);
    for (int x = 0; x < 16; x++) {
      if (!is_plant[y * 16 + x]) continue;
      int X = SWAY_M + x + d;
      if (X >= 0 && X < SWAY_W) back[y * SWAY_W + X] = plant[y * 16 + x];
    }
  }
  /* where the picture chip draws the tile: its BG1 scroll (10 bits) */
  int sx = ((s->tx * 16 - (int)g_ppu->hScroll[0]) % 1024 + 1024 + 512) % 1024 - 512;
  int sy = ((s->ty * 16 - (int)g_ppu->vScroll[0]) % 1024 + 1024 + 512) % 1024 - 512;
  uint8_t prio = (uint8_t)((e[0] & 0x2000) ? 3 : 2), math = (uint8_t)(g_ppu->cgadsub & 0x01);
  PpuExtraObject o = { .x = sx - SWAY_M, .y = sy, .width = SWAY_W, .height = 16, .stride = SWAY_W,
                       .priority = prio, .math = math, .oamSlot = slot_last(), .order = (uint32_t)(1 + k),
                       .pixels = back };
  s_crops.obj[(*n)++] = o;
  return true;
}
static void crops_hide(void)
{
  if (s_crops.shown && g_ppu) PpuSetExtraObjects(g_ppu, NULL, 0);
  s_crops.shown = false;
}
static void sway_start(int tx, int ty, int dir, int amp)
{
  int k = 0;
  for (int i = 0; i < SWAYS; i++) if (s_sway[i].on && s_sway[i].tx == tx && s_sway[i].ty == ty) { k = i; goto found; }
  for (int i = 0; i < SWAYS; i++) if (!s_sway[i].on) { k = i; goto found; }
  for (int i = 1; i < SWAYS; i++) if (s_sway[i].age > s_sway[k].age) k = i;   /* the oldest */
found:
  s_sway[k] = (Sway){ true, tx, ty, 0, dir, amp };
}
static void crops_frame(void)
{
  g_hm_crops_passable = g_cfg.walk_crops;
  g_hm_single_seed = g_cfg.single_seed;
  if (!g_cfg.walk_crops || g_ram[HM_MAP_ID] > 3) {
    memset(s_sway, 0, sizeof s_sway);
    s_crops.last_tx = s_crops.last_ty = -1;
    crops_hide();
    return;
  }
  int tx = hm_rd16(g_ram, HM_PLAYER_X) >> 4, ty = hm_rd16(g_ram, HM_PLAYER_Y) >> 4;
  int lx = s_crops.last_tx, ly = s_crops.last_ty;
  if (lx >= 0 && (tx != lx || ty != ly)) {
    /* lean the way the player goes (up and down: alternately) */
    int dir = tx > lx ? 1 : tx < lx ? -1 : ((tx + ty) & 1) ? 1 : -1;
    if (crop_type(farm_type(lx, ly))) sway_start(lx, ly, dir, 70);     /* stepping out */
    if (crop_type(farm_type(tx, ty))) sway_start(tx, ty, dir, 100);    /* stepping in */
  }
  s_crops.last_tx = tx; s_crops.last_ty = ty;
  int n = 0;
  for (int i = 0; i < SWAYS; i++) {
    if (!s_sway[i].on) continue;
    /* over: gone, unless the player still stands in it (then it stays,
     * still, under the player) */
    if (s_sway[i].age >= SWAY_FRAMES) {
      if (s_sway[i].tx == tx && s_sway[i].ty == ty) s_sway[i].age = SWAY_FRAMES - 1;
      else { s_sway[i].on = false; continue; }
    }
    if (!sway_draw(i, &n)) { s_sway[i].on = false; continue; }
    s_sway[i].age++;
  }
  if (n) { PpuSetExtraObjects(g_ppu, s_crops.obj, (size_t)n); s_crops.shown = true; }
  else crops_hide();
}

/* ── Mouse controls (click to use, click to walk) ──────────────────────────────
 * Only the buttons the game already has are pressed, as a player would:
 *   - left click on the tile next to the player (up, down, left, right):
 *     the player turns to it and uses the tool in hand (Y); on the
 *     player's own tile: the tool, the way the player faces;
 *   - left click farther away: the player walks there (holding the
 *     button, the player follows the pointer);
 *   - right click: the player walks next to that tile, turns to it and
 *     presses A (talk, pick up, open, put in the shipping box...);
 *   - with no control of the player (text, menus, the title): left click
 *     is A and right click is B.
 * The arrows or the pad take over at once. A thin square shows the tile
 * under the pointer: light within reach of the tool, brown farther away
 * (or, with seeds in hand, where they do not go: mouse_tool_fits). */
enum { MT_NONE, MT_WALK, MT_TOOL, MT_ACT };
static struct {
  int fx, fy;                 /* the pointer on the field, -1: outside */
  bool left_held, follow;
  int click;                  /* 1 left, 2 right: waiting for the next frame */
  int task, tx, ty, stage, frames, still, lastx, lasty, press_left;
  uint16_t press;
} s_mouse = { -1, -1 };

void mods_mouse(int fx, int fy, int button, bool down)
{
  s_mouse.fx = fx; s_mouse.fy = fy;
  if (button == 1) { s_mouse.left_held = down; if (down) s_mouse.click = 1; else s_mouse.follow = false; }
  else if (button == 2 && down) s_mouse.click = 2;
}
static bool mouse_controls_player(void)
{
  return g_ram[HM_MAP_ID] < HM_MAP_FIRST_PICTURE && g_ram[HM_INPUT_STATE] == 1 && hm_diary_loaded(g_ram);
}
/* the world tile under the pointer */
static bool mouse_tile(int *tx, int *ty)
{
  if (s_mouse.fx < 0) return false;
  int left, right;
  mods_ws_margins(&left, &right);
  int gx = s_mouse.fx - (mods_field_width() - 256) / 2 - mods_ws_offset(left, right), gy = s_mouse.fy;
  if (gx < -left || gx >= 256 + right) return false;
  int wx = hm_crossroads_world_x(hm_rd16(g_ram, HM_CAM_X) + gx), wy = hm_rd16(g_ram, HM_CAM_Y) + gy;
  if (wx < 0 || wy < 0) return false;
  *tx = wx >> 4; *ty = wy >> 4;
  /* In interiors the lit threshold (FF) sits one row above the real
     exit trigger. A tap anywhere on that light should walk through. */
  if (g_ram[HM_MAP_ID]>=4 && g_ram[HM_MAP_ID]<HM_MAP_FIRST_PICTURE) {
    int width=g_ram[HM_MAP_WIDTH]==1 ? 16 : g_ram[HM_MAP_WIDTH]==2 ? 32 : 64;
    if (*tx<width && *ty<63 && (*ty+1)*16<hm_rd16(g_ram,HM_CAM_MAX_Y)+224) {
      const uint8_t *cell=g_ram+HM_MAP_TILES+*ty*width+*tx;
      if (*cell==0xff && cell[width]>=0xc0 && cell[width]<0xd0) (*ty)++;
    }
  }
  return true;
}
static void player_tile(int *x, int *y) { *x = hm_rd16(g_ram, HM_PLAYER_X) >> 4; *y = hm_rd16(g_ram, HM_PLAYER_Y) >> 4; }
static int iabs(int v) { return v < 0 ? -v : v; }
static bool next_to(int ax, int ay, int bx, int by) { return iabs(ax - bx) + iabs(ay - by) == 1; }
/* Steer towards a world position. */
static uint16_t steer(int tx, int ty)
{
  int px = hm_rd16(g_ram, HM_PLAYER_X), py = hm_rd16(g_ram, HM_PLAYER_Y);
  int dx = tx - px, dy = ty - py;
  uint16_t m = 0;
  /* On foot the last pixel matters in a one-tile gap. Leave room for
     the horse's longer stride so it cannot oscillate across a turn. */
  int margin=(hm_rd16(g_ram,HM_GAME_STATE)&0x10) ? 2 : 1;
  if (dx > margin) m |= B_RIGHT; else if (dx < -margin) m |= B_LEFT;
  if (dy > margin) m |= B_DOWN; else if (dy < -margin) m |= B_UP;
  return m;
}
/* seeds in hand only go on tilled soil (on the farm, types 07 / 08): a
 * click anywhere else walks there instead of tossing seeds on the ground */
static bool mouse_tool_fits(int tx, int ty)
{
  uint8_t tool = g_ram[HM_TOOL_SELECTED];
  bool seeds = (tool >= 5 && tool <= 8) || tool == 0x0C;
  if (!seeds) return true;
  int ptx = hm_rd16(g_ram, HM_PLAYER_X) >> 4, pty = hm_rd16(g_ram, HM_PLAYER_Y) >> 4;
  if (tx == ptx && ty == pty) {                 /* the own tile: the one faced */
    static const int d[4][2] = { { 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 } };
    unsigned f = hm_rd16(g_ram, HM_PLAYER_DIRECTION) & 3;
    tx += d[f][0]; ty += d[f][1];
  }
  uint8_t t = g_ram[HM_MAP_ID] <= 3 ? farm_type(tx, ty) : 0;
  return t == 0x07 || t == 0x08;
}
/* Plan on half tiles. A node is a position for the player's feet, not
 * a point on the background. The normal movement code still owns each
 * step, including collisions, doors, speed, and mounted movement. */
enum { ROUTE_W=2*HM_FARM_MAX_COLS, ROUTE_H=2*HM_FARM_MAX_ROWS, ROUTE_N=ROUTE_W*ROUTE_H };
static struct {
  uint16_t nodes[ROUTE_N];
  int count, map, retries;
} route;

static void avoid_actor(uint8_t *blocked,int x,int y)
{
  for (int v=y/8-2;v<=y/8+2;v++) for (int u=x/8-2;u<=x/8+2;u++)
    if ((unsigned)u<ROUTE_W && (unsigned)v<ROUTE_H && abs(u*8-x)<15 && abs(v*8-y)<13)
      blocked[v*ROUTE_W+u]=1;
}

static void plan_route(int px,int py,int skip)
{
  static uint16_t queue[ROUTE_N],parent[ROUTE_N];
  static uint8_t blocked[ROUTE_N];
  static const int step[]={1,-1,ROUTE_W,-ROUTE_W};
  route.count=0;
  route.map=g_ram[HM_MAP_ID];
  unsigned ext=hm_farm_extension_active(g_ram);
  int cols=ext ? hm_farm_cols(ext) : g_ram[HM_MAP_WIDTH]==1 ? 16 : g_ram[HM_MAP_WIDTH]==2 ? 32 : 64;
  int rows=ext ? hm_farm_rows(ext) : (hm_rd16(g_ram,HM_CAM_MAX_Y)+239)/16;
  if (rows>64 && !ext) rows=64;
  if (cols*2>ROUTE_W || rows*2>ROUTE_H || px>=cols*16 || py>=rows*16) return;
  uint8_t props[256];
  uint32_t table=hm_rd24(g_ram,HM_TILE_PROPS);
  for (int i=0;i<256;i++) {
    props[i]=hm_bus_rd8(g_ram,table+4*i+2)&31;
    if (route.map<4 && g_hm_crops_passable && i>=0x1e && i<=0x6f) props[i]=0;
  }
  memset(blocked,1,sizeof blocked);
  int goal=(2*s_mouse.ty+1)*ROUTE_W+2*s_mouse.tx+1;
  for (int y=1;y<rows*2;y++) for (int x=1;x<cols*2;x++) {
    int n=y*ROUTE_W+x;
    bool clear=true;
    for (int i=0;i<4;i++) {
      int u=x*8+((i&1)?6:-6), v=y*8+((i&2)?6:-6);
      unsigned tile=ext ? hm_farm_current_tile(g_ram,u/16,v/16) : g_ram[HM_MAP_TILES+v/16*cols+u/16];
      if ((tile==0xff && route.map<4) || (tile>=0xc0 && tile<0xd0 && (u/16!=s_mouse.tx || v/16!=s_mouse.ty)) ||
          (!g_hm_walk_walls && ((props[tile]&(1|((u&8)?4:2)|((v&8)?16:8))) ||
           (route.map<4 && g_hm_big_shed && hm_shed_side(u,v))))) { clear=false; break; }
    }
    blocked[n]=!clear;
  }
  for (unsigned i=0;i<hm_event_count(g_ram);i++) {
    const uint8_t *slot=g_ram+hm_event_address(i);
    if (slot==g_ram+HM_HORSE_EVENT_SLOT && (hm_rd16(g_ram,HM_GAME_STATE)&0x10)) continue;
    if ((slot[SLOT_IN_USE]&1) && (slot[SLOT_FLAGS]&0x41)==1)
      avoid_actor(blocked,hm_rd16(slot,SLOT_X),hm_rd16(slot,SLOT_Y));
  }
  int hx,hy;
  if (helper_obstacle(&hx,&hy)) avoid_actor(blocked,hx,hy);
  if (skip>0 && skip<ROUTE_N) blocked[skip]=1;
  /* Project onto the nearest clear node, including off-centre door spawns. */
  int start=-1,best=9999;
  for (int y=py/8-1;y<=py/8+1;y++) for (int x=px/8-1;x<=px/8+1;x++) {
    int n=y*ROUTE_W+x;
    if (x<1 || x>=cols*2 || y<1 || y>=rows*2 || blocked[n]) continue;
    int d=abs(x*8-px)+abs(y*8-py);
    if (d<best) { best=d; start=n; }
  }
  if (start<0) return;
  memset(parent,0xff,sizeof parent);
  int end=start,tail=1;
  parent[start]=queue[0]=start;
  best=1<<30;
  for (int head=0;head<tail;head++) {
    int n=queue[head],dx=n%ROUTE_W-(2*s_mouse.tx+1),dy=n/ROUTE_W-(2*s_mouse.ty+1);
    int d=dx*dx+dy*dy;
    if (s_mouse.task==MT_WALK ? n==goal : (abs(dx)+abs(dy)==2 && (!dx || !dy))) { end=n; break; }
    if (s_mouse.task==MT_WALK && d<best) { end=n; best=d; }
    for (int i=0;i<4;i++) {
      int next=n+step[i];
      if (next<0 || next>=ROUTE_N || blocked[next] || parent[next]!=UINT16_MAX) continue;
      parent[next]=n;
      queue[tail++]=next;
    }
  }
  /* Keep only turns and the final stopping position. */
  for (int child=end,n=end;;child=n,n=parent[n]) {
    if (n==start || n==end || child-n!=n-parent[n])
      route.nodes[route.count++]=n;
    if (n==start) break;
  }
}

static void mouse_task(int task, int tx, int ty)
{
  route.count=route.retries=0;
  route.map=g_ram[HM_MAP_ID];
  s_mouse.task = task; s_mouse.tx = tx; s_mouse.ty = ty;
  s_mouse.stage = 0; s_mouse.frames = 0; s_mouse.still = 0;
  s_mouse.lastx = s_mouse.lasty = -1;
}
void mods_walk_to(int fx,int fy)
{
  if (!g_cfg.context_buttons || !g_cfg.touch_walk || !mouse_controls_player()) return;
  int tx,ty;
  s_mouse.fx=fx; s_mouse.fy=fy;
  s_mouse.click=0; s_mouse.follow=s_mouse.left_held=false;
  if (mouse_tile(&tx,&ty) && (s_mouse.task!=MT_WALK || tx!=s_mouse.tx || ty!=s_mouse.ty))
    mouse_task(MT_WALK,tx,ty);
}
uint16_t mods_mouse_pad(uint16_t pad)
{
  if (!g_cfg.mouse && !(g_cfg.touch_walk && g_cfg.context_buttons && s_mouse.task==MT_WALK)) { s_mouse.task = MT_NONE; s_mouse.click = 0; return pad; }
  int click = s_mouse.click; s_mouse.click = 0;
  if (s_mouse.press_left > 0) {                  /* a button being pressed */
    s_mouse.press_left--;
    return pad | s_mouse.press;
  }
  if (pad & (B_UP | B_DOWN | B_LEFT | B_RIGHT | B_A | B_Y | B_X)) { s_mouse.task = MT_NONE; s_mouse.follow = false; return pad; }
  if (!mouse_controls_player()) {
    s_mouse.task = MT_NONE; s_mouse.follow = false;
    if (click) { s_mouse.press = click == 1 ? B_A : B_B; s_mouse.press_left = 3; return pad | s_mouse.press; }
    return pad;
  }
  int ptx, pty, tx, ty;
  player_tile(&ptx, &pty);
  if (click && mouse_tile(&tx, &ty)) {
    if (click == 2) mouse_task(MT_ACT, tx, ty);
    else if (((tx == ptx && ty == pty) || next_to(tx, ty, ptx, pty)) && mouse_tool_fits(tx, ty)) mouse_task(MT_TOOL, tx, ty);
    else { mouse_task(MT_WALK, tx, ty); s_mouse.follow = true; }
  }
  if (s_mouse.task == MT_WALK && s_mouse.follow && s_mouse.left_held && mouse_tile(&tx, &ty) &&
      (tx != s_mouse.tx || ty != s_mouse.ty)) { mouse_task(MT_WALK,tx,ty); }
  if (s_mouse.task == MT_NONE) return pad;

  uint16_t action = g_ram[HM_PLAYER_ACTION];
  if (route.map!=g_ram[HM_MAP_ID] || ++s_mouse.frames>60*30) { s_mouse.task=MT_NONE; return pad; }
  bool walk=s_mouse.task==MT_WALK;
  if (walk || route.count || (!(ptx==s_mouse.tx && pty==s_mouse.ty) && !next_to(ptx,pty,s_mouse.tx,s_mouse.ty))) {
    int px=hm_rd16(g_ram,HM_PLAYER_X),py=hm_rd16(g_ram,HM_PLAYER_Y);
    if (!route.count && s_mouse.lastx==px && s_mouse.lasty==py && s_mouse.left_held) return pad;
    if (!route.count) plan_route(px,py,0);
    if (px==s_mouse.lastx && py==s_mouse.lasty && (action<=2 || action==9)) {
      if (++s_mouse.still>=5 && route.count) {
        int n=route.nodes[route.count-1];
        int x=(px+4)/8,y=(py+4)/8;
        x+=(n%ROUTE_W>x)-(n%ROUTE_W<x);
        y+=(n/ROUTE_W>y)-(n/ROUTE_W<y);
        plan_route(px,py,y*ROUTE_W+x);
        s_mouse.still=0;
        if (++route.retries>5) { s_mouse.task=MT_NONE; return pad; }
      }
    } else s_mouse.still=0;
    s_mouse.lastx=px; s_mouse.lasty=py;
    while (route.count) {
      int n=route.nodes[route.count-1];
      uint16_t m=steer((n%ROUTE_W)*8,(n/ROUTE_W)*8);
      if (m) return pad|m;
      route.count--;
    }
    /* Finish centering before turning. Touching the edge of an adjacent
       tile may still leave an object out of reach. */
    if (walk || !next_to(ptx,pty,s_mouse.tx,s_mouse.ty)) {
      if (!s_mouse.left_held || !walk) s_mouse.task=MT_NONE;
      return pad;
    }
  }
  /* next to the tile (or on it): turn to it, then the button */
  if (action != 0 && action != 1 && action != 2 && action != 9) return pad;     /* busy: wait */
  int dx = s_mouse.tx - ptx, dy = s_mouse.ty - pty;
  if (dx || dy) {
    int want = dy > 0 ? 0 : dy < 0 ? 1 : dx > 0 ? 2 : 3;          /* $DA: down, up, right, left */
    if (hm_rd16(g_ram, HM_PLAYER_DIRECTION) != want) {
      static const uint16_t arrow[4] = { B_DOWN, B_UP, B_RIGHT, B_LEFT };
      if (++s_mouse.stage > 6) { s_mouse.task = MT_NONE; return pad; }
      return pad | arrow[want];
    }
  }
  s_mouse.press = s_mouse.task == MT_ACT ? B_A : B_Y;
  s_mouse.press_left = 3;
  s_mouse.task = MT_NONE;
  return pad | s_mouse.press;
}

/* ── One seed at a time (src/toolused.c, g_hm_single_seed) ──────────────
 * The sowing itself is the game's (one tile per use, 9 per bag, the bag's
 * seeds kept in the saved game); the pause menu shows the seeds left.
 * Here: the toss (the feed's animation, $74 + facing, about a second) runs
 * one and a half times as fast: every other frame, the player's game object
 * ($0905: record $019C + $24 x it) has one frame less to wait on its
 * picture (+12), as if the game had counted twice (AnimateGameObjects). */
static void seeds_frame(uint8_t *ram)
{
  static unsigned tick;
  if (!g_cfg.single_seed || hm_rd16(ram, HM_PLAYER_ACTION) != 0x0A) return;
  uint8_t tool = ram[HM_TOOL_SELECTED];
  uint16_t anim = hm_rd16(ram, HM_ANIM_REQUEST);
  if (!((tool >= 5 && tool <= 8) || tool == 0x0C) || anim < 0x74 || anim > 0x77) return;
  if (++tick & 1) return;
  uint16_t obj = hm_rd16(ram, HM_PLAYER_GOBJ);
  if (obj >= 40) return;
  uint8_t *timer = &ram[HM_GAME_OBJECTS + GOBJ_SIZE * obj + GOBJ_TIMER];
  if (*timer >= 2 && *timer < 0xFE) (*timer)--;
}

/* ── The crop bag (src/items.c, g_hm_bag) ───────────────────────────────
 * (Nothing is drawn over the game: the pause menu's Harvest tab shows the
 * bag.) Nine places for what the player carries over his head (crops, eggs,
 * milk, food, goods, and fodder from the silo, item $1A: issue #6; not
 * tools, animals, lumber or the things that are set down in a place); a
 * place holds up to 10 of one kind (g_hm_bag_n: how many). The bag key
 * (Q, the pad's left trigger, the mouse's middle button):
 *   - holding such an item: it goes into the bag, onto the first place of
 *     its kind with room, else into the next empty place. The game's own
 *     way: its map object is set to state 8 (the step after shipping;
 *     fodder's steps, ItemFodderSteps, have it too), which takes it away
 *     and frees the hands; nothing is shipped or counted;
 *   - hands free: one comes out of the place chosen in the pause menu
 *     (where its cursor was left on the bag's row; none: the last place),
 *     as when picking something up (action 4: the animation, then holding it), but nothing
 *     is left on the map (g_hm_bag_take). Fodder taken out goes into a
 *     trough with A, as the silo's does (FodderIntoFeedBox);
 *   - the key held a second, hands free, where the last item was shipped
 *     (the player threw one
 *     into the shipping box from this very tile, facing this way, today:
 *     the day's shipped money, $7F1F07-$7F1F09, went up), before 5 pm:
 *     the chosen place (none chosen: the last one whose item has a
 *     price), all it holds, one after the other: out, then A to throw it.
 *     The game ships each one itself, so money and counts are its own.
 *     The other places stay as they are. It stops when the place
 *     is shipped, when a throw shipped nothing, or with the arrows.
 * A place that empties is closed up: the places after it move up one.
 * The bag goes with the diary (src/save.c; how many of each, which the
 * slot has no room for, in <rom>.bag) and with a save state
 * (mods_bag_saveload, mods_bag_counts_saveload). It is part of the pause
 * menu (on only with it): the menu's Inventory tab shows it, takes one
 * out of the place chosen (mods_bag_choose), or ships that place, there
 * at the shipping spot (mods_bag_ship), as the held key does. */
#define BAG_STACK 10                    /* of one kind in a place */
static struct {
  bool prev; int ship, wait, held;     /* held: frames the key has been down (hands free) */
  int place, left; uint8_t item;        /* shipping: the place, how many more, its item */
  uint32_t shipped;                     /* the day's shipped money, last frame */
  bool spot; int sx, sy, sdir, sday;    /* where the last shipping throw was */
} s_bag = { .held = -1 };

static bool bag_item(uint8_t it)
{
  it = hm_base_item(it);
  return (it >= 0x01 && it <= 0x0C) || (it >= 0x10 && it <= 0x1A) || it == 0x24 || (it >= 0x58 && it <= 0x5A);
}
static int bag_count(void) { int n = 0; while (n < 9 && g_hm_bag[n]) n++; return n; }
/* every place in use holds 1 to 10 (a bag from before the counts: 0 is
 * one), every other one none */
static void bag_counts_fix(void)
{
  /* Older Native Edition diaries can contain gaps after a drag. */
  int write = 0;
  for (int read = 0; read < 9; read++) {
    if (!g_hm_bag[read]) continue;
    if (write != read) {
      g_hm_bag[write] = g_hm_bag[read];
      g_hm_bag_n[write] = g_hm_bag_n[read];
      g_hm_bag[read] = 0;
    }
    write++;
  }
  int n = bag_count();
  for (int i = 0; i < 9; i++)
    g_hm_bag_n[i] = i >= n ? 0 : !g_hm_bag_n[i] ? 1 : g_hm_bag_n[i] > BAG_STACK ? BAG_STACK : g_hm_bag_n[i];
}

/* Each tool has one physical location. Converting both variants in place
 * also reconciles older diaries with a duplicate made by Fill shed. */
static void set_tool_level(uint8_t *ram, int level)
{
  unsigned action=hm_rd16(ram,HM_PLAYER_ACTION);
  if (ram[HM_INPUT_STATE]!=1 || ram[HM_MAP_ID]>=HM_MAP_FIRST_PICTURE ||
      (action>2 && action!=9) || ram[HM_ITEM_ON_HAND] || !hm_diary_loaded(ram) ||
      (hm_rd16(ram,HM_WEATHER_FLAGS)&0x4000)) return;
  static const uint8_t plain[] = {1,2,3,4,0x10};
  uint8_t *shed=ram+HM_SHED_ITEMS;
  unsigned before=hm_rd24(ram,HM_SHED_ITEMS);
  bool compact=false;
  for (int i=0;i<5;i++) {
    uint8_t gold=0x11+i, replacement=level==2 ? gold : plain[i];
    uint8_t *equipped[]={ram+HM_TOOL_SELECTED,ram+HM_TOOL_BACKPACK};
    bool found=false;
    for (int j=0;j<2;j++) {
      if (*equipped[j]!=plain[i] && *equipped[j]!=gold) continue;
      *equipped[j]=found ? 0 : replacement;
      found=true;
    }
    for (int j=0;j<9;j++) {
      if (g_hm_bag[j]!=(0x80|plain[i]) && g_hm_bag[j]!=(0x80|gold)) continue;
      g_hm_bag[j]=found ? 0 : (0x80|replacement);
      if (found) { g_hm_bag_n[j]=0; compact=true; }
      found=true;
    }
    int row=i==4, mask=i==4 ? 0x80 : 1<<i;
    shed[row]&=~mask;
    shed[2]&=~(1<<i);
    if (!found) {
      if (level==2) shed[2]|=1<<i;
      else shed[row]|=mask;
    }
  }
  if (compact) bag_counts_fix();
  /* Only the low five bits are tool upgrades. Preserve the fence marker. */
  ram[HM_HELPER_TOOLS]=(ram[HM_HELPER_TOOLS]&~31) | (level==2 ? 31 : 0);
  if (before!=hm_rd24(ram,HM_SHED_ITEMS)) workshop_restock();
}
/* where one more `it` goes: the first place of its kind with room, else
 * the next empty one; -1 when there is none */
static int bag_place_for(uint8_t it)
{
  int n = bag_count();
  for (int i = 0; i < n; i++) if (g_hm_bag[i] == it && g_hm_bag_n[i] < BAG_STACK) return i;
  return n < 9 ? n : -1;
}
static void bag_add_at(int p, uint8_t it)
{
  if (!g_hm_bag[p]) { g_hm_bag[p] = it; g_hm_bag_n[p] = 0; }
  g_hm_bag_n[p]++;
}
static bool holding(void) { return hm_rd16(g_ram, HM_GAME_STATE) & 0x0002; }
static uint16_t player_action(void) { return hm_rd16(g_ram, HM_PLAYER_ACTION); }
static uint32_t shipped_money(void) { return hm_rd24(g_ram, HM_SHIPPING_MONEY); }
static bool at_box(void)
{
  int x, y; player_tile(&x, &y);
  return s_bag.spot && x == s_bag.sx && y == s_bag.sy && hm_rd16(g_ram, HM_PLAYER_DIRECTION) == s_bag.sdir &&
         g_ram[HM_DAY] == s_bag.sday && g_ram[HM_MAP_ID] <= 3 && g_ram[HM_HOUR] < 0x11;
}
/* the box takes it: it has a price ($81:9FDE, 2 bytes per item, +1) */
static bool sellable(uint8_t it)
{
  return !(it & 0x80) && hm_bus_rd8(g_ram, hm_rom_at(0x819FDE) + 2u * hm_base_item(it) + 1) != 0;
}
/* the last place in the bag whose item the box takes, or -1 */
static int last_sellable(void)
{
  int i = bag_count();
  while (--i >= 0 && !sellable(g_hm_bag[i])) {}
  return i;
}
/* the map object of the item held */
static uint8_t *held_object(uint8_t it)
{
  for (int i = 0; i < 10; i++) {
    uint8_t *o = &g_ram[HM_MAP_OBJECTS + 16 * i];
    if ((o[0] & 1) && o[3] == it && o[2] == 2) return o;
  }
  return NULL;
}
static bool bag_put(int target)
{
  uint8_t it = g_ram[HM_ITEM_ON_HAND];
  if (!bag_item(it)) { host_toast(T("That does not go in the bag.")); return false; }
  int p = bag_place_for(it);
  if (target >= 0) {
    p = target;
    if (p >= 9 || p > bag_count() || (g_hm_bag[p] && (g_hm_bag[p] != it || g_hm_bag_n[p] >= BAG_STACK))) return false;
  }
  if (p < 0) { host_toast(T("The bag is full.")); return false; }
  uint8_t *o = held_object(it);
  if (!o) return false;
  o[2] = 8;
  bag_add_at(p, it);
  return true;
}
/* one out of place i (an emptied place is closed up), into the hands */
static bool bag_take_at(int i)
{
  int n = bag_count();
  if (i < 0 || i >= n) return false;
  if (g_hm_bag[i] & 0x80) {
    uint8_t previous = g_ram[HM_TOOL_SELECTED];
    g_ram[HM_TOOL_SELECTED] = g_hm_bag[i] & 0x7f;
    g_hm_bag[i] = previous ? previous | 0x80 : 0;
    g_hm_bag_n[i] = previous ? 1 : 0;
    return true;
  }
  g_ram[HM_ITEM_ON_HAND] = g_hm_bag[i];
  if (g_hm_bag_n[i] > 1) g_hm_bag_n[i]--;
  else {
    for (int j = i; j < n - 1; j++) { g_hm_bag[j] = g_hm_bag[j + 1]; g_hm_bag_n[j] = g_hm_bag_n[j + 1]; }
    g_hm_bag[n - 1] = 0; g_hm_bag_n[n - 1] = 0;
  }
  g_hm_bag_take = 1;
  hm_wr16(g_ram, HM_PLAYER_ACTION, 4);
  return true;
}
static bool bag_on(void) { return g_cfg.crop_bag; }   /* part of the pause menu */
bool mods_bag_move(int from, int to)
{
  int n = bag_count();
  if (!bag_on() || from < 0 || from >= n || to < 0 || to >= 9) return false;
  if (to >= n) to = n - 1;
  uint8_t item = g_hm_bag[from], count = g_hm_bag_n[from];
  g_hm_bag[from] = g_hm_bag[to]; g_hm_bag_n[from] = g_hm_bag_n[to];
  g_hm_bag[to] = item; g_hm_bag_n[to] = count;
  return true;
}
bool mods_bag_store_hand(int to)
{
  return bag_on() && holding() && player_action() <= 2 && bag_put(to);
}
static int s_bag_pending = -1;          /* the pause menu chose one to take out */
/* the place chosen in the pause menu (its cursor on the bag's row; -1
 * none): the key takes out of it and ships it. None, or an empty place
 * chosen: the last place. */
static int s_bag_sel = -1;
void mods_bag_select(int i) { s_bag_sel = i < 0 || i >= 9 ? -1 : i; }
/* the place the key takes out of: the chosen one, else the last; -1 empty */
int mods_bag_selected(void)
{
  int n = bag_on() ? bag_count() : 0;
  if (!n) return -1;
  return s_bag_sel >= 0 && s_bag_sel < n ? s_bag_sel : n - 1;
}
int mods_bag_items(uint8_t out[9], uint8_t counts[9])
{
  bag_counts_fix();
  int n = bag_on() ? bag_count() : 0;
  for (int i = 0; i < 9; i++) {
    out[i] = i < n ? g_hm_bag[i] : 0;
    if (counts) counts[i] = i < n ? g_hm_bag_n[i] : 0;
  }
  return n;
}
bool mods_bag_choose(int i)
{
  if (!bag_on() || i < 0 || i>=9 || !g_hm_bag[i]) return false;
  s_bag_pending = i;
  return true;
}
static int s_bag_ship_pending = -1;     /* the pause menu chose a place to ship */
/* shipping place i, all it holds, starts; false if its item has no price */
static bool ship_start(int i)
{
  if (i < 0 || i >= bag_count() || !sellable(g_hm_bag[i])) return false;
  s_bag.place = i; s_bag.item = g_hm_bag[i]; s_bag.left = g_hm_bag_n[i];
  s_bag.ship = 1; s_bag.wait = 0;
  return true;
}
int mods_bag_ship(int i)
{
  if (!bag_on() || i < 0 || i >= bag_count()) return BAG_SHIP_EMPTY;
  if (!sellable(g_hm_bag[i])) return BAG_SHIP_NO_PRICE;
  if (!at_box()) return BAG_SHIP_NOT_HERE;
  s_bag_ship_pending = i;
  return BAG_SHIP_OK;
}
/* tests (the script's "suitor bag <item>"): one into the bag, as Q would */
bool mods_bag_add(uint8_t it)
{
  bag_counts_fix();
  int p = bag_item(it) ? bag_place_for(it) : -1;
  if (p < 0) return false;
  bag_add_at(p, it);
  return true;
}
/* A save state (native/hw.c) keeps the bag as it is at that moment, as it
 * keeps what lies on the map: loaded from before an egg went into the bag,
 * the egg is on the ground again and not in the bag. A state saved before
 * the bag was kept leaves the bag as it is. Either way what the bag was
 * doing stops (shipping one after the other, one chosen in the pause
 * menu), and the day's shipped money is the loaded one (no throw seen, no
 * new day). */
void mods_bag_saveload(SaveLoadInfo *i)
{
  i->func(i, g_hm_bag, sizeof g_hm_bag);
  i->func(i, &g_hm_bag_take, sizeof g_hm_bag_take);
}
/* how many of each: a part of its own, after the bag's (a state saved
 * before the counts has the items alone: one of each) */
void mods_bag_counts_saveload(SaveLoadInfo *i) { i->func(i, g_hm_bag_n, sizeof g_hm_bag_n); }
static void bag_state_loaded(bool kept, bool counts)
{
  if (!kept) g_hm_bag_take = 0;
  if (kept && !counts) memset(g_hm_bag_n, 0, sizeof g_hm_bag_n);
  bag_counts_fix();
  s_bag.ship = 0; s_bag.wait = 0; s_bag.held = -1;
  s_bag_pending = -1; s_bag_ship_pending = -1;
  s_bag.shipped = shipped_money();
}
uint16_t mods_bag_pad(uint16_t pad, bool key)
{
  g_hm_bag_on = 1; /* Keep hidden contents tied to their save slot. */
  g_hm_wife_on = g_cfg.wife_help;            /* the diary keeps her help (wife.c) */
  bool press = key && !s_bag.prev;
  s_bag.prev = key;
  if (!bag_on() || !hm_diary_loaded(g_ram) || g_ram[HM_MAP_ID] >= HM_MAP_FIRST_PICTURE ||
      g_ram[HM_INPUT_STATE] != 1) { s_bag.ship = 0; s_bag_pending = -1; s_bag_ship_pending = -1; return pad; }
  bag_counts_fix();
  uint16_t act = player_action();
  uint32_t money = shipped_money();
  bool shipped_now = money > s_bag.shipped;
  if (shipped_now) {                          /* a throw into the box: remember where */
    int x, y; player_tile(&x, &y);
    s_bag.spot = true; s_bag.sx = x; s_bag.sy = y; s_bag.sdir = hm_rd16(g_ram, HM_PLAYER_DIRECTION); s_bag.sday = g_ram[HM_DAY];
  }
  if (money < s_bag.shipped) s_bag.spot = false;               /* a new day */
  s_bag.shipped = money;
  if (s_bag.ship) {
    if (pad & (B_UP | B_DOWN | B_LEFT | B_RIGHT)) { s_bag.ship = 0; return pad; }
    if (++s_bag.wait > 180) { s_bag.ship = 0; return pad; }        /* never forever */
    switch (s_bag.ship) {
    case 1:                                    /* hands free: the place's next one out */
      if (holding() || (act != 0 && act != 9)) return pad;
      if (s_bag.left <= 0 || s_bag.place >= bag_count() || g_hm_bag[s_bag.place] != s_bag.item || !at_box()) {
        s_bag.ship = 0; return pad;               /* the place is shipped (or gone) */
      }
      bag_take_at(s_bag.place); s_bag.left--;
      s_bag.ship = 2; s_bag.wait = 0;
      return pad;
    case 2:                                    /* holding it: throw it into the box */
      if (!holding() || (act != 0 && act != 9)) return pad;
      if (!at_box()) { s_bag.ship = 0; return pad; }               /* it stays in the hands */
      s_bag.ship = 3; s_bag.wait = 0;
      return pad | B_A;
    case 3:                                    /* thrown: wait until it is shipped */
      if (s_bag.wait < 3) return pad | B_A;
      if (shipped_now) { s_bag.ship = 1; s_bag.wait = 0; }
      else if (s_bag.wait > 120) s_bag.ship = 0;                 /* nothing shipped: stop */
      return pad;
    }
    return pad;
  }
  if (s_bag_ship_pending >= 0) {            /* chosen in the pause menu: that place into the box */
    int i = s_bag_ship_pending;
    if (holding() || (act != 0 && act != 9)) return pad;    /* wait until the hands are free */
    s_bag_ship_pending = -1;
    ship_start(i);
    return pad;
  }
  if (s_bag_pending >= 0) {                 /* chosen in the pause menu: one of that place out */
    int i = s_bag_pending;
    if (holding() || (act != 0 && act != 9)) return pad;    /* wait until the hands are free */
    s_bag_pending = -1;
    bag_take_at(i);
    return pad;
  }
  /* holding something: in at once. Hands free: a tap takes one out of the
   * chosen place (on letting go); held a second at the shipping spot, the
   * chosen place goes into the box, all it holds (none chosen: the last
   * place with a price) */
  if (press && holding()) { s_bag.held = -1; if (act <= 2) bag_put(-1); return pad; }
  if (press) s_bag.held = 0;
  if (s_bag.held < 0) return pad;
  if (key) {
    if (++s_bag.held == 60 && !holding() && (act == 0 || act == 9) && bag_count() && at_box()) {
      s_bag.held = -1;
      int n = bag_count(), i = s_bag_sel >= 0 && s_bag_sel < n ? s_bag_sel : -1;
      if (i >= 0) { if (!ship_start(i)) host_toast(T("That does not sell.")); }
      else if (!ship_start(last_sellable())) host_toast(T("Nothing in the bag sells."));
    }
    return pad;
  }
  /* let go after a tap */
  s_bag.held = -1;
  if (!holding() && (act == 0 || act == 9) && bag_count()) bag_take_at(mods_bag_selected());
  return pad;
}

/* ── Hand feeding ────────────────────────────────────────────────────────
 * In the barn (map $27), holding fodder from the silo (item $1A), A facing
 * a grown cow: she eats it from the player's hands. Her trough stays as it
 * is (empty: nothing shows in it); she is kept as fed today (s_feed.hand:
 * her trough's bit, FEED_BOX_BITS, trough n bit n) and the night's meal
 * counts her as fed from it: just before CowFeedingAndStatus (NightReset,
 * g_hm_night_cows) the bits go into the troughs' ($0932), which the night
 * empties after. Her trough is the one of her stall, as the night's meal
 * reads it: her own (0-11), or 12 while she is pregnant (the pregnant cows
 * share it, as their trough). The fodder in the hands goes as when it goes
 * into the bag (state 8).
 * A full trough, a cow already fed by hand today, or a calf (only grown
 * cows eat fodder): a word, and the fodder stays in the hands. The A press
 * is the game's no more until it is let go (it would drop the fodder at
 * the cow's feet). The wife's help (wife.c) leaves the cows fed by hand.
 * The cow in front: the event objects $18 + n are the cows (src/animals.c);
 * one is in front when her place ($1A / $1C of her slot) is 4 to 40
 * pixels ahead of the player and at most 14 to a side (CollideEventObjects
 * looks 12 pixels around a point ahead; cows are big, and one in her stall
 * stands between its middle and the trough). */
static struct { bool prev, swallow; uint16_t hand; } s_feed;   /* hand: the troughs' bits of the cows fed by hand today */
uint32_t mods_hand_fed(void)
{
  return s_feed.hand | (hm_livestock_expanded(g_ram) ? (uint32_t)hm_rd16(g_ram, HM_EXTRA_HAND_FEED) << 16 : 0);
}
/* the night's meal (src/day.c): the cows fed by hand ate, as from their troughs */
static void night_farm(uint8_t *ram, bool done)
{
  if (!done) {
    helper_return_feed();
    hm_wr16(ram, HM_COW_TROUGHS, hm_rd16(ram, HM_COW_TROUGHS) | s_feed.hand);
    if (hm_livestock_expanded(ram))
      hm_wr16(ram, HM_EXTRA_FEED, hm_rd16(ram, HM_EXTRA_FEED) | hm_rd16(ram, HM_EXTRA_HAND_FEED));
  } else {
    s_feed.hand = 0;
    hm_wr16(ram, HM_EXTRA_HAND_FEED, 0);
    /* NightReset has advanced the date, but has not yet saved the diary
     * or loaded the yard. Use the normal queue so construction goes first. */
    if (g_cfg.farm_helper && g_cfg.helper_move_in) {
      g_cfg.helper_move_in=false;
      g_hm_cottage_on=true;
      if (ram[HM_HELPER_STATUS]!=HM_HELPER_HIRED)
        ram[HM_HELPER_STATUS]=HM_HELPER_PENDING;
      mods_request_livestock_plot();
    }
  }
}
void mods_feed_saveload(SaveLoadInfo *i) { i->func(i, &s_feed.hand, sizeof s_feed.hand); }
/* the cow in front of the player in the barn, or -1 */
static int cow_in_front(void)
{
  static const int d[4][2] = { { 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 } };   /* down, up, right, left */
  unsigned f = hm_rd16(g_ram, HM_PLAYER_DIRECTION) & 3;
  int px = hm_rd16(g_ram, HM_PLAYER_X), py = hm_rd16(g_ram, HM_PLAYER_Y);
  int best = -1, best_e = 1 << 30;
  for (int i = 0; i < (int)hm_livestock_limit(g_ram); i++) {
    const uint8_t *c = &g_ram[hm_cow_record((unsigned)i)];
    if (!(c[0] & 0x01) || c[2] != 0x27) continue;
    const uint8_t *o = &g_ram[hm_event_address(hm_livestock_event(true, (unsigned)i))];
    if (!o[SLOT_IN_USE]) continue;
    int dx = (o[SLOT_X] | o[SLOT_X + 1] << 8) - px, dy = (o[SLOT_Y] | o[SLOT_Y + 1] << 8) - py;
    int ahead = dx * d[f][0] + dy * d[f][1], side = iabs(d[f][0] ? dy : dx);
    if (ahead < 4 || ahead > 40 || side > 14) continue;
    if (ahead + side < best_e) { best_e = ahead + side; best = i; }
  }
  return best;
}
/* The caller polls until the native dialogue closes. */
enum LivestockReply { OFFER_NEW, OFFER_OPEN, OFFER_ANSWERED, OFFER_FENCE, OFFER_OTHER };
static enum LivestockReply s_livestock_reply;

static void schedule_livestock_work(void)
{
  mods_request_livestock_plot();
  g_ram[HM_LIVESTOCK_STATUS] = HM_LIVESTOCK_BUILDING;
  g_ram[HM_LIVESTOCK_NIGHTS] = 0;
}

static void livestock_answer(int choice)
{
  s_livestock_reply = OFFER_ANSWERED;
  if (choice != 0 || g_ram[HM_LIVESTOCK_STATUS]) return;
  uint16_t wood = hm_rd16(g_ram, HM_STORED_WOOD);
  uint32_t money = hm_rd24(g_ram, HM_MONEY);
  if (wood < HM_LIVESTOCK_WOOD || money < HM_LIVESTOCK_COST) {
    textbox_reply("I need 5,000 G and 400 lumber. Come see me at my cabin when you're ready.");
    return;
  }
  hm_wr24(g_ram, HM_MONEY, money - HM_LIVESTOCK_COST);
  hm_wr16(g_ram, HM_STORED_WOOD, (uint16_t)(wood - HM_LIVESTOCK_WOOD));
  schedule_livestock_work();
  textbox_reply("We'll start work tomorrow. It'll take three days.");
}
static void livestock_work_text(bool finished)
{
  textbox_reply(finished ? "Your deluxe barn and coop are ready! Each has room for 20 animals."
                         : "We're working on the deluxe barn and coop. They'll be ready soon!");
}

static void fence_work_text(bool finished)
{
  textbox_reply(finished ? "The lumber stack is ready! Break rocks with your hammer to store stone. Each reinforced fence takes one stone and two lumber."
                         : "I'm fitting stone supports into the lumber stack. I'll be done tomorrow.");
}

static void lumber_stock_notice(void)
{
  char notice[2 * TEXTBOX_BYTES];
  snprintf(notice, sizeof notice, "%s  %u\n%s  %u",
           textbox_words(T("Stored lumber")), (unsigned)hm_rd16(g_ram, HM_STORED_WOOD),
           textbox_words(T("Stored stones")), (unsigned)hm_rd16(g_ram, HM_STORED_STONE));
  textbox_reply(notice);
}

static void fence_answer(int choice)
{
  s_livestock_reply = OFFER_ANSWERED;
  if (choice != 0 || g_ram[HM_FENCE_UPGRADE]) return;
  uint32_t money = hm_rd24(g_ram, HM_MONEY);
  if (money < HM_FENCE_COST) {
    textbox_reply("I need 500 G to upgrade the lumber stack.");
    return;
  }
  hm_wr24(g_ram, HM_MONEY, money - HM_FENCE_COST);
  g_ram[HM_FENCE_UPGRADE] = HM_FENCE_ORDERED;
  textbox_reply("I'll start tomorrow and finish in one day.");
  if (g_cfg.infinite_stones) {
    textbox_reply("Wait for the carpenter to finish the lumber stack.");
    s_stone_notice=true;
  }
}

static void carpenter_project(int choice)
{
  s_livestock_reply = choice == 0 ? OFFER_FENCE : choice == 1 ? OFFER_OTHER : OFFER_ANSWERED;
}

static HmLivestockOffer livestock_offer(void)
{
  if (s_livestock_reply == OFFER_OPEN) return HM_LIVESTOCK_WAIT;
  if (s_livestock_reply == OFFER_ANSWERED) {
    s_livestock_reply = OFFER_NEW;
    return HM_LIVESTOCK_HANDLED;
  }
  bool other = s_livestock_reply == OFFER_OTHER;
  if (other) s_livestock_reply = OFFER_NEW;
  if (g_ram[HM_FENCE_UPGRADE] == HM_FENCE_ORDERED || g_ram[HM_FENCE_UPGRADE] == HM_FENCE_WORKING) {
    if (g_ram[HM_FENCE_UPGRADE] == HM_FENCE_WORKING) fence_work_text(false);
    else textbox_reply("Please wait until tomorrow. That's when we'll start work.");
    return HM_LIVESTOCK_HANDLED;
  }
  if (!other && g_cfg.reinforced_fences && !g_ram[HM_FENCE_UPGRADE] &&
      (hm_rd16(g_ram, HM_FLAGS_64) & 0x00C0) && !(hm_rd16(g_ram, HM_FLAGS_66) & 0x01C0) &&
      g_ram[HM_LIVESTOCK_STATUS] != HM_LIVESTOCK_BUILDING) {
    bool opened = s_livestock_reply == OFFER_FENCE ?
        textbox_offer("I can upgrade your lumber stack to hold stones and make stronger fences.",
                      "Upgrade it for 500 G?", fence_answer) :
        textbox_choice(T("Which project?"), T("Reinforce fences"), T("Other work"), carpenter_project);
    if (opened) s_livestock_reply = OFFER_OPEN;
    return HM_LIVESTOCK_WAIT;
  }
  if (!g_cfg.livestock_expansion || hm_livestock_expanded(g_ram) ||
      !(hm_rd16(g_ram, HM_FLAGS_64) & 0x0080) || (hm_rd16(g_ram, HM_FLAGS_66) & 0x0100))
    return HM_LIVESTOCK_ORIGINAL;
  if (g_ram[HM_LIVESTOCK_STATUS] == HM_LIVESTOCK_BUILDING) {
    if (hm_livestock_working(g_ram)) livestock_work_text(false);
    else textbox_reply("Please wait until tomorrow. That's when we'll start work.");
    return HM_LIVESTOCK_HANDLED;
  }
  if (!textbox_offer("Special offer! A deluxe barn and coop for 5,000 G and 400 lumber.",
                     "Shall I start the work?", livestock_answer)) return HM_LIVESTOCK_WAIT;
  s_livestock_reply = OFFER_OPEN;
  return HM_LIVESTOCK_WAIT;
}

static bool house_finished_text(void)
{
  if (!g_cfg.livestock_expansion) return false;
  textbox_reply("Your house is finished! Take a look at your new deluxe log home.");
  return true;
}

static const uint32_t paint_colors[HM_PAINT_COLORS] = {
  UI_RGB(0xF65F55), UI_RGB(0x4E9EF8), UI_RGB(0x6AC95E),
  UI_RGB(0xFFE16A), UI_RGB(0xF68EBE), UI_RGB(0xC586F4),
  UI_RGB(0xFFD2E3), UI_RGB(0xD7BBFC), UI_RGB(0xAADCF4),
  UI_RGB(0xB9E8B8), UI_RGB(0xFFF0C9), UI_RGB(0xFFC49E),
  UI_RGB(0x577DCA), UI_RGB(0x9960C1), UI_RGB(0x62CCC0),
  UI_RGB(0xF0A25F), UI_RGB(0xBD5572), UI_RGB(0xC2C6CB),
  UI_RGB(0xA94132), UI_RGB(0xD88366), UI_RGB(0x956042),
  UI_RGB(0xDCAD70), UI_RGB(0xF4BA25), UI_RGB(0x929A42),
  UI_RGB(0x277052), UI_RGB(0x18B68A), UI_RGB(0xB8DA4B),
  UI_RGB(0x14768A), UI_RGB(0x384586), UI_RGB(0x8A9DF6),
  UI_RGB(0xDC349F), UI_RGB(0x793467), UI_RGB(0xFF8776),
  UI_RGB(0xF9FAF9), UI_RGB(0x798DA1), UI_RGB(0x42414C),
};
static const char *const paint_names[HM_PAINT_COLORS] = {
  "Red", "Blue", "Green", "Yellow", "Pink", "Purple",
  "Light pink", "Lilac", "Sky blue", "Mint", "Cream", "Peach",
  "Deep blue", "Plum", "Turquoise", "Orange", "Burgundy", "Gray",
  "Brick", "Clay", "Cocoa", "Sand", "Gold", "Olive",
  "Forest", "Jade", "Lime", "Teal", "Indigo", "Periwinkle",
  "Fuchsia", "Mulberry", "Coral", "Snow", "Slate", "Charcoal",
};
static bool s_take_paint;
static uint8_t s_paint_choices[HM_PAINT_COLORS];

static bool paint_palette(const char *title, uint64_t available, const char *confirmation, void (*answer)(int))
{
  _Static_assert(HM_PAINT_COLORS <= TEXTBOX_MAX_COLORS, "Paint colors must fit the picker");
  const char *names[HM_PAINT_COLORS];
  uint32_t colors[HM_PAINT_COLORS];
  uint8_t choices[HM_PAINT_COLORS];
  int count = 0;
  for (unsigned color = 1; color <= HM_PAINT_COLORS; color++) {
    if (!(available & hm_paint_color_bit(color))) continue;
    names[count] = paint_names[color - 1];
    colors[count] = paint_colors[color - 1];
    choices[count++] = (uint8_t)color;
  }
  if (!textbox_colors(title, names, colors, count, confirmation, answer)) return false;
  memcpy(s_paint_choices, choices, (size_t)count);
  return true;
}

static void medicine_answer(int doses)
{
  g_ram[HM_MEDICINE_BUY]=doses>0 ? doses : 0;
  g_ram[HM_ANSWER]=doses<=0;
  g_ram[HM_INPUT_STATE]=1;
}

static bool buy_medicine(unsigned price,unsigned owned)
{
  return textbox_medicine(price*10,owned,medicine_answer);
}

static void replace_paint(int choice)
{
  if (choice>=0) g_ram[HM_PAINT_SWAP]=s_paint_choices[choice];
  else g_ram[HM_PAINT_PENDING]=0;
  g_ram[HM_ANSWER]=choice<0;
  g_ram[HM_INPUT_STATE]=1;
}

static void paint_answer(int choice)
{
  g_ram[HM_PAINT_SWAP]=0;
  if (choice >= 0) {
    g_ram[HM_PAINT_PENDING] = s_paint_choices[choice];
    if (g_hm_big_shed && hm_paint_shelf_full(g_ram)) {
      if (paint_palette(T("Shelf full. Replace which can?"),hm_paint_owned(g_ram),
                        "Discard this can and buy the new one?",replace_paint)) return;
      choice=-1;
      g_ram[HM_PAINT_PENDING]=0;
    }
  }
  g_ram[HM_ANSWER] = choice < 0;
  g_ram[HM_INPUT_STATE] = 1;
}

static bool choose_paint(unsigned price)
{
  uint64_t available = ((UINT64_C(1) << HM_PAINT_COLORS) - 1) & ~hm_paint_owned(g_ram);
  char title[64];
  if (available) snprintf(title, sizeof title, T("Choose paint (%u G)"), price * 10);
  else snprintf(title, sizeof title, "%s", T("You own every paint color."));
  return paint_palette(title, available, "Buy this paint color?", paint_answer);
}

static void chicken_choice_answer(int choice)
{
  g_ram[HM_ANSWER] = choice < 0 ? 0xFF : (uint8_t)choice;
  g_ram[HM_INPUT_STATE] = 1;
}

static bool choose_chicken(void)
{
  return textbox_choice(T("Which breed?"), T("White Leghorn"), T("ISA Brown"), chicken_choice_answer);
}

static void chicken_price_answer(int choice)
{
  g_ram[HM_ANSWER] = choice != 0;
  g_ram[HM_INPUT_STATE] = 1;
}

static bool confirm_chicken(bool brown)
{
  char question[80];
  snprintf(question, sizeof question, T("Buy for %u G?"), hm_chicken_price(brown) * 10);
  return textbox_choice(question, T("yes"), T("no"), chicken_price_answer);
}

static bool sell_brown_egg(unsigned price)
{
  char question[80];
  snprintf(question, sizeof question, T("Sell for %u G?"), price * 10);
  return textbox_choice(question, T("yes"), T("no"), chicken_price_answer);
}

static void shed_paint_answer(int choice)
{
  if (choice < 0) return;
  g_ram[HM_PAINT_CAN] = s_paint_choices[choice];
  /* Only a physical pickup needs to replay A. A color swap keeps the tool in place. */
  s_take_paint = (g_ram[HM_SHED_ITEMS + 1] & HM_PAINT_SHELF_BIT) != 0;
}

bool mods_choose_owned_paint(void (*answer)(int))
{
  uint64_t owned = hm_paint_owned(g_ram);
  return g_cfg.native_paint && owned && paint_palette(T("Choose paint color"), owned, NULL, answer);
}

unsigned mods_paint_choice(int choice)
{
  return choice >= 0 && choice < HM_PAINT_COLORS ? s_paint_choices[choice] : 0;
}

uint32_t mods_paint_color(unsigned color)
{
  return color && color<=HM_PAINT_COLORS ? paint_colors[color-1] : 0;
}

const char *mods_paint_color_name(unsigned color)
{
  return color && color <= HM_PAINT_COLORS ? T(paint_names[color - 1]) : NULL;
}

bool mods_at_paint_shelf(void)
{
  if (g_cfg.expanded_shed || !g_cfg.native_paint || g_ram[HM_MAP_ID] != 0x26 || !hm_diary_loaded(g_ram) ||
      g_ram[HM_INPUT_STATE] != 1 || holding() || (player_action() > 2 && player_action() != 9) ||
      hm_rd16(g_ram, HM_PLAYER_DIRECTION) != 1) return false;
  int x = hm_rd16(g_ram, HM_PLAYER_X), y = hm_rd16(g_ram, HM_PLAYER_Y) - 7;
  if (x < HM_PAINT_SHELF_X || x >= HM_PAINT_SHELF_X + 16 ||
      y < HM_PAINT_SHELF_Y || y >= HM_PAINT_SHELF_Y + 16) return false;
  return hm_paint_owned(g_ram)!=0;
}

enum { PAINT_CAN_FILL = (1u << 5) | (1u << 8) | (1u << 15) };

static uint16_t paint_tint(unsigned color)
{
  if (!color || color > HM_PAINT_COLORS) return 0;
  uint32_t rgb = paint_colors[color - 1];
  return (uint16_t)((rgb >> 19 & 31) | (rgb >> 11 & 31) << 5 | (rgb >> 3 & 31) << 10);
}

static void paint_region(HmPaintRect rect, unsigned color, int surface)
{
  uint16_t tint = paint_tint(color);
  if (!tint) return;
  g_ppu->farmPaint[g_ppu->farmPaintCount++] = (struct PpuFarmPaint){
    rect.x0, rect.y0, rect.x1, rect.y1, tint, surface
  };
}

static void paint_can_sprites(const uint8_t *ram, uint8_t visible_map)
{
  g_ppu->paintCanObjTint = 0;
  uint16_t tint = paint_tint(ram[HM_PAINT_CAN]);
  if (!tint || visible_map >= HM_MAP_FIRST_PICTURE) return;

  /* The item sprite and the pieces that contain paint in animation $44. */
  static const uint16_t pieces[] = {0x488, 0x1E1, 0x1E3, 0x1E4, 0x1E5, 0x1E9, 0x200};
  memset(g_ppu->paintCanObjMasks, 0, sizeof g_ppu->paintCanObjMasks);
  for (unsigned i = 0; i < SDL_arraysize(pieces); i++) {
    unsigned slot = ram[HM_OBJ_PIECE_CACHE + pieces[i]];
    if (slot >= 64) continue;
    uint8_t tile = hm_bus_rd8(g_ram, hm_rom_at(0x868000) + 2 * slot);
    g_ppu->paintCanObjMasks[tile] = i == 0 ? PAINT_CAN_FILL : (1u << 5) | (1u << 15);
    g_ppu->paintCanObjTint = tint;
  }
}

static void paint_frame(const uint8_t *ram, uint8_t visible_map)
{
  _Static_assert(HM_PAINT_PARTS + HM_PAINT_SECTION_COUNT + 1 <= SDL_arraysize(g_ppu->farmPaint),
                 "The renderer must fit all farm paint regions");
  g_ppu->farmPaintCount = 0;
  /* The next map is selected while the farm and its open door are still visible. */
  g_ppu->expandedShedRoom = g_cfg.expanded_shed && visible_map==0x26;
  g_ppu->shedTiles = g_cfg.expanded_shed && visible_map < 4 &&
                     ram[HM_MAP_TILES + HM_SHED_DOOR] == 0xC6 ? ram + 0x2000 : NULL;
  if (visible_map < 4 && ram[HM_MAP_TILES + HM_COTTAGE_START] == 0xA0 &&
      ram[HM_MAP_TILES + HM_COTTAGE_START + 64] == 0xA1) {
    int x = HM_COTTAGE_COL * 16, y = HM_COTTAGE_ROW * 16;
    g_ppu->farmPaint[g_ppu->farmPaintCount++] = (struct PpuFarmPaint){
      x, y, x + HM_COTTAGE_W * 16, y + (HM_COTTAGE_H-2)*16, 0, kCottageRoof
    };
  }
  if (!g_cfg.native_paint) {
    g_ppu->paintCanObjTint = 0;
    return;
  }
  paint_can_sprites(ram, visible_map);
  if (visible_map == 0x26) {
    if (!g_cfg.expanded_shed && hm_paint_owned(ram))
      paint_region((HmPaintRect){HM_PAINT_SHELF_X, HM_PAINT_SHELF_Y + 6,
                                  HM_PAINT_SHELF_X + 16, HM_PAINT_SHELF_Y + 14}, ram[HM_PAINT_CAN], kPaintCan);
    return;
  }
  if (visible_map >= 4) return;
  g_ppu->expandedBarnPaint = hm_livestock_expanded(ram);
  static const unsigned part_order[] = {1, 0, 2, 3};
  static const unsigned edge[] = {96, 128, 144, 176, 208};
  for (unsigned i = 0; i < HM_PAINT_PARTS; i++) {
    HmPaintRect board = {edge[i], 304, edge[i + 1], 336};
    paint_region(board, ram[HM_PAINT_WALLS + part_order[i]], kPaintHouse);
  }
  for (unsigned i = 0; i < HM_PAINT_SECTION_COUNT; i++) {
    HmPaintRect front = hm_paint_building_rect(ram, i);
    int surface = kPaintFacade;
    if (i >= HM_PAINT_COOP_MIDDLE) surface = kPaintCoop;
    else if (i < HM_PAINT_COOP_LEFT || i >= HM_PAINT_BARN_WING_FIRST) surface = kPaintBarn;
    else if (i <= HM_PAINT_COOP_RIGHT) surface = kPaintCoop;
    else if (i == HM_PAINT_HORSE) surface = kPaintHorse;
    else if (i == HM_PAINT_SILO) {
      surface = kPaintSilo;
      front.y1++; /* Last masonry row, just above the cast shadow. */
    }
    if (g_ppu->shedTiles && i==HM_PAINT_SHED_LEFT) front.x0 -= HM_SHED_WALL_EXTRA;
    if (g_ppu->shedTiles && i==HM_PAINT_SHED_RIGHT) front.x1 += HM_SHED_WALL_EXTRA;
    paint_region(front, hm_farm_paint_color(ram, i), surface);
  }
}

static unsigned cow_look(unsigned index)
{
  static const uint8_t looks[] = {0, kDarkCow, kCopperCow};
  return g_cfg.animal_variety ? looks[index % SDL_arraysize(looks)] : 0;
}

static bool brown_hen(const uint8_t *ram, unsigned index)
{
  return ram[hm_chicken_record(index) + CHICKEN_BREED] == HM_ISA_BROWN;
}

static bool carried_brown_hen(const uint8_t *ram)
{
  unsigned event = ram[HM_CARRIED_SLOT];
  if (event < CHICKEN_SLOT0) return false;
  unsigned hen = hm_livestock_index(false, event);
  return hen < hm_chicken_slots(ram) && brown_hen(ram, hen);
}

static int bg1_vram_tile(int x, int y);

static void brown_egg_nests(const uint8_t *ram, uint8_t visible_map)
{
  if (visible_map != HM_COOP_MAP) return;
  for (unsigned i = 0; i < hm_chicken_slots(ram); i++) {
    if (!brown_hen(ram, i)) continue;
    uint16_t x, y;
    hm_animal_home(ram, false, i, &x, &y);
    x &= ~15; y &= ~15;
    /* The collected bit clears before the nest disappears from VRAM.
     * Follow the actual shell through the last displayed frame, for
     * both the helper and the player, regardless of pickup direction. */
    if (!hm_hen_egg(ram,i) && g_ppu->vram[bg1_vram_tile(x/8,y/8)]!=0x0CE7) continue;
    g_ppu->farmPaint[g_ppu->farmPaintCount++] = (struct PpuFarmPaint){x, y, x + 16, y + 16, 0, kBrownEggNest};
  }
}

/* Called after the DMA that copies these exact sprite pieces to the PPU.
 * A frame may render while WRAM already holds the next animation pose. */
void mods_livestock_oam(const uint8_t *ram)
{
  uint8_t looks[GOBJ_EXPANDED_MAX] = {0};
  unsigned object_limit = hm_livestock_expanded(ram) ? GOBJ_EXPANDED_MAX : GOBJ_MAX;
  g_ppu->livestockLooks = false;
  memset(g_ppu->livestockOam, 0, sizeof g_ppu->livestockOam);
  if (ram[HM_MAP_ID] >= HM_MAP_FIRST_PICTURE) return;
  for (unsigned group = 0; group < 2; group++) {
    bool cow = group == 0;
    unsigned count = cow ? hm_livestock_limit(ram) : hm_chicken_slots(ram);
    for (unsigned i = 0; i < count; i++) {
      const uint8_t *animal = ram + (cow ? hm_cow_record(i) : hm_chicken_record(i));
      unsigned event = hm_event_address(hm_livestock_event(cow, i));
      unsigned object = hm_rd16(ram, event + SLOT_OBJECT);
      if ((ram[event + SLOT_IN_USE] & 1) && (ram[event + SLOT_FLAGS] & 1) && object < object_limit) {
        if (cow && (animal[ANIMAL_STATUS] & 1)) looks[object] = (uint8_t)cow_look(i);
        if (!cow && brown_hen(ram, i)) {
          if (animal[ANIMAL_STATUS] & 0x08) looks[object] = kBrownHen;
          else if (animal[ANIMAL_STATUS] & 0x02) looks[object] = kBrownEgg;
        }
      }
      if (!cow && ram[HM_MAP_ID] == HM_COOP_MAP && !hm_livestock_expanded(ram) &&
          (animal[ANIMAL_STATUS] & 3) == 3 && brown_hen(ram, i)) {
        /* The original incubator uses its own event until the room reloads. */
        unsigned incubator = hm_event_address(0x14);
        unsigned egg_object = hm_rd16(ram, incubator + SLOT_OBJECT);
        if ((ram[incubator + SLOT_IN_USE] & 1) && (ram[incubator + SLOT_FLAGS] & 1) && egg_object < object_limit)
          looks[egg_object] = kBrownEgg;
      }
    }
  }
  for (unsigned i = 0; i < 10; i++) {
    const uint8_t *item = ram + HM_MAP_OBJECTS + 16 * i;
    unsigned object = hm_rd16(item, MOBJ_GOBJ);
    if (!(item[MOBJ_FLAGS] & 1) || object >= object_limit) continue;
    if (item[MOBJ_ITEM] == HM_BROWN_EGG_ITEM) looks[object] = kBrownEgg;
    if (item[MOBJ_ITEM] == 0x25 && carried_brown_hen(ram)) looks[object] = kBrownHen;
    if (hm_is_reinforced_fence_item(item[MOBJ_ITEM])) looks[object] = kReinforcedFence;
  }
  for (unsigned i = 0; i < SDL_arraysize(g_hm_oam_pieces); i++) {
    HmOamPiece piece = g_hm_oam_pieces[i];
    if (piece.object == 0xFF) break;
    if (piece.object >= object_limit) continue;
    unsigned look=piece.brown_egg ? kBrownEgg : looks[piece.object];
    if (!look) continue;
    uint32_t oam = g_ppu->oam[2 * i] | (uint32_t)g_ppu->oam[2 * i + 1] << 16;
    if (piece.oam != oam) continue;
    g_ppu->livestockOam[i] = (struct PpuLivestockLook){look, piece.graphic, piece.sprite};
    g_ppu->livestockLooks = true;
  }
}

int mods_hand_feed_target(void)
{
  if (!g_cfg.hand_feed || !hm_diary_loaded(g_ram) || g_ram[HM_MAP_ID]!=HM_BARN_MAP ||
      g_ram[HM_INPUT_STATE]!=1 || !holding() || g_ram[HM_ITEM_ON_HAND]!=0x1A || player_action()>2) return -1;
  return cow_in_front();
}
static bool hand_feed(int i)
{
  const uint8_t *c = &g_ram[hm_cow_record((unsigned)i)];
  if (!(c[0] & 0x08)) { host_toast(T("Only grown cows eat fodder.")); return true; }
  unsigned n = hm_cow_trough(g_ram, (unsigned)i, c[0]);
  uint32_t bit = 1u << n;
  if (hm_feed_bits(g_ram, true) & bit) { host_toast(T("Her trough is already full.")); return true; }
  if (mods_hand_fed() & bit) { host_toast(T("She has already eaten today.")); return true; }
  uint8_t *o = held_object(0x1A);
  if (!o) return false;
  o[2] = 8;                                   /* out of the hands, as into the bag */
  s_feed.hand |= (uint16_t)bit;
  if (n >= 16) hm_wr16(g_ram, HM_EXTRA_HAND_FEED, (uint16_t)(mods_hand_fed() >> 16 | bit >> 16));
  char t[96]; snprintf(t, sizeof t, T("Cow %d eats it from your hand."), i + 1);
  host_toast(t);
  return true;
}
uint16_t mods_feed_pad(uint16_t pad)
{
  /* A profile may have been changed at the title screen, before there was
     a diary to check. Keep the hired worker and his house together. */
  if (!config_helper_ready() && hm_diary_loaded(g_ram) && g_ram[HM_HELPER_STATUS]==HM_HELPER_HIRED) {
    g_cfg.farm_helper=true;
    g_cfg.helper_move_in=false;
    mods_request_livestock_plot();
    host_toast(T("Remove Milo in Cheats first, or start a new diary."));
  }
  g_hm_cottage_on=config_helper_ready();
  g_hm_big_shed=g_cfg.expanded_shed;
  g_hm_buy_medicine = buy_medicine;
  g_hm_choose_paint = g_cfg.native_paint ? choose_paint : NULL;
  g_hm_choose_chicken = g_cfg.animal_variety ? choose_chicken : NULL;
  g_hm_confirm_chicken = confirm_chicken;
  g_hm_sell_brown_egg = sell_brown_egg;
  g_hm_livestock_offer = livestock_offer;
  g_hm_livestock_work_text = livestock_work_text;
  g_hm_fence_work_text = fence_work_text;
  g_hm_lumber_stock_notice = lumber_stock_notice;
  g_hm_house_finished_text = house_finished_text;
  g_hm_night_cows = night_farm;               /* always: what was fed by hand counts, the option on or off */
  bool a = pad & B_A, press = a && !s_feed.prev;
  s_feed.prev = a;
  if (s_take_paint) {
    s_take_paint = false;
    s_feed.prev = true;
    return (uint16_t)(pad | B_A);
  }
  if (s_feed.swallow) {
    if (a) return (uint16_t)(pad & ~B_A);
    s_feed.swallow = false;
  }
  if (press && mods_at_paint_shelf() && mods_choose_owned_paint(shed_paint_answer)) {
    s_feed.swallow = true;
    return (uint16_t)(pad & ~B_A);
  }
  if (!press) return pad;
  int cow=mods_hand_feed_target();
  if (cow<0 || !hand_feed(cow)) return pad;
  s_feed.swallow = true;
  return (uint16_t)(pad & ~B_A);
}
/* The item's own sprite, the one the game draws over the player's head
 * (GetItemSprite, case 1; the tools on the shed's shelves: case 3, or 0):
 * DATA8_8196AF gives the item's list, the case the sprite; the sprite's entry ($86/$87:8080 + 2 x the number) its first
 * frame's piece list: a count, then 5 bytes a piece (the piece number,
 * X and Y offsets, attributes: palette bits 0-2, flips bits 4-5). A
 * piece's graphics are where the loader (LoadQueuedSpritePieces) takes them from:
 * bank $88 + (piece >> 8), $8000 + $2000 x (bits 6-7) + 32 x the byte at
 * $86:8000 + 2 x (bits 0-5); a 16x16 is the 8x8 tiles at +0, +$20, +$200,
 * +$220. The colours: the OBJ palettes of the game's CGRAM copy. */
static uint32_t snes_rgb(uint16_t c)
{
  uint32_t r = (c & 31) << 3, g = ((c >> 5) & 31) << 3, b = ((c >> 10) & 31) << 3;
  return UI_RGB(r << 16 | g << 8 | b);
}
/* any sprite of the game, drawn as its first frame into w x h (centred,
 * 0 = see-through); false if it has nothing to draw */
static bool draw_frame(uint16_t sprite, bool flip, uint32_t *out, int w, int h,
                        const uint8_t *day_palette, uint16_t can_tint, unsigned livestock_look,
                        uint32_t frame, bool indexed)
{
  enum { CW = HELPER_FRAME };                       /* a canvas big enough for any frame */
  static uint32_t canvas[CW * CW];
  /* Animated poses keep the original anchor. Draw straight into their
     destination rather than clearing and copying a second large canvas. */
  uint32_t *c=frame && w==CW && h==CW ? out : canvas;
  memset(out, 0, (size_t)w * h * sizeof *out);
  if (c!=out) memset(canvas,0,sizeof canvas);
  uint32_t table = hm_rom_at(sprite >= 0x262 ? 0x878080u : 0x868080u), bank = table & 0xFF0000u;   /* src/objects.c's */
  uint16_t number = sprite >= 0x262 ? (uint16_t)(sprite - 0x262) : sprite;
  uint16_t entry = hm_bus_rd16(g_ram, table + 2u * number);
  uint32_t pl = frame ? frame : (bank | hm_bus_rd16(g_ram, bank | entry));
  int count = hm_bus_rd8(g_ram, pl);
  if (count <= 0 || count > 16) return false;
  int x0 = CW, x1 = -1, y0 = CW, y1 = -1;
  for (int i = 0; i < count; i++) {
    uint16_t piece = hm_bus_rd16(g_ram, pl + 1 + 5u * i);
    int ox = (int8_t)hm_bus_rd8(g_ram, pl + 3 + 5u * i) + CW / 2, oy = (int8_t)hm_bus_rd8(g_ram, pl + 4 + 5u * i) + CW / 2;
    uint8_t attr = hm_bus_rd8(g_ram, pl + 5 + 5u * i);
    bool hf = ((attr >> 4) & 1) ^ flip, vf = (attr >> 5) & 1;
    if (flip) ox = CW - 16 - (ox - 0);   /* the whole frame mirrored */
    uint16_t part = (uint16_t)((piece & 0xFFC0) >> 6), low = piece & 0x3F;
    uint32_t src = (uint32_t)(0x88 + (part >> 2)) << 16 |
                   (uint16_t)((hm_bus_rd16(g_ram, hm_rom_at(0x868000) + 2u * low) & 0xFF) * 32u + ((part & 3u) << 13) + 0x8000);
    const uint8_t *palettes = day_palette ? day_palette : g_ram + HM_CGRAM_SHADOW + 256;
    const uint8_t *cg = palettes + (attr & 7) * 32;
    /* The four bitplanes of a tile row are shared by all eight pixels. */
    for (int y=0;y<16;y++) for (int col=0;col<16;col+=8) {
      int sy=vf ? 15-y : y;
      uint32_t t=src+(col ? 0x20 : 0)+(sy>=8 ? 0x200 : 0)+2*(sy&7);
      uint8_t p0=hm_bus_rd8(g_ram,t),p1=hm_bus_rd8(g_ram,t+1);
      uint8_t p2=hm_bus_rd8(g_ram,t+16),p3=hm_bus_rd8(g_ram,t+17);
      if (!(p0|p1|p2|p3)) continue;
      for (int sx=col;sx<col+8;sx++) {
        int x=hf ? 15-sx : sx,b=7-(sx&7);
        int ci = ((p0 >> b) & 1) | ((p1 >> b) & 1) << 1 | ((p2 >> b) & 1) << 2 | ((p3 >> b) & 1) << 3;
        int X = ox + x, Y = oy + y;
        if (!ci || X < 0 || Y < 0 || X >= CW || Y >= CW) continue;
        uint16_t color = (uint16_t)(cg[2 * ci] | cg[2 * ci + 1] << 8);
        if (can_tint && (PAINT_CAN_FILL & (1u << ci))) color = PpuPaintCanColor(color, can_tint);
        if (livestock_look && (attr & 7) == (livestock_look == kReinforcedFence ? 6 : 5)) {
          struct PpuLivestockLook look = { (uint8_t)livestock_look, piece, sprite };
          color = PpuLivestockColor(look, (unsigned)ci, color, sx, sy);
        }
        c[Y * CW + X] = indexed ? (uint32_t)((attr & 7)*16+ci) : snes_rgb(color);
        if (X < x0) x0 = X; if (X > x1) x1 = X; if (Y < y0) y0 = Y; if (Y > y1) y1 = Y;
      }
    }
  }
  if (x1 < 0) return false;
  if (c==out) return true;
  int dx = (w - (x1 - x0 + 1)) / 2 - x0, dy = (h - (y1 - y0 + 1)) / 2 - y0;   /* centred */
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      int X = x + dx, Y = y + dy;
      if (X >= 0 && Y >= 0 && X < w && Y < h && c[y * CW + x]) out[Y * w + X] = c[y * CW + x];
    }
  return true;
}
static bool draw_sprite(uint16_t sprite, bool flip, uint32_t *out, int w, int h,
                        const uint8_t *palette, uint16_t tint, unsigned look)
{
  return draw_frame(sprite,flip,out,w,h,palette,tint,look,0,false);
}

/* Follow the same piece lists and durations as UpdatePlayerObject. A zero
 * pointer loops a gait, while the final hold ends a one-shot action. */
static uint32_t sprite_frame(unsigned id, unsigned elapsed, unsigned *duration)
{
  uint32_t table=hm_rom_at(id>=0x262 ? 0x878080u : 0x868080u);
  uint32_t bank=table & 0xff0000;
  uint32_t first=bank | hm_bus_rd16(g_ram,table+2*(id>=0x262 ? id-0x262 : id));
  unsigned total=0;
  for (unsigned i=0;i<64;i++) {
    uint32_t at=first+3*i;
    unsigned ptr=hm_bus_rd16(g_ram,at);
    if (!ptr) {
      if (!total || duration) break;
      return sprite_frame(id,elapsed%total,NULL);
    }
    unsigned length=hm_bus_rd8(g_ram,at+2);
    if (length>=254) {
      if (duration) *duration=total+1;
      return bank|ptr;
    }
    total+=length;
    if (!duration && elapsed<total) return bank|ptr;
  }
  if (duration) *duration=total ? total : 1;
  return 0;
}

/* Map effects have a $FE terminator and may contain blank blink frames.
 * Read them independently of the player's ten map-object slots. */
bool mods_helper_effect(unsigned sprite,unsigned elapsed,uint32_t *out)
{
  unsigned duration;
  sprite_frame(sprite,0,&duration);
  if (elapsed>=duration) return false;
  uint32_t frame=sprite_frame(sprite,elapsed,NULL);
  if (!frame) return false;
  draw_frame(sprite,false,out,HELPER_FRAME,HELPER_FRAME,NULL,0,0,frame,false);
  return true;
}

unsigned mods_helper_duration(unsigned pose)
{
  unsigned duration;
  sprite_frame(hm_bus_rd16(g_ram,hm_rom_at(0x81D210)+3*pose),0,&duration);
  return duration;
}

/* Farmer OBJ palette 4. These indices distinguish the cap from the eyes,
 * skin, tools and gloves even when lighting makes two colours look alike. */
enum { MILO_CAP=70, MILO_SEAM, MILO_LOCK, MILO_LOCK_SHADE, MILO_HIGHLIGHT,
       MILO_SKIN, MILO_SKIN_SHADE, MILO_OUTLINE=78,
       MILO_SHADE=128, MILO_MID, MILO_LIGHT, MILO_GLEAM };

static bool cap_pixel(unsigned pixel)
{
  return pixel==MILO_CAP || pixel==MILO_SEAM;
}

/* Hair is a separate drawing, not a remap of the farmer's palette.
 * Each view has the same part, fringe and tapered locks. The coordinates
 * in the masks are measured from the head, including its top outline.
 * '.' exposes the face. A space cuts away the former brim and ponytail. */
enum MiloView { MILO_FRONT, MILO_BACK, MILO_PROFILE, MILO_BOWED, MILO_LOOK_UP, MILO_BITE, MILO_WIDE_EYES };
static const char milo_cut[][13][18]={
  [MILO_FRONT]={
    "     #######",
    "   ##yyymyym#", "  #myyyyymyy##", "  #yylllyyylly#",
    " #myllyyymlyym#", "  #myyymsymysm#", "  #msymcsmcsm#",
    "  #ssmcbbcbcs##", "  ##c.......c##", "  #bc.......cb#",
    "   ##.......##" },
  [MILO_BACK]={
    "     #######",
    "    #myyyyyy##", "   #myyyyyyyym#", "  #myyylyyylly#",
    " #mylllyylllyym#", "  #myyyyyyyyym#", "  #smmyyymmyym#",
    "  #ssmmyymmmss#", "  ##smmsmmssm##", "  #bc#sssss#cb#",
    "   ##ccbbbcc##" },
  [MILO_PROFILE]={
    "     ######",
    "   ##myyyyym#", "  #myyyyylyym#", "  #myyllyyllym#",
    " #myyllyyyylym#", " #mmyyymmyymym#", "  #smmymsymcm#",
    "  #ms##scscbc#", "  #s#cb#c....#", "  #mscb......#",
    "   #msc.....#", "    ##c....." },
  [MILO_BOWED]={
    "     #######",
    "   ##myyyymm#", "  #myyyyyyyy##", "  #yyllyyyylly#",
    " #myllyyylllym#", "  #myyyyymyyym#", "  #myyymyyyymm#",
    "  #msymmymsyms#", "  ##smsymcssm##", "  #bc.......cb#",
    "  #bc.......cb#", "   ##.......##" },
  [MILO_LOOK_UP]={
    "     ######",
    "   ##yyymyym#", "  #myllyyylym#", "  #yllmymslyym#",
    "  #mymscsbmsym#", "  #msc......sm#", "  #sc.......cs#",
    "   #........cs#", "   #.........s#", "   #.........c#",
    "   #.........#" },
  [MILO_BITE]={
    "     ######",
    "   ##yyymyym#", "  #myllyyylly#", "  #ylymsymsyym#",
    "  #mmsc....msm#", "  #ssc......ss#", "   #c.......cs#",
    "   #........cs#", "   #.........s#", "   #.........c#",
    "   #.........#", "    #.......#", "    #.......#" },
  [MILO_WIDE_EYES]={
    "     #######",
    "   ##yyymyym#", "  #myyyyymyy##", "  #yylllyyylly#",
    " #myllyyymlyym#", "  #myyymsymysm#", "  #msymcsmcsm#",
    "  #ssmcbbcbcs##", "  #s#.......#s#", "  #s.........s#",
    "  #...........#", "  #...........#", "   #.........#" }
};

static unsigned hair_mark(char mark)
{
  switch (mark) {
    case '#': return MILO_OUTLINE;
    case 's': return MILO_SHADE;
    case 'm': return MILO_MID;
    case 'y': return MILO_LIGHT;
    case 'l': return MILO_GLEAM;
    case 'b': return MILO_SKIN;
    case 'c': return MILO_SKIN_SHADE;
    default: return 0;
  }
}

/* Which pixels are in front of the head? The handle, brush and old locks
 * share two brown colours. A solid mark keeps the original pixel, including
 * the outline. Coordinates are relative to the pivot, facing right. */
typedef struct {
  int left, top;
  char row[14][18];
} MiloCover;

static const MiloCover *milo_cover(unsigned pose, unsigned t, int top)
{
  static const MiloCover sickle={-12,-15,{
    "####", "####", "#####", "######", "######", "######",
    "########", "########", "########", "########", "########" }};
  static const MiloCover low_sickle={-12,-10,{
    "########", "########", "########", "########", "#######", "######" }};
  static const MiloCover sickle_end={-12,-10,{
    "#######", "#######", "#######", "#######", "#######", "######" }};
  static const MiloCover hammer={-12,-19,{
    "##########", "###########", "#########", "#########", "##########", "###########",
    "   ##  #####", "        ####", "          ####", "          ####", "          ####" }};
  static const MiloCover axe={-12,-16,{
    "###############", "#########    ##", "#######", "#########", "##########",
    " ##########", "        ####", "         ####", "         ####", "         ####" }};
  static const MiloCover gold_axe={-12,-17,{
    "#################", "##########     ##", "##########", "##########", "###########",
    "       #####", "         ####", "          ####", "           ####", "           ####" }};
  static const MiloCover gold_axe_lift={-12,-16,{
    "###############", "########", "######", "#######", "########",
    "    #####", "      ####", "       ####", "       ####" }};
  static const MiloCover gold_hammer={-12,-16,{
    "###############", "#############", "############", "#############", "##############",
    "######### ####", "########   ####", "#######     ###", "######     ####" }};
  static const MiloCover gold_hammer_lift={-12,-16,{
    "#########", "########", "#######", "########", "#########",
    "#### #####", "###   #####", "##     ####", "##     ####" }};
  static const MiloCover hammer_front={-8,-18,{
    "#########", "#########", "#########", "#########", "#########", " #######",
    "   ###", "   ###", "   ###", "   ###", "   ###" }};
  static const MiloCover gold_front={-10,-17,{
    "#############", "#############", "############", "############", " ##########",
    "   #######", "     ###", "     ###", "     ###", "     ###" }};
  static const MiloCover gold_front_lift={-10,-19,{
    "#############",
    "#############", "#############", "############", " ##########", "   #######",
    "     ###", "     ###", "     ###", "     ###", "     ###", "     ###" }};
  static const MiloCover brush_up={-12,-17,{
    "#########", "##########", "##########", "##########", "##########",
    "##########", "#########", "#########", "########", "########", "######" }};
  static const MiloCover brush_mid={-3,-12,{
    "  #####", "  #######", " #########", "##########", "##########", "##########", "##########" }};
  static const MiloCover brush_down={-3,-9,{
    "   #####", "  #######", " ########", " #########", "##########" }};
  static const MiloCover sprinkler={-1,-20,{
    "############", "############", " ############", "  ############",
    "    ##########", "     ###", "     ###", "     ###", "     ###", "     ###" }};
  static const MiloCover sprinkler_low={-1,-17,{
    "##############", "##############", " #############", "  ############",
    "    ##########", "     ###", "     ###", "     ###", "     ###", "     ###" }};
  switch (pose) {
    case 0x47: return top==-20 ? &sprinkler : top==-17 ? &sprinkler_low : NULL;
    case 0x52: return t<16 ? &sickle : t<24 ? NULL : t<36 ? &low_sickle : &sickle_end;
    case 0x58: return t<16 ? &hammer_front : NULL;
    case 0x5a: return t<16 ? &hammer : NULL;
    case 0x5e: return t<16 ? &axe : NULL;
    case 0x64: return top==-17 ? &brush_up : top==-16 ? &brush_mid : &brush_down;
    case 0x82: return t<15 ? &gold_axe : t<27 ? &gold_axe_lift : NULL;
    case 0x84: return t<15 ? &gold_front : t<27 ? &gold_front_lift : NULL;
    case 0x86: return t<15 ? &gold_hammer : t<27 ? &gold_hammer_lift : NULL;
    default: return NULL;
  }
}

/* Working frames share palette entries with wood, eyes and the watering
 * can. Keep the original from the edge of the visible tool outward.
 * 47/48 are the upgraded watering and spinning animations, 50..5e the
 * basic swings, 64..6a the brush and can, 80..86 the heavy gold swings. */
static bool milo_foreground(unsigned pose, unsigned t, int x, int y, int row)
{
  switch (pose) {
    case 0x30: case 0x31: case 0x32:
      /* The rice ball starts one line below the other two meals. */
      return t<32 && y>=(pose==0x30 ? -14 : -15) &&
             x<=(y<=-14 ? -8 : pose==0x31 || y>=-9 || (pose==0x32 && y==-10) ? -5 : -6);
    case 0x47:
      if (y<=-19 && x==11) return true;
      return (t<16 || t>=78) && x>=(y<=-17 ? 0 : y<=-11 ? -1 : y==-10 ? 0 : 2);
    case 0x50: case 0x48:
      /* Both raised sickles share a diagonal grip in front of the hair. */
      if (t<16) return x<=-11 || (x<=-9 && y<=-8) ||
                       (y>=-8 && y<=-3 && x<=SDL_min(y,-5));
      if (pose==0x50) return t>=24 && t<36 && x>=10 && y>=-4;
      if (t<24 || t>=60) return x<=-11 || (y<=-13 && x<=-4);
      return false;
    case 0x51: return t>=24 && x<=-6 && y>=-7;
    case 0x52: return t<16 && y<=-16 && x<=-10;
    case 0x58: return t>=16 && t<24 && x==-1 && y>=-9;
    case 0x59:
      if (t<16) return x>=2;
      if (t<24) return x>=5 || (y<=-18 && x>=3);
      return x>=5 && y>=-8;
    case 0x5a:
      if (t<16) return false;
      if (t<24) return x>=12 || (y>=-6 && x>=11);
      return x>=11 && y>=-6;
    case 0x5c: return t<16 && x>=-5 && x<=-3;
    case 0x5d: return t<16 ? x>=2 : t<24 && x>=5;
    case 0x5e: return t<16 && x<=-12 && y<=-14;
    case 0x65: return x>=(row<5 ? 5 : 8);
    case 0x66: return y==row-18 ? (row<2 && x<=-2) || (row>=5 && x<=-3 && x>=-5) : row>=9 && x>=5;
    case 0x68: return t>=16 && ((y>=-10 && x>=5) || (y>=-8 && x>=0));
    case 0x69: return t>=16 ? x>=5 : x>=6 && y>=-5;
    case 0x6a: return t>=16 && x>=(y==-19 ? 1 : y==-18 ? 2 : y<=-15 ? 3 : y<=-11 ? 7 : 5);
    case 0x80: return t<27 && x>=-7 && x<=-1 && (row<5 || (x>=-5 && x<=-3));
    case 0x81: return t<15 ? x>=5 && y<=-11 : t<27 && x>=1;
    case 0x82: return t>=15 && t<27 && x<=-13;
    case 0x84: return t>=27 && t<33 && x>=-6 && x<=4;
    case 0x85:
      if (t>=27 && t<33) return (y==-26 && x<=-3) || (y==-25 && x<=-5);
      return t<15 ? x>=5 && y<=-8 : t<27 && x>=0;
    case 0x86:
      if (t<27) return x<=-12;
      if (t<41 && x<=-4 && y>=(t<33 ? -20 : -18)) return true;
      if (t<33) return x>=(y<=-25 ? y+35 : 11);
      return x>=(y<=-14 ? 12 : y==-13 ? 11 : 10) && y>=-14;
    default: return false;
  }
}

/* Close the outline at the contact between a tool and the old brim.
 * Some edges are shared with the original hair, especially on the swing. */
static bool milo_tool_edge(unsigned pose, unsigned t, int x, int y, int row, unsigned pixel)
{
  switch (pose) {
    case 0x48: case 0x50:
      return t<16 && y>=-8 && y<=-5 && x==y+1;
    case 0x52: return t<16 && ((x==-7 && y==-12) || (x==-6 && y==-10));
    case 0x5a: return t>=16 && t<24 && y>=-16 && y<=-14 && x==y+24;
    case 0x65: return row>=5 && x==7 && pixel;
    case 0x66: return row==6 && x==-6 && y==-12;
    case 0x6a: return t>=16 && x==6 && y>=-13 && y<=-11;
    case 0x86: return t>=27 && t<33 && x==-4 && y==-20;
    default: return false;
  }
}

static bool milo_glove(unsigned colour)
{
  return colour==69 || colour==79;
}

static void helper_hair(uint32_t *sprite,unsigned pose,unsigned t)
{
  enum { W=HELPER_FRAME, C=W/2 };
  bool mirror=(pose&3)==3 && pose!=0x47;
  if (mirror) pose--;
  int top=0;
  for (int y=-40;y<=-7 && !top;y++) {
    for (int x=-9;x<=9;x++) if (cap_pixel(sprite[(C+y)*W+C+x])) {
      top=y-1;
      break;
    }
  }
  if (!top) return;

  /* Anchor the bangs to the eyes, even while the head is tipped back or
   * the tool masks part of the crown. All offsets face right. */
  int cx=0, extra=0;
  enum MiloView view=(pose&3)==1 ? MILO_BACK : (pose&3)==2 ? MILO_PROFILE : MILO_FRONT;
  switch (pose) {
  case 0x0c: case 0x20:
    if (top>=-16 || top==-31 || top==-23) view=MILO_BOWED;
    break;
  case 0x10: case 0x78:
    if (top>=-14) { view=MILO_BOWED; extra=top==-13; }
    break;
  case 0x0e: case 0x22: if (t>=20 && t<28) cx=-1; break;
  case 0x12: if (t<16) cx=2; break;
  case 0x29: extra=1; break;
  case 0x30: case 0x31: case 0x32:
    view=t<32 ? MILO_FRONT : t<44 ? MILO_BITE : MILO_LOOK_UP;
    if (view==MILO_BITE) top-=2;
    break;
  case 0x47: view=top==-17 ? MILO_BOWED : MILO_FRONT; break;
  case 0x48:
    if (top==-18) {
      view=cap_pixel(sprite[(C+top+1)*W+C+3]) ? MILO_BACK : MILO_WIDE_EYES;
      cx=view==MILO_BACK ? 1 : -1;
      extra=view==MILO_BACK;
    } else { view=MILO_BOWED; cx=t<16 ? -1 : -3; }
    break;
  case 0x50: view=MILO_BOWED; cx=top==-14 ? -1 : 0; break;
  case 0x51: cx=t<16 ? -1 : 0; break;
  case 0x52: cx=t<16 ? 1 : t<24 ? 3 : t<36 ? 2 : 1; break;
  case 0x58: case 0x5c: if (t>=16) view=MILO_BOWED; break;
  case 0x59: case 0x5d: extra=t<16 ? 2 : 1; break;
  case 0x5a: cx=t<16 ? 0 : t<36 ? 4 : 3; break;
  case 0x5e: cx=t<16 ? -1 : 3; break;
  case 0x66: cx=1; break;
  case 0x68: view=MILO_BOWED; cx=t<16 ? -1 : -2; break;
  case 0x69: extra=t<16; break;
  case 0x7a: cx=top==-16 ? 1 : 3; break;
  case 0x80: case 0x84:
    if (t>=27) {
      view=(pose==0x80 && t>=41) ? MILO_WIDE_EYES : MILO_BOWED;
      cx=-1;
      extra=t>=33 && (t<41 || pose==0x84);
    } else {
      if (t>=15) top--;
      if (pose==0x84) top--;
    }
    break;
  case 0x81: case 0x85: extra=t>=15 && t<27 ? 2 : 0; break;
  case 0x82: cx=t<15 ? 0 : t<27 ? -2 : 3; if (t>=27 && t<33) extra=2; break;
  case 0x86: cx=t<15 ? 0 : t<27 ? -2 : 2; extra=t>=27 && t<41 ? (t<33 ? 2 : 4) : 0; break;
  }
  /* During a heavy swing the cap stretches vertically. Move the head
   * down with the face and erase the extra rows above the crown. */
  int rise=extra>1 && view==MILO_PROFILE ? extra-1 : 0;
  top+=rise;
  extra-=rise;
  /* Close the lower tip of the raised gold blade like the plain one. */
  if (pose==0x48 && t<16)
    for (int x=-12;x<=-10;x++) sprite[(C-1)*W+C+x]=MILO_OUTLINE;
  const MiloCover *cover=milo_cover(pose,t,top);
  /* Keep the original silhouette where the tool meets the new head.
   * Only close single-pixel gaps created by the cut, never transparent
   * background, the holes in the brush or gaps between motion lines. */
  uint32_t erased[16]={0};
  for (int row=-rise;row<13+extra;row++) {
    int line=row<5 ? row : row<5+extra ? 4 : row-extra;
    const char *cut=line<0 ? "                 " : milo_cut[view][line];
    if (!cut[0]) break;
    int y=top+row;
    for (int dx=-12;dx<=12;dx++) {
      int x=cx+dx;
      uint32_t *p=&sprite[(C+y)*W+C+(mirror ? -1-x : x)];
      unsigned pixel=*p;
      if (pixel && pixel!=MILO_OUTLINE && !cap_pixel(pixel) &&
          pixel!=MILO_LOCK && pixel!=MILO_LOCK_SHADE && pixel!=MILO_SKIN && pixel!=MILO_SKIN_SHADE)
        continue;
      /* The spin's startled eyes use the same brown as the old hair. */
      if (view==MILO_WIDE_EYES && pose==0x48 && (row==6 || row==7) &&
          x>=-7 && x<=3 && !cap_pixel(pixel)) continue;
      if (milo_tool_edge(pose,t,x,y,row,pixel)) {
        *p=MILO_OUTLINE;
        continue;
      }
      if (cover && !cap_pixel(pixel) && (unsigned)(y-cover->top)<14 && (unsigned)(x-cover->left)<17 &&
          cover->row[y-cover->top][x-cover->left]=='#') continue;
      /* The shoulder shares palette entries 70/71 with the old cap. */
      if (pose==0x86 && t>=27 && t<41 && x<=-3 && y>=(t<33 ? -15 : -13)) continue;
      if (milo_foreground(pose,t,x,y,row) &&
          (!cap_pixel(pixel) || pose==0x69 || pose==0x6a || (pose==0x68 && y>=-7))) continue;
      if (pose<0x30) {
        if (view==MILO_PROFILE && line>=5 && dx>=-5 && dx<=1 && pixel==MILO_OUTLINE &&
            (milo_glove(p[-W]) || milo_glove(p[W]) || milo_glove(p[-1]) || milo_glove(p[1]))) continue;
        if (view!=MILO_PROFILE && line>=7 && (dx<=-4 || dx>=4) && pixel==MILO_OUTLINE &&
            (pose==0x14 || pose==0x28 || (pose==0x10 && t>=20) ||
             (pose==0x1c && t<12) || pose==0x20 || (pose==0xc && t>=20 && t<28))) continue;
      }
      char mark=dx>=-8 && dx<=8 ? cut[dx+8] : 0;
      if (view==MILO_FRONT && line==7 && dx>=-2 && dx<=2 &&
          (pose==0x80 || pose==0x84 || pose==0x58 || pose==0x5c || pose==0x47)) mark='.';
      if (mark=='.' && cap_pixel(pixel)) mark='s';
      if (mark=='.') {
        if (pixel==MILO_LOCK || pixel==MILO_LOCK_SHADE) {
          if (view==MILO_PROFILE && dx>=4) *p=MILO_OUTLINE;
          if (view==MILO_WIDE_EYES && dx==5) *p=MILO_SHADE;
          if (view==MILO_LOOK_UP && dx>=2) *p=MILO_SHADE;
        }
        if (view==MILO_PROFILE && dx==4 && !pixel) *p=MILO_OUTLINE;
        continue;
      }
      if (!mark || mark==' ') {
        if (pixel==MILO_OUTLINE && line>=7 &&
            (p[W]==68 || p[-1]==68 || p[1]==68 ||
             milo_glove(p[W]) || milo_glove(p[-1]) || milo_glove(p[1]))) continue;
        if (line>=9 && (pixel==MILO_SKIN || pixel==MILO_SKIN_SHADE)) continue;
      }
      *p=hair_mark(mark);
      if (pixel && !*p && row>=0) erased[row]|=1u<<(dx+12);
    }
  }
  /* The sprinkler's starting pose has a low ponytail. */
  if (pose==0x47 && top==-18) {
    for (int y=-7;y<=-6;y++) for (int x=-9;x<=-6;x++) sprite[(C+y)*W+C+x]=0;
  }
  for (int y=top;y<=top+12+extra;y++) for (int dx=-12;dx<=12;dx++) {
    uint32_t *p=&sprite[(C+y)*W+C+(mirror ? -1-cx-dx : cx+dx)];
    if ((erased[y-top] & (1u<<(dx+12))) && p[-W] && p[W] && p[1] && p[-1]) *p=MILO_OUTLINE;
    if (*p==MILO_OUTLINE && !(p[-W-1]|p[-W]|p[-W+1]|p[-1]|p[1]|p[W-1]|p[W]|p[W+1])) *p=0;
  }
}

/* Repeated animation holds share a drawing, but not the sack, luggage,
   lighting or tool effects composited by the caller after this copy. */
static struct {
  uint32_t frame,pose;
  bool raised;
  uint8_t pal[256];
  uint32_t pixels[HELPER_FRAME*HELPER_FRAME];
} last_milo;

bool mods_helper_sprite(unsigned pose, unsigned elapsed, uint32_t *out)
{
  uint8_t pal[256];
  memcpy(pal, g_ram + HM_CGRAM_SHADOW + 256, sizeof pal);
  /* Only the clothing changes in the source palette. */
  hm_wr16(pal, 128 + 8, 4 | 10 << 5 | 9 << 10);
  hm_wr16(pal, 128 + 12, 11 | 21 << 5 | 16 << 10);
  hm_wr16(pal, 128 + 14, 5 | 14 << 5 | 12 << 10);
  uint32_t at = hm_rom_at(0x81D210) + 3 * pose;
  uint32_t frame=sprite_frame(hm_bus_rd16(g_ram,at),elapsed,NULL);
  if (!frame) return false;
  bool raised=elapsed>=16;
  if (last_milo.frame==frame && last_milo.pose==pose && last_milo.raised==raised &&
      !memcmp(last_milo.pal,pal,sizeof pal)) {
    memcpy(out,last_milo.pixels,sizeof last_milo.pixels);
    return true;
  }
  if (!draw_frame(hm_bus_rd16(g_ram,at),hm_bus_rd8(g_ram,at+2)!=0,
                  out,HELPER_FRAME,HELPER_FRAME,pal,0,0,frame,true)) return false;
  helper_hair(out,pose,elapsed);
  uint32_t colours[MILO_GLEAM+1];
  colours[0]=0;
  for (int i=1;i<MILO_SHADE;i++) colours[i]=snes_rgb(hm_rd16(pal,2*i));
  colours[MILO_SHADE]=UI_RGB(0x804018); colours[MILO_MID]=UI_RGB(0xbc7318);
  colours[MILO_LIGHT]=UI_RGB(0xe9a829); colours[MILO_GLEAM]=UI_RGB(0xffde78);
  /* The wide-open mouth shares the overalls' palette entry. */
  if (pose>=0x30 && pose<=0x32)
    for (int i=0;i<(HELPER_FRAME/2-4)*HELPER_FRAME;i++)
      if (out[i]==64+4) out[i]=MILO_OUTLINE;
  for (int i=0;i<HELPER_FRAME*HELPER_FRAME;i++) out[i]=colours[out[i]];
  last_milo.frame=frame;
  last_milo.pose=pose;
  last_milo.raised=raised;
  memcpy(last_milo.pal,pal,sizeof pal);
  memcpy(last_milo.pixels,out,sizeof last_milo.pixels);
  return true;
}

bool mods_sprite(uint16_t sprite, bool flip, uint32_t *out, int w, int h)
{
  return draw_sprite(sprite, flip, out, w, h, NULL, 0, 0);
}

bool mods_livestock_sprite(bool cow, unsigned index, bool adult, uint32_t *out, int w, int h)
{
  uint16_t sprite = cow ? (adult ? 0x1C7 : 0x1BA) : (adult ? 0x212 : 0x217);
  unsigned look = 0;
  if (cow) look = cow_look(index);
  else if (adult && brown_hen(g_ram, index)) look = kBrownHen;
  return draw_sprite(sprite, false, out, w, h, NULL, 0, look);
}

bool mods_pet_portrait(bool horse, uint32_t out[16 * 16])
{
  if (!g_rom) return false;
  /* Left-facing portraits with the farm's daytime OBJ colors. */
  bool grown = horse && g_ram[HM_HORSE_AGE] == 0x15;
  uint32_t table = grown ? 0xB38132 : horse ? 0xB3876E : 0xB3811D;
  uint16_t sprite = hm_bus_rd16(g_ram, hm_rom_at(table));
  enum { FRAME = 32, PORTRAIT = 16 };
  const uint8_t *palette = g_rom + hm_rom_file(0x14DE00);
  uint32_t pixels[FRAME * FRAME];
  if (!draw_sprite(sprite, false, pixels, FRAME, FRAME, palette, 0, 0)) return false;

  int top = 0;
  while (top < FRAME) {
    int x = 0;
    while (x < FRAME && !pixels[top * FRAME + x]) x++;
    if (x < FRAME) break;
    top++;
  }
  int face_height = grown ? 14 : horse ? 12 : 13;
  int face_width = grown ? 13 : horse ? 11 : 12;
  int height = SDL_min(face_height, FRAME - top), left = FRAME, right = -1;
  for (int y = top; y < top + height; y++) for (int x = 0; x < FRAME; x++) {
    if (!pixels[y * FRAME + x]) continue;
    left = SDL_min(left, x);
    right = SDL_max(right, x);
  }
  if (right < left) return false;
  right = SDL_min(right, left + face_width - 1);
  int width = right - left + 1, span = SDL_max(width, height);
  int w = (width * PORTRAIT + span / 2) / span, h = (height * PORTRAIT + span / 2) / span;
  int x0 = (PORTRAIT - w) / 2, y0 = (PORTRAIT - h) / 2;
  memset(out, 0, PORTRAIT * PORTRAIT * sizeof *out);
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
    int src_x = left + (2 * x + 1) * width / (2 * w);
    int src_y = top + (2 * y + 1) * height / (2 * h);
    out[(y0 + y) * PORTRAIT + x0 + x] = pixels[src_y * FRAME + src_x];
  }
  return true;
}

bool mods_helper_item_frame(uint8_t item, unsigned animation, unsigned elapsed, uint32_t *out)
{
  if (animation>11) return false;
  uint32_t entry=hm_rom_at(0x8196AF)+3u*hm_base_item(item);
  uint32_t list=hm_bus_rd16(g_ram,entry) | (uint32_t)hm_bus_rd8(g_ram,entry+2)<<16;
  uint32_t at=list+3u*animation;
  unsigned id=hm_bus_rd16(g_ram,at);
  uint32_t frame=sprite_frame(id,elapsed,NULL);
  return id && frame && draw_frame(id,hm_bus_rd8(g_ram,at+2)&1,out,HELPER_FRAME,HELPER_FRAME,
                                   NULL,0,item==HM_BROWN_EGG_ITEM ? kBrownEgg : 0,frame,false);
}

bool mods_storekeeper_sprite(unsigned elapsed,bool walking,int dir,uint32_t out[HELPER_FRAME*HELPER_FRAME])
{
  unsigned id=0x296+2*(dir<2 ? dir : 2)+walking;
  return draw_frame(id,dir==2,out,HELPER_FRAME,HELPER_FRAME,NULL,0,0,sprite_frame(id,elapsed,NULL),false);
}

static bool item_sprite_color(uint8_t it,int kase,uint32_t out[256],uint8_t color)
{
  unsigned look = it == HM_BROWN_EGG_ITEM ? kBrownEgg : 0;
  if (hm_is_reinforced_fence_item(it)) look = kReinforcedFence;
  if (it == 0x25 && g_ram[HM_ITEM_ON_HAND] == it && carried_brown_hen(g_ram)) look = kBrownHen;
  it = hm_base_item(it);
  memset(out, 0, 256 * sizeof *out);
  if (it == 0 || it > 0x5A) return false;
  uint32_t list = hm_bus_rd16(g_ram, hm_rom_at(0x8196AF) + it * 3u) | (uint32_t)hm_bus_rd8(g_ram, hm_rom_at(0x8196AF) + it * 3u + 2) << 16;
  uint16_t sprite = hm_bus_rd16(g_ram, list + 3u * kase);
  bool flip = hm_bus_rd8(g_ram, list + 3u * kase + 2) & 1;
  uint16_t can_tint = g_cfg.native_paint && it == 0x36 ? paint_tint(color) : 0;
  return sprite && draw_sprite(sprite, flip, out, 16, 16, NULL, can_tint, look);
}

/* a picture of an item in the bag, 16 x 16: its own sprite, or, if it has
 * none, a little drawing (12 x 12, centred) */
bool mods_item_sprite(uint8_t it,int kase,uint32_t out[256])
{
  return item_sprite_color(it,kase,out,g_ram[HM_PAINT_CAN]);
}

bool mods_can_sprite(uint8_t color,uint32_t out[256])
{
  return item_sprite_color(0x36,3,out,color) || item_sprite_color(0x36,0,out,color);
}

void mods_bag_icon(int x, int y, uint8_t it)
{
  uint32_t px[256];
  if (it&0x80) { tool_icon(x,y,it&0x7f); return; }
  if (mods_item_sprite(it, 1, px)) {
    for (int j = 0; j < 16; j++)
      for (int i = 0; i < 16; i++) if (px[j * 16 + i]) ui_rect(x + i, y + j, 1, 1, px[j * 16 + i]);
    return;
  }
  x += 2; y += 2;
  static const char *const TURNIP[12] = { "...g..g.....", "....gggg....", "...gggggg...", "....gggg....",
    "....pppp....", "...pwwwwp...", "..wwwwwwww..", "..wwwwwwww..", "..wwwwwwww..", "...wwwwww...", ".....ww.....", "......w....." };
  static const char *const POTATO[12] = { "............", "............", "...bbbbb....", "..bbbbbbbb..", ".bbbkbbbbbb.",
    ".bbbbbbbkbb.", ".bbkbbbbbbb.", ".bbbbbbbbbb.", "..bbbbkbbb..", "...bbbbbb...", "............", "............" };
  static const char *const TOMATO[12] = { "............", ".....gg.....", "...gggggg...", "..rrggggrr..", ".rrrrrrrrrr.",
    ".rrwrrrrrrr.", ".rrrrrrrrrr.", ".rrrrrrrrrr.", ".rrrrrrrrrr.", "..rrrrrrrr..", "...rrrrrr...", "............" };
  static const char *const CORN[12] = { "......g.....", ".....yyg....", "....yyyyg...", "...yyyyyg...", "...yyyyygg..",
    "..yyyyyygg..", "..yyyyygg...", ".gyyyyyg....", ".ggyyygg....", "..ggggg.....", "...gg.......", "............" };
  static const char *const EGG[12] = { "............", ".....ww.....", "....wwww....", "...wwwwww...", "...wwwwww...",
    "..wwwwwwww..", "..wwwwwwww..", "..wwwwwwww..", "..wwwwwwkw..", "...wwwwkw...", "....wwww....", "............" };
  static const char *const MILK[12] = { "....uuuu....", "....uuuu....", ".....ww.....", ".....ww.....", "....wwww....",
    "...wwwwww...", "...wuuuuw...", "...wuuuuw...", "...wwwwww...", "...wwwwww...", "...wwwwww...", "....kkkk...." };
  static const char *const SACK[12] = { "............", ".....kk.....", "....bbbb....", ".....bb.....", "...bbbbbb...",
    "..bbbbbbbb..", ".bbbbbbbbbb.", ".bbbbbbbbbb.", ".bbbbbbbbbb.", ".bbbbbbbbbb.", "..bbbbbbbb..", "............" };
  const char *const *p = it == 0x13 ? TURNIP : it == 0x12 ? POTATO : it == 0x11 ? TOMATO : it == 0x10 ? CORN :
                         it == 0x14 ? EGG : (it >= 0x15 && it <= 0x17) ? MILK : SACK;
  for (int j = 0; j < 12; j++)
    for (int i = 0; i < 12; i++) {
      uint32_t c;
      switch (p[j][i]) {
      case 'g': c = UI_RGB(0x4C9A3C); break;  case 'p': c = UI_RGB(0x9A4CA0); break;
      case 'w': c = UI_RGB(0xF8F4E4); break;  case 'b': c = UI_RGB(0xB07A40); break;
      case 'k': c = UI_RGB(0x6A4220); break;  case 'r': c = UI_RGB(0xD8402C); break;
      case 'y': c = UI_RGB(0xF0C838); break;  case 'u': c = UI_RGB(0x4878C8); break;
      default: continue;
      }
      ui_rect(x + i, y + j, 1, 1, c);
    }
}

/* the square on the tile under the pointer */
bool mods_mouse_hud(uint32_t *px, int w)
{
  int tx, ty, ptx, pty;
  if (!g_cfg.mouse || !mouse_controls_player() || !mouse_tile(&tx, &ty)) return false;
  if (!px) return true;
  player_tile(&ptx, &pty);
  bool reach = ((tx == ptx && ty == pty) || next_to(tx, ty, ptx, pty)) && mouse_tool_fits(tx, ty);
  int x = tx * 16 - hm_rd16(g_ram, HM_CAM_X) + (w - 256) / 2, y = ty * 16 - hm_rd16(g_ram, HM_CAM_Y);
  int left, right;
  mods_ws_margins(&left, &right);
  x += mods_ws_offset(left, right);
  ui_target(px, w, 224);
  uint32_t c = reach ? C_CREAM : UI_RGB(0x8A6236);
  ui_hline(x, y, 16, c); ui_hline(x, y + 15, 16, c);
  ui_vline(x, y, 16, c); ui_vline(x + 15, y, 16, c);
  return true;
}
static bool diary_screen(void)
{
  uint32_t pc=host_game_routine();
  return pc==0x82e0eb || pc==0x82e337 ||
         (mods_intro_touch_only() && g_ram[HM_MAP_ID]==0x5e &&
          (g_ram[HM_INTRO_STAGE]==7 || g_ram[HM_INTRO_STAGE]==8));
}

static bool title_demo(void)
{
  uint32_t pc=host_game_routine();
  return pc==0x82d1c0 || pc==0x82d347 || pc==0x82d3c7 || pc==0x82d6c9;
}

bool mods_intro_touch_only(void)
{
  uint32_t pc=host_game_routine();
  return pc==0x808000 || (pc>=0x82d1c0 && pc<=0x82e337);
}

bool mods_start_available(void)
{
  if (g_ram[HM_INPUT_STATE] != 4) return false;
  unsigned stage = g_ram[HM_INTRO_STAGE];
  if (stage >= 1 && stage <= 3) return (hm_rd16(g_ram, HM_FLAGS_5A) & 0x8000) != 0;
  return false;
}

enum { TITLE_INSET = 21, TITLE_BUTTON_Y = 204 };

bool mods_title_corner_hit(int x, int y, int center)
{
  int dx = x - center, dy = y - TITLE_BUTTON_Y;
  return dx*dx + dy*dy <= 14*14;
}

static int title_focus; /* 0: menu, 1: settings, 2: cartridge */

bool mods_title_rom_available(void) { return title_menu_active() && !diary_screen(); }

bool mods_rom_badge_hit(int x,int y,int width)
{
  int dx=x-(width-TITLE_INSET), dy=y-TITLE_INSET;
  return dx*dx+dy*dy<=14*14;
}

/* 16 x 11 badges, including the dark rim. */
void mods_region_flag(int x,int y,int region)
{
  if (region<0 || region>=HM_ROM_COUNT) return;
  ui_rect(x,y,16,11,C_WOOD_EDGE);
  x++; y++;
  ui_rect(x,y,14,9,C_CREAM);
  switch (region) {
  case HM_ROM_USA:
    for (int i=0;i<9;i+=2) ui_hline(x,y+i,14,C_RED);
    ui_rect(x,y,7,5,C_BLUE_DARK);
    for (int i=1;i<=5;i+=2) { ui_px(x+i,y+1,C_CREAM); ui_px(x+i,y+3,C_CREAM); }
    break;
  case HM_ROM_EUROPE:
    ui_rect(x,y,14,9,C_BLUE_DARK);
    for (int i=-1;i<=1;i++) {
      ui_px(x+7+i*3,y+1+abs(i),C_SELECT); ui_px(x+7+i*3,y+7-abs(i),C_SELECT);
    }
    ui_px(x+3,y+4,C_SELECT); ui_px(x+11,y+4,C_SELECT);
    break;
  case HM_ROM_JAPAN:
    ui_rect(x+5,y+2,4,5,C_RED); ui_rect(x+4,y+3,6,3,C_RED);
    break;
  case HM_ROM_GERMANY:
    ui_rect(x,y,14,3,UI_RGB(0x23212C)); ui_rect(x,y+3,14,3,C_RED); ui_rect(x,y+6,14,3,C_AMBER);
    break;
  }
}

void mods_rom_badge(int width,bool focused,int region)
{
  int cx=width-TITLE_INSET, cy=TITLE_INSET;
  ui_badge(cx,cy,C_WOOD_EDGE,C_PAPER);
  static const char globe[][16] = {
    ".....#####.....", "...##aabbb##...", "..#aaggabggg#..", ".#aagggbbgggg#.",
    ".#agggabbggdb#.", "#aaggbbbbdbbbb#", "#abbgbbbbbbggg#", "#abbbggbbbgggg#",
    "#bbbbggggbbggd#", "#bbbbgggdbbbbd#", ".#bbbggdbbbbd#.", ".#bbbggbbbbdd#.",
    "..#bbgdddddd#..", "...##ddddd##...", ".....#####....."
  };
  for (int y=0;y<15;y++) for (int x=0;x<15;x++) {
    char c=globe[y][x];
    if (c!='.') ui_px(cx+x-7,cy+y-7,c=='#' ? C_WOOD_EDGE : c=='a' ? UI_RGB(0xA9ECFF) :
        c=='g' ? UI_RGB(0x90CD4B) : c=='b' ? UI_RGB(0x429BDD) : C_BLUE_DARK);
  }
  mods_region_flag(cx-1,cy+4,region);
  if (focused) ui_hand(cx-22,cy-3);
}

uint16_t mods_title_button(int x, int y, int width)
{
  if ((unsigned)x >= (unsigned)width || (unsigned)y >= 224) return 0;
  int local = x - (width - 256) / 2;
  if (title_demo()) {
    hm_wr16(g_ram,HM_FLAGS_5C,hm_rd16(g_ram,HM_FLAGS_5C)|4);
    return B_B;
  }
  if (diary_screen()) {
    if (hm_overwrite_choice) {
      int button=launcher_diary_hit(x,y,width);
      if (button<0) return 0;
      hm_queue_diary_touch(7,button+2);
      return B_A;
    }
    if (MOBILE_MENU && mods_title_corner_hit(x,y,width-TITLE_INSET)) {
      hm_queue_diary_touch(g_ram[HM_INTRO_STAGE],-1);
      return B_B;
    }
    /* The two diary panels start at tile rows 6 and 16 on BG1. */
    if (local < 32 || local >= 224 || y < 40 || y >= 192) return 0;
    int slot = y >= 120;
    if (!slot && y >= 112) return 0;
    title_focus=0;
    hm_queue_diary_touch(g_ram[HM_INTRO_STAGE],slot);
    return B_A;
  }
  if (title_menu_active()) {
    static const int widths[] = {104, 68, 136};
    if (local < 64 || y < 128 || y >= 176) return 0;
    int row = (y - 128) / 16;
    if (local >= 64 + widths[row]) return 0;
    title_focus=0;
    g_ram[HM_TITLE_CURSOR] = row;
    return B_A;
  }
  return mods_intro_touch_only() && mods_start_available() ? B_START : 0;
}

bool mods_title_back(void)
{
  if (!diary_screen()) return false;
  hm_queue_diary_touch(g_ram[HM_INTRO_STAGE],-1);
  return true;
}

static bool gear_available(void)
{
  return !hm_overwrite_choice && (title_menu_active() || diary_screen());
}

bool mods_title_navigation(uint16_t *pad, bool *open_rom)
{
  static uint16_t previous, consumed;
  uint16_t down=*pad, pressed=down & ~previous;
  previous=down;
  consumed &= down;
  if (title_focus==2 && !mods_title_rom_available()) title_focus=0;
  if (!gear_available()) title_focus=0;
  else if (pressed & (B_LEFT|B_RIGHT)) {
    int count=mods_title_rom_available() ? 3 : 2;
    title_focus=(title_focus+((pressed&B_RIGHT) ? count-1 : 1))%count;
    consumed |= down;
  } else if (title_focus) {
    consumed |= down;
    if (pressed & (B_A|B_START)) {
      *open_rom=title_focus==2;
      title_focus=0;
      *pad=0;
      return true;
    }
    if (pressed & (B_UP|B_DOWN|B_B)) title_focus=0;
  }
  *pad &= ~consumed;
  return false;
}

bool mods_title_settings_hit(int x, int y)
{
  return gear_available() && mods_title_corner_hit(x,y,TITLE_INSET);
}

void mods_title_badge(int cx, bool back,bool focused)
{
  static const char arrow[8][9] = {"...#....","..##....",".###....","########",
                                   "########",".###....","..##....","...#...."};
  ui_badge(cx,TITLE_BUTTON_Y,C_WOOD_EDGE,C_PAPER);
  if (focused) ui_hand_left(cx+14,TITLE_BUTTON_Y-3);
  if (back) {
    for (int y=0;y<8;y++) for (int x=0;x<8;x++)
      if (arrow[y][x]=='#') ui_rect(cx-8+2*x,TITLE_BUTTON_Y-8+2*y,2,2,C_WOOD_EDGE);
    return;
  }
  /* Brass gear with a recessed blue hub. Keep the silhouette pixel aligned. */
  static const char gear[][20]={
    ".......#####.......",".......#hhh#.......","..###..#yyo#..###..",
    ".#hhh##hyyo###hyh#.",".#yyyyhhyyyyyyoyo#.",".#oyyyyooodoyyyoo#.",
    "..#oyyo#####oyyo#..","###hyo#wwwwd#oyo###","#hhyy#wbbaabd#yyyo#",
    "#hyyy#wbbaabd#yyyo#","#oyyy#wbbbbbd#yyoo#","###oyo#ddddd#oyo###",
    "..#oyyo#####oyyo#..",".#hyyyoooooooyyyo#.",".#yyyoyyyyyyyoyyo#.",
    ".#ooo##oyyo##oooo#.","..###..#yyo#..###..",".......#ooo#.......",".......#####......."
  };
  for (int y=0;y<19;y++) for (int x=0;x<19;x++) {
    char c=gear[y][x];
    if (c!='.') ui_px(cx+x-9,TITLE_BUTTON_Y+y-9,c=='#' ? C_WOOD_EDGE :
      c=='h' ? C_SELECT : c=='y' ? C_AMBER : c=='o' ? C_WOOD : c=='w' ? C_CREAM :
      c=='a' ? UI_RGB(0x9CE8F0) : c=='b' ? UI_RGB(0x318CA2) : C_BLUE_DARK);
  }
}

/* Map $36 starts at sunset, pauses between score pages, then pans
 * down to the farmer. Leave the final walk unobstructed. */
enum { CREDIT_START=600, CREDIT_END=CREDIT_START+180 };
static unsigned final_landscape_frames;

bool mods_hud(uint32_t *px, int w)
{
  if (final_landscape_frames >= CREDIT_START && final_landscape_frames < CREDIT_END &&
      hm_rd16(g_ram,HM_CAM_Y)<=32) {
    if (px) launcher_end_credit(px,w);
    return true;
  }
  bool diary = diary_screen();
  if (diary || title_menu_active()) {
    if (px) {
      ui_target(px,w,224);
      if (diary && hm_overwrite_choice) {
        launcher_diary_prompt(g_ram[0x098e],hm_overwrite_choice);
      } else {
        mods_title_badge(TITLE_INSET,false,title_focus==1);
        if (mods_title_rom_available()) mods_rom_badge(w,title_focus==2,g_hm_rom_version);
        if (diary && MOBILE_MENU) mods_title_badge(w-TITLE_INSET,true,false);
      }
    }
    return true;
  }
  return !mods_intro_touch_only() && gameplay_hud(px, w);
}

/* ── Widescreen (hm_widescreen.c) ───────────────────────────────────────
 * The picture chip draws real columns on both sides of the 256. BG1 (the
 * map) is kept well ahead of the camera in a 64x64-tile ring, so the
 * columns just outside the view hold the real map, except past the map's
 * edge: each side opens exactly as far as the camera is from the map's own
 * camera limit ($ED left, $F1 right). The middle of the farm opens fully;
 * at a map's edge that side closes; a one-screen room (limits 0/0) stays
 * 4:3. BG3 (text, the clock) stays in the 256. Screens that are not a map
 * ($22 >= $57: menus, the ending...) stay 4:3, except the start screens
 * (ws_start_screen). Sprites: the game
 * drops a piece outside [-16, 256) (PrepareOAMData); the limits widen with
 * the margins (g_hm_oam_left / g_hm_oam_right). Nothing the game computes
 * (camera, collisions, the people, the random numbers) sees the margins. */
static int s_ws_l, s_ws_r;
static bool s_show_fixed_road, s_show_summit;
static int s_pic_key = -1;   /* the screen being seen: its number | 0x100 with a diary loaded */
/* The screens from power-on to choosing the diary, also wide: the Natsume
 * logo ($5D), the title ($5C), the diary list ($5E), the names ($5F) and
 * the intro's road ($3C, before any diary is loaded). Their pictures go on
 * past the 256 (the title's sky, the lists' moving background; the road's
 * margins are its own picture reflected, mods_ws_mirror); on the lists
 * and the names, BG1 (the panels, and the
 * hidden ones beside them) stays in the 256 with BG3, see mods_ws_clamp. */
static bool ws_start_screen(void)
{
  uint8_t m = g_ram[HM_MAP_ID];
  return m == 0x5B || m == 0x5C || m == 0x5D || m == 0x5E || (m == 0x5F && g_ram[HM_INPUT_STATE] == 5) || (m == 0x3C && !hm_diary_loaded(g_ram));
}
/* Without limit follows the display beyond 16:9, within PPU capacity.
 * Without a display (headless tests), use 16:9. */
static float s_screen_aspect;
void mods_screen_aspect(float a) { s_screen_aspect = a; }
int mods_ws_budget(void)
{
  if (g_cfg.widescreen == WIDESCREEN_OFF) return 0;
  int limit = g_cfg.widescreen == WIDESCREEN_UNLIMITED ? WS_BUDGET : WS_BUDGET_16_9;
  if (!(s_screen_aspect > 0)) return WS_BUDGET_16_9;
  float b = (224.0f * s_screen_aspect - 256.0f) / 2.0f;
  return b <= 0 ? 0 : b >= limit ? limit : (int)(b + 0.5f);
}
int mods_field_width(void) { return g_cfg.widescreen ? 256 + 2 * mods_ws_budget() : 256; }
static int imin(int a, int b) { return a < b ? a : b; }
static int iclamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static bool ws_fixed_road(void)
{
  int m = g_ram[HM_MAP_ID];
  return ((m >= 0x0c && m <= 0x0f) || m == 0x3c) &&
         hm_rd16(g_ram, HM_CAM_MIN_X) == hm_rd16(g_ram, HM_CAM_MAX_X);
}
static void set_expanded_farm_picture(unsigned level)
{
  static uint8_t picture[HM_FARM_MAX_ROWS * HM_FARM_MAX_COLS * 8];
  unsigned row_bytes = hm_farm_cols(level) * 4, rows = hm_farm_rows(level) * 2;
  for (unsigned y = 0; y < rows; y++) {
    uint8_t *row = picture + y * row_bytes;
    unsigned x = 0;
    if (y < HM_FARM_SOUTH * 2) {
      memcpy(row, g_ram + 0x2000 + y * 256, HM_FARM_EAST * 4);
      x = HM_FARM_EAST * 2;
    }
    for (; x < row_bytes / 2; x += 2) {
      int cell = hm_farm_extension_index(level, x / 2, y / 2);
      memcpy(row + x * 2, g_ram + hm_farm_extension_picture_offset(cell, x, y), 4);
    }
  }
  g_ppu->worldMap = picture;
  g_ppu->worldMapRowBytes = row_bytes;
  g_ppu->worldMapRows = rows;
}

static void fence_picture(const uint8_t *ram, unsigned visible_map)
{
  static uint8_t tiles[HM_FARM_MAX_ROWS * HM_FARM_MAX_COLS];
  g_ppu->farmFenceTiles = NULL;
  if (visible_map >= 4 || ram[HM_FENCE_UPGRADE] != HM_FENCE_FINISHED) return;
  unsigned level = hm_farm_extension_active(ram);
  unsigned cols = hm_farm_cols(level), rows = hm_farm_rows(level);
  const uint8_t *field = ram + HM_MAP_TILES;
  if (level) {
    for (unsigned y = 0; y < rows; y++) {
      unsigned x = y < HM_FARM_SOUTH ? HM_FARM_EAST : 0;
      if (x) memcpy(tiles + y * cols, field + y * 64, x);
      unsigned from = hm_farm_live_offset(level) + hm_farm_extension_index(level, x, y);
      memcpy(tiles + y * cols + x, ram + from, cols - x);
    }
    field = tiles;
  }
  g_ppu->farmFenceTiles = field;
  g_ppu->farmFenceCols = cols;
  g_ppu->farmFenceRows = rows;
  g_ppu->farmFenceTile = HM_REINFORCED_FENCE_TILE;
}

/* BG1 and OAM are latched together, one movement update behind WRAM.
 * Ignore unrelated scroll values during scene cuts and scripted pans. */
static int drawn_axis(int cam,int scroll)
{
  int delta=((scroll-cam+512)&1023)-512;
  return abs(delta)<=8 ? cam+delta : cam;
}

static int drawn_x,drawn_y,view_player_x,view_player_y;
int mods_draw_camera_x(void) { return drawn_x; }
int mods_draw_camera_y(void) { return drawn_y; }
void mods_view_player(int *x,int *y) { *x=view_player_x; *y=view_player_y; }

static void ws_frame(void)
{
  static int last_x,last_y;
  int x=hm_rd16(g_ram,HM_PLAYER_X),y=hm_rd16(g_ram,HM_PLAYER_Y);
  bool continuous=s_pic_key>=0 && (s_pic_key&255)==g_ram[HM_MAP_ID] &&
                  abs(last_x-x)<=8 && abs(last_y-y)<=8;
  view_player_x=continuous ? last_x : x;
  view_player_y=continuous ? last_y : y;
  last_x=x; last_y=y;
  int cam=hm_rd16(g_ram,HM_CAM_X);
  drawn_x=drawn_axis(cam,g_ppu->hScroll[0]);
  drawn_y=drawn_axis(hm_rd16(g_ram,HM_CAM_Y),g_ppu->vScroll[0]);
  int l = 0, r = 0;
  if (g_cfg.widescreen && g_ram[HM_MAP_ID] < HM_MAP_FIRST_PICTURE) {
    int cl = hm_rd16(g_ram, HM_CAM_MIN_X), cr = hm_rd16(g_ram, HM_CAM_MAX_X);
    if (cr >= cl) {
      /* One scroll sample for both edges, even when direction reverses. */
      int pc=drawn_x;
      int budget = mods_ws_budget();
      int available_left = iclamp(pc - cl, 0, WS_BUDGET);
      int available_right = iclamp(cr - pc, 0, WS_BUDGET);
      /* Near a boundary, spend the missing columns on the opposite side. */
      l = imin(available_left, 2 * budget - imin(available_right, budget));
      r = imin(available_right, 2 * budget - l);
    }
  }
  /* The destination map and camera bounds change while the outgoing road
   * is still fading. Switch its padding only once that picture is black. */
  bool dark = PPU_forcedBlank(g_ppu) || PPU_brightness(g_ppu) == 0;
  /* The summit variants share the fenced foreground and distant panorama.
   * Change the displayed scene during blank, after the outgoing fade. */
  if (dark || s_pic_key < 0) {
    int map = g_ram[HM_MAP_ID];
    s_show_summit = map >= 0x31 && map <= 0x3a;
  }
  /* Loading a state skips the fade. Recompute the road margins and tiles
   * immediately instead of extending the title scene into an interior. */
  bool update_road = dark || s_pic_key < 0 || ws_fixed_road();
  if (update_road) s_show_fixed_road = ws_fixed_road();
  if (g_cfg.widescreen && (ws_start_screen() || s_show_fixed_road || s_show_summit)) {
    l = r = mods_ws_budget();
  }
  /* leaving a start screen, the game changes the screen's number before it
   * fades out: the margins stay as they were until the picture is dark (at
   * most two seconds), so the old picture never flashes 4:3 */
  static bool was_start;
  static int hold;
  bool start = g_cfg.widescreen && ws_start_screen();
  /* NamesScreen changes the map ID before fading out the farm. Its input
   * mode switches only after forced blank and VRAM clearing (src/names.c).
   * Keep the old visible span until the old picture disappears. */
  bool entering_names = g_ram[HM_MAP_ID] == 0x5F && g_ram[HM_INPUT_STATE] != 5;
  if (entering_names && !dark && s_pic_key >= 0) {
    l = s_ws_l; r = s_ws_r;
  } else if (!start && was_start && s_pic_key >= 0 && (s_pic_key & 255) != 0x5F && (l < s_ws_l || r < s_ws_r) && !dark && hold < 120) {
    l = s_ws_l; r = s_ws_r; hold++;
  } else {
    hold = 0;
    was_start = start;
  }
  /* Each credits map stores adjacent pages of names. Even a retained
     margin during a transition would expose the neighbouring page. */
  if (g_ram[HM_MAP_ID]>=0x4b && g_ram[HM_MAP_ID]<=0x56) l=r=0;
  /* A mode change during a fade must not retain wider old margins. */
  int budget = mods_ws_budget();
  l = imin(l, 2 * budget - imin(r, budget));
  r = imin(r, 2 * budget - l);
  s_ws_l = l; s_ws_r = r;
  unsigned extension = hm_farm_extension_active(g_ram);
  if (extension) set_expanded_farm_picture(extension);
  else if (!g_ppu->worldMapRows || dark ||
           (!entering_names && !(hm_rd16(g_ram, HM_WEATHER_FLAGS) & 0x4000))) {
    unsigned stride = hm_rd16(g_ram, 0x1a); /* LoadMap's BG1 row length */
    g_ppu->worldMap = (l || r) && g_ram[HM_MAP_ID] < HM_MAP_FIRST_PICTURE &&
                      (stride == 64 || stride == 128 || stride == 256)
                      ? g_ram + 0x2000 : NULL;
    g_ppu->worldMapRowBytes = stride;
    g_ppu->worldMapRows = 0;
  }
  /* The old BG3 can still be visible after the input state and map change.
   * Carry its centering through the fade into the name screen. */
  static bool dialogue_centered;
  if (dark || g_ram[HM_MAP_ID] != 0x5F || g_ram[HM_INPUT_STATE] == 5)
    dialogue_centered = !dark && g_ram[HM_MAP_ID] != 0x5F &&
        ((hm_rd16(g_ram, HM_FLAGS_5A) & 0x4000) || (g_cfg.zoom && mods_shows_game_map()));
  g_ppu->dialogueOffset = dialogue_centered ? -mods_ws_offset(l, r) : 0;
  g_ppu->summitSlopes = s_show_summit;
  g_ppu->roadEdgeTiles = s_show_fixed_road;
  if (update_road)
    g_ppu->introRoad = g_ram[HM_MAP_ID] == 0x3c;
  /* the same for how the layers are drawn (mods_ws_mirror, _clamp,
   * _bg1_camera): they follow the screen being seen, not the number the game
   * already changed (Start on the road: the title's number, the road still
   * fading out) */
  static int pic_hold;
  int key = g_ram[HM_MAP_ID] | (hm_diary_loaded(g_ram) ? 0x100 : 0);
  if (key != s_pic_key && s_pic_key >= 0 && !dark && pic_hold < 120) pic_hold++;
  else { s_pic_key = key; pic_hold = 0; }
  g_hm_oam_right = (uint16_t)(0x0100 + r);
  g_hm_oam_left = (uint16_t)(0xFFF0 - l);
}
void mods_ws_margins(int *left, int *right) { *left = s_ws_l; *right = s_ws_r; }
/* the intro's road ($3C) is one screen wide: past it, the map's memory
 * holds other rows, a few pixels off; its margins are the picture itself,
 * reflected at the edges (the grass, the fences and the bushes carry on) */
bool mods_shows_game_map(void)
{
  return s_pic_key >= 0 && (s_pic_key & 0x100) && (s_pic_key & 255) < HM_MAP_FIRST_PICTURE;
}

/* The picture survives for the entire fade after the destination changes. */
int mods_visible_map(void)
{
  return mods_shows_game_map() ? (s_pic_key & 255) : -1;
}

/* BG1 streams the map's 8px tiles into four 32x32 screens in VRAM. */
static int bg1_vram_tile(int x, int y)
{
  return 0x6000 + ((x & 32) ? 0x400 : 0) + ((y & 32) ? 0x800 : 0) +
         (y & 31) * 32 + (x & 31);
}

/* Player opening frames from map animations 14/15. Restore the farm's
 * actual facade on exit: map change 3 would put shutters on the barn.
 * Leave the player's animation queue and unrelated VRAM pages alone. */
void mods_helper_door(unsigned left, bool coop, bool open)
{
  static const uint16_t barn[] = {0x1614,0x1614,0x1618,0x1619,0x1614,0x1614};
  static const uint16_t shutters[] = {0x16D4,0x56D4,0x16E4,0x56E5,0x16F4,0x56F4};
  static const uint16_t doorway[] = {0x5614,0x5614,0x1614,0x1614,0x1614,0x1614};
  const uint16_t *closed=coop ? shutters : barn;
  int first=coop ? 0 : 2;
  for (int i=first;i<6;i++) {
    int x=left/8+i%2, y=41+i/2;
    unsigned at=0x2000+y*256+x*2;
    uint16_t before=open ? closed[i] : doorway[i];
    uint16_t after=open ? doorway[i] : closed[i];
    if (before==after || hm_rd16(g_ram,at)!=before) continue;
    hm_wr16(g_ram,at,after);
    int vram=bg1_vram_tile(x,y);
    if (g_ppu && PPU_bgTilemapAdr(g_ppu,0)==0x6000 && g_ppu->vram[vram]==before)
      g_ppu->vram[vram]=after;
  }
}

static void mountain_path_cheat(uint8_t *ram)
{
  bool enabled = g_cfg.open_mountain_path && hm_diary_loaded(ram);
  if (enabled == (g_hm_open_mountain_path != 0)) return;
  int map = ram[HM_MAP_ID];
  if (enabled && map >= 0x10 && map <= 0x13 && !(hm_rd16(ram, HM_FLAGS_64) & 0x0002)) {
    if (ram[HM_INPUT_STATE] != 1 || s_pic_key != (0x100 | map) || !g_ppu ||
        PPU_bgTilemapAdr(g_ppu, 0) != 0x6000 || (hm_rd16(ram, HM_GAME_STATE) & 0x0080)) return;
    int stride = hm_rd16(ram, 0x1a);
    /* The quake replaces a 2 by 5 block of 16px tiles at (0x170, 0x270). */
    enum { X = 0x170 / 8, Y = 0x270 / 8, COLS = 4, ROWS = 10 };
    if (stride != 128 && stride != 256) return;
    uint16_t before[ROWS][COLS];
    for (int y = 0; y < ROWS; y++) for (int x = 0; x < COLS; x++)
      before[y][x] = hm_rd16(ram, 0x2000 + (Y+y)*stride + (X+x)*2);

    uint8_t scratch[0x28], stack[0x40];
    memcpy(scratch, ram + 0x72, sizeof scratch);
    memcpy(stack, ram + 0x1FC0, sizeof stack);
    HmRegs r = {.db=0x7e, .s=0x1fff};
    hm_OpenMountainPath(ram, &r);
    memcpy(ram + 0x72, scratch, sizeof scratch);
    memcpy(ram + 0x1FC0, stack, sizeof stack);
    for (int y = 0; y < ROWS; y += 2) for (int x = 0; x < COLS; x += 2) {
      int vram = bg1_vram_tile(X+x, Y+y);
      /* Update a cached block only if it represents this map tile. */
      if (g_ppu->vram[vram] != before[y][x] || g_ppu->vram[vram+1] != before[y][x+1] ||
          g_ppu->vram[vram+32] != before[y+1][x] || g_ppu->vram[vram+33] != before[y+1][x+1]) continue;
      int at = 0x2000 + (Y+y)*stride + (X+x)*2;
      g_ppu->vram[vram] = hm_rd16(ram, at);
      g_ppu->vram[vram+1] = hm_rd16(ram, at+2);
      g_ppu->vram[vram+32] = hm_rd16(ram, at+stride);
      g_ppu->vram[vram+33] = hm_rd16(ram, at+stride+2);
    }
  }
  g_hm_open_mountain_path = enabled;
}

static bool farm_debris(uint8_t tile)
{
  /* Weeds, rocks and the four quarters of stumps and boulders.
   * Tile 0x06 is also the type of a broken fence, so leave it alone. */
  return tile == 0x03 || tile == 0x04 || (tile >= 0x09 && tile <= 0x10);
}

static bool s_livestock_plot_suspended;
static bool s_check_loaded_path;

/* Older quick states can contain roof graphics in the extension even if
 * all terrain types are correct. Compare the first quarter of any stump
 * with the source under the cottage before reusing the loaded picture. */
static bool stale_extension_picture(const uint8_t *ram)
{
  unsigned level=hm_farm_extension_active(ram);
  if (!level || ram[HM_MAP_TILES+HM_COTTAGE_DOOR]!=0xC6) return false;
  const uint8_t *roof=ram+0x2000+4*512+10*4;
  for (unsigned i=0;i<hm_farm_extension_size(level);i++) {
    if (ram[hm_farm_live_offset(level)+i]!=9) continue;
    const uint8_t *picture=ram+HM_FARM_EXTENSION_PICTURE+i*8;
    if (!memcmp(picture,roof,4) && !memcmp(picture+4,roof+256,4)) return true;
  }
  return false;
}

void mods_request_livestock_plot(void)
{
  s_check_loaded_path=true;
  s_livestock_plot_suspended = false;
  if (hm_diary_loaded(g_ram) && !g_ram[HM_LIVESTOCK_FARM_BUILT] && !hm_livestock_expanded(g_ram))
    g_ram[HM_LIVESTOCK_FARM_BUILT] = HM_LIVESTOCK_PLOT_PENDING;
}

static void livestock_plot_frame(uint8_t *ram)
{
  unsigned map = ram[HM_MAP_ID];
  if (map >= HM_MAP_FIRST_PICTURE || !hm_diary_loaded(ram)) return;
  if ((g_cfg.livestock_expansion || config_helper_ready()) && !s_livestock_plot_suspended && !ram[HM_LIVESTOCK_FARM_BUILT])
    mods_request_livestock_plot();
  bool moving_cottage = map < 4 && (ram[HM_MAP_TILES + HM_OLD_COTTAGE_DOOR] == 0xC6 ||
                                    ram[HM_MAP_TILES + HM_SHED_SIDE_DOOR] == 0xC6);
  if (map >= 4 ||
      s_pic_key != (0x100 | (int)map) || hm_farm_morning_busy(ram) ||
      (hm_rd16(ram, HM_GAME_STATE) & 2) || (hm_rd16(ram, HM_WEATHER_FLAGS) & 0x4000)) return;

  /* Ordinary map loads already redraw the path. A quick state restores
   * the old background too, so check it once when the farm is stable. */
  bool redraw_path = false;
  if (s_check_loaded_path) {
    redraw_path = hm_repair_cottage_path(ram);
    /* Quick saves from before the sign include the old chimney in VRAM. */
    if (g_hm_cottage_on && ram[HM_MAP_TILES+HM_COTTAGE_DOOR]==0xC6 &&
        ram[HM_MAP_TILES+HM_COTTAGE_SIGN]==0xa8) redraw_path=true;
    redraw_path |= hm_repair_farm_ground(ram);
    redraw_path |= stale_extension_picture(ram);
    redraw_path |= hm_missing_farm_sprites(ram);
  }
  bool refresh=s_check_loaded_path;
  s_check_loaded_path = false;
  if (refresh && g_hm_cottage_on && ram[HM_LIVESTOCK_FARM_BUILT]==HM_LIVESTOCK_PLOT_READY &&
      ram[HM_MAP_TILES+HM_COTTAGE_DOOR]!=0xC6 && !s_livestock_plot_suspended) {
    moving_cottage=true;
  }
  if (!g_hm_cottage_on && ram[HM_HELPER_STATUS]!=HM_HELPER_HIRED && ram[HM_LIVESTOCK_FARM_BUILT] &&
      ram[HM_MAP_TILES+HM_COTTAGE_DOOR]==0xC6) moving_cottage=true;
  if (!moving_cottage && !redraw_path &&
      ram[HM_LIVESTOCK_FARM_BUILT] != HM_LIVESTOCK_PLOT_PENDING) return;

  /* Reload the prepared terrain without moving the player onto the new fence. */
  unsigned x = hm_rd16(ram, HM_PLAYER_X), y = hm_rd16(ram, HM_PLAYER_Y);
  unsigned col = x / 16, row = y / 16;
  if (g_hm_cottage_on &&
      ((col >= HM_COTTAGE_COL && col < HM_COTTAGE_COL + HM_COTTAGE_W &&
        row >= HM_COTTAGE_ROW && row < HM_COTTAGE_ROW + HM_COTTAGE_H) ||
       (col==HM_COTTAGE_SIGN%64 && row==HM_COTTAGE_SIGN/64))) {
    x = HM_COTTAGE_X;
    y = HM_COTTAGE_Y;
  }
  if (ram[HM_LIVESTOCK_FARM_BUILT] == HM_LIVESTOCK_PLOT_PENDING &&
      col > 32 && col <= HM_LIVESTOCK_EAST_FENCE) {
    if (row == 14) y = 13 * 16 + 8;
    if (row == 30) y = 31 * 16 + 8;
    if (col == HM_LIVESTOCK_EAST_FENCE && row > 14 && row < 30) x = (col - 1) * 16 + 8;
  }
  hm_reload_farm(ram, (uint16_t)x, (uint16_t)y);
}

static bool can_test_livestock(void)
{
  int map = g_ram[HM_MAP_ID];
  return hm_diary_loaded(g_ram) && g_ram[HM_INPUT_STATE] == 1 && map < HM_MAP_FIRST_PICTURE &&
         !(hm_rd16(g_ram, HM_GAME_STATE) & 0x00C2) && !(hm_rd16(g_ram, HM_WEATHER_FLAGS) & 0x4000);
}

bool mods_schedule_livestock_work(void)
{
  if (!g_cfg.livestock_expansion || g_ram[HM_LIVESTOCK_STATUS] || !can_test_livestock()) return false;
  if (g_ram[HM_FENCE_UPGRADE] == HM_FENCE_ORDERED || g_ram[HM_FENCE_UPGRADE] == HM_FENCE_WORKING) return false;
  schedule_livestock_work();
  return true;
}

bool mods_restore_livestock(void)
{
  if (!can_test_livestock()) return false;
  int map = g_ram[HM_MAP_ID];
  bool was_expanded = hm_livestock_expanded(g_ram);
  if (!g_ram[HM_LIVESTOCK_STATUS] && !g_ram[HM_LIVESTOCK_FARM_BUILT]) return true;
  if (map < 4) hm_reload_farm(g_ram, 136, 416);
  hm_restore_livestock_footprint(g_ram);
  uint8_t kept_names[HM_BASE_HENS];
  memcpy(kept_names, g_ram + HM_TEST_HEN_NAMES, sizeof kept_names);
  uint8_t plan[HM_HELPER_PLAN_SIZE];
  memcpy(plan, g_ram + HM_HELPER_PLAN, sizeof plan);
  helper_return_feed();
  uint8_t extra=g_ram[HM_MEDICINE_EXTRA];
  hm_reset_livestock(g_ram);
  g_ram[HM_MEDICINE_EXTRA]=extra;
  memcpy(g_ram + HM_HELPER_PLAN, plan, sizeof plan);
  memcpy(g_ram + HM_TEST_HEN_NAMES, kept_names, sizeof kept_names);
  s_livestock_plot_suspended = true;
  if (was_expanded) hm_restore_livestock_animals(g_ram);
  if (map < 4 || map == HM_BARN_MAP || map == HM_COOP_MAP) {
    /* Re-enter the farm at the path so the player never lands in a moved wall. */
    g_ram[HM_TRANSITION_MAP] = g_ram[HM_SEASON];
    hm_wr16(g_ram, HM_TRANSITION_X, 136);
    hm_wr16(g_ram, HM_TRANSITION_Y, 416);
    hm_wr16(g_ram, HM_WEATHER_FLAGS, hm_rd16(g_ram, HM_WEATHER_FLAGS) | 0x4000);
  }
  return true;
}

/* Stored IDs start at 1. Keep their order for saved test diaries. */
static const char *const test_hen_names[] = {
  NULL, "Pipoca", "Canela", "Amora", "Mel", "Brisa", "Lua", "Estrela",
  "Nina", "Lola", "Dora", "Mila", "Rosa", "Lili", "Flora", "Pipa", "Fifi",
  "Luma", "Clara", "Luna", "Nuvem", "Nala", "Rubi", "Pita", "Pena", "Sol",
  "Fava", "Menta", "Gigi", "Tina", "Bela", "Violeta", "Noz"
};

const char *mods_test_hen_name(unsigned index)
{
  if (index >= hm_chicken_slots(g_ram)) return NULL;
  unsigned name = g_ram[HM_TEST_HEN_NAMES + index];
  return name < SDL_arraysize(test_hen_names) ? test_hen_names[name] : NULL;
}

static unsigned fill_named_hens(int needed)
{
  bool used[SDL_arraysize(test_hen_names)] = {0};
  for (unsigned i = 0; i < hm_chicken_slots(g_ram); i++) {
    unsigned id = g_ram[HM_TEST_HEN_NAMES + i];
    if ((g_ram[hm_chicken_record(i)] & 1) && id < SDL_arraysize(used)) used[id] = true;
  }
  uint8_t available[SDL_arraysize(test_hen_names)], names[HM_LIVESTOCK_LIMIT];
  int count = 0;
  for (unsigned id = 1; id < SDL_arraysize(used); id++)
    if (!used[id]) available[count++] = (uint8_t)id;
  if (count < needed) return 0;
  for (int i = 0; i < needed; i++) {
    int pick = SDL_rand(count);
    names[i] = available[pick];
    available[pick] = available[--count];
  }
  return hm_fill_test_hens(g_ram, names, g_cfg.animal_variety);
}

static unsigned fill_named_cows(int needed)
{
  static const char *const names[] = {
    "Amor", "Aura", "Bela", "Bia", "Cleo", "Cora", "Dara", "Diva",
    "Dora", "Elka", "Fada", "Fifi", "Flor", "Gaia", "Gigi", "Iara",
    "Jade", "Juja", "Kika", "Lia", "Lola", "Lua", "Luma", "Luna",
    "Mel", "Mila", "Mimi", "Moka", "Nala", "Nina", "Noa", "Rosa",
    "Rubi", "Sara", "Tina", "Zara",
  };
  uint8_t available[SDL_arraysize(names)][4], picked[HM_LIVESTOCK_LIMIT][4];
  int count = 0;
  for (unsigned i = 0; i < SDL_arraysize(names); i++) {
    uint8_t code[4] = {0xB1, 0xB1, 0xB1, 0xB1};
    for (int j = 0; j < 4 && names[i][j]; j++) {
      unsigned letter = names[i][j] - (j ? 'a' : 'A');
      code[j] = (uint8_t)(letter + (hm_japanese() ? 0xC6 : j ? 0 : 0x1A));
    }
    bool used = false;
    for (unsigned j = 0; j < HM_LIVESTOCK_LIMIT; j++) {
      const uint8_t *cow = g_ram + hm_cow_record(j);
      if ((cow[0] & 1) && !memcmp(cow + COW_NAME, code, sizeof code)) { used = true; break; }
    }
    if (!used) memcpy(available[count++], code, sizeof code);
  }
  if (count < needed) return 0;
  for (int i = 0; i < needed; i++) {
    int pick = SDL_rand(count);
    memcpy(picked[i], available[pick], sizeof picked[i]);
    if (pick != --count) memcpy(available[pick], available[count], sizeof available[pick]);
  }
  return hm_fill_cows(g_ram, picked[0]);
}

bool mods_fill_livestock(bool cows)
{
  if (!can_test_livestock()) return false;
  int needed = (int)hm_livestock_limit(g_ram) - g_ram[cows ? HM_COW_N : HM_CHICKEN_N];
  if (needed <= 0 || !(cows ? fill_named_cows(needed) : fill_named_hens(needed))) return false;

  int map = cows ? HM_BARN_MAP : HM_COOP_MAP;
  if (g_ram[HM_MAP_ID] == map) {
    g_ram[HM_TRANSITION_MAP] = map;
    hm_wr16(g_ram, HM_TRANSITION_X, hm_rd16(g_ram, HM_PLAYER_X));
    hm_wr16(g_ram, HM_TRANSITION_Y, hm_rd16(g_ram, HM_PLAYER_Y));
    hm_wr16(g_ram, HM_WEATHER_FLAGS, hm_rd16(g_ram, HM_WEATHER_FLAGS) | 0x4000);
  }
  return true;
}

static bool farm_editable(void)
{
  int map = g_ram[HM_MAP_ID];
  if (!hm_diary_loaded(g_ram) || g_ram[HM_INPUT_STATE] != 1 || s_pic_key != (0x100 | map) ||
      (hm_rd16(g_ram, HM_GAME_STATE) & 0x0080)) return false;
  return map >= 4 || (g_ppu && g_ram[HM_MAP_WIDTH] == 4 && PPU_bgTilemapAdr(g_ppu, 0) == 0x6000);
}

int mods_reinforce_fences(void)
{
  if (g_ram[HM_FENCE_UPGRADE] != HM_FENCE_FINISHED || !farm_editable()) return -1;
  bool live = g_ram[HM_MAP_ID] < 4;
  unsigned level = live ? hm_farm_extension_active(g_ram) : hm_prepare_farm_extension(g_ram);
  int count = 0;
  /* Reinforcement uses the same base graphics. The renderer reads the tile
   * type directly, so no map reload or VRAM rewrite is necessary. */
  for (unsigned y = 0; y < hm_farm_rows(level); ++y) {
    for (unsigned x = 0; x < hm_farm_cols(level); ++x) {
      int cell = hm_farm_extension_index(level, x, y);
      unsigned saved = cell < 0 ? HM_FARM_TILES + y*64 + x : hm_farm_saved_offset(level) + cell;
      unsigned current = cell < 0 ? HM_MAP_TILES + y*64 + x : hm_farm_live_offset(level) + cell;
      if (g_ram[live ? current : saved] != HM_WOOD_FENCE_TILE) continue;
      g_ram[saved] = HM_REINFORCED_FENCE_TILE;
      if (live) g_ram[current] = HM_REINFORCED_FENCE_TILE;
      ++count;
    }
  }
  return count;
}

int mods_clear_farm(void)
{
  if (!farm_editable()) return -1;
  bool live = g_ram[HM_MAP_ID] < 4;

  /* The live map holds edits made since the last visit. Use its copy for
   * cleanup on the farm and the saved field everywhere else. */
  uint8_t *field = g_ram + (live ? HM_MAP_TILES : HM_FARM_TILES);
  enum { SIDE = 64, SOIL = 0x02, BG1_MAP = 0x2000, ROW_BYTES = 256, STACK_AT = 0x1FE0 };
  uint8_t scratch[0x24], stack[0x20];
  if (live) {
    memcpy(scratch, g_ram + 0x72, sizeof scratch);
    memcpy(stack, g_ram + STACK_AT, sizeof stack);
  }
  int count = 0;
  for (int i = 0; i < SIDE * SIDE; i++) {
    if (!farm_debris(field[i])) continue;
    field[i] = SOIL;
    count++;
    if (!live) continue;
    int x = (i % SIDE) * 2, y = (i / SIDE) * 2;
    int at = BG1_MAP + y * ROW_BYTES + x * 2;
    int vram = bg1_vram_tile(x, y);
    /* The same VRAM slot represents several world tiles. Refresh it
     * only when its 2x2 entries match the old graphics of this tile. */
    bool cached = g_ppu->vram[vram] == hm_rd16(g_ram, at) &&
                  g_ppu->vram[vram+1] == hm_rd16(g_ram, at+2) &&
                  g_ppu->vram[vram+32] == hm_rd16(g_ram, at+ROW_BYTES) &&
                  g_ppu->vram[vram+33] == hm_rd16(g_ram, at+ROW_BYTES+2);
    HmRegs r = {.a=0x0E, .x=x*8, .y=y*8, .db=0x7E, .s=0x1FFF};
    hm_DrawTileChange(g_ram, &r);
    if (cached) {
      g_ppu->vram[vram] = hm_rd16(g_ram, at);
      g_ppu->vram[vram+1] = hm_rd16(g_ram, at+2);
      g_ppu->vram[vram+32] = hm_rd16(g_ram, at+ROW_BYTES);
      g_ppu->vram[vram+33] = hm_rd16(g_ram, at+ROW_BYTES+2);
    }
  }
  unsigned extension = live ? hm_farm_extension_active(g_ram) : hm_prepare_farm_extension(g_ram);
  if (extension) {
    uint8_t *saved = g_ram + hm_farm_saved_offset(extension);
    uint8_t *current = g_ram + hm_farm_live_offset(extension);
    const uint8_t *terrain = live ? current : saved;
    for (unsigned y = 0; y < hm_farm_rows(extension); y++) {
      for (unsigned x = y < HM_FARM_SOUTH ? HM_FARM_EAST : 0; x < hm_farm_cols(extension); x++) {
        int cell = hm_farm_extension_index(extension, x, y);
        if (!farm_debris(terrain[cell])) continue;
        saved[cell] = SOIL;
        count++;
        if (live) {
          current[cell] = SOIL;
          HmRegs r = { .a=0x0E, .x=x*16, .y=y*16, .db=0x7E, .s=0x1FFF };
          hm_DrawTileChange(g_ram, &r);
        }
      }
    }
  }
  if (live) {
    memcpy(g_ram + HM_FARM_TILES, field, SIDE * SIDE);
    memcpy(g_ram + 0x72, scratch, sizeof scratch);
    memcpy(g_ram + STACK_AT, stack, sizeof stack);
    if (count) g_ram[HM_TOOL_HITS] = 0;
  }
  return count;
}

unsigned mods_ws_mirror(void)
{
  if (s_show_summit) return 1u << 1; /* join the panorama at its actual edges */
  return s_pic_key == 0x3C ? 0x0F : s_show_fixed_road ? 0x03 : 0;
}
/* The intro's farm ($5B): BG1 (the fence, the gate, the mountains) is a
 * panorama 512 pixels wide that the camera crosses from 256 to 0. Wide,
 * its ends would come into the margins (and past them its other end: a
 * hill cut off against the mountains). So the picture chip draws it with
 * the camera kept inside the panorama, at most the margin's width from the
 * game's own: the picture stays wide from beginning to end and never shows
 * past the panorama. Only the drawing: the game's scroll is put back. */
bool mods_ws_bg1_camera(int *lo, int *hi)
{
  if ((s_pic_key & 0xFF) != 0x5B || !s_ws_l) return false;
  /* Beyond the panorama's width, pin its camera to the centre. */
  *lo = imin(s_ws_l, 128); *hi = 256 - imin(s_ws_r, 128);
  return true;
}
unsigned mods_ws_clamp(void)
{
  int m = s_pic_key & 0xFF;
  return (s_show_summit || m == 0x5E || m == 0x5F) ? (1u << 0) | (1u << 2) : 1u << 2;
}

/* ── The endless game (hm_endless.c) ─────────────────────────────────────
 * On the morning of Summer 30, Year 3, the house's map code ($83:DED3)
 * sees the date and goes to the ending (the parents' visit, the verdict,
 * the credits), which ends on a night landscape that never leaves. With
 * the endless game, the ending plays in full; then the game goes back and
 * carries on: Fall of Year 3, Year 4, 5...
 *   1. On Summer 29, Year 3, while the player is free to move, the host
 *      keeps a copy of the whole machine at the start of every GameLoop
 *      frame (the native build's clean point: no routine half done; the
 *      night's sleep and the morning's house happen inside one long
 *      GameLoop frame, so the last clean point before the ending is the
 *      29th's evening).
 *   2. The ending begins ($7F1F5E bit 1): the last copy is kept.
 *   3. The final landscape (map $36, the clock on, $7F1F5E bit 15) has
 *      stayed 15 seconds: the copy is loaded back, the game is told to go
 *      on to the next day ($0973 = 2, as going to bed), and the house's
 *      date check fails this once, so Summer 30 starts like any other day.
 * A diary saved that last night and loaded wakes up on the 30th with no
 * 29th to go back to: then the date check fails at once and the game
 * simply goes on (the ending is not shown).
 * Past the third year the diary's "1st/2nd/3rd" (a three-entry table,
 * $82:F298) goes on: 4th, 5th... 21st. */
#define ENDING_MAP 0x36
#define SETTLE_FRAMES 900
static struct { int phase; bool have, skip, restore; int settle; } s_end;

static bool in_window(const uint8_t *r) { return r[HM_YEAR] == 2 && r[HM_SEASON] == 1 && r[HM_DAY] >= 29 && r[HM_DAY] <= 30; }
static uint16_t year_suffix(uint16_t x, uint16_t rom_value)
{
  if (x < 12) return rom_value;
  unsigned year = x / 4u + 1u;
  unsigned n100 = year % 100u, n10 = year % 10u;
  const char *s = (n100 >= 11 && n100 <= 13) ? "th" : n10 == 1 ? "st" : n10 == 2 ? "nd" : n10 == 3 ? "rd" : "th";
  return (uint16_t)(s[(x & 2) ? 1 : 0] - 'a');           /* the font: 'a' is tile 0 */
}
static void endless_frame(uint8_t *r)
{
  /* The last landscape also runs in a regular, finite playthrough. Step
   * $25 is set by RanchMasteryCalculator after the earlier slides. */
  uint16_t f = hm_rd16(r,HM_FLAGS_5E);
  bool final_scene = r[HM_MAP_ID]==ENDING_MAP && (f & 0x8000) && (r[HM_TIME_RUNNING]&1);
  if (!final_scene || !in_window(r) || r[HM_ENDING_STEP]!=0x25 || r[HM_HOUR]<17)
    final_landscape_frames=0;
  else if (final_landscape_frames<CREDIT_END) final_landscape_frames++;
  g_hm_year_suffix = g_cfg.endless ? year_suffix : NULL;
  if (!g_cfg.endless) { memset(&s_end, 0, sizeof s_end); g_hm_no_ending = 0; return; }
  if (!in_window(r)) { memset(&s_end, 0, sizeof s_end); g_hm_no_ending = 0; return; }
  if (s_end.phase == 0) {
    if (r[HM_DAY] == 30 && !(f & 0x0002) && !s_end.have) s_end.skip = true;   /* a diary of the last night */
    if ((f & 0x0002) && s_end.have && !s_end.skip) { s_end.phase = 1; s_end.settle = 0; }
  } else {
    s_end.settle = final_scene ? s_end.settle + 1 : 0;
    if (s_end.settle >= SETTLE_FRAMES) s_end.restore = true;
  }
  g_hm_no_ending = s_end.skip;
}
bool mods_endless_keep(void)
{
  const uint8_t *r = g_ram;
  if (getenv("HM_ENDLESS_DEBUG") && g_cfg.endless && in_window(r))
    fprintf(stderr, "endless: day %u input %u D2 %04X phase %d skip %d have %d\n", r[HM_DAY], r[HM_INPUT_STATE],
            r[0xD2] | r[0xD3] << 8, s_end.phase, s_end.skip, s_end.have);
  if (!g_cfg.endless || !in_window(r) || r[HM_DAY] != 29 || s_end.phase != 0 || s_end.skip) return false;
  return r[HM_INPUT_STATE] == 1;
}
void mods_endless_kept(bool ok) { s_end.have = ok; }
bool mods_endless_restore(void)
{
  bool want = s_end.restore;
  s_end.restore = false;
  return want;
}
void mods_endless_restored(void)
{
  /* back on the 29th's evening: on to the next morning, as after a night */
  s_end.phase = 0; s_end.skip = true; s_end.settle = 0;
  g_hm_no_ending = 1;
  hm_wr16(g_ram, HM_TIME_RUNNING, 2);
  fprintf(stderr, "endless: the ending was shown; on to Summer 30, Year 3\n");
}

typedef struct { int remaining,map,x,y,still; bool whistle,horizontal,yielding; } PetCall;
static PetCall pet_calls[2];

/* The horse takes a two-pixel grid so it can line up with narrow gaps.
 * The dog keeps its four-pixel detours after direct pursuit gets blocked. */
enum { DOG_STRIDE=4, HORSE_STRIDE=2, PET_CELLS=HM_FARM_MAX_COLS*HM_FARM_MAX_ROWS*16*16/(HORSE_STRIDE*HORSE_STRIDE) };
static const int pet_dx[4]={0,0,1,-1}, pet_dy[4]={1,-1,0,0};
typedef struct {
  uint8_t steps[PET_CELLS];
  int count, target_x, target_y, owner_x, owner_y, last_dir, retry;
  bool detour, reached;
} PetPath;
static PetPath pet_paths[2];

static bool pet_point_blocked(const uint8_t *ram,const uint8_t *props,int columns,int x,int y)
{
  if (x < 0 || y < 0 || x / 16 >= columns) return true;
  uint8_t tile = hm_farm_extension_active(ram) ? hm_farm_current_tile(ram, x / 16, y / 16) :
                 ram[HM_MAP_TILES + (y / 16) * columns + x / 16];
  uint8_t p = props[tile];
  if (tile==0xff || tile==0xe1 || (tile>=0xc0 && tile<0xd0)) return true;
  if (p&1) return true;
  if (p&2) return !(x&8);
  if (p&4) return (x&8)!=0;
  if (p&8) return !(y&8);
  return (p&16) && (y&8);
}

/* A nearby horse still has to reach the owner's side of a wall or fence. */
static bool horse_near_owner(const uint8_t *ram,const uint8_t *props,int columns,int x,int y,int px,int py)
{
  int dx=px-x, dy=py-y;
  if (dx*dx+dy*dy>15*15) return false;
  int distance=abs(dx)>abs(dy) ? abs(dx) : abs(dy);
  for (int i=1;i<distance;i++)
    if (pet_point_blocked(ram,props,columns,x+dx*i/distance,y+dy*i/distance)) return false;
  return true;
}

static void pet_find_path(PetPath *path,uint8_t *ram,int x,int y,int px,int py,int blocked,bool horse,bool yield_lane)
{
  static uint32_t queue[PET_CELLS];
  static uint8_t visited[PET_CELLS];
  uint8_t props[256];
  uint32_t table=hm_rd24(ram,HM_TILE_PROPS);
  for (int i=0;i<256;i++) {
    uint8_t prop=hm_bus_rd8(ram,table+4*i+2);
    if (horse && (prop&0x80)) {
      uint8_t sides=hm_bus_rd8(ram,table+4*i+3);
      if (!(sides&(1u<<(ram[HM_PLAYER_DIRECTION]&3))) || !(sides&(0x10u<<(ram[HM_SEASON]&3)))) prop=0;
    }
    props[i]=prop;
  }
  path->count=0;
  path->reached=false;
  path->target_x=x; path->target_y=y;
  path->owner_x=px; path->owner_y=py;
  int width=ram[HM_MAP_WIDTH]==1 ? 256 : ram[HM_MAP_WIDTH]==2 ? 512 : 1024;
  int height=hm_rd16(ram,HM_CAM_MAX_Y)+224;
  if (height>1024) height=1024;
  unsigned extension = hm_farm_extension_active(ram);
  if (extension) {
    width = hm_farm_cols(extension) * 16;
    height = hm_farm_rows(extension) * 16;
  }
  if (x>=width || y>=height || px>=width || py>=height) return;
  int stride=horse ? HORSE_STRIDE : DOG_STRIDE, grid=width/stride;
  memset(visited,0,(size_t)grid*((height+stride-1)/stride));
  int root=(y/stride)*grid+x/stride, closest=root;
  int best=(x-px)*(x-px)+(y-py)*(y-py);
  visited[root]=5;
  queue[0]=(uint32_t)root;
  const uint8_t *other=ram+(horse ? HM_DOG_EVENT_SLOT : HM_HORSE_EVENT_SLOT);
  bool avoid_other=yield_lane && (other[SLOT_IN_USE]&1) && (other[SLOT_FLAGS]&0x41)==1 &&
                   hm_pet_on_map(ram,!horse);
  int ox=hm_rd16(other,SLOT_X), oy=hm_rd16(other,SLOT_Y);
  for (int read=0,end=1;read<end;read++) {
    int cell=queue[read];
    int cx=(cell%grid)*stride+(x%stride);
    int cy=(cell/grid)*stride+(y%stride);
    /* During the visit, find the nearest free shoulder of the path.
     * Never fall back to pursuing the farmer when the lane is sealed. */
    if (yield_lane ? !helper_visit_lane(cx,cy) :
        horse ? horse_near_owner(ram,props,width/16,cx,cy,px,py) : abs(cx-px)<=13 && abs(cy-py)<=13) {
      closest=cell;
      path->reached=true;
      break;
    }
    if (yield_lane && abs(cx-x)+abs(cy-y)>=128) continue;
    if (!yield_lane && horse) {
      int distance=(cx-px)*(cx-px)+(cy-py)*(cy-py);
      if (distance<best) { best=distance; closest=cell; }
    }
    for (int dir=0;dir<4;dir++) {
      if (cell==root && blocked==(1<<dir)) continue;
      int dx=pet_dx[dir], dy=pet_dy[dir];
      int nx=cx+stride*dx, ny=cy+stride*dy;
      if (nx<6 || nx>=width-6 || ny<6 || ny>=height-6) continue;
      int next=cell+dx+grid*dy;
      if (visited[next]) continue;
      bool open=true;
      for (int step=horse ? 1 : stride;step<=stride;step++) {
        int sx=cx+step*dx, sy=cy+step*dy;
        int fx=sx+6*dx, fy=sy+6*dy;
        if (fx<0 || fx>=width || fy<0 || fy>=height ||
            ((horse || yield_lane) && abs(sx-px)<=12 && abs(sy-py)<=12) ||
            (avoid_other && abs(sx-ox)<16 && abs(sy-oy)<14 &&
             abs(sx-ox)+abs(sy-oy)<abs(cx-ox)+abs(cy-oy)) ||
            pet_point_blocked(ram,props,width/16,fx+6*dy,fy+6*dx) ||
            pet_point_blocked(ram,props,width/16,fx-6*dy,fy-6*dx)) {
          open=false;
          break;
        }
      }
      if (!open) continue;
      visited[next]=(uint8_t)(dir+1);
      queue[end++]=(uint32_t)next;
    }
  }
  for (int cell=closest;cell!=root;) {
    int dir=visited[cell]-1;
    path->steps[path->count++]=(uint8_t)dir;
    cell-=pet_dx[dir]+grid*pet_dy[dir];
  }
}

static void pet_call_frame(uint8_t *ram,bool horse)
{
  PetCall *call=&pet_calls[horse];
  PetPath *path=&pet_paths[horse];
  int *motion=horse ? &g_hm_horse_direction : &g_hm_dog_direction;
  *motion=0;
  bool whistle=hm_rd16(ram,HM_PLAYER_ACTION)==(horse ? 0x0d : 0x1b);
  bool start=whistle && !call->whistle;
  call->whistle=whistle;
  int *whistle_state=horse ? &g_hm_horse_whistle : &g_hm_dog_whistle;
  if (!whistle) *whistle_state=0;
  int map=ram[HM_MAP_ID];
  const uint8_t *slot=ram+(horse ? HM_HORSE_EVENT_SLOT : HM_DOG_EVENT_SLOT);
  if (!hm_diary_loaded(ram) || ram[HM_INPUT_STATE]!=1 || !hm_pet_on_map(ram,horse) ||
      !(hm_rd16(ram,HM_FLAGS_68)&(horse ? 0x100 : 0x80)) || (hm_rd16(ram,HM_GAME_STATE)&(horse ? 0x810 : 0x800)) ||
      !(slot[SLOT_IN_USE]&1) || (slot[SLOT_FLAGS]&0x40)) {
    call->remaining=0;
    call->yielding=false;
    if (!horse) hm_reset_dog_display();
    return;
  }
  int x=hm_rd16(slot,SLOT_X), y=hm_rd16(slot,SLOT_Y);
  bool visiting=helper_visit_active();
  bool yield_lane=visiting && helper_visit_lane(x,y);
  if (call->yielding && !yield_lane) {
    call->remaining=0;
    if (visiting) {
      *motion=HM_PET_HOLD_LANE;
      return;
    }
  }
  bool begin_yield=yield_lane && (!call->yielding || !call->remaining || call->map!=map);
  call->yielding=yield_lane;
  if (begin_yield || start) {
    path->detour=false; path->retry=0; path->last_dir=0;
    *whistle_state=yield_lane ? 0 : 1;
    call->map=map;
    call->remaining=900;
    call->still=0;
    call->horizontal=abs((int)hm_rd16(ram,HM_PLAYER_X)-x)>abs((int)hm_rd16(ram,HM_PLAYER_Y)-y);
  }
  if (!call->remaining || call->map!=map) { call->remaining=0; if (!horse) hm_reset_dog_display(); return; }
  int dx=(int)hm_rd16(ram,HM_PLAYER_X)-x, dy=(int)hm_rd16(ram,HM_PLAYER_Y)-y;
  if (!yield_lane && !horse && abs(dx)<=13 && abs(dy)<=13) { call->remaining=0; return; }
  int visible_x=horse ? x : hm_crossroads_display_x(x,-1)+hm_dog_display_offset(x);
  call->still=(call->x==visible_x && call->y==y) ? call->still+1 : 0;
  call->x=visible_x;
  call->y=y;
  call->remaining--;
  int px=x+dx, py=y+dy;
  bool stalled=call->still>=5 && path->last_dir;
  if (begin_yield || (horse && start) || stalled ||
      (path->detour && (abs(px-path->owner_x)>8 || abs(py-path->owner_y)>8))) {
    path->detour=true;
    pet_find_path(path,ram,x,y,px,py,stalled ? path->last_dir : 0,horse,yield_lane);
    call->still=0;
    path->retry=24;
  }
  if (path->detour) {
    if (path->target_x==x && path->target_y==y) {
      if (horse && !path->count && path->reached) {
        if (px==path->owner_x && py==path->owner_y) {
          call->remaining=0;
          *motion=16;
          return;
        }
        path->retry=0;
      }
      if (!path->count && --path->retry<=0) {
        pet_find_path(path,ram,x,y,px,py,0,horse,yield_lane);
        path->retry=24;
      }
      if (path->count) {
        int dir=path->steps[--path->count];
        int stride=horse ? HORSE_STRIDE : DOG_STRIDE;
        path->target_x+=stride*pet_dx[dir];
        path->target_y+=stride*pet_dy[dir];
      }
    }
    if (x!=path->target_x) *motion=x<path->target_x ? 4 : 8;
    else if (y!=path->target_y) *motion=y<path->target_y ? 1 : 2;
    /* Hold position if every route is blocked instead of wandering away. */
    else *motion=yield_lane ? HM_PET_HOLD_LANE : 16;
  } else {
    if (abs(dx)<=12) call->horizontal=false;
    else if (abs(dy)<=12) call->horizontal=true;
    *motion=call->horizontal ? (dx>0 ? 4 : 8) : (dy>0 ? 1 : 2);
  }
  path->last_dir=*motion>=16 ? 0 : *motion;
}

void mods_reset_dog_call(void)
{
  hm_reveal_page=false;
  hm_queue_diary_touch(0,0);
  hm_crossroads_width(0);
  hm_reset_dog_display();
  memset(pet_calls,0,sizeof pet_calls);
  g_hm_horse_direction=0;
  g_hm_horse_whistle=0;
  g_hm_dog_whistle=0;
  g_hm_dog_direction=0;
}
/* A save state keeps the whole machine; with it, what the mods keep in the
 * diary (the suitors' love, their heart events and the wedding; the
 * goddess's hearts; the wife's days of help), as it is at that moment, and
 * the suitors' scenes going on. So loading a state from before a dance or
 * a gift takes back what came after, as it does for the game's own girls. */
void mods_saveload(SaveLoadInfo *i)
{
  i->func(i, g_hm_suitor, HM_TOWN_SUITORS*sizeof *g_hm_suitor);
  i->func(i, &g_hm_suitor_events, sizeof g_hm_suitor_events);
  i->func(i, &g_hm_suitor_wed, sizeof g_hm_suitor_wed);
  i->func(i, &g_hm_goddess_hearts, sizeof g_hm_goddess_hearts);
  i->func(i, &g_hm_goddess_day, sizeof g_hm_goddess_day);
  i->func(i, &g_hm_goddess_flags, sizeof g_hm_goddess_flags);
  i->func(i, &g_hm_wife_until, sizeof g_hm_wife_until);
  suitors_saveload(i);
}

/* Older states saved in the shed can already have the duplicate stamped into BG1. */
static void restore_paint_shelf(void)
{
  if (!g_ppu || g_ram[HM_MAP_ID] != 0x26 || !g_ram[HM_PAINT_LEGACY_CANS + 1] ||
      hm_rd16(g_ram, 0x1a) != 64 || PPU_bgTilemapAdr(g_ppu, 0) != 0x6000) return;

  static const uint16_t can[] = {0x10a0, 0x10a1, 0x10b0, 0x10b1};
  static const uint16_t empty[][4] = {
    {0x6411, 0x6410, 0x6419, 0x6418}, /* left edge of the original shelf */
    {0x0408, 0x0409, 0x441b, 0x041a}, /* original paint slot while the can is carried */
  };
  unsigned slots = (g_ram[HM_SHED_ITEMS + 1] & HM_PAINT_SHELF_BIT) ? 1 : 2;
  for (unsigned slot = 0; slot < slots; slot++) {
    int x = HM_PAINT_SHELF_X / 8 - 2 + (int)slot * 2, y = HM_PAINT_SHELF_Y / 8;
    unsigned at = 0x2000 + y * 64 + x * 2;
    if (hm_rd16(g_ram, at) != can[0] || hm_rd16(g_ram, at + 2) != can[1] ||
        hm_rd16(g_ram, at + 64) != can[2] || hm_rd16(g_ram, at + 66) != can[3]) continue;
    for (int i = 0; i < 4; i++) {
      int row = i / 2, col = i % 2;
      hm_wr16(g_ram, at + 64 * row + 2 * col, empty[slot][i]);
      int address = bg1_vram_tile(x + col, y + row);
      if (g_ppu->vram[address] == can[i]) g_ppu->vram[address] = empty[slot][i];
    }
  }
}

void mods_state_loaded(bool kept, bool bag, bool counts, bool fed)
{
  s_mouse.task=MT_NONE;
  s_mouse.follow=s_mouse.left_held=false;
  s_mouse.press_left=s_mouse.click=route.count=0;
  s_stone_notice=false;
  s_take_paint = false;
  s_check_loaded_path = true;
  s_pic_key = -1;                            /* PPU and map now come from the loaded state. */
  restore_paint_shelf();
  s_livestock_reply = OFFER_NEW;
  suitors_state_loaded(kept);
  bag_state_loaded(bag, counts);
  if (!fed) s_feed.hand = 0;                 /* a state from before: none fed by hand */
  s_feed.prev = s_feed.swallow = false;
}

void mods_reset(void)
{
  last_milo.frame=0;
  s_stone_notice=false;
  s_take_paint = false;
  s_livestock_reply = OFFER_NEW;
  s_livestock_plot_suspended = false;
  s_check_loaded_path = false;
  s_ws_l = s_ws_r = 0; s_pic_key = -1; s_show_fixed_road = s_show_summit = false;
  mods_reset_dog_call();
  wife_reset();
  g_hm_freeze_clock=g_hm_walk_walls=g_hm_early_horse=g_hm_open_mountain_path=g_hm_wake_day=0;
  g_hm_workroom_clock=false;
  g_hm_skip_introductions = false;
  goddess_reset();
  suitors_reset();
  mods_bag_select(-1);                  /* no place marked in the bag */
  memset(&s_feed, 0, sizeof s_feed);    /* no cow fed by hand */
  g_hm_endurance=0;
  g_hm_clock_rate=HM_CLOCK_UNIT;
  g_hm_workroom_divisor=1;
  memset(&s_end, 0, sizeof s_end);
  g_hm_no_ending = 0;
  memset(s_sway, 0, sizeof s_sway);
  s_crops.last_tx = s_crops.last_ty = -1;
  if (g_ppu) crops_hide();
  g_hm_oam_right = 0x0100; g_hm_oam_left = 0xFFF0;
}

static int entry_delay;
bool mods_controls_waiting(void) { return entry_delay>0; }

/* The destination and its objects are installed before the previous picture
 * has faded out. Wait for both the player pad and the new picture. */
bool mods_action_ready(void)
{
  if (!g_rom || !g_ppu || PPU_forcedBlank(g_ppu) || PPU_brightness(g_ppu)!=15 ||
      g_ram[HM_INPUT_STATE]!=1 || mods_controls_waiting() || g_ram[HM_DOOR_STEP] ||
      (hm_rd16(g_ram,HM_WEATHER_FLAGS)&0x4000) || (hm_rd16(g_ram,HM_FLAGS_5C)&0x20) ||
      (hm_rd16(g_ram,HM_GAME_STATE)&0x50c4)!=0x4000) return false;
  if (hm_diary_loaded(g_ram) && mods_visible_map()!=g_ram[HM_MAP_ID]) return false;
  if (helper_visit_active() || hm_inventor_scene(g_ram)) return false;
  unsigned act=hm_rd16(g_ram,HM_PLAYER_ACTION);
  return act==0x11 || act==0x12 || (act!=3 && !hm_bus_rd8(g_ram,HM_ROM(0x84c7b6)+act));
}

void mods_frame(uint8_t *ram)
{
  if (ram[HM_INPUT_STATE]!=2) hm_reveal_page=false;
  if (mods_intro_touch_only()) entry_delay=12;
  else if (entry_delay && g_ppu && !PPU_forcedBlank(g_ppu) && PPU_brightness(g_ppu)>=8) entry_delay--;
  int map=ram[HM_MAP_ID];
  hm_crossroads_width(map>=0x0c && map<=0x0f && ws_fixed_road() ? mods_ws_budget() : 0);
  pet_call_frame(ram,false);
  pet_call_frame(ram,true);
  cheats_frame(ram);
  g_hm_expand_farm = g_cfg.farm_expansion;
  livestock_plot_frame(ram);
  mountain_path_cheat(ram);
  if (g_cfg.tool_level) set_tool_level(ram,g_cfg.tool_level);
  qol_frame(ram);
  endless_frame(ram);
  seeds_frame(ram);
  wife_frame(ram);
  goddess_frame();
  goddess_married_tick(ram);
  suitors_frame();
  if (g_ppu) {
    ws_frame();
    /* Door transitions select the destination before fading out the old map. */
    g_ppu->farmStoneWalls = 0;
    if (g_cfg.restored_stone_walls && (s_pic_key & 255) < 4) {
      if (hm_rd16(ram, HM_FLAGS_64) & 0x0080) g_ppu->farmStoneWalls |= kRestoredHouseWall;
      if (hm_livestock_expanded(ram)) g_ppu->farmStoneWalls |= kRestoredBarnWall;
    }
    paint_frame(ram, (uint8_t)s_pic_key);
    fence_picture(ram, (uint8_t)s_pic_key);
    brown_egg_nests(ram, (uint8_t)s_pic_key);
    crops_frame();
  }
}
