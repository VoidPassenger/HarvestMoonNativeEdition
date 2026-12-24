/*
 * mapedit.c — changing tiles of the current map (a tool hits the ground, a
 * crop grows, a fence breaks...).
 *
 * A map exists three times: the tile types the game logic reads
 * ($09B6, GetTileContent), the full BG1 tilemap in WRAM ($7E:2000, what
 * the screen shows, see MEMORIA.md) and the 64x64 window of it in VRAM.
 * Changing a tile updates the first two here; CODE_81A688 then queues DMA
 * transfers for the VRAM (that part writes DMA registers and is not
 * rewritten yet).
 *
 * The "tile changes" table $81:B363 has 6 bytes per entry:
 *   +0 word  offset of the graphics in $A6:A096
 *   +2 byte  rows (of 16x16 tiles)      +3 byte  columns
 *   +4 word  the tile type to write in $09B6 (0 = leave it)
 */
#include <string.h>
#include "hm_decomp.h"
#include "hm_ram.h"   /* from the recompilation project */
#include "hm_vars.h"
#include "hm_regs.h"
#include "farm_extension.h"

/* ── Names of the memory locations used here ────────────────────────────── */
/* ROM tables */
#define TILE_CHANGES      HM_ROM(0x81B363)   /* the tile changes, 6 bytes each: */
#define CHG_GFX           0          /*   16b: the graphics' offset in TILE_GRAPHICS */
#define CHG_ROWS          2          /*   8b: rows of 16x16 tiles */
#define CHG_COLS          3          /*   8b: columns */
#define CHG_TYPE          4          /*   16b: the tile type to write (0 = leave it) */
#define TILE_GRAPHICS     HM_ROM(0xA6A096)   /* ROM, bank $A6 */
#define MAP_ANIMATIONS    HM_ROM(0x81B963)   /* 3 bytes each: a long pointer to a map animation */
#define MAP_ANIM_BANK_AT  2          /*   8b: the pointer's bank */
#define JOINS             HM_ROM(0x82B02A)   /* DATA8_82B02A: 16 entries */
/* A map animation's steps (7 bytes, at [HM_MAP_ANIM]) */
#define STEP_CHANGE       0          /* 16b: the tile change ($FFFF end, $FFFE jump) */
#define STEP_X            2          /* 16b: where, pixels */
#define STEP_Y            4          /* 16b */
#define STEP_FRAMES       6          /* 8b: frames to wait after it */
#define STEP_BYTES        7
#define JUMP_ADDR         2          /* in a $FFFE step: 16b the address to go on at, */
#define JUMP_BANK         4          /*   8b its bank */

/* WRAM */
#define BG1_TILEMAP       0x2000     /* $7E:2000: the map's whole BG1 tilemap (bank $7E) */
#define ANIMATION_WAIT    0x0989     /* DB: frames left before the map animation's next step */
#define VRAM_TILEMAP      0x6000     /* VRAM: the 64x64 window of the BG1 tilemap */

/* Direct page. $72-$99 mean different things in different routines: the names
 * below say whose use each one is. ReadTileChange's results (also read by its
 * callers): */
#define CHANGE_GFX        0x7E   /* 16b: the graphics' offset in TILE_GRAPHICS */
#define CHANGE_COLS       0x80   /* 16b: the columns (the callers then make it 4 x: the
                                  * bytes of a row of the graphics) */
#define CHANGE_ROWS       0x82   /* 16b: the rows */
#define CHANGE_TYPE       0x84   /* 16b: the tile type to write (0 = none) */
/* The graphics being copied: */
#define SOURCE_PTR        0x72   /* long $72-$74: the graphics (AddProgrammedDMA's source) */
#define SOURCE_BANK       0x74
/* DrawTileChange's own uses: */
#define DRAW_COL          0x7E   /* first the tilemap offset of the column (CHANGE_GFX
                                  * after ReadTileChange) */
#define DRAW_ROW          0x80   /* first the tilemap offset of the row (CHANGE_COLS
                                  * after ReadTileChange) */
#define DRAW_STRIDE       0x88   /* tilemap bytes from one row to the next */
#define DRAW_START        0x86   /* the tilemap offset of the top-left corner */
#define TILEMAP_PTR       0x75   /* long $75-$77: where the row goes in BG1_TILEMAP */
#define TILEMAP_PTR_BANK  0x77
#define GFX_ROW_PTR       0x78   /* long $78-$7A: the start of the graphics' row */
#define GFX_ROW_PTR_BANK  0x7A
#define SCREEN_SKIP       0x8E   /* $40 once the row crossed into the next screen */
#define CROSSED           0x90   /* bytes done in the row (+ $40 at a screen crossing) */
/* SetTileTypeBlock's own uses (DrawWholeMap: TILE_X / TILE_Y too): */
#define BLOCK_TYPE        0x99   /* 8b: the tile type */
#define TILE_X            0x82   /* 16b: the position, pixels (CHANGE_ROWS elsewhere) */
#define TILE_Y            0x84   /* 16b (CHANGE_TYPE elsewhere) */
#define BLOCK_COLS        0x86   /* 16b: the block's columns */
#define BLOCK_ROWS        0x88   /* 16b: its rows */
#define BLOCK_ROW16       0x8E   /* 8b (read as 16b): 16 x the row */
#define BLOCK_COL16       0x90   /* 8b (read as 16b): 16 x the column */
/* QueueTileGraphicsDMA's own uses: */
#define QUEUE_COL         0x7E   /* the tile's column (CHANGE_GFX after ReadTileChange) */
#define QUEUE_ROW         0x80   /* the tile's row (CHANGE_COLS after ReadTileChange) */
#define QUEUE_VRAM        0x86   /* the VRAM address of the top-left corner */
#define ROW_SOURCE        0x75   /* long $75-$77: the start of the graphics' row */
#define ROW_SOURCE_BANK   0x77
#define FIRST_CHANNEL     0x92   /* 8b: the pair's first DMA channel (2, then 0) */
#define DMA_CHANNEL       0x27   /* 8b: AddProgrammedDMA's channel */
#define DMA_B_ADDRESS     0x29   /* 8b: its destination register (B-bus, $21xx) */
/* DrawWholeMap's own uses: */
#define JOIN_MASK         0x86   /* the neighbours of the same kind (left 8, right 2,
                                  * up 4, down 1) */
#define JOIN_ADD          0x94   /* 8b: JOINS[mask] - 1, added to the drawing */
/* The map animation (StartMapAnimation, RunMapAnimation): */
#define ANIM_ENTRY        0x7E   /* StartMapAnimation: the entry asked for */
#define JUMP_PTR          0x72   /* RunMapAnimation: long $72-$74, a jump's target */
#define JUMP_PTR_BANK     0x74
/* Others: */
#define MAP_OBJ_PTR       0x07   /* long $07-$09: the map object worked on (objects.c) */

static void push16(uint8_t *ram, HmRegs *r, uint16_t v)
{
  hm_push8(ram, r, (uint8_t)(v >> 8));
  hm_push8(ram, r, (uint8_t)v);
}
static uint16_t pull16(uint8_t *ram, HmRegs *r)
{
  uint8_t lo = hm_pull8(ram, r);
  return (uint16_t)(lo | hm_pull8(ram, r) << 8);
}

/* ─────────────────────────────────────────────────────────────────────────
 * ReadTileChange ($81:A801, JSL, RTL). A = entry of the tile-changes table;
 * $7E = graphics offset, $82 = rows, $80 = columns, $84 = tile type.
 * Leftovers: A = $84, X = 6 A + 4, C from the 6 A sum.
 * ───────────────────────────────────────────────────────────────────────── */
void hm_ReadTileChange(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x81A801);
  uint16_t n = r->a;
  uint32_t s = (uint32_t)(uint16_t)(n << 2) + n;      /* ASL; ASL; CLC; ADC */
  s = (s & 0xFFFF) + n + (s > 0xFFFF);                 /* ADC (carry chained) */
  r->c = s > 0xFFFF;
  uint16_t x = (uint16_t)s;
  hm_dp_w16(ram, r, CHANGE_GFX, hm_bus_rd16(ram, TILE_CHANGES + x));
  hm_dp_w16(ram, r, CHANGE_ROWS, hm_bus_rd8(ram, TILE_CHANGES + (uint16_t)(x + CHG_ROWS)));
  hm_dp_w16(ram, r, CHANGE_COLS, hm_bus_rd8(ram, TILE_CHANGES + (uint16_t)(x + CHG_COLS)));
  r->a = hm_bus_rd16(ram, TILE_CHANGES + (uint16_t)(x + CHG_TYPE));
  hm_dp_w16(ram, r, CHANGE_TYPE, r->a);
  r->x = (uint16_t)(x + CHG_TYPE);
}

/* ─────────────────────────────────────────────────────────────────────────
 * DrawTileChange ($81:A83A, JSL, RTL). A = tile change, X/Y = position in
 * pixels. Copies its graphics (rows x columns of 16x16 tiles, each 2x2
 * tilemap entries) from $A6:A096 into the BG1 tilemap at $7E:2000. The
 * tilemap is 32 entries wide per screen and the map is $0181 screens wide
 * (1, 2 or 4); crossing to the next 32-entry screen skips $40 bytes.
 * Leftovers: $72-$7A pointers, $86 start, $88 row stride, $8E/$90 the
 * screen-crossing counters; A = the final $7E, X = $80, Y = rows, C = 1.
 * ───────────────────────────────────────────────────────────────────────── */
#define RET_83A_CHANGES 0xA88A   /* JSL ReadTileChange at $81:A887 */

bool hm_livestock_interior(const uint8_t *ram, unsigned map)
{
  return hm_livestock_expanded(ram) && (map == HM_BARN_MAP || map == HM_COOP_MAP);
}

/* The east wall and its fixtures move as a unit. Pen end caps move up
 * with the shortened rows, so removing a trough never cuts through a pen. */
static bool new_barn_floor(unsigned x, unsigned y)
{
  if (y < 4 || y > 22) return false;
  if (x >= 27 && x <= 28 && y >= 20) return true;
  if (x >= 3 && x < 5) return y <= 20;
  if (x >= 5 && x <= 12) return y >= 17 && (x >= 11 || y <= 20);
  if (x >= HM_BARN_LEFT_MATERNITY_COLUMN - 2 && x <= HM_BARN_LEFT_MATERNITY_COLUMN && y >= 21)
    return false;
  return x >= 13 && x < 25 && !(x >= 17 && y <= 16);
}
static unsigned coop_east_fixtures(unsigned y)
{
  return ((y >= HM_COOP_INCUBATOR_UPPER - 1 && y <= HM_COOP_INCUBATOR_UPPER + 1) ||
          (y >= HM_COOP_INCUBATOR_LOWER - 1 && y <= HM_COOP_INCUBATOR_LOWER + 1)) ? 3 : 2;
}

static bool new_coop_floor(unsigned x, unsigned y)
{
  if ((y == 11 && x == 4) || (y == 12 && x == 12)) return true;
  return y >= 4 && y < HM_COOP_EXIT_ROW && x >= 13 && x < HM_COOP_ROOM_TILES - coop_east_fixtures(y);
}
static bool barn_left_dispenser(unsigned x, unsigned y)
{
  return (x == 1 && y >= 9 && y <= 12) || (x == 0 && (y == 10 || y == 11));
}

static void livestock_room_source(bool cow, unsigned x, unsigned y, unsigned *sx, unsigned *sy)
{
  *sx = x;
  *sy = y;
  if (cow) {
    if (barn_left_dispenser(x, y)) *sx = 15 - x;
    else if (x >= 25) *sx = x - (HM_BARN_ROOM_TILES - 16);
    else if (x >= 5 && x <= 12 && y >= 3 && y <= 16) *sx = x - HM_BARN_LEFT_PEN_SHIFT;
    else if (x >= 17 && y >= 3 && y <= 16) *sx = x - (HM_BARN_ROOM_TILES - 16);
    else if (x >= 3 && x < 5 && y == 3) *sx = 10;
    else if (x >= HM_BARN_LEFT_MATERNITY_COLUMN - 2 && x <= HM_BARN_LEFT_MATERNITY_COLUMN &&
             (y == 21 || y == 22))
      *sx = x - HM_BARN_LEFT_MATERNITY_COLUMN + 12;
    else if (x >= 11) *sx = y == 3 ? 12 : 10;
    if (x == 29 && y >= 20 && y <= 22) *sy = 19;
    if (y == 16 && ((x >= 5 && x <= 12) || (x >= 17 && x <= 24))) *sy = 18;
  } else if (x >= 14) {
    if (y >= HM_COOP_FEED_ROW - 1 && y <= HM_COOP_FEED_ROW + 1) {
      /* Extend the middle of the original rack before its last slot and end cap. */
      *sx = x < HM_COOP_ROOM_TILES - 3 ? 3 : x - (HM_COOP_ROOM_TILES - 16);
    } else {
      if (x >= HM_COOP_ROOM_TILES - coop_east_fixtures(y)) {
        *sx = x - (HM_COOP_ROOM_TILES - 16);
        if (y >= HM_COOP_INCUBATOR_UPPER - 1 && y <= HM_COOP_INCUBATOR_UPPER + 1)
          *sy += HM_COOP_INCUBATOR_LOWER - HM_COOP_INCUBATOR_UPPER;
      } else {
        *sx = 10;
      }
    }
  }
}
/* Collision for a worker in the other room. Read the original tile
 * through the same room expansion mapping without changing the live map. */
uint8_t hm_livestock_room_tile(uint8_t *ram, unsigned map, unsigned x, unsigned y)
{
  bool cow=map==HM_BARN_MAP;
  unsigned sx=x, sy=y;
  if (hm_livestock_expanded(ram)) {
    if (cow) {
      for (unsigned i=0;i<HM_LIVESTOCK_LIMIT+HM_BARN_MATERNITY_STALLS;i++) {
        int tx,ty;
        hm_trough_position(true,true,i,&tx,&ty);
        if (x==(unsigned)tx/16 && y==(unsigned)ty/16) return 0xE2+i%12;
      }
    } else if (y==HM_COOP_FEED_ROW && x>=HM_COOP_FEED_FIRST && x<HM_COOP_FEED_FIRST+HM_LIVESTOCK_LIMIT)
      return 0xE2+(x-HM_COOP_FEED_FIRST)%12;
    if (cow ? new_barn_floor(x,y) : new_coop_floor(x,y)) return 0xA0;
    livestock_room_source(cow,x,y,&sx,&sy);
  }
  uint32_t entry=hm_rom_at(0x82B174)+map*3;
  uint32_t source=hm_bus_rd16(ram,entry) | (uint32_t)hm_bus_rd8(ram,entry+2)<<16;
  return hm_bus_rd8(ram,source+sy*16+sx);
}

void hm_livestock_widen_map(uint8_t *ram, unsigned map)
{
  bool cow = map == HM_BARN_MAP;
  enum { TILE_ROWS = 32, SOURCE_WIDTH = 16, STREAM_WIDTH = 64 };
  unsigned width = cow ? HM_BARN_ROOM_TILES : HM_COOP_ROOM_TILES;
  uint8_t *picture = ram + BG1_TILEMAP;
  uint8_t original_picture[TILE_ROWS * SOURCE_WIDTH * 8], original_tiles[TILE_ROWS * SOURCE_WIDTH];
  unsigned height = cow ? TILE_ROWS : 16;
  uint8_t *tiles = ram + HM_MAP_TILES;
  memcpy(original_picture, picture, height * SOURCE_WIDTH * 8);
  memcpy(original_tiles, tiles, height * SOURCE_WIDTH);
  memset(picture, 0, 0x8000);
  memset(tiles, 0xA1, 0x1000);

  static const uint8_t floor_at[2][3][2] = {
    { {3, 6}, {6, 12}, {11, 11} }, { {12, 4}, {2, 5}, {13, 5} }
  };
  for (unsigned y = 0; y < height; y++) {
    for (unsigned x = 0; x < width; x++) {
      unsigned sx, sy;
      livestock_room_source(cow, x, y, &sx, &sy);
      bool floor = cow ? new_barn_floor(x, y) : new_coop_floor(x, y);
      bool left_dispenser = cow && barn_left_dispenser(x, y);
      uint8_t type = floor ? 0xA0 : original_tiles[sy * SOURCE_WIDTH + sx];
      if (left_dispenser && type == 0xA3) type = 0xA2;
      tiles[y * STREAM_WIDTH + x] = type;
      if (floor) {
        unsigned pattern = ((x * 17 + y * 11) ^ (x * y * 13)) % 13;
        const uint8_t *sample = floor_at[cow][pattern < 2 ? pattern + 1 : 0];
        sx = sample[0];
        sy = sample[1];
      }
      for (unsigned half = 0; half < 2; half++) {
        size_t to = ((y * 2 + half) * STREAM_WIDTH + x) * 4;
        size_t from = ((sy * 2 + half) * SOURCE_WIDTH + sx) * 4;
        if (left_dispenser) {
          hm_wr16(picture, to, hm_rd16(original_picture, from + 2) ^ 0x4000);
          hm_wr16(picture, to + 2, hm_rd16(original_picture, from) ^ 0x4000);
        } else {
          memcpy(picture + to, original_picture + from, 4);
        }
        if (left_dispenser && x == 1 && y == 9 && half == 0) {
          size_t ground = (9 * 2 * SOURCE_WIDTH + 1) * 4;
          memcpy(picture + to, original_picture + ground, 4);
        }
        /* Use the room's floor palette for exposed ground beside the east fixtures. */
        if (cow && x >= 27 && x < 29) {
          for (unsigned part = 0; part < 4; part += 2) {
            uint16_t tile = hm_rd16(picture, to + part), art = tile & 0x3FF;
            if ((tile & 0x1C00) == 0x1000 &&
                ((art >= 4 && art <= 7) || (art >= 0x14 && art <= 0x17)))
              hm_wr16(picture, to + part, (tile & ~0x1C00) | 0x0800);
          }
        }
      }
    }
  }
  for (unsigned n = 0; n < HM_LIVESTOCK_LIMIT + (cow ? HM_BARN_MATERNITY_STALLS : 0); n++) {
    int x, y;
    hm_trough_position(cow, true, n, &x, &y);
    tiles[(y / 16) * STREAM_WIDTH + x / 16] = (uint8_t)(0xE2 + n % 12);
  }
}

/* Work with complete 16px farm tiles, including both rows of the BG1
 * picture. The loft and coop wings repeat a plain section of their roof
 * and siding, while the silo and the coop entrance move intact. */
static unsigned farm_front_source(unsigned x, unsigned y)
{
  if (x < 25) {
    if (y <= 16) return 20;
    return y >= 22 ? 19 : 21;
  }
  if (x < 33) return x - 4;               /* silo and the coop door */
  if (x < 35) return y >= 22 ? 27 : 29;   /* new wing past the coop door */
  if (x < 38) return x - 6;               /* coop corner and its ground border */
  return x == HM_LIVESTOCK_EAST_FENCE ? 32 : x - 5;
}
static void copy_farm_picture_tile(uint8_t *picture, unsigned x, unsigned y, unsigned sx, unsigned sy)
{
  if (x == sx && y == sy) return;
  for (unsigned part = 0; part < 2; part++) {
    size_t to = ((y * 2 + part) * 64 + x) * 4;
    size_t from = ((sy * 2 + part) * 64 + sx) * 4;
    memcpy(picture + to, picture + from, 4);
  }
}
static void draw_livestock_siding(uint8_t *picture)
{
  for (unsigned row = 40; row <= 43; row++) {
    uint8_t *line = picture + row * 256;
    uint16_t barn = hm_rd16(line, 21 * 4 + 2);
    uint16_t coop = row == 40 ? hm_rd16(line, 35 * 4 + 2) : barn;
    for (unsigned x = 21; x <= 25; x++) {
      if (x != 21) hm_wr16(line, x * 4, barn);
      hm_wr16(line, x * 4 + 2, barn);
    }
    for (unsigned x = 33; x <= 35; x++) {
      if (x != 33) hm_wr16(line, x * 4, coop);
      hm_wr16(line, x * 4 + 2, coop);
    }
  }
}

static uint32_t original_farm_tiles(void)
{
  uint32_t pointer = HM_ROM(0x82B174);
  return hm_bus_rd16(NULL, pointer) | (uint32_t)hm_bus_rd8(NULL, pointer + 2) << 16;
}

static void repair_livestock_footprint(uint8_t *current)
{
  uint32_t original = original_farm_tiles();
  for (unsigned y = 15; y <= 23; y++) {
    unsigned offset = y * 64;
    for (unsigned x = 21; x <= 39; x++) {
      unsigned previous = x < 26 ? 21 : x < 33 ? x - 4 :
                          y == 23 ? 31 : x < 37 ? (y >= 22 ? 30 : 29) : x - 8;
      unsigned updated = farm_front_source(x, y);
      if (previous != updated && current[offset + x] == hm_bus_rd8(NULL, original + offset + previous))
        current[offset + x] = hm_bus_rd8(NULL, original + offset + updated);
    }
  }
}

static bool livestock_debris(uint8_t tile)
{
  return tile == 0x03 || tile == 0x04 || (tile >= 0x09 && tile <= 0x10);
}

/* A bare tile (1) leaves the seasonal background untouched. Older building
 * moves left bare tiles on top of baked-in weeds, stumps, rocks and posts.
 * Use explicit soil (2) there, keeping anything the player placed since.
 * Follow the same source columns as the expanded barn and coop picture. */
bool hm_repair_farm_ground(uint8_t *ram)
{
  if (ram[HM_MAP_ID] >= 4) return false;
  uint32_t original = original_farm_tiles();
  bool expanded = hm_livestock_expanded(ram);
  bool prepared = ram[HM_LIVESTOCK_FARM_BUILT] == HM_LIVESTOCK_PLOT_READY;
  bool changed = false;
  for (unsigned y = 3; y < HM_FARM_SOUTH; ++y) {
    for (unsigned x = 2; x < HM_FARM_EAST; ++x) {
      unsigned at = y * 64 + x;
      if (ram[HM_MAP_TILES + at] != 1) continue;
      unsigned sx = x;
      if (expanded && y >= 15 && y <= 23 && x >= 21 && x <= 39)
        sx = farm_front_source(x, y);
      else if (x == 32 && ((expanded && y >= 24 && y <= 30) || (prepared && y >= 15 && y < 30)))
        sx = 33;
      uint8_t tile = hm_bus_rd8(NULL, original + y * 64 + sx);
      if (!livestock_debris(tile) && tile != HM_WOOD_FENCE_TILE && tile != 6) continue;
      ram[HM_MAP_TILES + at] = 2;
      if (ram[HM_FARM_TILES + at] == 1) ram[HM_FARM_TILES + at] = 2;
      changed = true;
    }
  }
  return changed;
}

static void clear_livestock_debris(uint8_t *tiles)
{
  for (unsigned y = 14; y <= 30; y++) {
    unsigned left = y >= 15 && y <= 23 ? 21 : 33;
    for (unsigned x = left; x <= HM_LIVESTOCK_EAST_FENCE; x++) {
      unsigned index = y * 64 + x;
      uint8_t tile = tiles[index];
      if (!livestock_debris(tile)) continue;
      if (tile < 0x09) {
        tiles[index] = 0x02;
      } else {
        /* Clear all four parts of a stump or boulder that crosses the lot boundary. */
        unsigned part = (tile - 0x09) & 3;
        unsigned corner = index - (part & 1) - (part >> 1) * 64;
        uint8_t first = tile - part;
        for (unsigned i = 0; i < 4; i++) {
          unsigned at = corner + (i & 1) + (i >> 1) * 64;
          if (tiles[at] == first + i) tiles[at] = 0x02;
        }
      }
    }
  }
}

static void prepare_livestock_plot(uint8_t *tiles)
{
  enum { OLD_FENCE = 32, TOP = 14, BOTTOM = 30, FENCE = 0x05, SOIL = 0x02 };
  for (unsigned y = TOP; y <= BOTTOM; y++) {
    uint8_t *line = tiles + y * 64;
    if (y == TOP || y == BOTTOM)
      memset(line + OLD_FENCE + 1, FENCE, HM_LIVESTOCK_EAST_FENCE - OLD_FENCE);
    else {
      line[OLD_FENCE] = SOIL;
      line[HM_LIVESTOCK_EAST_FENCE] = FENCE;
    }
  }
}

/* Old diaries used the east side of the shed. Remove only the building
 * and its step, never adjacent field edits or the original farm fence. */
static void remove_east_cottage(uint8_t *field)
{
  if (field[HM_SHED_SIDE_DOOR]==0xC6) {
    for (unsigned row=25;row<=30;row++)
      for (unsigned col=18;col<=22;col++) {
        unsigned at=row*64+col;
        if (at==HM_SHED_SIDE_DOOR || field[at]==(row==25 ? 0xA0 : row==30 ? 0xA8 : 0xA1))
          field[at]=1;
      }
  }
  bool large = field[HM_OLD_COTTAGE_DOOR] == 0xC6;
  if (!large && (field[25*64+30] != 0xA0 || field[28*64+32] != 0xA1)) return;
  unsigned top = large ? 24 : 25, width = large ? 5 : 3;
  for (unsigned y = top; y <= 28; ++y)
    for (unsigned x = 30; x < 30 + width; ++x) {
      unsigned at = y*64+x;
      if (field[at] == (y == top ? 0xA0 : 0xA1) || (large && at == HM_OLD_COTTAGE_DOOR))
        field[at] = x < 32 ? 1 : 2;
    }
  unsigned step = 29*64 + (large ? 32 : 31);
  if (field[step] == 0xA8) field[step] = large ? 2 : 1;
}

/* On the first visit after moving the cottage, clear animals from the new
 * walls and doorway before the game spawns them from their saved positions. */
static void clear_cottage_site(uint8_t *ram)
{
  unsigned positions[HM_LIVESTOCK_LIMIT + HM_EXPANDED_HEN_SLOTS + 1], count = 0;
  for (unsigned i = 0; i < hm_livestock_limit(ram); ++i) {
    unsigned cow = hm_cow_record(i);
    if ((ram[cow] & 1) && ram[cow+COW_MAP] < 4) positions[count++] = cow+COW_X;
  }
  for (unsigned i = 0; i < hm_chicken_slots(ram); ++i) {
    unsigned hen = hm_chicken_record(i);
    if ((ram[hen] & 1) && ram[hen+CHICKEN_MAP] < 4) positions[count++] = hen+CHICKEN_X;
  }
  if ((hm_rd16(ram, HM_FLAGS_68) & 0x80) && ram[HM_DOG_MAP] < 4) positions[count++] = HM_DOG_X;

  for (unsigned i = 0; i < count; ++i) {
    unsigned pos = positions[i];
    int x = hm_rd16(ram,pos), y = hm_rd16(ram,pos+2);
    bool on_lot=x>=HM_COTTAGE_COL*16 && x<(HM_COTTAGE_COL+HM_COTTAGE_W)*16 &&
                y>=HM_COTTAGE_ROW*16 && y<HM_COTTAGE_Y+8;
    if (!on_lot && !hm_cottage_approach(x,y)) continue;
    int best = 0x7fffffff, bx = x, by = y;
    for (int row = 3; row <= 12; ++row) {
      for (int col = 2; col < HM_LIVESTOCK_EAST_FENCE; ++col) {
        uint8_t tile = ram[HM_MAP_TILES + row*64 + col];
        if (tile != 1 && tile != 2 && tile != 0xA8) continue;
        if (hm_cottage_approach(col*16+8,row*16+8) ||
            (row==HM_COTTAGE_Y/16 && col>=HM_COTTAGE_COL-1 && col<=HM_COTTAGE_COL+HM_COTTAGE_W)) continue;
        int px = col*16+8, py = row*16+8;
        int dist = (x-px)*(x-px) + (y-py)*(y-py);
        if (dist >= best) continue;
        bool occupied = false;
        for (unsigned j = 0; j < count; ++j) {
          int dx = px-hm_rd16(ram,positions[j]), dy = py-hm_rd16(ram,positions[j]+2);
          if (dx > -24 && dx < 24 && dy > -16 && dy < 16) { occupied = true; break; }
        }
        if (!occupied) { best = dist; bx = px; by = py; }
      }
    }
    hm_wr16(ram,pos,bx);
    hm_wr16(ram,pos+2,by);
  }
}

/* Keep the front walk and the gap in the north fence open. Relocate
 * existing crops and placed objects to the nearest free patch on upgrade. */
static bool cottage_plot(int x,int y)
{
  return (x>=HM_COTTAGE_COL && x<HM_COTTAGE_COL+HM_COTTAGE_W &&
          y>=HM_COTTAGE_ROW && y<=HM_COTTAGE_Y/16) ||
         (x==HM_COTTAGE_LANE && y>=10 && y<=24) ||
         (y==24 && x>=HM_COTTAGE_LANE && x<=8) ||
         (y==10 && x>=HM_COTTAGE_LANE && x<=8) || (x==8 && y==9);
}

/* Type 1 keeps the background baked into the original map, including
 * weeds and fence posts. Type 2 explicitly draws cleared soil. Repair
 * old yards as well, without removing anything planted or built since. */
bool hm_repair_cottage_path(uint8_t *ram)
{
  if (ram[HM_MAP_ID]>=4 || ram[HM_MAP_TILES+HM_COTTAGE_DOOR]!=0xC6) return false;
  bool changed=false;
  /* Older installations cut a single post out of this run. Restore it
   * once, matching the neighbors, then respect subsequent player edits. */
  if (!(ram[HM_HELPER_TOOLS]&HM_COTTAGE_FENCE_CHECKED)) {
    int at=HM_COTTAGE_FENCE_ROW*64+HM_COTTAGE_LANE;
    uint8_t *p=ram+HM_MAP_TILES+at;
    if ((*p==1 || *p==2) && p[-1]==p[1] &&
        (p[-1]==HM_WOOD_FENCE_TILE || p[-1]==HM_REINFORCED_FENCE_TILE)) {
      *p=ram[HM_FARM_TILES+at]=p[-1];
      changed=true;
    }
    ram[HM_HELPER_TOOLS]|=HM_COTTAGE_FENCE_CHECKED;
  }
  for (int y=HM_COTTAGE_ROW; y<=25; ++y)
    for (int x=HM_COTTAGE_LANE-1; x<=HM_COTTAGE_COL+HM_COTTAGE_W; ++x) {
      int at=y*64+x;
      if (ram[HM_MAP_TILES+at]!=1) continue;
      if (!cottage_plot(x,y) && !cottage_plot(x+1,y) && !cottage_plot(x-1,y) &&
          !cottage_plot(x,y-1) && !cottage_plot(x,y+1)) continue;
      ram[HM_MAP_TILES+at]=ram[HM_FARM_TILES+at]=2;
      changed=true;
    }
  return changed;
}

static void prepare_cottage(uint8_t *field)
{
  for (int y=HM_COTTAGE_ROW;y<=24;y++)
    for (int x=HM_COTTAGE_LANE;x<HM_COTTAGE_COL+HM_COTTAGE_W;x++) {
      if (!cottage_plot(x,y)) continue;
      int at=y*64+x;
      uint8_t t=field[at];
      if (t>=9 && t<=16) {
        int part=(t-9)&3, base=at-(part&1)-(part>>1)*64;
        for (int i=0;i<4;i++) {
          int p=base+(i&1)+(i>>1)*64;
          if (field[p]==t-part+i) field[p]=2;
        }
      } else if (t<0xA0 || t==HM_REINFORCED_FENCE_TILE) {
        if (x==HM_COTTAGE_LANE && y==HM_COTTAGE_FENCE_ROW &&
            (t==HM_WOOD_FENCE_TILE || t==HM_REINFORCED_FENCE_TILE)) continue;
        if (t>4) {
          int best=9999, dest=-1;
          for (int j=3;j<=12;j++) for (int i=2;i<40;i++) {
            int d=(i-x)*(i-x)+(j-y)*(j-y);
            if (d>=best || cottage_plot(i,j) || field[j*64+i]!=1) continue;
            best=d; dest=j*64+i;
          }
          if (dest>=0) field[dest]=t;
        }
        field[at]=2;
      }
    }
}

/* The guest house faces south, aligned with the farmhouse door.
 * Use the starter house's 8px tiles independently of the player's upgrades. */
static void draw_cottage(uint8_t *ram)
{
  static const uint16_t face[HM_COTTAGE_H*2][HM_COTTAGE_W*2] = {
    {0x3610,0x3611,0x3611,0x3611,0x3611,0x3611,0x3611,0x3611,0x3611,0x7610},
    {0x3620,0x3620,0x3620,0x3620,0x3620,0x3620,0x3620,0x3620,0x3620,0x3621},
    {0x1630,0x1630,0x1630,0x1630,0x1630,0x1630,0x1630,0x1630,0x3642,0x3631},
    {0x1630,0x1640,0x1630,0x1630,0x1630,0x1630,0x1630,0x1630,0x3640,0x3631},
    {0x1640,0x1642,0x1640,0x1642,0x1640,0x1642,0x1640,0x1642,0x3642,0x3641},
    {0x1650,0x1650,0x1650,0x1650,0x1650,0x1650,0x1650,0x1650,0x3652,0x3651},
    {0x1660,0x1643,0x5644,0x5644,0x5643,0x1661,0x1482,0x1430,0x5482,0x5660},
    {0x1670,0x1653,0x1654,0x1655,0x5653,0x1662,0x1492,0x1440,0x5492,0x5670},
    {0x1670,0x1663,0x1664,0x1665,0x5663,0x1656,0x14a2,0x1450,0x14b5,0x5670},
    {0x1671,0x1673,0x1674,0x1675,0x5673,0x1672,0x1672,0x1672,0x1672,0x5671},
  };
  remove_east_cottage(ram + HM_MAP_TILES);
  remove_east_cottage(ram + HM_FARM_TILES);
  if (!g_hm_cottage_on && ram[HM_HELPER_STATUS]!=HM_HELPER_HIRED) {
    if (ram[HM_MAP_TILES+HM_COTTAGE_DOOR]==0xC6) {
      uint32_t original=original_farm_tiles();
      for (unsigned y=0;y<=HM_COTTAGE_H;y++) for (unsigned x=0;x<HM_COTTAGE_W;x++) {
        int at=HM_COTTAGE_START+y*64+x;
        if (y==HM_COTTAGE_H && at!=HM_COTTAGE_SIGN && ram[HM_MAP_TILES+at]!=0xA8) continue;
        ram[HM_MAP_TILES+at]=ram[HM_FARM_TILES+at]=hm_bus_rd8(NULL,original+at);
      }
    }
    return;
  }
  bool installing = ram[HM_MAP_TILES + HM_COTTAGE_DOOR] != 0xC6;
  if (installing) {
    prepare_cottage(ram+HM_MAP_TILES);
    prepare_cottage(ram+HM_FARM_TILES);
  }
  for (unsigned y = 0; y < HM_COTTAGE_H; ++y)
    for (unsigned x = 0; x < HM_COTTAGE_W; ++x) {
      unsigned at = HM_COTTAGE_START + y*64 + x;
      uint8_t tile = ram[HM_MAP_TILES + at];
      if (at == HM_COTTAGE_DOOR && tile == 0xC6) continue;
      if (tile != 1 && tile != 2 && tile != 0xA8 && !livestock_debris(tile) &&
          tile != (y ? 0xA1 : 0xA0)) return;
    }
  for (unsigned y = 0; y < HM_COTTAGE_H; ++y) {
    unsigned at = HM_COTTAGE_START + y*64;
    memset(ram + HM_MAP_TILES + at, y ? 0xA1 : 0xA0, HM_COTTAGE_W);
    memset(ram + HM_FARM_TILES + at, y ? 0xA1 : 0xA0, HM_COTTAGE_W);
  }
  ram[HM_MAP_TILES + HM_COTTAGE_DOOR] = ram[HM_FARM_TILES + HM_COTTAGE_DOOR] = 0xC6;
  hm_repair_cottage_path(ram);
  if (installing) clear_cottage_site(ram);
  /* Match the stone step in front of the shed. */
  for (unsigned x = 0; x < HM_COTTAGE_W; ++x) {
    unsigned at = HM_COTTAGE_START + HM_COTTAGE_H*64 + x;
    uint8_t tile = ram[HM_MAP_TILES + at];
    if (tile != 0xA8 && (tile < 1 || tile > 4)) continue;
    ram[HM_MAP_TILES + at] = ram[HM_FARM_TILES + at] = 0xA8;
    copy_farm_picture_tile(ram + BG1_TILEMAP, HM_COTTAGE_COL+x,
                           HM_COTTAGE_ROW+HM_COTTAGE_H, x == HM_COTTAGE_ENTRY ? 26 : 24, 30);
  }
  /* Use the farm sign by the north wall. Its original interaction
     belongs to a different location, so only copy the artwork. */
  if (ram[HM_MAP_TILES+HM_COTTAGE_SIGN]==0xA8 || ram[HM_MAP_TILES+HM_COTTAGE_SIGN]==0xA1) {
    ram[HM_MAP_TILES+HM_COTTAGE_SIGN]=ram[HM_FARM_TILES+HM_COTTAGE_SIGN]=0xA1;
    copy_farm_picture_tile(ram+BG1_TILEMAP,HM_COTTAGE_SIGN%64,HM_COTTAGE_SIGN/64,24,8);
  }
  for (unsigned y = 0; y < HM_COTTAGE_H*2; ++y)
    for (unsigned x = 0; x < HM_COTTAGE_W*2; ++x)
      hm_wr16(ram, BG1_TILEMAP + (HM_COTTAGE_ROW*2+y)*256 + HM_COTTAGE_COL*4+x*2, face[y][x]);
}

enum {
  COTTAGE_LEFT = HM_COTTAGE_X - 8, COTTAGE_TOP = HM_COTTAGE_Y - 40,
  HOME_CLOSED = 1, HOME_OPEN = 2
};

/* The helper can use the door while another map animation is running.
 * Only queue changes on an actual edge, without taking over that animation. */
void hm_cottage_door(uint8_t *ram, const HmRegs *regs, bool open)
{
  unsigned at = BG1_TILEMAP + (COTTAGE_TOP/8+2)*256 + COTTAGE_LEFT/4;
  if (hm_rd16(ram, at) != (open ? 0x1664 : 0x1614)) return;
  HmRegs r = *regs;
  r.d = 0;
  r.x = COTTAGE_LEFT;
  r.y = COTTAGE_TOP;
  r.a = open ? HOME_OPEN : HOME_CLOSED;
  hm_ChangeMapTile(ram, &r);
}

void hm_livestock_farm_front(uint8_t *ram)
{
  uint8_t *picture = ram + BG1_TILEMAP, *current = ram + HM_MAP_TILES;
  uint8_t layout = ram[HM_LIVESTOCK_FARM_BUILT];
  bool expanded = hm_livestock_expanded(ram);
  if (layout == HM_LIVESTOCK_PLOT_PENDING || layout == HM_LIVESTOCK_PLOT_LEGACY || (!layout && expanded)) {
    clear_livestock_debris(current);
    if (layout != HM_LIVESTOCK_PLOT_LEGACY) prepare_livestock_plot(current);
    layout = ram[HM_LIVESTOCK_FARM_BUILT] = HM_LIVESTOCK_PLOT_READY;
    memcpy(ram + HM_FARM_TILES, current, 0x1000);
  }
  bool prepared = layout == HM_LIVESTOCK_PLOT_READY;
  if (!expanded) {
    if (prepared)
      for (unsigned y = 15; y < 30; y++) copy_farm_picture_tile(picture, 32, y, 33, y);
    if (prepared) draw_cottage(ram);
    return;
  }
  for (unsigned y = 15; y <= 23; y++)
    for (unsigned x = 39; x >= 21; x--)
      copy_farm_picture_tile(picture, x, y, farm_front_source(x, y), y);
  draw_livestock_siding(picture);
  for (unsigned y = 24; y <= 30; y++)
    copy_farm_picture_tile(picture, 32, y, 33, y);
  draw_cottage(ram);
  /* Keep the entry on the door tile and clear the old trigger from saved yards. */
  if (!prepared) {
    if (layout == 1) {
      repair_livestock_footprint(current);
      memcpy(ram + HM_FARM_TILES, current, 0x1000);
      ram[HM_LIVESTOCK_FARM_BUILT] = 2;
    }
    if (current[HM_LIVESTOCK_COOP_PORCH] == 0xC5) {
      current[HM_LIVESTOCK_COOP_PORCH] = 0xA8;
      ram[HM_FARM_TILES + HM_LIVESTOCK_COOP_PORCH] = 0xA8;
    }
    return;
  }

  /* Commit the footprint once. Later loads draw the farm's current
   * fences and retain field edits, rather than reinstalling the fence. */
  clear_livestock_debris(current);
  for (unsigned y = 15; y <= 23; y++) {
    uint8_t *line = current + y * 64;
    for (unsigned x = 39; x >= 21; x--) {
      uint8_t tile = line[farm_front_source(x, y)];
      line[x] = livestock_debris(tile) ? 0x02 : tile;
    }
  }
  memcpy(ram + HM_FARM_TILES, current, 0x1000);
  ram[HM_LIVESTOCK_FARM_BUILT] = 2;
}

void hm_restore_livestock_footprint(uint8_t *ram)
{
  uint8_t layout = ram[HM_LIVESTOCK_FARM_BUILT];
  if (!layout || layout == HM_LIVESTOCK_PLOT_PENDING) return;
  uint32_t original = original_farm_tiles();
  uint8_t *field = ram + HM_FARM_TILES;
  remove_east_cottage(field);
  if (field[HM_COTTAGE_DOOR] == 0xC6) {
    for (unsigned y = 0; y <= HM_COTTAGE_H; ++y)
      for (unsigned x = 0; x < HM_COTTAGE_W; ++x) {
        unsigned at = HM_COTTAGE_START + y*64+x;
        if (y == HM_COTTAGE_H && at!=HM_COTTAGE_SIGN && field[at] != 0xA8) continue;
        field[at] = hm_bus_rd8(NULL, original + at);
      }
  }
  for (unsigned y = 14; y <= 30; y++) {
    for (unsigned x = 21; x <= HM_LIVESTOCK_EAST_FENCE; x++) {
      bool changed = y >= 15 && y <= 23;
      if (y == 14 || y == 30) changed = x > 32;
      if (y >= 24 && y < 30) changed = x == 32 || x == HM_LIVESTOCK_EAST_FENCE;
      if (layout == HM_LIVESTOCK_PLOT_READY || layout == HM_LIVESTOCK_PLOT_LEGACY)
        changed = x == 32 || (x > 32 && (y == 14 || y == 30 || x == HM_LIVESTOCK_EAST_FENCE));
      if (changed) {
        unsigned index = y * 64 + x;
        ram[HM_FARM_TILES + index] = hm_bus_rd8(NULL, original + index);
      }
    }
  }
}

void hm_DrawTileChange(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x81A83A);
  unsigned start_x = r->x / 16, start_y = r->y / 16;
  unsigned extended = hm_farm_extension_active(ram);
  uint16_t change = r->a;
  push16(ram, r, change);                                /* PHA */
  hm_dp_w16(ram, r, DRAW_COL, (uint16_t)((r->x >> 4) << 2));
  uint16_t row = (uint16_t)((r->y >> 4) << 7), stride = 0x40;
  hm_dp_w16(ram, r, DRAW_ROW, row);
  hm_dp_w16(ram, r, DRAW_STRIDE, stride);
  uint8_t width = hm_bus_rd8(ram, ((uint32_t)r->db << 16) + HM_MAP_WIDTH);
  if (width != 1) {
    row = (uint16_t)(row << 1); stride = (uint16_t)(stride << 1);
    hm_dp_w16(ram, r, DRAW_ROW, row); hm_dp_w16(ram, r, DRAW_STRIDE, stride);
    if (width != 2) {
      row = (uint16_t)(row << 1); stride = (uint16_t)(stride << 1);
      hm_dp_w16(ram, r, DRAW_ROW, row); hm_dp_w16(ram, r, DRAW_STRIDE, stride);
    }
  }
  hm_dp_w16(ram, r, DRAW_START, (uint16_t)(hm_dp_r16(ram, r, DRAW_COL) + row));
  r->a = pull16(ram, r);                                 /* PLA */
  hm_jsl(ram, r, RET_83A_CHANGES, 0x81);
  hm_ReadTileChange(ram, r);
  hm_rtl(ram, r);

  uint16_t cols4 = (uint16_t)(hm_dp_r16(ram, r, CHANGE_COLS) << 2);
  hm_dp_w16(ram, r, CHANGE_COLS, cols4);
  uint16_t src = (uint16_t)((uint16_t)TILE_GRAPHICS + hm_dp_r16(ram, r, CHANGE_GFX));
  hm_dp_w16(ram, r, SOURCE_PTR, src); hm_dp_w16(ram, r, GFX_ROW_PTR, src);
  *hm_dp(ram, r, SOURCE_BANK) = (uint8_t)(TILE_GRAPHICS >> 16); *hm_dp(ram, r, GFX_ROW_PTR_BANK) = (uint8_t)(TILE_GRAPHICS >> 16);
  hm_dp_w16(ram, r, TILEMAP_PTR, (uint16_t)(BG1_TILEMAP + hm_dp_r16(ram, r, DRAW_START)));
  *hm_dp(ram, r, TILEMAP_PTR_BANK) = 0x7E;
  hm_dp_w16(ram, r, SCREEN_SKIP, 0);
  hm_dp_w16(ram, r, CROSSED, 0);

  uint16_t rows = hm_dp_r16(ram, r, CHANGE_ROWS);
  uint16_t y = 0;
  do {
    push16(ram, r, y);                                   /* PHY */
    for (uint16_t pass = 0; pass != 2; pass++) {         /* the two halves */
      push16(ram, r, pass);                              /* PHA */
      uint16_t sy = 0, dx = 0;
      hm_dp_w16(ram, r, CROSSED, 0);
      do {
        uint16_t v = hm_bus_rd16(ram, hm_dp_long(ram, r, SOURCE_PTR, sy));
        push16(ram, r, sy);                              /* PHY; TXY */
        unsigned gx = start_x * 2 + dx / 2, gy = (start_y + y) * 2 + pass;
        int cell = hm_farm_extension_index(extended, gx / 2, gy / 2);
        if (cell >= 0) hm_wr16(ram, hm_farm_extension_picture_offset(cell, gx, gy), v);
        else if (!extended || hm_farm_extension_bounds(extended, gx / 2, gy / 2))
          hm_bus_wr16(ram, hm_dp_long(ram, r, TILEMAP_PTR, dx), v);
        sy = (uint16_t)(pull16(ram, r) + 2);             /* PLY; INY; INY */
        dx = (uint16_t)(dx + 2);
        pull16(ram, r); push16(ram, r, pass);            /* PLA; PHA */
        uint16_t crossed = (uint16_t)(hm_dp_r16(ram, r, CROSSED) + 2);
        hm_dp_w16(ram, r, CROSSED, crossed);
        if ((uint16_t)(hm_dp_r16(ram, r, CHANGE_GFX) + crossed) & 0x0040) {
          hm_dp_w16(ram, r, SCREEN_SKIP, 0x40);          /* next screen */
          hm_dp_w16(ram, r, CROSSED, (uint16_t)(crossed + 0x40));
          sy = (uint16_t)(sy + 0x40);
        }
      } while (dx != hm_dp_r16(ram, r, CHANGE_COLS));
      hm_dp_w16(ram, r, SOURCE_PTR, (uint16_t)(hm_dp_r16(ram, r, SOURCE_PTR) + 0x40));
      hm_dp_w16(ram, r, TILEMAP_PTR, (uint16_t)(hm_dp_r16(ram, r, TILEMAP_PTR) + hm_dp_r16(ram, r, DRAW_STRIDE)));
      pull16(ram, r);                                    /* PLA */
      r->x = dx;
    }
    uint32_t next = (uint32_t)hm_dp_r16(ram, r, GFX_ROW_PTR) + hm_dp_r16(ram, r, CHANGE_COLS);
    next = (next & 0xFFFF) + hm_dp_r16(ram, r, SCREEN_SKIP) + (next > 0xFFFF);
    hm_dp_w16(ram, r, GFX_ROW_PTR, (uint16_t)next);
    hm_dp_w16(ram, r, SOURCE_PTR, (uint16_t)next);
    hm_dp_w16(ram, r, SCREEN_SKIP, 0);
    r->a = (uint16_t)(hm_dp_r16(ram, r, CHANGE_GFX) + hm_dp_r16(ram, r, CROSSED));
    hm_dp_w16(ram, r, CHANGE_GFX, r->a);
    y = (uint16_t)(pull16(ram, r) + 1);                  /* PLY; INY */
  } while (y != rows);
  r->y = y;
  r->c = 1;
}

/* ─────────────────────────────────────────────────────────────────────────
 * SetTileTypeBlock ($82:B060, JSL, RTL). A (8-bit) = a tile type; writes it into
 * the map's tile types ($09B6) for a block of $86 columns x $88 rows of
 * tiles whose top-left corner is X, Y (pixels). The per-tile offsets are
 * kept 8-bit in $8E/$90 but read back as 16-bit words, so the bytes $8F
 * and $91 left by whoever ran before count too (they are 0 in practice).
 * Leftovers: $99 = type, $82/$84 = X/Y; A = (index high byte : type),
 * X = $86, Y = $88, C = 1.
 * ───────────────────────────────────────────────────────────────────────── */
#define RET_B060_INDEX 0xB090   /* JSR GetTileIndex at $82:B08E */

static void write_field_tile(uint8_t *ram, unsigned x, unsigned y, uint32_t legacy,
                             bool saved, uint8_t type)
{
  unsigned extended = hm_farm_extension_active(ram);
  if (extended) {
    int cell = hm_farm_extension_index(extended, x, y);
    if (cell >= 0) {
      ram[hm_farm_saved_offset(extended) + cell] = type;
      if (!saved) ram[hm_farm_live_offset(extended) + cell] = type;
      return;
    }
    if (!hm_farm_extension_bounds(extended, x, y)) return;
  }
  hm_bus_wr8(ram, legacy & 0xFFFFFF, type);
}

void hm_SetTileTypeBlock(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x82B060);
  uint8_t type = (uint8_t)r->a;
  *hm_dp(ram, r, BLOCK_TYPE) = type;
  hm_dp_w16(ram, r, TILE_X, r->x);
  hm_dp_w16(ram, r, TILE_Y, r->y);
  uint16_t row = 0;
  do {
    push16(ram, r, row);                                 /* PHY */
    *hm_dp(ram, r, BLOCK_ROW16) = (uint8_t)(row << 4);
    uint16_t col = 0;
    do {
      push16(ram, r, col);                               /* PHX */
      *hm_dp(ram, r, BLOCK_COL16) = (uint8_t)(col << 4);
      r->x = (uint16_t)(hm_dp_r16(ram, r, TILE_X) + hm_dp_r16(ram, r, BLOCK_ROW16));
      r->y = (uint16_t)(hm_dp_r16(ram, r, TILE_Y) + hm_dp_r16(ram, r, BLOCK_COL16));
      unsigned x = r->x / 16, y = r->y / 16;
      hm_push8(ram, r, (uint8_t)(RET_B060_INDEX >> 8));
      hm_push8(ram, r, (uint8_t)RET_B060_INDEX);
      hm_GetTileIndex(ram, r);
      hm_pull8(ram, r); hm_pull8(ram, r);
      r->a = (uint16_t)((r->a & 0xFF00) | type);
      write_field_tile(ram, x, y, ((uint32_t)r->db << 16) + HM_MAP_TILES + r->x, false, type);
      col = (uint16_t)(pull16(ram, r) + 1);              /* PLX; INX */
    } while (col != hm_dp_r16(ram, r, BLOCK_COLS));
    row = (uint16_t)(pull16(ram, r) + 1);                /* PLY; INY */
  } while (row != hm_dp_r16(ram, r, BLOCK_ROWS));
  r->x = hm_dp_r16(ram, r, BLOCK_COLS);
  r->y = row;
  r->c = 1;
}

/* ─────────────────────────────────────────────────────────────────────────
 * QueueTileGraphicsDMA ($81:A6C1, JSL, RTL; CODE_81A6C1 in HM-Decomp).
 * A = tile change, X/Y = position. Queues the DMA transfers that copy the
 * change's graphics ($A6:A096 + offset) into the VRAM tilemap: two per
 * tile row (the two halves), $80 bytes each, VRAM address mode $80.
 * The VRAM address: $6000 + 2 col + 64 row, where col / row wrap at 32
 * (the 64x64 window is four 32x32 screens) and the right / bottom screens
 * add $3E0 / $400. The first pair uses DMA channels 2 and 3, the next
 * ones 0 and 1.
 * Leftovers: $7E/$80/$82/$84 (ReadTileChange, then $80 = 4 cols, $82 = 2 rows),
 * $72/$75 source pointers, $86 base, $92 = 0; A = the last source, X =
 * rows*2, Y = 4 cols, C = 1.
 * ───────────────────────────────────────────────────────────────────────── */
#define RET_6C1_CHANGES 0xA747   /* JSL ReadTileChange at $81:A744 */
#define RET_6C1_DMA_A   0xA788   /* JSL AddProgrammedDMA at $81:A785 */
#define RET_6C1_DMA_B   0xA7B7   /* ... at $81:A7B4 */

/* col or row: wrap at 32 */
static uint16_t screen_part(uint16_t v) { return v >= 0x20 ? (uint16_t)(v - 0x20) : v; }
static bool second_screen(uint16_t v) { return (v >= 0x10 && v < 0x20) || v >= 0x30; }

static void queue_half(uint8_t *ram, HmRegs *r, uint8_t channel, uint16_t row_x, uint16_t ret)
{
  *hm_dp(ram, r, DMA_CHANNEL) = channel;
  *hm_dp(ram, r, DMA_B_ADDRESS) = BBAD_VRAM;             /* VRAM */
  r->y = hm_dp_r16(ram, r, CHANGE_COLS);
  r->x = (uint16_t)((row_x << 5) + hm_dp_r16(ram, r, QUEUE_VRAM));
  r->a = 0x0080;
  hm_jsl(ram, r, ret, 0x80);
  hm_AddProgrammedDMA(ram, r);
  hm_rtl(ram, r);
}

void hm_QueueTileGraphicsDMA(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x81A6C1);
  if (hm_farm_extension_active(ram)) return;
  push16(ram, r, r->a);                                  /* PHA */
  uint16_t col = (uint16_t)(r->x >> 4), row = (uint16_t)(r->y >> 4);
  hm_dp_w16(ram, r, QUEUE_COL, col);
  hm_dp_w16(ram, r, QUEUE_ROW, row);
  uint16_t vram = (uint16_t)(VRAM_TILEMAP + (screen_part(col) << 1));
  if (second_screen(col)) vram = (uint16_t)(vram + 0x03E0);
  vram = (uint16_t)(vram + (screen_part(row) << 6));
  if (second_screen(row)) vram = (uint16_t)(vram + 0x0400);
  hm_dp_w16(ram, r, QUEUE_VRAM, vram);
  hm_dp_w16(ram, r, SOURCE_PTR, (uint16_t)TILE_GRAPHICS); hm_dp_w16(ram, r, ROW_SOURCE, (uint16_t)TILE_GRAPHICS);
  *hm_dp(ram, r, SOURCE_BANK) = (uint8_t)(TILE_GRAPHICS >> 16); *hm_dp(ram, r, ROW_SOURCE_BANK) = (uint8_t)(TILE_GRAPHICS >> 16);

  r->a = pull16(ram, r);                                 /* PLA */
  hm_jsl(ram, r, RET_6C1_CHANGES, 0x81);
  hm_ReadTileChange(ram, r);
  hm_rtl(ram, r);

  hm_dp_w16(ram, r, CHANGE_COLS, (uint16_t)(hm_dp_r16(ram, r, CHANGE_COLS) << 2));
  hm_dp_w16(ram, r, CHANGE_ROWS, (uint16_t)(hm_dp_r16(ram, r, CHANGE_ROWS) << 1));
  uint16_t src = (uint16_t)(hm_dp_r16(ram, r, SOURCE_PTR) + hm_dp_r16(ram, r, CHANGE_GFX));
  hm_dp_w16(ram, r, SOURCE_PTR, src); hm_dp_w16(ram, r, ROW_SOURCE, src);
  *hm_dp(ram, r, FIRST_CHANNEL) = 2;

  uint16_t x = 0;
  do {
    push16(ram, r, x);                                   /* PHX */
    queue_half(ram, r, *hm_dp(ram, r, FIRST_CHANNEL), x, RET_6C1_DMA_A);
    hm_dp_w16(ram, r, SOURCE_PTR, (uint16_t)(hm_dp_r16(ram, r, SOURCE_PTR) + 0x40));
    x = (uint16_t)(pull16(ram, r) + 1);                  /* PLX; INX; PHX */
    push16(ram, r, x);
    queue_half(ram, r, (uint8_t)(*hm_dp(ram, r, FIRST_CHANNEL) + 1), x, RET_6C1_DMA_B);
    r->a = (uint16_t)(hm_dp_r16(ram, r, ROW_SOURCE) + hm_dp_r16(ram, r, CHANGE_COLS));
    hm_dp_w16(ram, r, ROW_SOURCE, r->a); hm_dp_w16(ram, r, SOURCE_PTR, r->a);
    *hm_dp(ram, r, FIRST_CHANNEL) = 0;
    x = (uint16_t)(pull16(ram, r) + 1);                  /* PLX; INX */
  } while (x != hm_dp_r16(ram, r, CHANGE_ROWS));
  r->x = x;
  r->c = 1;
}

/* ─────────────────────────────────────────────────────────────────────────
 * ChangeMapTile ($81:A688, JSL, RTL; CODE_81A688 in HM-Decomp). A = tile
 * change (0 = nothing), X/Y = position in pixels. Does all of it: queues
 * the VRAM copy, writes the BG1 tilemap in WRAM, and, if the change has a
 * tile type, writes it into $09B6 for the whole block.
 * Leftovers: $86/$88 = columns / rows; registers from SetTileTypeBlock when it
 * runs, otherwise A = 0, X/Y = the position and C from ReadTileChange.
 * ───────────────────────────────────────────────────────────────────────── */
#define RET_688_QUEUE   0xA698   /* JSL QueueTileGraphicsDMA at $81:A695 */
#define RET_688_BG1     0xA6A4   /* JSL DrawTileChange at $81:A6A1 */
#define RET_688_CHANGES 0xA6AB   /* JSL ReadTileChange at $81:A6A8 */
#define RET_688_TYPES   0xA6BF   /* JSL SetTileTypeBlock at $81:A6BC */

void hm_ChangeMapTile(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x81A688);
  if (r->a == 0) { r->c = 1; return; }                    /* CMP #0 */
  uint16_t change = r->a, x = r->x, y = r->y;
  push16(ram, r, y); push16(ram, r, x); push16(ram, r, change);
  hm_jsl(ram, r, RET_688_QUEUE, 0x81);
  hm_QueueTileGraphicsDMA(ram, r);
  hm_rtl(ram, r);
  pull16(ram, r); pull16(ram, r); pull16(ram, r);
  push16(ram, r, y); push16(ram, r, x); push16(ram, r, change);
  r->a = change; r->x = x; r->y = y;
  hm_jsl(ram, r, RET_688_BG1, 0x81);
  hm_DrawTileChange(ram, r);
  hm_rtl(ram, r);
  r->a = pull16(ram, r);                                 /* PLA */
  hm_jsl(ram, r, RET_688_CHANGES, 0x81);
  hm_ReadTileChange(ram, r);
  hm_rtl(ram, r);
  r->x = pull16(ram, r);                                 /* PLX; PLY */
  r->y = pull16(ram, r);
  hm_dp_w16(ram, r, BLOCK_COLS, hm_dp_r16(ram, r, CHANGE_COLS));
  hm_dp_w16(ram, r, BLOCK_ROWS, hm_dp_r16(ram, r, CHANGE_ROWS));
  r->a = hm_dp_r16(ram, r, CHANGE_TYPE);
  if (r->a == 0) return;
  hm_jsl(ram, r, RET_688_TYPES, 0x82);
  hm_SetTileTypeBlock(ram, r);
  hm_rtl(ram, r);
}

/* ─────────────────────────────────────────────────────────────────────────
 * StartMapAnimation ($81:A5E1, JSL, RTL; CODE_81A5E1 in HM-Decomp). A =
 * an entry of the table $81:B963 (3 bytes each: a long pointer to a map
 * animation script). Points $CF-$D1 at it and clears $0989 (the script's
 * wait counter); RunMapAnimation then plays it frame by frame (the magic
 * beans growing, for one).
 * Leftovers: $7E = A in; A = (high byte of the pointer word : bank),
 * X = 3 A + 2, C from the 3 A sum.
 * ───────────────────────────────────────────────────────────────────────── */

void hm_StartMapAnimation(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x81A5E1);
  uint16_t n = r->a;
  hm_dp_w16(ram, r, ANIM_ENTRY, n);
  uint32_t sum = (uint32_t)(uint16_t)(n << 1) + n;       /* ASL; CLC; ADC $7E */
  r->c = sum > 0xFFFF;
  uint16_t x = (uint16_t)sum;
  uint16_t word = hm_bus_rd16(ram, (MAP_ANIMATIONS + x) & 0xFFFFFF);
  hm_dp_w16(ram, r, HM_MAP_ANIM, word);
  x = (uint16_t)(x + MAP_ANIM_BANK_AT);
  uint8_t bank = hm_bus_rd8(ram, (MAP_ANIMATIONS + x) & 0xFFFFFF);
  *hm_dp(ram, r, HM_MAP_ANIM_BANK) = bank;
  r->a = (uint16_t)((word & 0xFF00) | bank);
  r->x = x;
  hm_bus_wr8(ram, ((uint32_t)r->db << 16) | ANIMATION_WAIT, 0);
}

/* ─────────────────────────────────────────────────────────────────────────
 * EditTileOnMap ($82:B03A, JSL, RTL). A (low byte) = a tile type, X / Y =
 * a position in pixels: writes the type into the current map ($09B6 +
 * GetTileIndex). Only the logic map changes, not the picture (that is
 * ChangeMapTile's job).
 * EditFarmTile ($82:B049): the same on the farm's own copy
 * ($7E:A4E6), first setting the width code $0181 = 4 (64 tiles).
 * Leftovers: those of GetTileIndex, with A's low byte = the type. The PHA
 * of the type stays on the stack.
 * ───────────────────────────────────────────────────────────────────────── */
#define RET_03A_INDEX   0xB041
#define RET_049_INDEX   0xB057

static uint16_t tile_index_keeping(uint8_t *ram, HmRegs *r, uint8_t type, uint16_t ret)
{
  hm_push8(ram, r, type);                                /* PHA */
  push16(ram, r, ret);                                   /* JSR GetTileIndex */
  hm_GetTileIndex(ram, r);
  pull16(ram, r);
  hm_pull8(ram, r);                                      /* PLA */
  r->a = (uint16_t)((r->a & 0xFF00) | type);
  return r->x;
}

void hm_EditTileOnMap(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x82B03A);
  uint8_t type = (uint8_t)r->a;
  unsigned x = r->x / 16, y = r->y / 16;
  uint16_t tile = tile_index_keeping(ram, r, type, RET_03A_INDEX);
  write_field_tile(ram, x, y, ((uint32_t)r->db << 16) + HM_MAP_TILES + tile, false, type);
}

void hm_EditFarmTile(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x82B049);
  uint8_t type = (uint8_t)r->a;
  unsigned x = r->x / 16, y = r->y / 16;
  hm_bus_wr8(ram, ((uint32_t)r->db << 16) + HM_MAP_WIDTH, 4);
  uint16_t tile = tile_index_keeping(ram, r, type, RET_049_INDEX);
  write_field_tile(ram, x, y, WRAM_LONG(HM_FARM_TILES) + tile, true, type);
}

/* ─────────────────────────────────────────────────────────────────────────
 * DrawWholeMap ($82:AF00, JSL, RTL): draw the whole map (64 x 64 tiles of
 * 16 pixels) from its tile types ($09B6). For each tile type t (1-$9F):
 * the drawing is byte +0 of its entry in the property table [$0D] (0:
 * nothing to draw). The types $73-$79 join with their neighbours of the
 * same kind ("autotiling", fences and the like): the four neighbours give
 * a mask (left 8, right 2, up 4, down 1) and DATA8_82B02A[mask] - 1 is
 * added to the drawing. Each tile is drawn with DrawTileChange.
 * ───────────────────────────────────────────────────────────────────────── */

static uint8_t tile_at(uint8_t *ram, const HmRegs *r, uint16_t x)
{
  return hm_bus_rd8(ram, (((uint32_t)r->db << 16) + HM_MAP_TILES + x) & 0xFFFFFF);
}
static bool joins(HmRegs *r, uint8_t t)                    /* CMP #$73; CMP #$7A */
{
  r->c = t >= 0x73;
  if (!r->c) return false;
  r->c = t >= 0x7A;
  return !r->c;
}

void hm_DrawWholeMap(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x82AF00);
  unsigned extended = hm_farm_extension_active(ram);
  unsigned width = hm_farm_cols(extended) * 16;
  unsigned height = hm_farm_rows(extended) * 16;
  for (uint16_t y = 0; y < height; ) {
    for (uint16_t x = 0; x < width; ) {
      push16(ram, r, y);                                   /* PHY; PHX */
      push16(ram, r, x);
      hm_dp_w16(ram, r, TILE_X, x);
      hm_dp_w16(ram, r, TILE_Y, y);
      r->x = x; r->y = y;
      push16(ram, r, 0xAF10);                              /* JSR GetTileIndex */
      hm_GetTileIndex(ram, r);
      pull16(ram, r);
      uint16_t at = r->x;
      uint8_t t = extended ? hm_farm_current_tile(ram, x / 16, y / 16) : tile_at(ram, r, at);
      if (ram[HM_MAP_ID] < 4 && t == HM_REINFORCED_FENCE_TILE) t = HM_WOOD_FENCE_TILE;
      r->a = (uint16_t)((r->a & 0xFF00) | t);
      bool draw = false;
      uint8_t pic = 0;
      if (t != 0) {
        r->c = t >= 0xA0;
        if (!r->c) {
          bool fence = joins(r, t);
          if (fence) {
            uint16_t mask = 0;
            static const struct { int16_t d; uint16_t bit; int dx, dy; } N[4] = {
              { -1, 8, -1, 0 }, { 1, 2, 1, 0 }, { -0x40, 4, 0, -1 }, { 0x40, 1, 0, 1 } };
            hm_dp_w16(ram, r, JOIN_MASK, 0);
            for (unsigned k = 0; k < 4; k++) {
              push16(ram, r, at);                          /* PHX ... PLX */
              uint16_t nx = (uint16_t)(at + N[k].d);
              r->c = N[k].d < 0 ? at >= (uint16_t)-N[k].d : (uint32_t)at + N[k].d > 0xFFFF;
              r->x = nx;
              uint8_t nt = extended ? hm_farm_current_tile(ram, x / 16 + N[k].dx, y / 16 + N[k].dy) :
                                      tile_at(ram, r, nx);
              r->a = (uint16_t)((nx & 0xFF00) | nt);
              pull16(ram, r);
              r->x = at;
              if (joins(r, nt)) {
                mask |= N[k].bit;
                r->a = mask;
                hm_dp_w16(ram, r, JOIN_MASK, mask);
              }
            }
            push16(ram, r, at);                            /* PHX; LDA $86; TAX */
            r->x = mask;
            uint8_t join = (uint8_t)(hm_bus_rd8(ram, JOINS + mask) - 1);
            *hm_dp(ram, r, JOIN_ADD) = join;
            pull16(ram, r);
            r->x = at;
            uint16_t yy = (uint16_t)(t << 2);              /* LDA #0; XBA; LDA; ASL; ASL */
            r->c = 0;
            r->y = yy;
            uint8_t base = hm_bus_rd8(ram, hm_dp_long(ram, r, HM_TILE_PROPS, yy));
            uint16_t s = (uint16_t)(base + join);          /* CLC; ADC $94 (8 bits) */
            r->c = s > 0xFF;
            pic = (uint8_t)s;
            draw = true;
          } else {
            uint16_t yy = (uint16_t)(t << 2);
            r->c = 0;
            r->y = yy;
            pic = hm_bus_rd8(ram, hm_dp_long(ram, r, HM_TILE_PROPS, yy));
            r->a = pic;
            draw = pic != 0;
          }
        }
      }
      if (draw) {
        r->a = pic;
        r->x = hm_dp_r16(ram, r, TILE_X);
        r->y = hm_dp_r16(ram, r, TILE_Y);
        hm_jsl(ram, r, 0xB008, 0x81);
        hm_DrawTileChange(ram, r);
        hm_rtl(ram, r);
      }
      x = pull16(ram, r);                                  /* PLX; PLY */
      y = pull16(ram, r);
      x = (uint16_t)(x + 0x10);
      r->a = x;
      r->c = x >= width;
      r->x = x;
      r->y = y;
    }
    y = (uint16_t)(y + 0x10);
    r->a = y;
    r->c = y >= height;
    r->y = y;
  }
  /* Cast the same narrow shadow as the tool shed onto clear ground. */
  if (ram[HM_MAP_ID] < 4 && ram[HM_MAP_TILES + HM_COTTAGE_START] == 0xA0 &&
      ram[HM_MAP_TILES + HM_COTTAGE_START + 64] == 0xA1) {
    for (unsigned row = 2; row < HM_COTTAGE_H * 2; ++row) {
      unsigned tile = ram[HM_MAP_TILES + HM_COTTAGE_START - 1 + row/2*64];
      if (tile == 1 || tile == 2)
        hm_wr16(ram, BG1_TILEMAP + (HM_COTTAGE_ROW*2+row)*256 + HM_COTTAGE_COL*4-2,
                row == HM_COTTAGE_H*2-1 ? 0x0676 : 0x0666);
    }
  }
}

/* ─────────────────────────────────────────────────────────────────────────
 * SnowFootprints ($81:A58F, JSL, RTL): footprints in the snow. Called every 8
 * steps of the player with $0907 / $0909 = where the player was 8 steps
 * before. In winter, on the farm (maps 0-3) or the mountain ($10-$14), if
 * that tile's type is 1, 2, $A8 or $F6 (snow), the picture of change $11
 * is queued for the VRAM there (QueueTileGraphicsDMA): only the screen
 * changes, not the map, so the prints are gone when the map is loaded
 * again. Leftovers: A, X, Y, C from the last compare or call.
 * ───────────────────────────────────────────────────────────────────────── */

void hm_SnowFootprints(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x81A58F);
  uint8_t season = hm_bus_rd8(ram, WRAM_LONG(HM_SEASON));
  r->a = (uint16_t)((r->a & 0xFF00) | season);
  r->c = season >= 3;
  if (season != 3) return;                                 /* not winter */
  uint8_t map = *hm_dp(ram, r, HM_MAP_ID);
  r->a = (uint16_t)((r->a & 0xFF00) | map);
  r->c = map >= 4;
  if (map >= 4) {
    r->c = map >= 0x10;
    if (map < 0x10) return;
    r->c = map >= 0x15;
    if (map >= 0x15) return;
  }
  uint32_t db = (uint32_t)r->db << 16;
  r->a = 0;
  r->x = hm_bus_rd16(ram, db | HM_FOOTPRINT_X);
  r->y = hm_bus_rd16(ram, db | HM_FOOTPRINT_Y);
  hm_jsl(ram, r, 0xA5B7, 0x82);
  hm_GetTileProperty(ram, r);
  hm_rtl(ram, r);
  r->a = r->x;                                             /* TXA */
  static const uint16_t snow[4] = { 0x0001, 0x0002, 0x00A8, 0x00F6 };
  bool on_snow = false;
  for (int i = 0; i < 4 && !on_snow; i++) {
    r->c = r->a >= snow[i];
    on_snow = r->a == snow[i];
  }
  if (!on_snow) return;
  r->a = 0x0011;
  r->x = hm_bus_rd16(ram, db | HM_FOOTPRINT_X);
  r->y = hm_bus_rd16(ram, db | HM_FOOTPRINT_Y);
  hm_jsl(ram, r, 0xA5DF, 0x81);
  if (hm_farm_extension_active(ram)) hm_DrawTileChange(ram, r);
  else hm_QueueTileGraphicsDMA(ram, r);
  hm_rtl(ram, r);
}

/* ─────────────────────────────────────────────────────────────────────────
 * RunMapAnimation ($81:A600, JSL, RTL): plays the map animation started by
 * StartMapAnimation, one step per call: [$CF-$D1] points at 7-byte steps
 * (tile change, X, Y words, then frames to wait); each is done with
 * ChangeMapTile and $0989 counts the wait down. $FFFF ends it ($CF-$D1 =
 * 0), $FFFE jumps to the long pointer that follows (whose first step is
 * done at once, unchecked).
 * Leftovers: A, X, Y from the last step, C from its add (or a compare).
 * ───────────────────────────────────────────────────────────────────────── */

void hm_RunMapAnimation(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x81A600);
  uint32_t wait = (uint32_t)r->db << 16 | ANIMATION_WAIT;
  r->a = hm_dp_r16(ram, r, HM_MAP_ANIM);
  if (!r->a) {
    r->a = (uint16_t)((r->a & 0xFF00) | *hm_dp(ram, r, HM_MAP_ANIM_BANK));
    if (!(r->a & 0xFF)) return;                            /* no animation */
  }
  uint8_t w = hm_bus_rd8(ram, wait);
  r->a = (uint16_t)((r->a & 0xFF00) | w);
  if (w) { hm_bus_wr8(ram, wait, (uint8_t)(w - 1)); return; }
  r->a = hm_bus_rd16(ram, hm_dp_long(ram, r, HM_MAP_ANIM, STEP_CHANGE));
  r->c = r->a >= 0xFFFF;
  if (r->a == 0xFFFF) {                                    /* the end */
    hm_dp_w16(ram, r, HM_MAP_ANIM, 0);
    *hm_dp(ram, r, HM_MAP_ANIM_BANK) = 0;
    return;
  }
  r->c = r->a >= 0xFFFE;
  if (r->a == 0xFFFE) {                                    /* jump */
    r->y = JUMP_ADDR;
    hm_dp_w16(ram, r, JUMP_PTR, hm_bus_rd16(ram, hm_dp_long(ram, r, HM_MAP_ANIM, JUMP_ADDR)));
    r->y = JUMP_BANK;
    uint8_t bank = hm_bus_rd8(ram, hm_dp_long(ram, r, HM_MAP_ANIM, JUMP_BANK));
    *hm_dp(ram, r, JUMP_PTR_BANK) = bank;
    r->a = hm_dp_r16(ram, r, JUMP_PTR);
    hm_dp_w16(ram, r, HM_MAP_ANIM, r->a);
    r->a = (uint16_t)((r->a & 0xFF00) | bank);
    *hm_dp(ram, r, HM_MAP_ANIM_BANK) = bank;
  }
  uint16_t change = hm_bus_rd16(ram, hm_dp_long(ram, r, HM_MAP_ANIM, STEP_CHANGE));
  push16(ram, r, change);
  uint16_t x = hm_bus_rd16(ram, hm_dp_long(ram, r, HM_MAP_ANIM, STEP_X));
  push16(ram, r, x);
  uint16_t y = hm_bus_rd16(ram, hm_dp_long(ram, r, HM_MAP_ANIM, STEP_Y));
  push16(ram, r, y);
  uint8_t frames = hm_bus_rd8(ram, hm_dp_long(ram, r, HM_MAP_ANIM, STEP_FRAMES));
  hm_bus_wr8(ram, wait, frames);
  r->y = pull16(ram, r); r->x = pull16(ram, r); r->a = pull16(ram, r);
  if (ram[HM_MAP_ID] < 4 && ram[HM_COTTAGE_INSIDE] == 1 &&
      ram[HM_DOOR_STEP] && change == HOME_OPEN) {
    r->x = COTTAGE_LEFT;
    r->y = COTTAGE_TOP;
  }
  if (ram[HM_MAP_ID] < 4 && hm_livestock_expanded(ram) &&
      r->x >= 27 * 16 && r->x <= 29 * 16 && r->y >= 19 * 16 && r->y <= 22 * 16)
    r->x += HM_LIVESTOCK_COOP_SHIFT;
  hm_jsl(ram, r, 0xA64C, 0x81);
  hm_ChangeMapTile(ram, r);
  hm_rtl(ram, r);
  uint32_t next = (uint32_t)hm_dp_r16(ram, r, HM_MAP_ANIM) + STEP_BYTES;
  r->c = next > 0xFFFF;
  r->a = (uint16_t)next;
  hm_dp_w16(ram, r, HM_MAP_ANIM, r->a);
}

/* FreeMapObject ($81:A4F1, JSL, RTL): frees the map object at [$07] (its
 * flags = 0) and clears $0974 (its flags' copy). A's low byte = 0. */
void hm_FreeMapObject(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x81A4F1);
  r->y = 0;
  r->a &= 0xFF00;
  hm_bus_wr8(ram, hm_dp_long(ram, r, MAP_OBJ_PTR, 0), 0);
  hm_bus_wr8(ram, (uint32_t)r->db << 16 | HM_ITEM_FLAGS, 0);
}
