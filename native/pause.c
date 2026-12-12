/*
 * pause.c — a Harvest Moon 64-style pause menu, for the native build.
 *
 * Ported from the recompilation (HarvestMoonSNESRecomp, hm_pause.c). Opened
 * with M on the keyboard or the right stick's click (R3), neither of which a
 * SNES pad has, so no game button is taken. The game stands still at a
 * frame's end while it is open (the host's loop, main.c), so reading and
 * writing WRAM here is as safe as the game's own code between frames; the
 * music keeps playing (the sound chip runs on its own).
 *
 * Drawn at the console's resolution, 256x224, so its pixels are the game's
 * size: a checkered floor, wooden frames with parchment inside, pixel type
 * and 16x16 item icons (ui.c). The girls' faces are the game's own sprites,
 * read from your ROM when the menu opens (kFaces); the Goddess is a sixth.
 * With the male suitors on, up and down on the hearts page show theirs.
 *
 * Pages (L / R):
 *   Tools   the hand and backpack at the top, the tool shed as a grid.
 *           Equip, swap and put away follow the game's own shed routine
 *           TakeToolFromShelf and the tool table at $81:BE0F (hm_ram.h).
 *   Hearts  the five girls' affection ($7F1F1F.., 0..999).
 *   Farm    money, shipping, stock, cows, happiness, tomorrow's weather.
 * With mouse controls on, the mouse works here too (pause_mouse).
 */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#include "hm_decomp.h"
#include "hm_ram.h"
#include "hm_vars.h"
#include "native.h"
#include "ui.h"
#include "i18n.h"
#include "pause.h"
#include "goddess.h"
#include "suitors.h"
#include "config.h"
#include "mods.h"
#include "wife.h"
#include "touch.h"
#include "host.h"

enum { GRID_COLS = 8, GRID_ROWS = 3, LW = 256, LH = 224 };

static struct {
  bool open;
  bool moving;
  int source;
  bool tool_preview;
  int tab;               /* 0 tools, 1 hearts, 2 farm, 3 the crop bag (when on) */
  int an, ar, ac;        /* animals: the section (0 cows, 1 chickens), its row and column */
  int cx, cy;            /* tools cursor: cy -1 = the top slots (cx 0 hand, 1 bag) */
  char message[96];      /* the tools page's feedback line */
  bool live;             /* drawn for a second screen while the game goes on */
  int page;              /* hearts: 0 the girls, 1 the suitors (when on) */
} s;

/* ── Game data ───────────────────────────────────────────────────────── */
typedef struct { uint8_t id; const char *name; } ToolName;
/* ids are the game's own item numbers (hm_ram.h, $0921); this order is the
 * grid's. */
static const ToolName kTools[] = {
  {0x01, "Sickle"}, {0x02, "Hoe"}, {0x03, "Hammer"}, {0x04, "Ax"},
  {0x10, "Watering Can"}, {0x0E, "Milker"}, {0x0F, "Brush"}, {0x0B, "Bell"},
  {0x05, "Corn Seeds"}, {0x06, "Tomato Seeds"}, {0x07, "Potato Seeds"}, {0x08, "Turnip Seeds"},
  {0x0C, "Grass Seeds"}, {0x09, "Cow Medicine"}, {0x0A, "Miracle Potion"}, {0x0D, "Paint"},
  {0x11, "Gold Sickle"}, {0x12, "Gold Hoe"}, {0x13, "Gold Hammer"}, {0x14, "Gold Ax"},
  {0x15, "Sprinkler"}, {0x16, "Magic Beans"}, {0x17, "Blue Diamond"}, {0x18, "Blue Feather"},
};
enum { NTOOLS = sizeof kTools / sizeof kTools[0] };

const char *tool_name(uint8_t id)
{
  if (id == 0) return T("(nothing)");
  if (id == 0x19) return T("Chicken Feed");
  if (id == 0x1A) return T("Cow Feed");
  if (id == 0x18 && goddess_golden_feather()) return T("Golden Feather");   /* the Goddess's (goddess.c) */
  for (int i = 0; i < NTOOLS; i++) if (kTools[i].id == id) return T(kTools[i].name);
  return "?";
}
/* a seed bag's bags (0: not a seed bag) */
static unsigned bag_count_of(uint8_t id)
{
  int k = id >= 0x05 && id <= 0x08 ? id - 0x04 : id == 0x0C ? 0 : -1;
  return k < 0 ? 0 : g_ram[HM_SEEDS_GRASS_N + k];
}
/* a little dark label with a number, its bottom-right corner at (rx, by) */
static void count_badge(int rx, int by, unsigned n)
{
  char c[12]; snprintf(c, sizeof c, "%u", n);
  int w = ui_text_w(UI_SMALL, c) + 4;
  ui_rect(rx - w, by - 8, w, 8, C_WOOD_EDGE);
  ui_text(UI_SMALL, rx - w + 2, by - 1, c, C_CREAM);
}
/* a seed bag's count: bags; with "one seed at a time", the seeds left */
static unsigned item_count(uint8_t id)
{
  int k = id >= 0x05 && id <= 0x08 ? id - 0x04 : id == 0x0C ? 0 : -1;   /* grass, corn .. turnip */
  if (k < 0) return 0;
  unsigned bags = g_ram[HM_SEEDS_GRASS_N + k];
  if (g_cfg.single_seed && bags) return bags * 9u - g_hm_seeds_used[k];
  return bags;
}
/* The shed slot of an item: DATA16_81BE0F, bytes 6 (row) and 7 (mask) of
 * each 8-byte entry. Read from the ROM so it can never disagree with it. */
static bool shed_slot(uint8_t id, int *row, uint8_t *mask)
{
  if (id == 0 || id > 0x1A || !g_rom) return false;
  const uint8_t *e = g_rom + hm_rom_file(0xBE0F) + id * 8;   /* $81:BE0F, LoROM file offset */
  *row = e[6]; *mask = e[7];
  return *mask != 0;
}
static bool in_shed(uint8_t id)
{
  int row; uint8_t mask;
  return shed_slot(id, &row, &mask) && (g_ram[HM_SHED_ITEMS + row] & mask);
}
static void set_in_shed(uint8_t id, bool on)
{
  int row; uint8_t mask;
  if (!shed_slot(id, &row, &mask)) return;
  if (on) g_ram[HM_SHED_ITEMS + row] |= mask; else g_ram[HM_SHED_ITEMS + row] &= (uint8_t)~mask;
}
static bool player_free(void)
{
  /* Normal control, nothing carried, and the player either idle (0), in the
   * standing-still idle animation (9), walking (1) or running (2): never in
   * the middle of using, showing or dropping something. */
  uint16_t act = hm_rd16(g_ram, HM_PLAYER_ACTION);
  return hm_diary_loaded(g_ram) && g_ram[HM_INPUT_STATE] == 1 &&
         (act == 0 || act == 1 || act == 2 || act == 9) && g_ram[HM_ITEM_ON_HAND] == 0;
}

/* a tool's picture: the game's own sprite of it on the shed's shelf (the
 * shelf items $2A-$43 are the tools 1-$1A; their case 3, or 0), else the
 * drawn icon */
void tool_icon(int x, int y, uint8_t id)
{
  uint32_t px[256];
  if (g_rom && id >= 1 && id <= 0x1A && (mods_item_sprite((uint8_t)(0x29 + id), 3, px) || mods_item_sprite((uint8_t)(0x29 + id), 0, px))) {
    if (id == 0x18 && goddess_golden_feather())      /* the Golden Feather: its blues made gold */
      for (int k = 0; k < 256; k++) {
        uint32_t c = px[k];
        int r = c >> 16 & 0xFF, g = c >> 8 & 0xFF, b = c & 0xFF;
        if (!c || b <= r || b <= g) continue;
        int l = (r + g + b * 2) / 4;                 /* its lightness, 0-255 */
        px[k] = UI_RGB((uint32_t)(l + 96 > 255 ? 255 : l + 96) << 16 | (uint32_t)(l + 64 > 255 ? 255 : l + 64) << 8 | (uint32_t)(l / 3));
      }
    for (int j = 0; j < 16; j++)
      for (int i = 0; i < 16; i++) if (px[j * 16 + i]) ui_px(x + i, y + j, px[j * 16 + i]);
    return;
  }
  ui_icon(x, y, id);
}

static void say(const char *m) { snprintf(s.message, sizeof s.message, "%s", m); }

/* the inventory's rows: the shed's 3, and the crop bag's when it is on */
enum { BAG_ROW = GRID_ROWS };
static int inv_rows(void) { return GRID_ROWS + (g_cfg.crop_bag ? 1 : 0); }
static bool on_bag(void) { return s.tab == 0 && s.cy == BAG_ROW; }

/* The item under the cursor (0 = none). */
static uint8_t cursor_item(void)
{
  if (s.cy == BAG_ROW) return 0;
  if (s.cy < 0) return g_ram[s.cx == 0 ? HM_TOOL_SELECTED : HM_TOOL_BACKPACK];
  int i = s.cy * GRID_COLS + s.cx;
  return i < NTOOLS && in_shed(kTools[g_cfg.tool_order[i]-'A'].id) ? kTools[g_cfg.tool_order[i]-'A'].id : 0;
}

/* Equip a shed item -- TakeToolFromShelf: the hand tool drops into an empty
 * backpack; otherwise it goes back to the shed (the game never lets an item
 * be in two places). Then the new item leaves the shed. */
static void equip_from_shed(uint8_t id)
{
  uint8_t hand = g_ram[HM_TOOL_SELECTED];
  if (hand) {
    if (g_ram[HM_TOOL_BACKPACK] == 0) g_ram[HM_TOOL_BACKPACK] = hand;
    else set_in_shed(hand, true);
  }
  g_ram[HM_TOOL_SELECTED] = id;
  set_in_shed(id, false);
  char m[96]; snprintf(m, sizeof m, T("Now holding: %s"), tool_name(id)); say(m);
}
static void supply_tool(int id)
{
  int address=0;
  if (id>=5 && id<=8) address=HM_SEEDS_CORN_N+id-5;
  else if (id==0x0c) address=HM_SEEDS_GRASS_N;
  else if (id==0x19) address=HM_FEED_CHICKS_N;
  else if (id==0x1a) address=HM_FEED_COW_N;
  if (address && !g_ram[address]) g_ram[address]=1;
}
void cheat_equip_tool(int id,bool pack)
{
  if (!player_free()) { host_toast(T("You can't change tools right now.")); return; }
  uint8_t *target=&g_ram[pack ? HM_TOOL_BACKPACK : HM_TOOL_SELECTED];
  uint8_t *other=&g_ram[pack ? HM_TOOL_SELECTED : HM_TOOL_BACKPACK];
  supply_tool(id);
  if (*target==id) return;
  if (id && *other==id) *other=*target;
  else {
    if (*target) set_in_shed(*target,true);
    for (int i=0;i<9 && id;i++) if (g_hm_bag[i]==(0x80|id)) g_hm_bag[i]=0;
  }
  if (id) set_in_shed(id,false);
  *target=id;
}
void cheat_fill_shed(void)
{
  for (int id=1;id<=0x1a;id++) {
    if (id==g_ram[HM_TOOL_SELECTED] || id==g_ram[HM_TOOL_BACKPACK]) continue;
    bool stored=false;
    for (int i=0;i<9;i++) if (g_hm_bag[i]==(0x80|id)) stored=true;
    if (!stored) { set_in_shed(id,true); supply_tool(id); }
  }
}
static void swap_hand_bag(void)
{
  uint8_t t = g_ram[HM_TOOL_SELECTED];       /* the game's own X swap */
  g_ram[HM_TOOL_SELECTED] = g_ram[HM_TOOL_BACKPACK];
  g_ram[HM_TOOL_BACKPACK] = t;
  say(T("Swapped hand and backpack."));
}

static void toggle_move(void)
{
  if (s.tab!=0) return;
  s.moving=!s.moving;
  s.source=-1;
  s.tool_preview=false;
}
enum { HAND_SLOT=NTOOLS+9, PACK_SLOT };
static uint8_t hud_carried_item(void);
static int grid_pitch(void) { return g_cfg.crop_bag ? 21 : 27; }
static int current_slot(void)
{
  if (s.cy<0) return HAND_SLOT+s.cx;
  return on_bag() ? NTOOLS+s.cx : s.cy*GRID_COLS+s.cx;
}
/* High bit distinguishes an equipped tool from a carried crop in the bag. */
static uint8_t slot_item(int slot)
{
  if (slot<0 || slot>PACK_SLOT) return 0;
  if (slot==HAND_SLOT && hud_carried_item()) return hud_carried_item();
  if (slot>=NTOOLS && slot<HAND_SLOT) {
    uint8_t items[9];
    mods_bag_items(items,NULL);
    return items[slot-NTOOLS];
  }
  uint8_t id;
  if (slot>=HAND_SLOT) id=g_ram[slot==HAND_SLOT ? HM_TOOL_SELECTED : HM_TOOL_BACKPACK];
  else { id=kTools[g_cfg.tool_order[slot]-'A'].id; if (!in_shed(id)) return 0; }
  return id ? 0x80|id : 0;
}
static void reorder_shed(int from,int to)
{
  char tmp=g_cfg.tool_order[to];
  g_cfg.tool_order[to]=g_cfg.tool_order[from];
  g_cfg.tool_order[from]=tmp;
  config_save();
}
static void transfer(int from,int to)
{
  uint8_t item=slot_item(from), items[9];
  if (!item || from==to || to<0 || to>PACK_SLOT) return;
  bool from_bag=from>=NTOOLS && from<HAND_SLOT, to_bag=to>=NTOOLS && to<HAND_SLOT;
  int n=mods_bag_items(items,NULL);
  if (from_bag && to_bag) { mods_bag_move(from-NTOOLS,to-NTOOLS); return; }
  if (from<NTOOLS && to<NTOOLS) { reorder_shed(from,to); return; }
  if ((from<NTOOLS || to<NTOOLS) && !g_cfg.remote_tool_shed) { say(T("Go to the tool shed to pick up or store tools.")); return; }
  if (!(item&0x80)) {
    if (from==HAND_SLOT && to_bag && mods_bag_store_hand(to-NTOOLS)) { s.open=false; return; }
    if (from_bag && to==HAND_SLOT && player_free() && mods_bag_choose(from-NTOOLS)) { s.open=false; return; }
    say(T("That does not go in the bag.")); return;
  }
  if (!player_free()) { say(T("You can't change tools right now.")); return; }
  if (to_bag && items[to-NTOOLS]) { say(n==9 ? T("The bag is full (9).") : T("Choose an empty slot.")); return; }
  uint8_t id=item&0x7f;
  uint8_t *dest=to==PACK_SLOT ? &g_ram[HM_TOOL_BACKPACK] : &g_ram[HM_TOOL_SELECTED];
  uint8_t *origin=from==PACK_SLOT ? &g_ram[HM_TOOL_BACKPACK] : &g_ram[HM_TOOL_SELECTED];
  if (from>=HAND_SLOT && to>=HAND_SLOT) { swap_hand_bag(); return; }
  if (to<NTOOLS) {
    int k=0;
    while (k<NTOOLS && kTools[g_cfg.tool_order[k]-'A'].id!=id) k++;
    if (k==NTOOLS) { say(T("That doesn't go in the tool shed.")); return; }
    if (k!=to) reorder_shed(k,to);
    set_in_shed(id,true);
  } else if (to_bag) {
    g_hm_bag[to-NTOOLS]=item;
    g_hm_bag_n[to-NTOOLS]=1;
  } else if (from<NTOOLS) {
    if (*dest) {
      int row; uint8_t mask;
      if (!shed_slot(*dest,&row,&mask) || row>2) { say(T("That doesn't go in the tool shed.")); return; }
      set_in_shed(*dest,true);
    }
    *dest=id;
  }
  if (from<NTOOLS) set_in_shed(id,false);
  else if (from_bag) {
    uint8_t old=to>=HAND_SLOT ? *dest : 0;
    if (to>=HAND_SLOT) *dest=id;
    if (old) g_hm_bag[from-NTOOLS]=0x80|old;
    else g_hm_bag[from-NTOOLS]=0;
  } else *origin=0;
}
static void move_item(void)
{
  int index=current_slot();
  if (s.source<0) { if (slot_item(index)) s.source=index; return; }
  transfer(s.source,index);
  s.source=-1; s.moving=false;
}
static void bag_take_out(void);
static void action_a(void)
{
  if (s.tab != 0) return;
  if (s.moving) { move_item(); return; }
  if (on_bag()) { bag_take_out(); return; }
  if (s.cy >= 0 && !g_cfg.remote_tool_shed) { say(T("Go to the tool shed to pick up or store tools.")); return; }
  if (!player_free()) { say(T("You can't change tools right now.")); return; }
  if (s.cy < 0) { if (g_ram[HM_TOOL_BACKPACK] || g_ram[HM_TOOL_SELECTED]) swap_hand_bag(); return; }
  uint8_t id = cursor_item();
  if (id) equip_from_shed(id);
}
static void bag_ship_out(void);
static void action_x(void)
{
  if (s.tab != 0) return;
  if (on_bag()) { bag_ship_out(); return; }
  if (!player_free()) { say(T("You can't change tools right now.")); return; }
  swap_hand_bag();
}
static void action_y(void)   /* put the hand (or the selected bag) item away */
{
  if (s.tab != 0 || on_bag()) return;
  if (!player_free()) { say(T("You can't change tools right now.")); return; }
  if (!g_cfg.remote_tool_shed) { say(T("Go to the tool shed to pick up or store tools.")); return; }
  uint32_t where = (s.cy < 0 && s.cx == 1) ? HM_TOOL_BACKPACK : HM_TOOL_SELECTED;
  uint8_t id = g_ram[where];
  int row; uint8_t mask;
  if (!id) { say(T("Nothing to put away.")); return; }
  if (!shed_slot(id, &row, &mask) || row > 2) { say(T("That doesn't go in the tool shed.")); return; }
  set_in_shed(id, true);
  g_ram[where] = 0;
  char m[96]; snprintf(m, sizeof m, T("Put away: %s"), tool_name(id)); say(m);
}

/* ── The faces: the game's own sprites, read from your ROM ───────────── */
/* Front-facing frame of each one in the NPC sprite sheets ($8F:8000 on,
 * file 0x78000: 4bpp tiles, 16 per 0x200-byte row; a frame is 2 tiles
 * wide, its top two rows are the head) and the sprite palette it is drawn
 * with ($A9:DE20.., the game's OBJ palette table). The girls were found by
 * watching the flower festival: talking to each girl raised exactly one
 * heart counter, and the tiles she was drawn with matched these ROM bytes.
 * The Goddess is her praying frame (the scene at her pond), a few rows
 * below the townsfolk, with the table's last palette: green hair, white
 * dress. Hearts order: Maria, Ann, Nina, Ellen, Eve, then the Goddess. */
/* The suitors are found the same way (native/suitors.c, suitors_face):
 * their front frames, all with the table's fifth palette. */
enum { GIRL_FACES = 6, FACE_GODDESS = 5, FACES = GIRL_FACES + HM_SUITORS };
static struct { uint32_t frame, palette; } kFaces[FACES] = {
  { 0x078200, 0x14DE20 },   /* Maria: blue hair */
  { 0x078B00, 0x14DE20 },   /* Ann: orange ponytail */
  { 0x07B2C0, 0x14DE40 },   /* Nina: pink hair */
  { 0x07A280, 0x14DE80 },   /* Ellen: brown hair */
  { 0x07A3C0, 0x14DE40 },   /* Eve: blonde */
  { 0x088C00, 0x14E000 },   /* the Goddess: green hair, white dress */
};
static uint32_t s_face[FACES][16 * 16];
static bool s_faces_ok;

static void load_faces(void)
{
  if (s_faces_ok || !g_rom) return;
  for (int i = 0; i < suitors_count() && GIRL_FACES + i < FACES; i++)
    kFaces[GIRL_FACES + i].frame = suitors_face(i), kFaces[GIRL_FACES + i].palette = 0x14DE80;
  for (int g = 0; g < FACES; g++) {
    uint32_t pal[16], colours = hm_rom_file(kFaces[g].palette);
    for (int i = 0; i < 16; i++) {
      uint16_t v = g_rom[colours + i * 2] | g_rom[colours + i * 2 + 1] << 8;
      uint32_t r = (v & 31) << 3, gg = ((v >> 5) & 31) << 3, b = ((v >> 10) & 31) << 3;
      pal[i] = i ? (0xFF000000u | r << 16 | gg << 8 | b | (r >> 5) << 16 | (gg >> 5) << 8 | (b >> 5)) : 0;
    }
    for (int ty = 0; ty < 2; ty++)
      for (int tx = 0; tx < 2; tx++) {
        const uint8_t *t = g_rom + hm_rom_file(kFaces[g].frame) + ty * 0x200 + tx * 0x20;
        for (int y = 0; y < 8; y++)
          for (int x = 0; x < 8; x++) {
            int b = 7 - x;
            int c = ((t[y * 2] >> b) & 1) | (((t[y * 2 + 1] >> b) & 1) << 1) |
                    (((t[16 + y * 2] >> b) & 1) << 2) | (((t[16 + y * 2 + 1] >> b) & 1) << 3);
            s_face[g][(ty * 8 + y) * 16 + tx * 8 + x] = pal[c];
          }
      }
  }
  s_faces_ok = true;
}

/* ── Pieces of the screen ────────────────────────────────────────────── */
static const char *kDays[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char *kSeasons[4] = { "Spring", "Summer", "Fall", "Winter" };
static const uint32_t kSeasonCol[4] = { UI_RGB(0xE8789A), UI_RGB(0x3E9A3C), UI_RGB(0xD8762A), UI_RGB(0x4A84D8) };

static void clock_face(int cx, int cy, int r)
{
  for (int y = -r - 1; y <= r + 1; y++)
    for (int x = -r - 1; x <= r + 1; x++) {
      int d2 = x * x + y * y;
      if (d2 <= r * r) ui_px(cx + x, cy + y, C_CREAM);
      else if (d2 <= (r + 1) * (r + 1) + 1) ui_px(cx + x, cy + y, C_WOOD_EDGE);
    }
  for (int k = 0; k < 12; k++) {
    double a = k * M_PI / 6;
    ui_px(cx + (int)lround(sin(a) * (r - 1)), cy - (int)lround(cos(a) * (r - 1)), C_INK_SOFT);
  }
  unsigned hour = g_ram[HM_HOUR] % 12, minute = (g_ram[HM_MINUTES] % 15) * 4;
  double am = minute * M_PI / 30, ah = (hour + minute / 60.0) * M_PI / 6;
  for (int i = 1; i <= r - 2; i++)
    ui_px(cx + (int)lround(sin(am) * i), cy - (int)lround(cos(am) * i), C_INK_SOFT);
  for (int i = 1; i <= r - 5; i++)
    ui_px(cx + (int)lround(sin(ah) * i), cy - (int)lround(cos(ah) * i), C_RED);
  ui_px(cx, cy, C_WOOD_EDGE);
}

static void draw_top(void)
{
  uint8_t *r = g_ram;
  char buf[64];
  /* date and clock */
  ui_frame(4, 4, 96, 46, C_PAPER);
  int season = r[HM_SEASON] & 3;
  const char *sname = T(kSeasons[season]);
  int sw = ui_text_w(UI_SMALL, sname) + 8;
  ui_rect(9, 9, sw, 10, kSeasonCol[season]);
  ui_hline(9, 18, sw, C_WOOD_EDGE);
  ui_text_sh(UI_SMALL, 13, 16, sname, C_CREAM);
  snprintf(buf, sizeof buf, "%u", r[HM_DAY]);
  int nx = ui_text(UI_BODY, 10, 36, buf, C_INK);
  ui_text(UI_SMALL, nx + 3, 36, T(kDays[r[HM_WEEKDAY] % 7]), C_INK_SOFT);
  snprintf(buf, sizeof buf, T("Year %u"), r[HM_YEAR] + 1u);
  ui_text(UI_SMALL, 10, 45, buf, C_INK_SOFT);
  clock_face(84, 21, 10);                        /* hands... */
  snprintf(buf, sizeof buf, "%u:%02u", r[HM_HOUR], (r[HM_MINUTES] % 15) * 4);
  ui_text_c(UI_SMALL, 84, 45, buf, C_INK);               /* ...and the time in figures */

  /* hand and backpack */
  bool on_top = s.tab == 0 && s.cy < 0;
  ui_slot(104, 8, 26, C_GREEN, C_GREEN_DARK, on_top && s.cx == 0);
  ui_slot(134, 8, 26, C_BLUE, C_BLUE_DARK, on_top && s.cx == 1);
  if (hud_carried_item()) mods_bag_icon(109,13,hud_carried_item());
  else tool_icon(109, 13, r[HM_TOOL_SELECTED]);
  tool_icon(139, 13, r[HM_TOOL_BACKPACK]);
  { unsigned n = item_count(r[HM_TOOL_SELECTED]); if (n) count_badge(130, 34, n); }
  { unsigned n = item_count(r[HM_TOOL_BACKPACK]); if (n) count_badge(160, 34, n); }
  ui_text_c(UI_SMALL, 117, 45, T("Hand"), C_CREAM);
  ui_text_c(UI_SMALL, 147, 45, T("Bag"), C_CREAM);
  ui_text_c(UI_SMALL, 117, 44, T("Hand"), C_WOOD_EDGE);
  ui_text_c(UI_SMALL, 147, 44, T("Bag"), C_WOOD_EDGE);

  /* money and stamina */
  ui_frame(164, 4, 88, 46, C_PAPER);
  for (int y = -4; y <= 4; y++)                   /* coin */
    for (int x = -4; x <= 4; x++) {
      int d2 = x * x + y * y;
      if (d2 <= 16) ui_px(175 + x, 21 + y, d2 >= 10 ? C_GOLD_DARK : C_GOLD);
    }
  ui_px(174, 19, C_CREAM);
  snprintf(buf, sizeof buf, "%u G", (unsigned)hm_rd24(r, HM_MONEY) * 10u);
  ui_text_r(UI_BODY, 245, 26, buf, C_INK);
  ui_text(UI_SMALL, 170, 38, T("Stamina"), C_INK_SOFT);
  unsigned st = r[HM_CURRENT_STAMINA], mx = r[HM_MAX_STAMINA] ? r[HM_MAX_STAMINA] : 1;
  if (st > mx) st = mx;
  ui_rect(170, 41, 76, 5, C_WOOD_EDGE);
  ui_rect(171, 42, 74, 3, C_PAPER_DARK);
  ui_rect(171, 42, (int)(74 * st / mx), 3, st * 4 < mx ? C_RED : C_GREEN);
}

static const char *kTabs[4] = { "Inventory", "Hearts", "Farm", "Animals" };
static int ntabs(void) { return 4; }

static bool show_back_button(void)
{
#ifdef SDL_PLATFORM_ANDROID
  return true;
#else
  return touch_visible();
#endif
}

enum { CLOSE_W = 20, CLOSE_H = 16, CLOSE_MARGIN = 6 };

static void draw_tabs(void)
{
  int x = 8;
  for (int t = 0; t < ntabs(); t++) {
    const char *name = T(kTabs[t]);
    int w = ui_text_w(UI_SMALL, name) + 12;
    bool on = t == s.tab;
    int y = on ? 53 : 55;
    ui_rect(x + 1, y, w - 2, 70 - y, C_WOOD_EDGE);
    ui_rect(x, y + 1, w, 69 - y, C_WOOD_EDGE);
    ui_rect(x + 1, y + 1, w - 2, 69 - y, on ? C_PAPER : C_WOOD);
    ui_hline(x + 2, y + 1, w - 4, on ? C_CREAM : C_WOOD_LIGHT);
    if (on) ui_text(UI_SMALL, x + 6, y + 9, name, C_INK);
    else ui_text_sh(UI_SMALL, x + 6, y + 9, name, C_CREAM);
    x += w + 2;
  }
  if (show_back_button()) return;
  ui_text_sh(UI_SMALL, 250 - ui_text_w(UI_SMALL, T("L / R  tabs")), 63, T("L / R  tabs"), C_CREAM);
}

/* the crop bag (mods.c): its 9 places; the one under the cursor */
static const char *bag_name(uint8_t it, char *buf, size_t n)
{
  static const char *const names[8] = { "Corn", "Tomato", "Potato", "Turnip", "Egg", "Milk (S)", "Milk (M)", "Milk (L)" };
  if (it&0x80) return tool_name(it&0x7f);
  if (it >= 0x10 && it <= 0x17) return T(names[it - 0x10]);
  if (it == 0x1A) return T("Fodder");                 /* from the silo */
  snprintf(buf, n, "%s", T("Item"));
  return buf;
}
static unsigned bag_price(uint8_t it) { return g_rom ? g_rom[hm_rom_file(0x9FDE) + 2u * it + 1] * 10u : 0; }  /* $81:9FDE */
static void bag_take_out(void)
{
  uint8_t items[9];
  int n = mods_bag_items(items, NULL);
  if (s.cx >= n) { say(n ? T("(nothing)") : T("The bag is empty.")); return; }
  if (!player_free()) { say(T("You can't take things out right now.")); return; }
  if (mods_bag_choose(s.cx)) s.open = false;            /* out as the game goes on */
}
/* X on a place: all it holds into the shipping box, as the game goes on
 * (there where one was shipped by hand today, as the bag key held) */
static void bag_ship_out(void)
{
  uint8_t items[9];
  int n = mods_bag_items(items, NULL);
  if (s.cx >= n) { say(n ? T("(nothing)") : T("The bag is empty.")); return; }
  if (!player_free()) { say(T("You can't take things out right now.")); return; }
  switch (mods_bag_ship(s.cx)) {
  case BAG_SHIP_OK: s.open = false; break;
  case BAG_SHIP_NO_PRICE: say(T("That does not sell.")); break;
  case BAG_SHIP_NOT_HERE: say(T("Ship one by hand here first.")); break;
  default: say(T("(nothing)")); break;
  }
}
/* the bag's first help line: take out (A), ship the place (X) */
static const char *bag_help_a(void) { return s.live ? T("Tap: take it out") : T("A  take it out"); }
static const char *bag_help_x(void) { return s.live ? T("Ship them") : T("X  ship them"); }
static int bag_help_x_at(int x) { return x + ui_text_w(UI_BODY, bag_help_a()) + 14; }

static void draw_tools(int x, int y)
{
  /* the shed, every shed item in a fixed place; missing ones are empty */
  ui_text(UI_SMALL, x, y + 7, T("IN THE TOOL SHED"), C_INK_SOFT);
  for (int i = 0; i < NTOOLS; i++) {
    int gx = i % GRID_COLS, gy = i / GRID_COLS;
    int sx = x + gx * 21, sy = y + 11 + gy * grid_pitch();
    bool sel = s.cy == gy && s.cx == gx;
    bool have = in_shed(kTools[g_cfg.tool_order[i]-'A'].id);
    ui_rect(sx, sy, 20, grid_pitch()-1, s.moving && s.source==i ? C_GREEN_DARK : sel ? C_GOLD_DARK : C_PAPER_LINE);
    ui_rect(sx + 1, sy + 1, 18, grid_pitch()-3, sel ? C_SELECT : (have ? C_PAPER : C_PAPER_DARK));
    if (have) {
      tool_icon(sx + 2, sy + (grid_pitch()-17)/2, kTools[g_cfg.tool_order[i]-'A'].id);
      unsigned n = item_count(kTools[g_cfg.tool_order[i]-'A'].id);
      if (n) count_badge(sx + 20, sy + grid_pitch()-1, n);
    }
  }
  /* the crop bag, under the shed: 9 places */
  int by = y + 11 + GRID_ROWS * 21 + 1;
  uint8_t bag[9], bagn[9];
  int bn = g_cfg.crop_bag ? mods_bag_items(bag, bagn) : 0;
  int chosen = g_cfg.crop_bag ? mods_bag_selected() : -1;   /* the one Q takes out of */
  if (g_cfg.crop_bag)
    for (int i = 0; i < 9; i++) {
      int sx = x + i * 18;
      bool sel = s.cy == BAG_ROW && s.cx == i;
      ui_rect(sx, by, 18, 18, sel || i == chosen ? C_GOLD_DARK : C_PAPER_LINE);
      if (i == chosen && !sel) {                    /* marked: a gold ring */
        ui_rect(sx + 1, by + 1, 16, 16, C_GOLD);
        ui_rect(sx + 2, by + 2, 14, 14, C_PAPER);
      } else ui_rect(sx + 1, by + 1, 16, 16, sel ? C_SELECT : (i < bn ? C_PAPER : C_PAPER_DARK));
      if (i < bn) { mods_bag_icon(sx + 1, by + 1, bag[i]); if (bagn[i] > 1) count_badge(sx + 18, by + 18, bagn[i]); }
    }
  /* the cursor: a little hand pointing at the slot */
  int px0, py0;
  if (s.cy < 0) { px0 = 104 + s.cx * 30 - 9; py0 = 18; }
  else if (s.cy == BAG_ROW) { px0 = x + s.cx * 18 - 7; py0 = by + 5; }
  else { px0 = x + s.cx * 21 - 7; py0 = y + 11 + s.cy * grid_pitch() + grid_pitch()/2 - 4; }
  static const char *hand[7] = { "..##....", ".#cc####", "#cccccc#", "#ccc####", "#cccc#..", ".####...", "........" };
  for (int j = 0; j < 7; j++)
    for (int i = 0; i < 8; i++)
      if (hand[j][i] == '#') ui_px(px0 + i, py0 + j, C_WOOD_EDGE);
      else if (hand[j][i] == 'c') ui_px(px0 + i, py0 + j, C_CREAM);

  /* right column: what is under the cursor */
  int rx = x + GRID_COLS * 21 + 6;
  uint8_t id = cursor_item();
  ui_rect(rx - 4, y + 1, 64, 69, C_CREAM);
  ui_vline(rx - 4, y + 1, 69, C_PAPER_LINE);
  if (s.cy < 0) ui_text(UI_SMALL, rx, y + 9, s.cx == 0 ? T("In hand:") : T("In backpack:"), C_INK_SOFT);
  if (s.cy == BAG_ROW) {                        /* the crop bag's place */
    char c[48];
    snprintf(c, sizeof c, "%s  %d/9", T("Crop bag"), bn);
    ui_text(UI_SMALL, rx, y + 9, c, C_INK_SOFT);
    if (bag[s.cx]) {
      char buf[48];
      mods_bag_icon(rx, y + 13, bag[s.cx]);
      if (bagn[s.cx] > 1) count_badge(rx + 20, y + 31, bagn[s.cx]);
      ui_text(UI_SMALL, rx, y + 38, bag_name(bag[s.cx], buf, sizeof buf), C_INK);
      unsigned p = bag_price(bag[s.cx]);
      if (p) { snprintf(c, sizeof c, T("Sells for %u G"), p); ui_text(UI_SMALL, rx, y + 48, c, C_GREEN_DARK); }
    } else {
      ui_text(UI_SMALL, rx, y + 38, bn ? T("(nothing)") : T("The bag is empty."), C_INK_SOFT);
    }
    return;
  }
  if (id) {
    tool_icon(rx, y + 13, id);
    const char *name = tool_name(id);
    /* wrap a two-word name over two lines when it is too wide */
    char a[48]; snprintf(a, sizeof a, "%s", name);
    char *sp = strchr(a, ' ');
    if (sp && ui_text_w(UI_SMALL, a) > 58) { *sp = 0; ui_text(UI_SMALL, rx, y + 38, a, C_INK); ui_text(UI_SMALL, rx, y + 46, sp + 1, C_INK); }
    else ui_text(UI_SMALL, rx, y + 38, a, C_INK);
    unsigned bags = bag_count_of(id);
    if (bags) {                                 /* how much is left, in words */
      char c[48];
      int ly = sp && ui_text_w(UI_SMALL, name) > 58 ? y + 58 : y + 50;
      if (g_cfg.single_seed) {
        unsigned n = item_count(id);
        snprintf(c, sizeof c, n == 1 ? T("1 seed") : T("%u seeds"), n);
        ui_text(UI_SMALL, rx, ly, c, C_GREEN_DARK);
        ly += 9;
      }
      snprintf(c, sizeof c, bags == 1 ? T("1 bag") : T("%u bags"), bags);
      ui_text(UI_SMALL, rx, ly, c, g_cfg.single_seed ? C_INK_SOFT : C_GREEN_DARK);
    }
  } else {
    ui_text(UI_SMALL, rx, y + 38, T("(nothing)"), C_INK_SOFT);
  }
}


static uint32_t heart_colour(unsigned v)
{
  static const uint32_t tier[8] = { UI_RGB(0x5A4A5A), UI_RGB(0x8A5AC8), UI_RGB(0x4A78E0), UI_RGB(0x46A846),
                                    UI_RGB(0xE0C028), UI_RGB(0xEC8A2A), UI_RGB(0xF27AA8), UI_RGB(0xE0303A) };
  static const unsigned lim[8] = { 100, 200, 350, 450, 550, 650, 800, 1000 };
  for (int i = 0; i < 8; i++) if (v < lim[i]) return tier[i];
  return tier[7];
}

static const char *const names[5] = { "Maria", "Ann", "Nina", "Ellen", "Eve" };

static void draw_suitors(int x, int y)
{
  load_faces();
  int rows = suitors_count(), step = 19;
  for (int i = 0; i < rows; i++) {
    int ry = y + i * step;
    unsigned v = (unsigned)suitors_love(i);
    ui_rect(x, ry, 18, 18, C_WOOD_EDGE);
    ui_rect(x + 1, ry + 1, 16, 16, C_PAPER_DARK);
    if (s_faces_ok)
      for (int j = 0; j < 16; j++)
        for (int k = 0; k < 16; k++) ui_px(x + 1 + k, ry + 1 + j, s_face[GIRL_FACES + i][j * 16 + k]);
    const char *name = T(suitors_name(i));
    ui_text(UI_BODY, x + 24, ry + 13, name, suitors_is_husband(i) ? C_RED : C_INK);
    unsigned full = (v + 50) / 100;
    uint32_t col = heart_colour(v);
    int hx = 24 + ui_text_w(UI_BODY, name) + 5;      /* the hearts after the name (long ones: "Papá de Ann") */
    if (hx < 76) hx = 76;
    if (hx > 120) hx = 120;
    for (int h = 0; h < 10; h++) ui_heart(x + hx + h * 9, ry + 6, col, (unsigned)h < full);
    char num[8]; snprintf(num, sizeof num, "%u", v);
    ui_text_r(UI_SMALL, x + 236, ry + 12, num, C_INK_SOFT);
    if (i < rows - 1) ui_hline(x + 22, ry + step - 1, 214, C_PAPER_LINE);
  }
}

static void draw_hearts(int x, int y)
{
  if (s.page && g_cfg.male_suitors) { draw_suitors(x, y); return; }
  load_faces();
  int rows = g_cfg.goddess ? 6 : 5, step = rows == 6 ? 16 : 19;
  int fs = rows == 6 ? 16 : 18, ty = rows == 6 ? 12 : 13, hy = rows == 6 ? 4 : 6;   /* a frame, the text, the hearts */
  for (int i = 0; i < rows; i++) {
    int ry = y + i * step;
    unsigned v = i < 5 ? hm_rd16(g_ram, HM_HEARTS_BASE + i * 2) : g_hm_goddess_hearts;
    if (v > 999 && i < 5) v = 999;
    if (v > 1000) v = 1000;
    /* portrait frame */
    ui_rect(x, ry, fs, fs, C_WOOD_EDGE);
    ui_rect(x + 1, ry + 1, fs - 2, fs - 2, C_PAPER_DARK);
    int cut = (18 - fs) / 2;                         /* six rows: the pictures lose a pixel each side */
    if (s_faces_ok)
      for (int j = 0; j < fs - 2; j++)
        for (int k = 0; k < fs - 2; k++) ui_px(x + 1 + k, ry + 1 + j, s_face[i][(j + cut) * 16 + k + cut]);
    ui_text(UI_BODY, x + 24, ry + ty, i < FACE_GODDESS ? T(names[i]) : T("Goddess"), C_INK);
    unsigned full = (v + 50) / 100;
    uint32_t col = heart_colour(v);
    for (int h = 0; h < 10; h++) ui_heart(x + 76 + h * 9, ry + hy, col, (unsigned)h < full);
    char num[8]; snprintf(num, sizeof num, "%u", v);
    ui_text_r(UI_SMALL, x + 236, ry + ty - 1, num, C_INK_SOFT);
    if (i < rows - 1) ui_hline(x + 22, ry + step - 1, 214, C_PAPER_LINE);
  }
}

/* Distances are measured from the edges of the two 16px footprints.
 * Centre-to-centre distance orders characters whose footprints touch. */
static int nearby_candidates(int order[3], unsigned slots[FACES])
{
  const int no_candidate = 9999;
  int best[FACES];
  for (int i = 0; i < FACES; i++) best[i] = no_candidate;
  int px = hm_rd16(g_ram, HM_PLAYER_X), py = hm_rd16(g_ram, HM_PLAYER_Y);
  for (int i = 0; i < 0x31; i++) {
    unsigned at = 0xb586 + 64*i;
    if (!(g_ram[at+SLOT_IN_USE]&1) || (g_ram[at+SLOT_FLAGS]&0x43) != 1) continue;
    int dx = abs((int)hm_rd16(g_ram,at+SLOT_X) - px);
    int dy = abs((int)hm_rd16(g_ram,at+SLOT_Y) - py);
    if (dx > 21 || dy > 21) continue;
    int gx = SDL_max(dx-16, 0), gy = SDL_max(dy-16, 0);
    if (gx*gx + gy*gy > 25) continue;

    int candidate = wife_girl_for_sprite(hm_rd16(g_ram,at+SLOT_SPRITE));
    if (candidate < 0 && g_cfg.male_suitors) {
      int who = suitors_who_in_slot(at);
      if (who >= 0) candidate = GIRL_FACES + who;
    }
    if (candidate < 0) continue;
    int distance = dx*dx + dy*dy;
    if (distance < best[candidate]) {
      best[candidate] = distance;
      slots[candidate] = at;
    }
  }
  int count = 0;
  while (count < 3) {
    int nearest = 0;
    for (int i = 1; i < FACES; i++) if (best[i] < best[nearest]) nearest = i;
    if (best[nearest] == no_candidate) break;
    order[count++] = nearest;
    best[nearest] = no_candidate;
  }
  return count;
}

static bool hud_active(void)
{
  return !mods_intro_touch_only() && g_rom && hm_diary_loaded(g_ram) && g_ram[HM_INPUT_STATE] == 1 &&
         g_ram[HM_MAP_ID] < HM_MAP_FIRST_PICTURE;
}

static int bound(int value, int max)
{
  return value < 0 ? 0 : value > max ? max : value;
}

static int field_x(int world_x, int width)
{
  int left, right;
  mods_ws_margins(&left,&right);
  return hm_crossroads_display_x(world_x,hm_rd16(g_ram,HM_PLAYER_X)) - hm_rd16(g_ram, HM_CAM_X) + (width-256)/2 + mods_ws_offset(left,right);
}

SDL_Rect state_portrait_view(int width)
{
  const int w = 112, h = 63;
  int cx = field_x(hm_rd16(g_ram,HM_PLAYER_X),width);
  int cy = (int)hm_rd16(g_ram,HM_PLAYER_Y)-hm_rd16(g_ram,HM_CAM_Y)-9;
  return (SDL_Rect){bound(cx-w/2,width-w), bound(cy-h/2,224-h), w, h};
}

SDL_Rect gameplay_view(int width)
{
  SDL_Rect view = {0,0,width,224};
  if (!g_cfg.zoom || !mods_shows_game_map()) return view;
  static const int percent[] = {100,125,150,200};
  view.w = width*100/percent[g_cfg.zoom];
  view.h = 224*100/percent[g_cfg.zoom];
  view.x = bound(field_x(hm_rd16(g_ram,HM_PLAYER_X),width)-view.w/2,width-view.w);
  view.y = bound((int)hm_rd16(g_ram,HM_PLAYER_Y)-hm_rd16(g_ram,HM_CAM_Y)-10-view.h/2,224-view.h);
  return view;
}

bool gameplay_pet_controls(void)
{
#ifdef SDL_PLATFORM_ANDROID
  return hud_active() && host_gameplay_icons();
#else
  return false;
#endif
}

/* Portraits at native resolution, facing the player. */
/* Fallback for the touch-layout preview before a ROM has been loaded. */
static const char *const pet_face[2][12] = {
  {"............","..###..###..",".#bb####bb#.",".#bbboooob#.",".#bboooobb#.",
   ".#b#koook#b.",".#b#owwwwo#.","..##wwkkww#.","...#wwkkww#.","....#wwww#..",
   ".....####...","............"},
  {"..##....##..","..#b#..#b#..","..#bb##bb#..","..#bbddbb#..",".#bbbddbbb#.",
   ".#bkboobkb#.","..#bboobb#..","..#bbwwbb#..","...#wwww#...","...#kwwk#...",
   "....#ww#....",".....##....."}
};

/* Fur, muzzle and ink from the dog's daytime sprite palette. */
static const uint32_t dog_colors[] = { UI_RGB(0x986000), UI_RGB(0xd09800), UI_RGB(0xf8d800),
                                       UI_RGB(0xf8f8f8), UI_RGB(0x303028) };
static const uint32_t horse_colors[] = { C_WOOD_EDGE, UI_RGB(0x9a582c), UI_RGB(0xd79a53),
                                         C_CREAM, UI_RGB(0x291925), UI_RGB(0x694023) };

static bool pet_owned(int pet)
{
  return (hm_rd16(g_ram, HM_FLAGS_68) & (0x80u << pet)) != 0;
}

static bool pet_nearby(int pet)
{
  return !(pet ? g_cfg.hide_horse : g_cfg.hide_dog) && pet_owned(pet) && hm_pet_on_map(g_ram,pet != 0);
}

static int pet_center(int width,int pet)
{
  return width-HUD_SIDE_INSET-15-(!pet && pet_nearby(1) ? 26 : 0);
}

static bool hud_slots_visible(void);

static int tools_center_y(void)
{
  return 15+26*touch_shortcut_rows();
}

static int pet_row(void)
{
  return tools_center_y()+(hud_slots_visible() ? 26 : 0);
}

enum { HUD_GROUP_W=56, HUD_GROUP_H=54 };
static SDL_Rect hud_rect(int width,bool right)
{
  int percent=touch_visible() ? (105*g_cfg.touch_size+50)/100 : 100;
  int w=(HUD_GROUP_W*percent+50)/100,h=(HUD_GROUP_H*percent+50)/100;
  int x=right ? width-HUD_SIDE_INSET+2-w : HUD_SIDE_INSET;
  int y=right ? (tools_center_y()-13)*percent/100 : 0;
  return (SDL_Rect){SDL_clamp(x,0,width-w),SDL_clamp(y,0,224-h),w,h};
}

void gameplay_icon_coords(int width,bool right,int *x,int *y)
{
  SDL_Rect r=hud_rect(width,right);
  *x=(int)floorf((*x-r.x+.5f)*HUD_GROUP_W/r.w)+(right ? width-HUD_SIDE_INSET-54 : HUD_SIDE_INSET);
  *y=(int)floorf((*y-r.y+.5f)*HUD_GROUP_H/r.h)+(right ? tools_center_y()-13 : 0);
}

uint16_t gameplay_pet_tap(int x, int y, int width)
{
  if (!gameplay_pet_controls()) return 0;
  if (touch_visible() && g_cfg.context_buttons) {
    int id=gameplay_badge_pick(x,y,width,false);
    return id==HUD_DOG ? B_L : id==HUD_HORSE ? B_R : 0;
  }
  gameplay_icon_coords(width,true,&x,&y);
  for (int pet = 0; pet < 2; pet++) {
    int dx = x - pet_center(width, pet), dy = y - pet_row();
    if (dx*dx + dy*dy <= 13*13 && pet_nearby(pet)) return pet ? B_R : B_L;
  }
  return 0;
}

static void pet_art(int pet, int x, int y, int size)
{
  uint32_t portrait[16 * 16];
  if (mods_pet_portrait(pet != 0, portrait)) {
    int art = size == 18 ? 16 : size, inset = (size - art) / 2;
    for (int j = 0; j < art; j++) for (int k = 0; k < art; k++) {
      uint32_t pixel = portrait[(j * 16 / art) * 16 + k * 16 / art];
      if (pixel) ui_px(x + inset + k, y + inset + j, pixel);
    }
    return;
  }
  const char *palette = pet ? "#bowkd" : "#bowk";
  const uint32_t *colors = pet ? horse_colors : dog_colors;
  for (int j=0; j<size; j++) for (int k=0; k<size; k++) {
    char pixel = pet_face[pet][j*12/size][k*12/size];
    const char *ink = strchr(palette,pixel);
    if (ink) ui_px(x+k,y+j,colors[ink-palette]);
  }
}

static void draw_pet_badges(int width,int origin_x,int origin_y)
{
  for (int pet=0; pet<2; pet++) {
    if (!pet_nearby(pet)) continue;
    int cx = pet_center(width,pet)-origin_x;
    int cy = pet_row()-origin_y;
    ui_badge(cx,cy,C_WOOD_EDGE,C_PAPER);
    pet_art(pet,cx-9,cy-9,18);
  }
}

static void draw_player_badge(int cx, int cy)
{
  int maximum = g_ram[HM_MAX_STAMINA], stamina = g_ram[HM_CURRENT_STAMINA];
  double energy = maximum ? (double)stamina / maximum : 0;
  uint32_t color = energy <= .10 ? C_RED : energy <= .30 ? UI_RGB(0xf58c32) : C_GREEN;
  uint32_t sprite[16*32]={0};
  if (g_rom) mods_sprite(hm_bus_rd16(g_ram,0x81d210), false, sprite, 16, 32);
  int first = 0;
  while (first < 16) {
    bool visible = false;
    for (int x=0; x<16; x++) if (sprite[first*16+x]) visible = true;
    if (visible) break;
    first++;
  }
  static unsigned char angle[25][25];
  static bool ready;
  for (int y=-12; y<=12; y++) for (int x=-12; x<=12; x++) {
    int radius = x*x+y*y;
    if (radius > 144) continue;
    uint32_t c = C_WOOD_EDGE;
    if (radius < 121 && radius >= 81) {
      if (!ready) {
        double a = atan2((double)x,(double)-y);
        if (a<0) a += 2*M_PI;
        angle[y+12][x+12] = (unsigned char)(a*255/(2*M_PI));
      }
      c = angle[y+12][x+12] < energy*255 ? color : C_INK_SOFT;
    } else if (radius < 81) {
      c = C_PAPER;
      if (x >= -8 && x < 8 && y >= -8 && y < 8) {
        uint32_t p = sprite[(first+y+8)*16+x+8];
        if (p) c = p;
      }
    }
    ui_px(cx+x,cy+y,c);
  }
  ready = true;
}

static void slot_origin(int width, int *x, int *y)
{
  *x = width-HUD_SIDE_INSET-53;
  *y = tools_center_y()-12;
}

static uint8_t hud_carried_item(void)
{
  return (hm_rd16(g_ram, HM_GAME_STATE) & 2) ? g_ram[HM_ITEM_ON_HAND] : 0;
}

static bool hud_slots_visible(void)
{
  return g_ram[HM_TOOL_SELECTED] || g_ram[HM_TOOL_BACKPACK] || hud_carried_item();
}

bool gameplay_slot_tap(int x, int y, int width, uint16_t *pad)
{
  if (!hud_active() || !host_gameplay_icons() || !hud_slots_visible()) return false;
  if (touch_visible() && g_cfg.context_buttons) {
    int id=gameplay_badge_pick(x,y,width,false);
    if (id==HUD_PACK) *pad |= B_X;
    return id==HUD_HAND || id==HUD_PACK;
  }
  gameplay_icon_coords(width,true,&x,&y);
  int left, top;
  slot_origin(width,&left,&top);
  bool backpack = x >= left+25;
  int dx = x-left-(backpack ? 38 : 12), dy = y-top-12;
  if (dx*dx+dy*dy > 13*13) return false;
  if (backpack) *pad |= B_X;
  return true;
}

static void hud_frame(int x, int y, int w, int h, uint32_t pink, uint32_t fill)
{
  ui_rect(x + 2, y, w-4, h, pink);
  ui_rect(x + 1, y + 1, w-2, h-2, pink);
  ui_rect(x, y + 2, w, h-4, pink);
  /* Half coverage on the inner pixel gives a 1.5px stroke at native resolution. */
  uint32_t inner = (pink & fill) + (((pink ^ fill) & 0xfefefefeu) >> 1);
  ui_rect(x + 2, y + 1, w-4, h-2, inner);
  ui_rect(x + 1, y + 2, w-2, h-4, inner);
  ui_rect(x + 2, y + 2, w-4, h-4, fill);
}

/* Compose the touch HUD at its native resolution, then scale the completed
 * artwork. Transparent pixels leave the scene underneath intact. */
static void hud_group(uint32_t *dst,int width,SDL_Rect rect,const uint32_t *art,int art_w,int art_h,int opacity)
{
  if (!opacity) return;
  int w=rect.w,h=rect.h,left=rect.x,top=rect.y;
  for (int y=0;y<h;y++) {
    if ((unsigned)(top+y)>=224) continue;
    for (int x=0;x<w;x++) {
      int sx=(2*x+1)*art_w/(2*w), sy=(2*y+1)*art_h/(2*h);
      uint32_t fg=art[sy*art_w+sx];
      if (!fg || (unsigned)(left+x)>=(unsigned)width) continue;
      uint32_t *pixel=&dst[(top+y)*width+left+x];
      if (opacity==100) { *pixel=fg; continue; }
      *pixel=ui_over(fg,*pixel,(255*opacity+50)/100);
    }
  }
}

/* The preview includes example tools and animals even before a diary is loaded. */
static bool badge_visible(int id,bool preview)
{
  if (touch_placement(&g_cfg,id)->hidden) return false;
  if (preview || id<=HUD_CLOCK) return true;
  if (id<=HUD_PACK) return hud_slots_visible();
  return pet_nearby(id-HUD_DOG);
}

SDL_Rect gameplay_badge_rect(int id,int width,bool preview)
{
  const struct TouchPlacement *p=touch_placement(&g_cfg,id);
  int scale=(105*g_cfg.touch_size+50)/100;
  int art_w=id==HUD_CLOCK ? 32 : 26, art_h=id==HUD_CLOCK ? 36 : 26;
  int w=(art_w*scale*p->size+5000)/10000, h=(art_h*scale*p->size+5000)/10000;
  int x,y;
  if (id<=HUD_CLOCK) {
    x=HUD_SIDE_INSET+((id==HUD_CLOCK ? 42 : 15)*scale+50)/100;
    y=(id==HUD_CLOCK ? 18 : 15)*scale/100;
  } else {
    bool other_pet=id==HUD_DOG && badge_visible(HUD_HORSE,preview);
    x=width-HUD_SIDE_INSET-((id==HUD_HAND || other_pet ? 41 : 15)*scale+50)/100;
    int tools_y=preview ? 15+26*(!g_cfg.placement[8].hidden || !g_cfg.placement[9].hidden) : tools_center_y();
    bool tools=badge_visible(HUD_HAND,preview) || badge_visible(HUD_PACK,preview);
    y=(tools_y+(id>=HUD_DOG && tools ? 26 : 0))*scale/100;
  }
  if (p->x>=0) x=(p->x*(width-1)+500)/1000;
  if (p->y>=0) y=(p->y*223+500)/1000;
  return (SDL_Rect){SDL_clamp(x-w/2,0,width-w),SDL_clamp(y-h/2,0,224-h),w,h};
}

int gameplay_badge_pick(int x,int y,int width,bool preview)
{
  for (int id=HUD_HORSE;id>=HUD_PORTRAIT;id--) {
    if (!badge_visible(id,preview)) continue;
    SDL_Rect r=gameplay_badge_rect(id,width,preview);
    if (x>=r.x && y>=r.y && x<r.x+r.w && y<r.y+r.h) return id;
  }
  return -1;
}

void gameplay_badges_draw(uint32_t *dst,int stride,int width,int offset,bool preview)
{
  for (int id=HUD_PORTRAIT;id<=HUD_HORSE;id++) {
    if (!badge_visible(id,preview)) continue;
    int w=id==HUD_CLOCK ? 32 : 26,h=id==HUD_CLOCK ? 36 : 26;
    uint32_t art[32*36]={0};
    ui_target(art,w,h);
    if (id==HUD_PORTRAIT) draw_player_badge(13,13);
    else if (id==HUD_CLOCK) {
      char time[16];
      clock_face(16,14,10);
      snprintf(time,sizeof time,"%u:%02u",g_ram[HM_HOUR],(g_ram[HM_MINUTES]%15)*4);
      ui_text_sh(UI_SMALL,16-ui_text_w(UI_SMALL,time)/2,34,time,C_CREAM);
    } else {
      ui_badge(13,13,id==HUD_HAND ? UI_RGB(0xff73b5) : C_WOOD_EDGE,C_PAPER);
      if (id>=HUD_DOG) pet_art(id-HUD_DOG,4,4,18);
      else if (id==HUD_HAND && hud_carried_item()) mods_bag_icon(5,5,hud_carried_item());
      else {
        int item=g_ram[id==HUD_HAND ? HM_TOOL_SELECTED : HM_TOOL_BACKPACK];
        if (preview && !item) item=id==HUD_HAND ? 1 : 2;
        if (g_rom) tool_icon(5,5,item); else ui_icon(5,5,item);
      }
    }
    SDL_Rect r=gameplay_badge_rect(id,width,preview);
    r.x+=offset;
    int opacity=(100-g_cfg.touch_transparency)*(100-touch_placement(&g_cfg,id)->transparency)/100;
    hud_group(dst,stride,r,art,w,h,opacity);
  }
  ui_target(dst,stride,224);
}

void gameplay_corner_icons(uint32_t *dst,int width)
{
  char text[32];
  if (host_gameplay_icons() && touch_visible() && g_cfg.context_buttons) gameplay_badges_draw(dst,width,width,0,false);
  else if (host_gameplay_icons()) {
    uint32_t icons[HUD_GROUP_W*HUD_GROUP_H]={0};
    bool mobile=touch_visible();
    int opacity=100-g_cfg.touch_transparency;
    ui_target(icons,HUD_GROUP_W,HUD_GROUP_H);
    draw_player_badge(15,15);
    clock_face(42,14,10);
    snprintf(text,sizeof text,"%u:%02u",g_ram[HM_HOUR],(g_ram[HM_MINUTES]%15)*4);
    ui_text_sh(UI_SMALL,42-ui_text_w(UI_SMALL,text)/2,34,text,C_CREAM);
    hud_group(dst,width,hud_rect(width,false),icons,HUD_GROUP_W,HUD_GROUP_H,mobile ? opacity : 100);

    int x,y;
    slot_origin(width,&x,&y);
    memset(icons,0,sizeof icons);
    draw_pet_badges(width,x-1,y-1);
    if (hud_slots_visible()) {
      ui_badge(13,13,UI_RGB(0xff73b5),C_PAPER);
      ui_badge(39,13,C_WOOD_EDGE,C_PAPER);
      uint8_t carried=hud_carried_item();
      if (carried) mods_bag_icon(5,5,carried);
      else tool_icon(5,5,g_ram[HM_TOOL_SELECTED]);
      tool_icon(31,5,g_ram[HM_TOOL_BACKPACK]);
    }
    hud_group(dst,width,hud_rect(width,true),icons,HUD_GROUP_W,HUD_GROUP_H,opacity);
  }
  ui_target(dst,width,224);
}

bool gameplay_hud(uint32_t *dst, int width)
{
  if (mods_controls_waiting()) return false;
  if (!hud_active()) return false;
  if (!dst) return host_gameplay_icons();
  if (!g_cfg.nearby_hearts) return true;
  char text[32];
  int order[3];
  unsigned slots[FACES];
  int count=nearby_candidates(order,slots);
#ifdef SDL_PLATFORM_ANDROID
  if (count>1) count=1;
#endif
  ui_target(dst,width,224);
  if (count) load_faces();
  SDL_Rect view = gameplay_view(width), cards[3];
  for (int i=0; i<count; i++) {
    int candidate = order[i], suitor = candidate - GIRL_FACES;
    unsigned slot = slots[candidate];
    const char *name = T(suitor >= 0 ? suitors_name(suitor) : names[candidate]);
    int card_width = SDL_max(46, 20 + ui_text_w(UI_SMALL, name));
    int cx = (field_x(hm_rd16(g_ram,slot+SLOT_X),width)-view.x)*width/view.w;
    int feet = (int)hm_rd16(g_ram,slot+SLOT_Y)-hm_rd16(g_ram,HM_CAM_Y);
    int row = bound((feet-28-view.y)*224/view.h-19,224-19);
    int card_x = bound(cx-card_width/2,width-card_width);
    /* Stack nearby labels upward when characters stand shoulder to shoulder. */
    for (int j=0; j<i; j++) {
      if (card_x <= cards[j].x + cards[j].w && cards[j].x <= card_x + card_width && abs(cards[j].y-row)<20)
        row = cards[j].y >= 20 ? cards[j].y-20 : cards[j].y+20;
    }
    cards[i] = (SDL_Rect){card_x,row,card_width,19};
    unsigned love = suitor >= 0 ? (unsigned)suitors_love(suitor) : hm_rd16(g_ram,HM_HEARTS_BASE+2*candidate);
    if (love > 999) love = 999;
    hud_frame(card_x,row,card_width,19,C_WOOD_EDGE,C_PAPER);
    ui_image(card_x+2,row+2,s_face[candidate],16,16);
    ui_text(UI_SMALL,card_x+18,row+8,name,C_INK);
    unsigned red = (love*255 + 499)/999;
    ui_heart_pixels(card_x+18,row+11,UI_RGB(red << 16),UI_RGB((red/2) << 16),0);
    snprintf(text,sizeof text,"x %u",(love+50)/100);
    ui_text(UI_SMALL,card_x+27,row+17,text,C_INK);
  }
  return true;
}

static void draw_farm(int x, int y)
{
  static const char *weather[12] = { "Sunny", "Rain", "Snow", "Hurricane", "Fair", "Storm",
    "Flower Festival", "Harvest Festival", "Thanksgiving",
    "Star Night Festival", "New Year", "Egg Festival" };
  uint8_t *r = g_ram;
  char v[64];
  int row = 0, col = 0;
#define ITEM(label, ...) do { snprintf(v, sizeof v, __VA_ARGS__); \
    int ix = x + col * 120, iy = y + row * 19; \
    ui_text(UI_SMALL, ix, iy + 8, T(label), C_INK_SOFT); ui_text_r(UI_BODY, ix + 114, iy + 16, v, C_INK); \
    ui_hline(ix, iy + 18, 114, C_PAPER_LINE); \
    if (++row == 5) { row = 0; col++; } } while (0)
  ITEM("Time", "%u:%02u", r[HM_HOUR], (r[HM_MINUTES] % 15) * 4);
  ITEM("Shipped today", "%u G", (unsigned)hm_rd24(r, HM_SHIPPING_MONEY) * 10u);
  ITEM("Lumber", "%u", hm_rd16(r, HM_STORED_WOOD));
  ITEM("Fodder", "%u", hm_rd16(r, HM_STORED_GRASS));
  ITEM("Cows", "%u", r[HM_COW_N]);
  ITEM("Happiness", "%u / 999", hm_rd16(r, HM_HAPPINESS));
  ITEM("Dog hugs", "%u", hm_rd16(r, HM_DOG_HUGS));
  ITEM("Tomorrow's weather", "%s", r[HM_WEATHER_TOMORROW] < 12 ? T(weather[r[HM_WEATHER_TOMORROW]]) : "?");
  ITEM("Stamina", "%u / %u", r[HM_CURRENT_STAMINA], r[HM_MAX_STAMINA]);
#undef ITEM
}

/* ── The animals: the barn's cows and the coop's chickens ─────────────
 * Their records (animals.c): a cow 16 bytes at $7E:C1C6 (+0 status: 02
 * newborn calf, 04 calf, 08 adult, 10 cranky, 20 sick, 40 pregnant; +1
 * today: 01 brushed, 02 milked, 04 talked to; +2 the map, $27 the barn;
 * +3 days left sick; +4 happiness, the milk's size: below $60 S, below $C0
 * M, else L); a chicken 8 bytes at $7E:C286 (+0: 02 egg, 04 chick, 08 hen,
 * 10 hungry; +1 the map, $28 the coop). Pictures: the game's own sprites
 * (cow $1C7, calf $1BA, hen $212, chick $217, the egg item $23). */
enum { COWS = 12, CHICKENS = 13, ANIMAL_CAPACITY = COWS + CHICKENS + 2, ROWS_SHOWN = 5 };
static const uint8_t *cow(int i) { return &g_ram[HM_COW_DATA + 16 * i]; }
static const uint8_t *hen(int i) { return &g_ram[HM_CHICKEN_DATA + 8 * i]; }
/* the animals there are, cows first: (section 0 cow / 1 chicken, slot) */
static int animal_list(int sec[ANIMAL_CAPACITY], int slot[ANIMAL_CAPACITY])
{
  int n = 0;
  for (int pet=0; pet<2; pet++) if (pet_owned(pet)) { sec[n] = 2+pet; slot[n++] = 0; }
  for (int i = 0; i < COWS; i++) if (cow(i)[0]) { sec[n] = 0; slot[n] = i; n++; }
  for (int i = 0; i < CHICKENS; i++) if (hen(i)[0]) { sec[n] = 1; slot[n] = i; n++; }
  return n;
}
static void animals_move(int dx, int dy)
{
  int sec[ANIMAL_CAPACITY], slot[ANIMAL_CAPACITY];
  int n = animal_list(sec, slot);
  (void)dx;
  if (!n) { s.ac = s.ar = 0; return; }
  if (dy) s.ac = (s.ac + n + dy) % n;
  if (s.ac >= n) s.ac = n - 1;
  if (s.ac < s.ar) s.ar = s.ac;
  if (s.ac >= s.ar + ROWS_SHOWN) s.ar = s.ac - ROWS_SHOWN + 1;
}
/* the animal's picture, the game's own sprite, in a w x h box at (x, y) */
static void animal_picture(int sec, int i, int x, int y, int w, int h)
{
  if (sec >= 2) { pet_art(sec-2,x+(w-h)/2,y,h); return; }
  static uint32_t px[48 * 24];
  uint8_t st = sec == 0 ? cow(i)[0] : hen(i)[0];
  bool ok;
  if (sec == 0) ok = mods_sprite((st & 0x08) ? 0x1C7 : 0x1BA, false, px, w, h);
  else if (st & 0x02) {
    uint32_t e[256];
    ok = mods_item_sprite(0x23, 0, e);
    memset(px, 0, sizeof px);
    for (int j = 0; ok && j < 16 && j < h; j++)
      for (int k = 0; k < 16 && k + (w - 16) / 2 < w; k++) px[j * w + k + (w - 16) / 2] = e[j * 16 + k];
  } else ok = mods_sprite((st & 0x08) ? 0x212 : 0x217, false, px, w, h);
  if (!ok) return;
  for (int j = 0; j < h; j++)
    for (int k = 0; k < w; k++) if (px[j * w + k]) ui_px(x + k, y + j, px[j * w + k]);
}
static void animal_name(int sec, int i, char *buf, size_t n)
{
  if (sec >= 2) { snprintf(buf,n,"%s",sec == 2 ? T("Dog") : T("Horse")); return; }
  snprintf(buf, n, "%s %d", sec == 0 ? T("Cow") : T("Chicken"), i + 1);
}
/* fed today, as the night's meal will see it (src/animals.c): a grown cow
 * in the barn with food in her trough ($0932 bit n: her own, or 12 while
 * pregnant) or fed by hand (mods_hand_fed); a hen in the coop among the
 * first $0931 hens there (the night gives the boxes filled to the coop's
 * hens in their order). 1 fed, 0 not yet; -1 none of this: calves (they
 * need none in the barn), chicks, eggs, and those outside (they graze) */
static int animal_fed(int sec, int i)
{
  if (sec == 0) {
    const uint8_t *c = cow(i);
    if (!(c[0] & 0x08) || c[2] != 0x27) return -1;
    int n = (c[0] & 0x40) ? 12 : i;
    return ((hm_rd16(g_ram, HM_COW_TROUGHS) | mods_hand_fed()) >> n) & 1;
  }
  const uint8_t *h = hen(i);
  if (!(h[0] & 0x08) || h[1] != 0x28) return -1;
  int before = 0;
  for (int j = 0; j < i; j++) if ((hen(j)[0] & 0x08) && hen(j)[1] == 0x28) before++;
  return before < g_ram[HM_CHICKENS_FED];
}
/* like the girls' hearts: a row each, the cows with ten hearts of
 * happiness (0-255; the chickens have none), and the food they ate when
 * they are fed today (animal_fed) */
static void draw_animals(int x, int y)
{
  int sec[ANIMAL_CAPACITY], slot[ANIMAL_CAPACITY];
  int n = animal_list(sec, slot);
  if (!n) { ui_text(UI_BODY, x + 4, y + 40, T("No animals yet."), C_INK_SOFT); return; }
  if (s.ac >= n) s.ac = n - 1;
  for (int r = 0; r < ROWS_SHOWN && s.ar + r < n; r++) {
    int k = s.ar + r, sc = sec[k], i = slot[k];
    int ry = y + 1 + r * 19;
    bool sel = k == s.ac;
    if (sel) ui_rect(x - 2, ry - 1, 240, 19, C_SELECT);
    ui_rect(x, ry, 36, 18, C_WOOD_EDGE);
    ui_rect(x + 1, ry + 1, 34, 16, C_PAPER_DARK);
    animal_picture(sc, i, x + 2, ry + 1, 32, 16);
    char name[32]; animal_name(sc, i, name, sizeof name);
    ui_text(UI_BODY, x + 42, ry + 13, name, C_INK);
    if (sc == 0) {
      unsigned v = cow(i)[4];
      unsigned full = (v * 10 + 127) / 255;
      uint32_t col = heart_colour(v * 1000 / 256);
      for (int h = 0; h < 10; h++) ui_heart(x + 112 + h * 9, ry + 6, col, (unsigned)h < full);
      char num[8]; snprintf(num, sizeof num, "%u", v);
      ui_text_r(UI_SMALL, x + 236, ry + 12, num, C_INK_SOFT);
    } else if (sc == 1) {
      uint8_t st = hen(i)[0];
      const char *kind = (st & 0x02) ? T("egg in the incubator") : (st & 0x04) ? T("chick") : T("hen");
      ui_text(UI_SMALL, x + 112, ry + 12, kind, C_INK_SOFT);
    }
    if (animal_fed(sc, i) == 1) mods_bag_icon(x + 203, ry + 1, sc == 0 ? 0x1A : 0x19);   /* fed today: fodder / chicken feed */
    if (r < ROWS_SHOWN - 1 && k < n - 1) ui_hline(x + 40, ry + 18, 196, C_PAPER_LINE);
  }
  /* more above / below */
  if (s.ar > 0) for (int j = 0; j < 3; j++) ui_hline(x + 237 - j, y - 2 + j, 1 + 2 * j, C_WOOD_DARK);
  if (s.ar + ROWS_SHOWN < n) for (int j = 0; j < 3; j++) ui_hline(x + 235 + j, y + 96 + j, 5 - 2 * j, C_WOOD_DARK);
}
static void animal_details(int x)
{
  int sec[ANIMAL_CAPACITY], slot[ANIMAL_CAPACITY];
  int n = animal_list(sec, slot);
  if (!n) { ui_text(UI_BODY, x, 193, T("No animals yet."), C_INK_SOFT); return; }
  if (s.ac >= n) s.ac = n - 1;
  int i = slot[s.ac];
  char a[96], b[128];
  if (sec[s.ac] >= 2) {
    animal_name(sec[s.ac],i,a,sizeof a);
    ui_text(UI_BODY,x,193,a,C_INK);
    if (sec[s.ac] == 2) {
      snprintf(b,sizeof b,"%s: %u",T("Dog hugs"),hm_rd16(g_ram,HM_DOG_HUGS));
      ui_text(UI_SMALL,x,205,b,C_INK_SOFT);
    }
    return;
  }
  if (sec[s.ac] == 0) {
    const uint8_t *c = cow(i);
    if (!c[0]) { ui_text(UI_BODY, x, 193, T("(empty)"), C_INK_SOFT); return; }
    bool adult = c[0] & 0x08;
    snprintf(a, sizeof a, "%s %d · %s", T("Cow"), i + 1, adult ? T("adult") : T("calf"));
    if (c[0] & 0x20) { char t[40]; snprintf(t, sizeof t, T(" · sick (%u days)"), c[3]); strncat(a, t, sizeof a - strlen(a) - 1); }
    if (c[0] & 0x40) strncat(a, T(" · pregnant"), sizeof a - strlen(a) - 1);
    if (c[0] & 0x10) strncat(a, T(" · cranky"), sizeof a - strlen(a) - 1);
    int fed = animal_fed(0, i);
    if (fed >= 0) strncat(a, fed ? T(" · fed today") : T(" · not fed yet"), sizeof a - strlen(a) - 1);
    ui_text(UI_BODY, x, 193, a, C_INK);
    const char *milk = c[4] < 0x60 ? "S" : c[4] < 0xC0 ? "M" : "L";
    snprintf(b, sizeof b, T("Happiness %u/255"), c[4]);
    if (adult && !(c[0] & 0x40)) { char t[24]; snprintf(t, sizeof t, T(" · milk %s"), milk); strncat(b, t, sizeof b - strlen(b) - 1); }
    char t[96];
    const char *yes = T("yes"), *no = T("no");
    snprintf(t, sizeof t, " · %s %s · %s %s%s%s%s%s", T("brushed"), (c[1] & 1) ? yes : no, T("talked"), (c[1] & 4) ? yes : no,
             adult ? " · " : "", adult ? T("milked") : "", adult ? " " : "", adult ? ((c[1] & 2) ? yes : no) : "");
    strncat(b, t, sizeof b - strlen(b) - 1);
    ui_text(UI_SMALL, x, 205, b, C_INK_SOFT);
  } else {
    const uint8_t *h = hen(i);
    if (!h[0]) { ui_text(UI_BODY, x, 193, T("(empty)"), C_INK_SOFT); return; }
    const char *kind = (h[0] & 0x02) ? T("egg in the incubator") : (h[0] & 0x04) ? T("chick") : T("hen");
    snprintf(a, sizeof a, "%s %d · %s", T("Chicken"), i + 1, kind);
    if (h[0] & 0x10) strncat(a, T(" · hungry"), sizeof a - strlen(a) - 1);
    int fed = animal_fed(1, i);
    if (fed >= 0) strncat(a, fed ? T(" · fed today") : T(" · not fed yet"), sizeof a - strlen(a) - 1);
    ui_text(UI_BODY, x, 193, a, C_INK);
    ui_text(UI_SMALL, x, 205, h[1] == 0x28 ? T("In the coop") : T("Outside"), C_INK_SOFT);
  }
}

static const char *swap_label(void)
{
  return host_show_button_hints() ? T("X  hand ↔ backpack") : T("Swap tools");
}

static void store_label(char *label, size_t size)
{
  if (host_show_button_hints() && s.cy>=0) snprintf(label,size,"Y / O  %s",T("Move items"));
  else if (!g_cfg.remote_tool_shed) label[0] = 0;
  else if (host_show_button_hints()) snprintf(label,size,"%s %s",T("Y  put away in"),T("the tool shed"));
  else snprintf(label,size,"%s",T("Store in shed"));
}

static void draw_textbox(void)
{
  ui_frame(4, 176, 248, 44, C_PAPER);
  ui_vline(9,183,29,C_PAPER_LINE);
  int x = 13;
  if (s.tab==0) {
    ui_frame(185,146,58,16,s.moving ? C_SELECT : C_CREAM);
    ui_text_c(UI_SMALL,214,157,s.moving ? T("Cancel") : T("Move items"),C_INK);
    if (s.moving) {
      ui_text(UI_SMALL,x,193,s.source<0 ? T("Choose an item to move.") : T("Choose a destination slot."),C_INK);
      return;
    }
  }
  if (on_bag()) {
    if (s.message[0]) ui_text_wrap(ui_text_w(UI_BODY,s.message)<=230 ? UI_BODY : UI_SMALL,x,190,230,9,2,s.message,C_GREEN_DARK);
    else if (!player_free()) ui_text(UI_BODY, x, 193, T("(only while you can move)"), C_RED);
    else if (s.tool_preview) ui_text(UI_SMALL, x, 193, T("Tap twice to select, or drag to a slot."), C_INK);
    else ui_text(UI_SMALL, x, 193, T("Tap twice to select, or drag to a slot."), C_INK);
    if (host_show_button_hints()) ui_text(UI_SMALL, x, 205, T("Q  put what you carry in / take the last out"), C_INK_SOFT);
  } else if (s.tab == 0) {
    if (s.message[0]) ui_text_wrap(ui_text_w(UI_BODY,s.message)<=230 ? UI_BODY : UI_SMALL,x,190,230,9,2,s.message,C_GREEN_DARK);
    else if (s.cy >= 0 && !g_cfg.remote_tool_shed) ui_text_wrap(UI_SMALL,x,190,230,9,2,T("Go to the tool shed to pick up or store tools."),C_INK);
    else if (!player_free()) ui_text(UI_BODY, x, 193, T("(only while you can move)"), C_RED);
    else if (s.tool_preview) ui_text(UI_SMALL, x, 193, T("Tap twice to select, or drag to a slot."), C_INK);
    else ui_text(UI_SMALL, x, 193, T("Tap twice to select, or drag to a slot."), C_INK);
    char help[128];
    char store[80]; store_label(store,sizeof store);
    snprintf(help, sizeof help, "%s    %s", swap_label(), store);
    ui_text(UI_SMALL, x, 205, help, C_INK_SOFT);
  } else if (s.tab == 3) {
    animal_details(x);
  } else if (s.tab == 1 && s.page && g_cfg.male_suitors) {
    ui_text(UI_SMALL, x, 192, T("Marks: 500 heart event · 1000 Blue Feather"), C_INK);
    ui_text(UI_SMALL, x, 201, T("Up / Down  the girls"), C_INK_SOFT);
  } else if (s.tab == 1) {
    ui_text(UI_SMALL, x, 192, T("Marks: 200 heart event · 450 first child ·"), C_INK);
    ui_text(UI_SMALL, x, 201, g_cfg.male_suitors ? T("650 second child · Up / Down  the men")
                                                 : T("650 second child · maximum 999"), C_INK);
  } else {
    char d[96];
    snprintf(d, sizeof d, T("%s, %s %u, Year %u"), T(kDays[g_ram[HM_WEEKDAY] % 7]),
             T(kSeasons[g_ram[HM_SEASON] & 3]), g_ram[HM_DAY], g_ram[HM_YEAR] + 1u);
    ui_text(UI_BODY, x, 196, d, C_INK);
  }
  if (s.live) ui_text(UI_SMALL, x, 214, T("Tap to choose  ·  the game goes on"), C_INK_SOFT);
  else if (host_show_button_hints()) ui_text(UI_SMALL, x, 214, T("B / M / Esc  close     ·     the game is paused"), C_INK_SOFT);
  /* the blinking-arrow corner of a game text box, standing still */
  for (int j = 0; j < 3; j++) ui_hline(241 + j, 210 + j, 5 - 2 * j, C_WOOD_DARK);
}

static uint32_t s_canvas[LW * LH];

static void render(void)
{
  ui_target(s_canvas, LW, LH);
  ui_checker();
  draw_top();
  draw_tabs();
  ui_frame(4, 68, 248, 106, C_PAPER);
  if (s.tab == 0) draw_tools(12, 72);
  else if (s.tab == 1) draw_hearts(10, 73);
  else if (s.tab == 3) draw_animals(10, 72);
  else draw_farm(12, 73);
  draw_textbox();
}

/* ── Input ───────────────────────────────────────────────────────────── */
static void move(int dx, int dy)
{
  if (s.tab == 3) { animals_move(dx, dy); return; }
  if (s.tab == 1 && dy && g_cfg.male_suitors) { s.page ^= 1; return; }
  if (s.tab != 0) { if (dx) s.tab = (s.tab + ntabs() + dx) % ntabs(); return; }
  s.message[0] = 0;
  if (dy) {
    int rows = inv_rows();
    s.cy += dy;
    if (s.cy < -1) s.cy = rows - 1;
    if (s.cy >= rows) s.cy = -1;
    if (s.cy < 0) s.cx = s.cx >= GRID_COLS / 2 ? 1 : 0;
    else if (dy > 0 && s.cy == 0) s.cx = s.cx ? 5 : 1;
    else if (s.cy < GRID_ROWS && s.cx >= GRID_COLS) s.cx = GRID_COLS - 1;
  }
  if (dx) {
    int cols = s.cy < 0 ? 2 : s.cy == BAG_ROW ? 9 : GRID_COLS;
    s.cx = (s.cx + cols + dx) % cols;
  }
  if (s.cy == BAG_ROW) mods_bag_select(s.cx);   /* the place the bag key works on */
}
static void tab(int dir) { s.moving=false; s.tab = (s.tab + ntabs() + dir) % ntabs(); s.message[0] = 0; }

void pause_action(char a)
{
  s.tool_preview = false;
  switch (a) {
    case 'u': move(0, -1); break;
    case 'd': move(0, +1); break;
    case 'l': move(-1, 0); break;
    case 'r': move(+1, 0); break;
    case 'L': tab(-1); break;
    case 'R': tab(+1); break;
    case 'A': action_a(); break;
    case 'X': action_x(); break;
    case 'Y': if (s.cy<0 && !s.moving) action_y(); else toggle_move(); break;
    case 'O': toggle_move(); break;
    case 'B': s.open = false; break;
  }
}

/* ── The mouse (with mouse controls on) ───────────────────────────────
 * Pointing moves the cursor (the tabs, the hand and backpack, the shed, the
 * crop bag, the animals); a left click there is A, and on the help lines
 * does what they say (X swap, Y put away, close); the right click closes;
 * the wheel goes through the animals. (mx, my): the menu's own 256 x 224. */
static bool hit(int mx, int my, int x, int y, int w, int h) { return mx >= x && my >= y && mx < x + w && my < y + h; }
static bool text_hit(int mx, int my, int x, int base, const char *t)
{
  return hit(mx, my, x - 2, base - 9, ui_text_w(UI_SMALL, t) + 4, 12);
}
static int inventory_hit(int mx,int my,int *col,int *row)
{
    int cx = 0, cy = -9;
    if (hit(mx, my, 104, 8, 26, 26)) { cx = 0; cy = -1; }
    else if (hit(mx, my, 134, 8, 26, 26)) { cx = 1; cy = -1; }
    for (int i = 0; i < NTOOLS && cy == -9; i++)
      if (hit(mx, my, 12 + (i % GRID_COLS) * 21, 83 + (i / GRID_COLS) * grid_pitch(), 20, grid_pitch()-1)) { cx = i % GRID_COLS; cy = i / GRID_COLS; }
    for (int i = 0; i < 9 && cy == -9 && g_cfg.crop_bag; i++)
      if (hit(mx, my, 12 + i * 18, 72 + 11 + GRID_ROWS * 21 + 1, 18, 18)) { cx = i; cy = BAG_ROW; }
    *col=cx; *row=cy;
    if (cy==-9) return -1;
    if (cy==-1) return HAND_SLOT+cx;
    return cy==BAG_ROW ? NTOOLS+cx : cy*GRID_COLS+cx;
}
static struct { int source,x,y,start_x,start_y; bool active; } drag={.source=-1};
bool pause_drag(int width,int x,int y,int phase)
{
  x-=(width-LW)/2;
  int cx,cy,slot=inventory_hit(x,y,&cx,&cy);
  if (phase==0) {
    drag.source=s.tab==0 && slot_item(slot) ? slot : -1;
    drag.start_x=x; drag.start_y=y; drag.active=false;
    return false;
  }
  if (phase==3 || s.tab!=0) { drag.source=-1; drag.active=false; return false; }
  if (drag.source<0) return false;
  drag.x=x; drag.y=y;
  if (abs(x-drag.start_x)+abs(y-drag.start_y)>=4) drag.active=true;
  bool active=drag.active;
  if (phase==2) {
    if (active) {
      if (slot>=0) { s.cx=cx; s.cy=cy; transfer(drag.source,slot); }
      s.moving=s.tool_preview=false; s.source=-1;
    }
    drag.source=-1; drag.active=false;
  }
  return active;
}
void pause_mouse(int width, int mx, int my, bool moved, bool click, bool rclick, int wheel)
{
  bool confirm = s.tool_preview;
  if (click) s.tool_preview = false;
  if (rclick) { s.open = false; return; }
  if (wheel && s.tab == 3) animals_move(0, -wheel);
  if (mx < 0 || (!moved && !click)) return;
  if (width && show_back_button() && hit(mx,my,width-CLOSE_W-CLOSE_MARGIN,CLOSE_MARGIN,CLOSE_W,CLOSE_H)) {
    if (click) {
      if (s.moving) toggle_move();
      else if (s.tab) { s.tab=0; s.message[0]=0; s.tool_preview=false; }
      else s.open=false;
    }
    return;
  }
  if (width) mx -= (width-LW)/2;
  for (int t = 0, x = 8; t < ntabs(); t++) {                    /* the tabs */
    int w = ui_text_w(UI_SMALL, T(kTabs[t])) + 12;
    if (hit(mx, my, x, 53, w, 17)) { if (click && s.tab != t) { s.moving=false; s.tab = t; s.message[0] = 0; } return; }
    x += w + 2;
  }
  if (click && host_show_button_hints() && text_hit(mx, my, 12, 214, T("B / M / Esc  close"))) { s.open = false; return; }
  if (s.tab == 0) {
    if (click && hit(mx,my,185,146,58,16)) { toggle_move(); return; }
    int cx=0,cy=-9;
    inventory_hit(mx,my,&cx,&cy);
    if (cy != -9) {
      if (cy == BAG_ROW) mods_bag_select(cx);
      bool same = cx == s.cx && cy == s.cy;
      if (!same) { s.tool_preview = false; s.cx = cx; s.cy = cy; s.message[0] = 0; }
      if (click) {
        if (s.moving) { move_item(); return; }
        if (cy >= 0 && !on_bag() && !g_cfg.remote_tool_shed) {
          say(T("Go to the tool shed to pick up or store tools."));
          return;
        }
        if ((s.open || !on_bag()) && cy >= 0 && !(same && confirm)) {
          s.tool_preview = slot_item(current_slot()) != 0;
          s.message[0] = 0;
        }
        else action_a();
      }
      return;
    }
    if (click && on_bag() &&                                   /* the bag's help line: ship them */
        hit(mx, my, bag_help_x_at(12) - 2, 193 - 11, ui_text_w(UI_BODY, bag_help_x()) + 4, 14)) { action_x(); return; }
    if (click && !on_bag()) {                                  /* the help line */
      const char *xs = swap_label();
      char ys[96]; store_label(ys,sizeof ys);
      int x2 = 12 + ui_text_w(UI_SMALL, xs) + ui_text_w(UI_SMALL, "    ");
      if (text_hit(mx, my, 12, 205, xs)) action_x();
      else if (ys[0] && text_hit(mx, my, x2, 205, ys)) { if (host_show_button_hints() && s.cy>=0) toggle_move(); else action_y(); }
    }
  } else if (s.tab == 3) {
    int sec[ANIMAL_CAPACITY], slot[ANIMAL_CAPACITY];
    int n = animal_list(sec, slot);
    for (int r = 0; r < ROWS_SHOWN && s.ar + r < n; r++)
      if (hit(mx, my, 8, 72 + r * 19, 242, 19)) s.ac = s.ar + r;
  }
}

/* ── Live, on a second screen (second.c) ──────────────────────────────
 * The same menu, drawn every other frame while the game goes on, and used
 * by touch: a tap is a click there (equip, swap, take out, the tabs); on
 * the Animals page a drag scrolls the list. Changes are made between two
 * frames, as the game's own code would. Before a diary is loaded: the
 * floor and a line saying so. */
void pause_live_render(uint32_t *dst)
{
  if (!hm_diary_loaded(g_ram)) {
    ui_target(dst, LW, LH);
    ui_checker();
    ui_frame(28, 92, 200, 40, C_PAPER);
    ui_text_c(UI_BODY, 128, 116, T("Load a diary to begin."), C_INK);
    return;
  }
  if (s.tab >= ntabs()) s.tab = 0;
  if (s.cy >= inv_rows() || s.cy < -1) s.cy = 0;
  s.live = true;
  render();
  s.live = false;
  memcpy(dst, s_canvas, sizeof s_canvas);
}
void pause_live_touch(int action, int x, int y)
{
  static int last_y, acc;
  if (!hm_diary_loaded(g_ram)) return;
  if (s.open) return;
  if (action==0) { last_y=y; acc=0; }
  if (s.tab==0 && pause_drag(LW,x,y,action)) return;
  if (action==2) {
    pause_mouse(0,x,y,true,true,false,0);
    s.open=false;
  } else if (action==1 && s.tab==3) {
    acc += y - last_y; last_y = y;
    while (acc <= -12) { animals_move(0, +1); acc += 12; }
    while (acc >= 12) { animals_move(0, -1); acc -= 12; }
  }
}

bool pause_can_open(void) { return hm_diary_loaded(g_ram); }
void pause_open(void)
{
  drag.source=-1; drag.active=false;
  s.moving=false;
  s.tool_preview = false;
  s.open = true;
  s.message[0] = 0;
  if (s.tab >= ntabs()) s.tab = 0;
  if (s.cy >= inv_rows() || s.cy < -1) s.cy = 0;
}
bool pause_is_open(void) { return s.open; }

/* The menu into dst (dst_w x 224): 256 wide in the middle, the floor
 * carrying on into a widescreen picture's margins. */
void pause_draw(uint32_t *dst, int dst_w)
{
  render();
  if (drag.active) {
    uint8_t item=slot_item(drag.source);
    if (item) mods_bag_icon(drag.x-8,drag.y-8,item);
  }
  int ox = (dst_w - LW) / 2;
  for (int y = 0; y < LH; y++)
    for (int x = 0; x < dst_w; x++) {
      int lx = x - ox;
      dst[y * dst_w + x] = (lx >= 0 && lx < LW) ? s_canvas[y * LW + lx]
                         : ((((lx >> 4) ^ (y >> 4)) & 1) ? C_CHECK_B : C_CHECK_A);
    }
  if (show_back_button()) {
    int x = dst_w-CLOSE_W-CLOSE_MARGIN, y = CLOSE_MARGIN;
    ui_target(dst,dst_w,LH);
    ui_frame(x,y,CLOSE_W,CLOSE_H,C_PAPER);
    if (s.tab || s.moving) {
      ui_hline(x+5,y+7,11,C_WOOD_EDGE);
      for (int i=0;i<5;i++) {
        ui_px(x+5+i,y+7-i,C_WOOD_EDGE);
        ui_px(x+5+i,y+7+i,C_WOOD_EDGE);
      }
    } else for (int i=0; i<7; i++) {
      ui_hline(x+6+i,y+4+i,2,C_WOOD_EDGE);
      ui_hline(x+12-i,y+4+i,2,C_WOOD_EDGE);
    }
  }
}
