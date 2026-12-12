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
#include "native.h"
#include "config.h"
#include "mods.h"
#include "ui.h"
#include "host.h"
#include "i18n.h"
#include "wife.h"
#include "pause.h"
#include "touch.h"
#include "launcher.h"
#include "goddess.h"
#include "suitors.h"

extern Ppu *g_ppu;

static void grow_horse(uint8_t *ram)
{
  if (!(hm_rd16(ram,HM_FLAGS_68)&0x0100) || (hm_rd16(ram,HM_GAME_STATE)&0x0010)) return;
  bool foal = ram[HM_HORSE_AGE] != 0x15;
  ram[HM_HORSE_AGE] = 0x15;
  hm_wr16(ram,HM_FLAGS_64,hm_rd16(ram,HM_FLAGS_64)|0x0100);  /* saddlebags delivered */
  uint8_t *slot = ram + HM_HORSE_EVENT_SLOT;
  if (!foal || !hm_pet_on_map(ram,true) || !(slot[SLOT_IN_USE]&1) || !(slot[SLOT_FLAGS]&1)) return;
  int x = hm_rd16(slot,SLOT_X), y = hm_rd16(slot,SLOT_Y);
  HmRegs r = { .db = 0x7e, .a = 0x17 };
  hm_FreeEventSlot(ram,&r);
  r.a = 0x17; r.x = 0; r.y = 0x10;
  hm_StartEventScriptLong(ram,&r);
  hm_wr16(slot,SLOT_X,x);
  hm_wr16(slot,SLOT_Y,y);
  ram[HM_HORSE_TIMER] = 0;
}

/* ── Cheats (hm_cheats.c) ────────────────────────────────────────────── */
static void cheats_frame(uint8_t *ram)
{
  const Config *c = &g_cfg;
  bool loaded=hm_diary_loaded(ram);
  g_hm_freeze_clock=loaded && c->freeze_clock;
  g_hm_walk_walls=loaded && c->walls;
  g_hm_early_horse=loaded && c->early_horse;
  if (!loaded) return;
  if (c->grown_horse && ram[HM_INPUT_STATE]==1 && ram[HM_MAP_ID]<HM_MAP_FIRST_PICTURE) grow_horse(ram);
  if (c->money && hm_rd24(ram, HM_MONEY) != HM_MONEY_MAX) hm_wr24(ram, HM_MONEY, HM_MONEY_MAX);
  if (c->stamina && ram[HM_CURRENT_STAMINA] < ram[HM_MAX_STAMINA]) ram[HM_CURRENT_STAMINA] = ram[HM_MAX_STAMINA];
  if (c->stock) {
    if (hm_rd16(ram, HM_STORED_WOOD) < HM_STOCK_MAX) hm_wr16(ram, HM_STORED_WOOD, HM_STOCK_MAX);
    if (hm_rd16(ram, HM_STORED_GRASS) < HM_STOCK_MAX) hm_wr16(ram, HM_STORED_GRASS, HM_STOCK_MAX);
  }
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
static struct { unsigned phase; bool have_expect; uint8_t expect; } s_qol;

static void qol_frame(uint8_t *ram)
{
  /* fast text: what the game itself does while A is held ($84:CF38) */
  if (g_cfg.fast_text && ram[HM_TEXT_TICK] < 4) ram[HM_TEXT_TICK] = 4;
  /* longer days: UpdateTime adds 1 to the seconds every frame the clock
   * runs; to cancel the next tick, take 1 off now (only after a frame the
   * game ticked: when it stops calling UpdateTime nothing piles up). 0 - 1
   * is 255, which the game's 8-bit INC turns back into 0 with no minute
   * passing (it compares for 60). */
  if (g_hm_freeze_clock) s_qol.have_expect=false;
  else if (g_cfg.day_length) {
    static const unsigned allow[5] = { 1, 2, 1, 1, 1 }, period[5] = { 1, 3, 2, 3, 4 };
    int f = g_cfg.day_length;
    if (!hm_diary_loaded(ram) || (hm_rd16(ram, HM_TIME_RUNNING) & 3) != 1) {
      s_qol.have_expect = false;
    } else {
      uint8_t cur = ram[HM_SECONDS];
      if (s_qol.have_expect && cur != s_qol.expect) {
        s_qol.phase = (s_qol.phase + 1) % period[f];
        if (s_qol.phase >= allow[f]) ram[HM_SECONDS] = (uint8_t)(cur - 1);
      }
      s_qol.expect = ram[HM_SECONDS];
      s_qol.have_expect = true;
    }
  }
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
  if (tx < 0 || ty < 0 || tx >= 64 || ty >= 64) return 0;
  return g_ram[HM_MAP_TILES + ty * 64 + tx];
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
  int task, tx, ty, stage, frames, still, lastx, lasty, axis_only, press_left;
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
  return true;
}
static void player_tile(int *x, int *y) { *x = hm_rd16(g_ram, HM_PLAYER_X) >> 4; *y = hm_rd16(g_ram, HM_PLAYER_Y) >> 4; }
static int iabs(int v) { return v < 0 ? -v : v; }
static bool next_to(int ax, int ay, int bx, int by) { return iabs(ax - bx) + iabs(ay - by) == 1; }
/* toward the middle of tile (tx, ty): the arrows to hold, 0 there */
static uint16_t steer(int tx, int ty)
{
  int px = hm_rd16(g_ram, HM_PLAYER_X), py = hm_rd16(g_ram, HM_PLAYER_Y);
  int dx = tx * 16 + 8 - px, dy = ty * 16 + 8 - py;
  uint16_t m = 0;
  if (dx > 2) m |= B_RIGHT; else if (dx < -2) m |= B_LEFT;
  if (dy > 2) m |= B_DOWN; else if (dy < -2) m |= B_UP;
  /* stuck on something: one axis at a time, the other first */
  if (s_mouse.axis_only == 1 && (m & (B_UP | B_DOWN))) m &= (uint16_t)(B_UP | B_DOWN);
  else if (s_mouse.axis_only == 2 && (m & (B_LEFT | B_RIGHT))) m &= (uint16_t)(B_LEFT | B_RIGHT);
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
static void mouse_task(int task, int tx, int ty)
{
  s_mouse.task = task; s_mouse.tx = tx; s_mouse.ty = ty;
  s_mouse.stage = 0; s_mouse.frames = 0; s_mouse.still = 0; s_mouse.axis_only = 0;
  s_mouse.lastx = s_mouse.lasty = -1;
}
void mods_walk_to(int fx,int fy)
{
  if (!g_cfg.context_buttons || !g_cfg.touch_walk || !mouse_controls_player()) return;
  int tx,ty;
  s_mouse.fx=fx; s_mouse.fy=fy;
  s_mouse.click=0; s_mouse.follow=s_mouse.left_held=false;
  if (mouse_tile(&tx,&ty)) mouse_task(MT_WALK,tx,ty);
}
/* the tile next to (tx, ty) closest to the player */
static void beside(int tx, int ty, int *bx, int *by)
{
  static const int d[4][2] = { { 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 } };
  int px = hm_rd16(g_ram, HM_PLAYER_X), py = hm_rd16(g_ram, HM_PLAYER_Y), best = 1 << 30;
  for (int i = 0; i < 4; i++) {
    int x = tx + d[i][0], y = ty + d[i][1];
    int e = iabs(x * 16 + 8 - px) + iabs(y * 16 + 8 - py);
    if (e < best) { best = e; *bx = x; *by = y; }
  }
}
uint16_t mods_mouse_pad(uint16_t pad)
{
  if (!g_cfg.mouse && !(g_cfg.touch_walk && g_cfg.context_buttons && s_mouse.task==MT_WALK)) { s_mouse.task = MT_NONE; s_mouse.click = 0; return pad; }
  int click = s_mouse.click; s_mouse.click = 0;
  if (s_mouse.press_left > 0) {                  /* a button being pressed */
    s_mouse.press_left--;
    return pad | s_mouse.press;
  }
  if (pad & (B_UP | B_DOWN | B_LEFT | B_RIGHT)) { s_mouse.task = MT_NONE; s_mouse.follow = false; return pad; }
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
      (tx != s_mouse.tx || ty != s_mouse.ty)) { s_mouse.tx = tx; s_mouse.ty = ty; s_mouse.still = 0; s_mouse.axis_only = 0; }
  if (s_mouse.task == MT_NONE) return pad;

  uint16_t action = g_ram[HM_PLAYER_ACTION];
  if (++s_mouse.frames > 60 * 8) { s_mouse.task = MT_NONE; return pad; }   /* never forever */
  /* where to stand */
  int gx = s_mouse.tx, gy = s_mouse.ty;
  bool there;
  if (s_mouse.task == MT_WALK) there = false;
  else if ((ptx == gx && pty == gy) || next_to(ptx, pty, gx, gy)) there = true;
  else { beside(gx, gy, &gx, &gy); there = false; }
  if (!there) {
    uint16_t m = steer(gx, gy);
    if (!m) {                                   /* arrived */
      if (s_mouse.task == MT_WALK) { if (!s_mouse.left_held) s_mouse.task = MT_NONE; return pad; }
      return pad;                               /* next frame: turn and act */
    }
    int px = hm_rd16(g_ram, HM_PLAYER_X), py = hm_rd16(g_ram, HM_PLAYER_Y);
    if (px == s_mouse.lastx && py == s_mouse.lasty && action != 0x0A) {
      if (++s_mouse.still == 10) s_mouse.axis_only = s_mouse.axis_only == 1 ? 2 : 1;
      if (s_mouse.still >= 40) { s_mouse.task = MT_NONE; return pad; }   /* blocked: give up */
    } else { s_mouse.still = 0; }
    s_mouse.lastx = px; s_mouse.lasty = py;
    return pad | m;
  }
  /* next to the tile (or on it): turn to it, then the button */
  if (action != 0 && action != 1 && action != 2) return pad;     /* busy: wait */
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

static void upgrade_gold_tools(uint8_t *ram)
{
  int action = hm_rd16(ram,HM_PLAYER_ACTION);
  /* Reentering the shed loads its shelf objects from the updated inventory. */
  if (ram[HM_INPUT_STATE]!=1 || ram[HM_MAP_ID]==0x26 || ram[HM_MAP_ID]>=HM_MAP_FIRST_PICTURE ||
      (action>2 && action!=9) || !hm_diary_loaded(ram)) return;
  static const uint8_t plain[] = {1,2,3,4,0x10};
  bool compact = false;
  for (int i=0;i<5;i++) {
    uint8_t gold = 0x11+i;
    uint8_t *equipped[] = {ram+HM_TOOL_SELECTED,ram+HM_TOOL_BACKPACK};
    bool found = false;
    for (int j=0;j<2;j++) {
      if (*equipped[j]!=plain[i] && *equipped[j]!=gold) continue;
      *equipped[j] = found ? 0 : gold;
      found = true;
    }
    for (int j=0;j<9;j++) {
      if (g_hm_bag[j]!=(0x80|plain[i]) && g_hm_bag[j]!=(0x80|gold)) continue;
      g_hm_bag[j] = found ? 0 : (0x80|gold);
      compact |= found;
      found = true;
    }
    if (i==4) ram[HM_SHED_ITEMS+1] &= 0x7f;
    else ram[HM_SHED_ITEMS] &= ~(1u<<i);
    if (found) ram[HM_SHED_ITEMS+2] &= ~(1u<<i);
    else ram[HM_SHED_ITEMS+2] |= 1u<<i;
  }
  if (compact) bag_counts_fix();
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
static bool sellable(uint8_t it) { return !(it & 0x80) && hm_bus_rd8(g_ram, hm_rom_at(0x819FDE) + 2u * it + 1) != 0; }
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
#define EVENT_SLOTS 0x0B586u            /* $7E:B586 + $40 x n */
static struct { bool prev, swallow; uint16_t hand; } s_feed;   /* hand: the troughs' bits of the cows fed by hand today */
uint16_t mods_hand_fed(void) { return s_feed.hand; }
/* the night's meal (src/day.c): the cows fed by hand ate, as from their troughs */
static void night_cows(uint8_t *ram, bool done)
{
  if (!done) hm_wr16(ram, HM_COW_TROUGHS, hm_rd16(ram, HM_COW_TROUGHS) | s_feed.hand);
  else s_feed.hand = 0;
}
void mods_feed_saveload(SaveLoadInfo *i) { i->func(i, &s_feed.hand, sizeof s_feed.hand); }
/* the cow in front of the player in the barn, or -1 */
static int cow_in_front(void)
{
  static const int d[4][2] = { { 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 } };   /* down, up, right, left */
  unsigned f = hm_rd16(g_ram, HM_PLAYER_DIRECTION) & 3;
  int px = hm_rd16(g_ram, HM_PLAYER_X), py = hm_rd16(g_ram, HM_PLAYER_Y);
  int best = -1, best_e = 1 << 30;
  for (int i = 0; i < 12; i++) {
    const uint8_t *c = &g_ram[HM_COW_DATA + 16 * i];
    if (!(c[0] & 0x01) || c[2] != 0x27) continue;
    const uint8_t *o = &g_ram[EVENT_SLOTS + 0x40 * (0x18 + i)];
    if (!o[SLOT_IN_USE]) continue;
    int dx = (o[SLOT_X] | o[SLOT_X + 1] << 8) - px, dy = (o[SLOT_Y] | o[SLOT_Y + 1] << 8) - py;
    int ahead = dx * d[f][0] + dy * d[f][1], side = iabs(d[f][0] ? dy : dx);
    if (ahead < 4 || ahead > 40 || side > 14) continue;
    if (ahead + side < best_e) { best_e = ahead + side; best = i; }
  }
  return best;
}
static bool hand_feed(void)
{
  int i = cow_in_front();
  if (i < 0) return false;
  const uint8_t *c = &g_ram[HM_COW_DATA + 16 * i];
  if (!(c[0] & 0x08)) { host_toast(T("Only grown cows eat fodder.")); return true; }
  int n = (c[0] & 0x40) ? 12 : i;
  uint16_t bit = hm_bus_rd16(g_ram, hm_rom_at(0x82A571) + 2u * n);   /* FEED_BOX_BITS */
  if (hm_rd16(g_ram, HM_COW_TROUGHS) & bit) { host_toast(T("Her trough is already full.")); return true; }
  if (s_feed.hand & bit) { host_toast(T("She has already eaten today.")); return true; }
  uint8_t *o = held_object(0x1A);
  if (!o) return false;
  o[2] = 8;                                   /* out of the hands, as into the bag */
  s_feed.hand |= bit;
  char t[96]; snprintf(t, sizeof t, T("Cow %d eats it from your hand."), i + 1);
  host_toast(t);
  return true;
}
uint16_t mods_feed_pad(uint16_t pad)
{
  g_hm_night_cows = night_cows;               /* always: what was fed by hand counts, the option on or off */
  bool a = pad & B_A, press = a && !s_feed.prev;
  s_feed.prev = a;
  if (s_feed.swallow) {
    if (a) return (uint16_t)(pad & ~B_A);
    s_feed.swallow = false;
  }
  if (!press || !g_cfg.hand_feed || !hm_diary_loaded(g_ram) || g_ram[HM_MAP_ID] != 0x27 ||
      g_ram[HM_INPUT_STATE] != 1 || !holding() || g_ram[HM_ITEM_ON_HAND] != 0x1A || player_action() > 2) return pad;
  if (!hand_feed()) return pad;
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
static bool draw_sprite(uint16_t sprite, bool flip, uint32_t *out, int w, int h, const uint8_t *day_palette)
{
  enum { CW = 64 };                       /* a canvas big enough for any frame */
  static uint32_t c[CW * CW];
  memset(out, 0, (size_t)w * h * sizeof *out);
  memset(c, 0, sizeof c);
  uint32_t table = hm_rom_at(sprite >= 0x262 ? 0x878080u : 0x868080u), bank = table & 0xFF0000u;   /* src/objects.c's */
  uint16_t number = sprite >= 0x262 ? (uint16_t)(sprite - 0x262) : sprite;
  uint16_t entry = hm_bus_rd16(g_ram, table + 2u * number);
  uint32_t pl = bank | hm_bus_rd16(g_ram, bank | entry);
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
    for (int y = 0; y < 16; y++)
      for (int x = 0; x < 16; x++) {
        int sx = hf ? 15 - x : x, sy = vf ? 15 - y : y;
        uint32_t t = src + (sx >= 8 ? 0x20 : 0) + (sy >= 8 ? 0x200 : 0);
        int r = sy & 7, b = 7 - (sx & 7);
        uint8_t p0 = hm_bus_rd8(g_ram, t + 2u * r), p1 = hm_bus_rd8(g_ram, t + 2u * r + 1);
        uint8_t p2 = hm_bus_rd8(g_ram, t + 16 + 2u * r), p3 = hm_bus_rd8(g_ram, t + 17 + 2u * r);
        int ci = ((p0 >> b) & 1) | ((p1 >> b) & 1) << 1 | ((p2 >> b) & 1) << 2 | ((p3 >> b) & 1) << 3;
        int X = ox + x, Y = oy + y;
        if (!ci || X < 0 || Y < 0 || X >= CW || Y >= CW) continue;
        c[Y * CW + X] = snes_rgb((uint16_t)(cg[2 * ci] | cg[2 * ci + 1] << 8));
        if (X < x0) x0 = X; if (X > x1) x1 = X; if (Y < y0) y0 = Y; if (Y > y1) y1 = Y;
      }
  }
  if (x1 < 0) return false;
  int dx = (w - (x1 - x0 + 1)) / 2 - x0, dy = (h - (y1 - y0 + 1)) / 2 - y0;   /* centred */
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      int X = x + dx, Y = y + dy;
      if (X >= 0 && Y >= 0 && X < w && Y < h && c[y * CW + x]) out[Y * w + X] = c[y * CW + x];
    }
  return true;
}
bool mods_sprite(uint16_t sprite, bool flip, uint32_t *out, int w, int h)
{
  return draw_sprite(sprite, flip, out, w, h, NULL);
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
  if (!draw_sprite(sprite, false, pixels, FRAME, FRAME, palette)) return false;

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

bool mods_item_sprite(uint8_t it, int kase, uint32_t out[256])
{
  memset(out, 0, 256 * sizeof *out);
  if (it == 0 || it > 0x5A) return false;
  uint32_t list = hm_bus_rd16(g_ram, hm_rom_at(0x8196AF) + it * 3u) | (uint32_t)hm_bus_rd8(g_ram, hm_rom_at(0x8196AF) + it * 3u + 2) << 16;
  uint16_t sprite = hm_bus_rd16(g_ram, list + 3u * kase);
  bool flip = hm_bus_rd8(g_ram, list + 3u * kase + 2) & 1;
  return sprite && mods_sprite(sprite, flip, out, 16, 16);
}

/* a picture of an item in the bag, 16 x 16: its own sprite, or, if it has
 * none, a little drawing (12 x 12, centred) */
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

void mods_rom_badge(int width,bool focused)
{
  int cx=width-TITLE_INSET, cy=TITLE_INSET;
  ui_badge(cx,cy,C_WOOD_EDGE,C_PAPER);
  static const char globe[][16]={
    ".....#####.....","...##..#..##...","..#..#.#.#..#..",".#...#.#.#...#.",
    ".#############.","#...#..#..#...#","#...#..#..#...#","###############",
    "#...#..#..#...#","#...#..#..#...#",".#############.",".#...#.#.#...#.",
    "..#..#.#.#..#..","...##..#..##...",".....#####....."
  };
  for (int y=0;y<15;y++) for (int x=0;x<15;x++)
    if (globe[y][x]=='#') ui_px(cx+x-7,cy+y-7,C_WOOD_EDGE);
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
      if (y<114 || y>=138 || local<32 || local>=224) return 0;
      hm_queue_diary_touch(7,local<128 ? 2 : 3);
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
  if (focused) ui_hand(cx-21,TITLE_BUTTON_Y-3);
  if (back) {
    for (int y=0;y<8;y++) for (int x=0;x<8;x++)
      if (arrow[y][x]=='#') ui_rect(cx-8+2*x,TITLE_BUTTON_Y-8+2*y,2,2,C_WOOD_EDGE);
    return;
  }
  static uint32_t gear[18][18];
  if (!gear[0][0]) {
    for (int y=0;y<18;y++) for (int x=0;x<18;x++) {
      int ink=0;
      for (int sy=0;sy<4;sy++) for (int sx=0;sx<4;sx++) {
        double dx=x-9+(sx+0.5)/4, dy=y-9+(sy+0.5)/4;
        double r=dx*dx+dy*dy;
        if (r>=8 && (r<41 || (r<67 && cos(8*atan2(dy,dx))>0.05))) ink++;
      }
      uint32_t color=0;
      for (int shift=0;shift<=16;shift+=8)
        color|=(((((C_WOOD_EDGE>>shift)&255)*ink+((C_PAPER>>shift)&255)*(16-ink))/16)<<shift);
      gear[y][x]=UI_RGB(color);
    }
  }
  for (int y=0;y<18;y++) for (int x=0;x<18;x++)
    if (gear[y][x]!=C_PAPER) ui_px(cx+x-9,TITLE_BUTTON_Y+y-9,gear[y][x]);
}

bool mods_hud(uint32_t *px, int w)
{
  bool diary = diary_screen();
  if (diary || title_menu_active()) {
    if (px) {
      ui_target(px,w,224);
      if (diary && hm_overwrite_choice) {
        int x=(w-224)/2;
        ui_frame(x,82,224,62,C_PAPER);
        ui_text_c(UI_BODY,w/2,106,T("Overwrite this diary?"),C_INK);
        for (int i=0;i<2;i++) {
          int bx=w/2-96+i*96;
          ui_frame(bx,114,96,24,hm_overwrite_choice==i+1 ? C_PAPER_DARK : C_PAPER);
          ui_text_c(UI_SMALL,bx+48,130,i ? T("Continue") : T("Back"),C_INK);
        }
      } else {
        mods_title_badge(TITLE_INSET,false,title_focus==1);
        if (mods_title_rom_available()) mods_rom_badge(w,title_focus==2);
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
static void ws_frame(void)
{
  int l = 0, r = 0;
  if (g_cfg.widescreen && g_ram[HM_MAP_ID] < HM_MAP_FIRST_PICTURE) {
    int cl = hm_rd16(g_ram, HM_CAM_MIN_X), cr = hm_rd16(g_ram, HM_CAM_MAX_X);
    int cam = hm_rd16(g_ram, HM_CAM_X);
    if (cr >= cl) {
      /* the camera the picture chip draws with (its 10-bit scroll, next to
       * the game's own): the smaller margin wins */
      int hs = g_ppu->hScroll[0] & 0x3ff;
      int pc = (cam & ~0x3ff) | hs;
      if (pc - cam > 512) pc -= 1024;
      else if (cam - pc > 512) pc += 1024;
      int budget = mods_ws_budget();
      int available_left = iclamp(imin(cam - cl, pc - cl), 0, WS_BUDGET);
      int available_right = iclamp(imin(cr - cam, cr - pc), 0, WS_BUDGET);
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
  if (dark || ws_fixed_road()) s_show_fixed_road = ws_fixed_road();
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
  if (entering_names && !dark) {
    l = s_ws_l; r = s_ws_r;
  } else if (!start && was_start && (s_pic_key & 255) != 0x5F && (l < s_ws_l || r < s_ws_r) && !dark && hold < 120) {
    l = s_ws_l; r = s_ws_r; hold++;
  } else {
    hold = 0;
    was_start = start;
  }
  /* A mode change during a fade must not retain wider old margins. */
  int budget = mods_ws_budget();
  l = imin(l, 2 * budget - imin(r, budget));
  r = imin(r, 2 * budget - l);
  s_ws_l = l; s_ws_r = r;
  unsigned stride = hm_rd16(g_ram, 0x1a); /* LoadMap's BG1 row length */
  g_ppu->worldMap = (l || r) && g_ram[HM_MAP_ID] < HM_MAP_FIRST_PICTURE &&
                    (stride == 64 || stride == 128 || stride == 256)
                    ? g_ram + 0x2000 : NULL;
  g_ppu->worldMapRowBytes = stride;
  /* The old BG3 can still be visible after the input state and map change.
   * Carry its centering through the fade into the name screen. */
  static bool dialogue_centered;
  if (dark || g_ram[HM_MAP_ID] != 0x5F || g_ram[HM_INPUT_STATE] == 5)
    dialogue_centered = !dark && g_ram[HM_MAP_ID] != 0x5F &&
        ((hm_rd16(g_ram, HM_FLAGS_5A) & 0x4000) || (g_cfg.zoom && mods_shows_game_map()));
  g_ppu->dialogueOffset = dialogue_centered ? -mods_ws_offset(l, r) : 0;
  g_ppu->summitSlopes = s_show_summit;
  g_ppu->roadEdgeTiles = s_show_fixed_road;
  if (dark || ws_fixed_road())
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

/* BG1 streams the map's 8px tiles into four 32x32 screens in VRAM. */
static int bg1_vram_tile(int x, int y)
{
  return 0x6000 + ((x & 32) ? 0x400 : 0) + ((y & 32) ? 0x800 : 0) +
         (y & 31) * 32 + (x & 31);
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

int mods_clear_farm(void)
{
  int map = g_ram[HM_MAP_ID];
  if (!hm_diary_loaded(g_ram) || g_ram[HM_INPUT_STATE] != 1 || s_pic_key != (0x100 | map) ||
      (hm_rd16(g_ram, HM_GAME_STATE) & 0x0080)) return -1;
  bool live = map < 4;
  if (live && (!g_ppu || g_ram[HM_MAP_WIDTH] != 4 || PPU_bgTilemapAdr(g_ppu, 0) != 0x6000)) return -1;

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
  g_hm_year_suffix = g_cfg.endless ? year_suffix : NULL;
  if (!g_cfg.endless) { memset(&s_end, 0, sizeof s_end); g_hm_no_ending = 0; return; }
  if (!in_window(r)) { memset(&s_end, 0, sizeof s_end); g_hm_no_ending = 0; return; }
  uint16_t f = (uint16_t)(r[HM_FLAGS_5E] | r[HM_FLAGS_5E + 1] << 8);
  if (s_end.phase == 0) {
    if (r[HM_DAY] == 30 && !(f & 0x0002) && !s_end.have) s_end.skip = true;   /* a diary of the last night */
    if ((f & 0x0002) && s_end.have && !s_end.skip) { s_end.phase = 1; s_end.settle = 0; }
  } else {
    bool final_scene = r[HM_MAP_ID] == ENDING_MAP && (f & 0x8000) && (r[HM_TIME_RUNNING] & 1);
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

typedef struct { int remaining,map,x,y,still; bool whistle,horizontal; } PetCall;
static PetCall pet_calls[2];

/* The horse takes a two-pixel grid so it can line up with narrow gaps.
 * The dog keeps its four-pixel detours after direct pursuit gets blocked. */
enum { DOG_STRIDE=4, HORSE_STRIDE=2, PET_GRID=1024/HORSE_STRIDE, PET_CELLS=PET_GRID*PET_GRID };
static const int pet_dx[4]={0,0,1,-1}, pet_dy[4]={1,-1,0,0};
typedef struct {
  uint8_t steps[PET_CELLS];
  int count, target_x, target_y, owner_x, owner_y, last_dir, retry;
  bool detour, reached;
} PetPath;
static PetPath pet_paths[2];

static bool pet_point_blocked(const uint8_t *ram,const uint8_t *props,int columns,int x,int y)
{
  uint8_t tile=ram[HM_MAP_TILES+(y>>4)*columns+(x>>4)], p=props[tile];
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

static void pet_find_path(PetPath *path,uint8_t *ram,int x,int y,int px,int py,int blocked,bool horse)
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
  if (x>=width || y>=height || px>=width || py>=height) return;
  int stride=horse ? HORSE_STRIDE : DOG_STRIDE, grid=width/stride;
  memset(visited,0,(size_t)grid*((height+stride-1)/stride));
  int root=(y/stride)*grid+x/stride, closest=root;
  int best=(x-px)*(x-px)+(y-py)*(y-py);
  visited[root]=5;
  queue[0]=(uint32_t)root;
  for (int read=0,end=1;read<end;read++) {
    int cell=queue[read];
    int cx=(cell%grid)*stride+(x%stride);
    int cy=(cell/grid)*stride+(y%stride);
    if (horse ? horse_near_owner(ram,props,width/16,cx,cy,px,py) : abs(cx-px)<=13 && abs(cy-py)<=13) {
      closest=cell;
      path->reached=true;
      break;
    }
    if (horse) {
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
            (horse && abs(sx-px)<=12 && abs(sy-py)<=12) ||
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
    if (!horse) hm_reset_dog_display();
    return;
  }
  int x=hm_rd16(slot,SLOT_X), y=hm_rd16(slot,SLOT_Y);
  if (start) {
    path->detour=false; path->retry=0; path->last_dir=0;
    *whistle_state=1;
    call->map=map;
    call->remaining=900;
    call->still=0;
    call->horizontal=abs((int)hm_rd16(ram,HM_PLAYER_X)-x)>abs((int)hm_rd16(ram,HM_PLAYER_Y)-y);
  }
  if (!call->remaining || call->map!=map) { call->remaining=0; if (!horse) hm_reset_dog_display(); return; }
  int dx=(int)hm_rd16(ram,HM_PLAYER_X)-x, dy=(int)hm_rd16(ram,HM_PLAYER_Y)-y;
  if (!horse && abs(dx)<=13 && abs(dy)<=13) { call->remaining=0; return; }
  int visible_x=horse ? x : hm_crossroads_display_x(x,-1)+hm_dog_display_offset(x);
  call->still=(call->x==visible_x && call->y==y) ? call->still+1 : 0;
  call->x=visible_x;
  call->y=y;
  call->remaining--;
  int px=x+dx, py=y+dy;
  bool stalled=call->still>=5 && path->last_dir;
  if ((horse && start) || stalled || (path->detour && (abs(px-path->owner_x)>8 || abs(py-path->owner_y)>8))) {
    path->detour=true;
    pet_find_path(path,ram,x,y,px,py,stalled ? path->last_dir : 0,horse);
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
        pet_find_path(path,ram,x,y,px,py,0,horse);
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
    else *motion=16;
  } else {
    if (abs(dx)<=12) call->horizontal=false;
    else if (abs(dy)<=12) call->horizontal=true;
    *motion=call->horizontal ? (dx>0 ? 4 : 8) : (dy>0 ? 1 : 2);
  }
  path->last_dir=*motion==16 ? 0 : *motion;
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
  i->func(i, g_hm_suitor, sizeof g_hm_suitor);
  i->func(i, &g_hm_suitor_events, sizeof g_hm_suitor_events);
  i->func(i, &g_hm_suitor_wed, sizeof g_hm_suitor_wed);
  i->func(i, &g_hm_goddess_hearts, sizeof g_hm_goddess_hearts);
  i->func(i, &g_hm_goddess_day, sizeof g_hm_goddess_day);
  i->func(i, &g_hm_goddess_flags, sizeof g_hm_goddess_flags);
  i->func(i, &g_hm_wife_until, sizeof g_hm_wife_until);
  suitors_saveload(i);
}
void mods_state_loaded(bool kept, bool bag, bool counts, bool fed)
{
  suitors_state_loaded(kept);
  bag_state_loaded(bag, counts);
  if (!fed) s_feed.hand = 0;                 /* a state from before: none fed by hand */
  s_feed.prev = s_feed.swallow = false;
}

void mods_reset(void)
{
  s_ws_l = s_ws_r = 0; s_pic_key = -1; s_show_fixed_road = s_show_summit = false;
  mods_reset_dog_call();
  wife_reset();
  g_hm_freeze_clock=g_hm_walk_walls=g_hm_early_horse=g_hm_open_mountain_path=g_hm_wake_day=0;
  goddess_reset();
  suitors_reset();
  mods_bag_select(-1);                  /* no place marked in the bag */
  memset(&s_feed, 0, sizeof s_feed);    /* no cow fed by hand */
  memset(&s_qol, 0, sizeof s_qol);
  memset(&s_end, 0, sizeof s_end);
  g_hm_no_ending = 0;
  memset(s_sway, 0, sizeof s_sway);
  s_crops.last_tx = s_crops.last_ty = -1;
  if (g_ppu) crops_hide();
  g_hm_oam_right = 0x0100; g_hm_oam_left = 0xFFF0;
}

static int entry_delay;
bool mods_controls_waiting(void) { return entry_delay>0; }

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
  mountain_path_cheat(ram);
  if (g_cfg.gold_tools) upgrade_gold_tools(ram);
  qol_frame(ram);
  endless_frame(ram);
  seeds_frame(ram);
  wife_frame(ram);
  goddess_frame();
  goddess_married_tick(ram);
  suitors_frame();
  if (g_ppu) { ws_frame(); crops_frame(); }
}
