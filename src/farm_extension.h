#ifndef HM_FARM_EXTENSION_H
#define HM_FARM_EXTENSION_H

#include <stdbool.h>
#include <stdint.h>
#include "hm_vars.h"

/* Keep the original stride and diary map intact. The added ground replaces
 * the old east and south borders in the live map and moves them outward. */
enum {
  HM_FARM_EAST = 62, HM_FARM_SOUTH = 60,
  HM_FARM_EXTRA_X = 5, HM_FARM_EXTRA_Y = 4,
  HM_FARM_MAX_COLS = 64 + 2 * HM_FARM_EXTRA_X, HM_FARM_MAX_ROWS = 64 + 2 * HM_FARM_EXTRA_Y,
  HM_FARM_EXTENSION_SIZE = (64 + HM_FARM_EXTRA_X) * (64 + HM_FARM_EXTRA_Y) - HM_FARM_EAST * HM_FARM_SOUTH,
  HM_FARM_EXTENSION_MAX_SIZE = HM_FARM_MAX_COLS * HM_FARM_MAX_ROWS - HM_FARM_EAST * HM_FARM_SOUTH,
  HM_FARM_EXTENSION_SAVED = 0x1A000,
  HM_FARM_EXTENSION_LIVE = 0x1A400,
  HM_FARM_EXTENSION_PICTURE = 0x1A800,
  HM_FARM_EXTENSION_WIDE_SAVED = HM_FARM_EXTENSION_PICTURE + HM_FARM_EXTENSION_MAX_SIZE * 8,
  HM_FARM_EXTENSION_WIDE_LIVE = HM_FARM_EXTENSION_WIDE_SAVED + HM_FARM_EXTENSION_MAX_SIZE,
  HM_FARM_EXTENSION_LAST = HM_FARM_EXTENSION_LIVE - 4,
  HM_FARM_EXTENSION_WIDE_READY = HM_FARM_EXTENSION_LIVE - 3,
  HM_FARM_EXTENSION_READY = HM_FARM_EXTENSION_LIVE - 2,
  HM_FARM_EXTENSION_ACTIVE = HM_FARM_EXTENSION_LIVE - 1,
};
_Static_assert(HM_FARM_EXTENSION_WIDE_LIVE + HM_FARM_EXTENSION_MAX_SIZE <= HM_LIVESTOCK_DATA,
               "Farm land and livestock must use disjoint WRAM");
_Static_assert(HM_FARM_EXTENSION_SAVED + HM_FARM_EXTENSION_SIZE <= HM_PAINT_EXTRA &&
               HM_PAINT_END <= HM_FARM_EXTENSION_LAST,
               "House paint uses the free space after the smaller farm plot");

extern unsigned g_hm_expand_farm;

static inline unsigned hm_farm_extension_active(const uint8_t *ram)
{
  unsigned level = ram[HM_FARM_EXTENSION_ACTIVE];
  return level <= 2 && ram[HM_MAP_ID] < 4 ? level : 0;
}

static inline unsigned hm_farm_cols(unsigned level) { return 64 + level * HM_FARM_EXTRA_X; }
static inline unsigned hm_farm_rows(unsigned level) { return 64 + level * HM_FARM_EXTRA_Y; }
static inline unsigned hm_farm_saved_offset(unsigned level)
{
  return level == 2 ? HM_FARM_EXTENSION_WIDE_SAVED : HM_FARM_EXTENSION_SAVED;
}
static inline unsigned hm_farm_live_offset(unsigned level)
{
  return level == 2 ? HM_FARM_EXTENSION_WIDE_LIVE : HM_FARM_EXTENSION_LIVE;
}
static inline unsigned hm_farm_extension_size(unsigned level)
{
  return level == 2 ? HM_FARM_EXTENSION_MAX_SIZE : HM_FARM_EXTENSION_SIZE;
}
static inline bool hm_farm_extension_bounds(unsigned level, unsigned x, unsigned y)
{
  return x < hm_farm_cols(level) && y < hm_farm_rows(level);
}
static inline int hm_farm_extension_index(unsigned level, unsigned x, unsigned y)
{
  if (!level || !hm_farm_extension_bounds(level, x, y)) return -1;
  unsigned cols = hm_farm_cols(level), strip = cols - HM_FARM_EAST;
  if (y >= HM_FARM_SOUTH)
    return HM_FARM_SOUTH * strip + (y - HM_FARM_SOUTH) * cols + x;
  if (x >= HM_FARM_EAST)
    return y * strip + x - HM_FARM_EAST;
  return -1;
}

static inline uint8_t hm_farm_current_tile(const uint8_t *ram, unsigned x, unsigned y)
{
  unsigned level = hm_farm_extension_active(ram);
  if (level) {
    int tile = hm_farm_extension_index(level, x, y);
    if (tile >= 0) return ram[hm_farm_live_offset(level) + tile];
    if (!hm_farm_extension_bounds(level, x, y)) return 0xA1;
  }
  return x < 64 && y < 64 ? ram[HM_MAP_TILES + y * 64 + x] : 0xA1;
}

/* Each added 16px cell stores its four 8px entries together. */
static inline unsigned hm_farm_extension_picture_offset(int cell, unsigned x, unsigned y)
{
  return HM_FARM_EXTENSION_PICTURE + cell * 8 + (y & 1) * 4 + (x & 1) * 2;
}

void hm_farm_extension_build_picture(uint8_t *ram);
void hm_farm_extension_check_reload(uint8_t *ram);
unsigned hm_prepare_farm_extension(uint8_t *ram);
void hm_reload_farm(uint8_t *ram, uint16_t x, uint16_t y);

#endif
