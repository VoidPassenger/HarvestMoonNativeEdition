#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Farm coordinates. The roof projects one walkable tile behind the walls. */
enum {
  HM_SHED_LEFT = 384, HM_SHED_RIGHT = 464, HM_SHED_ROOF = 400,
  HM_SHED_BACK = 416, HM_SHED_FRONT = 480, HM_SHED_EXTRA = 6,
  /* Recess the posts under the eaves. A 13-pixel actor still fits between
     the wall and an obstacle on the far side of a one-tile lane. */
  HM_SHED_WALL_EXTRA = 3, HM_SHED_EAVES = 448,
  HM_SHED_DOOR = 29 * 64 + 26
};

static inline bool hm_shed_side(unsigned x, unsigned y)
{
  return y >= HM_SHED_BACK && y < HM_SHED_FRONT &&
         ((x >= HM_SHED_LEFT - HM_SHED_WALL_EXTRA && x < HM_SHED_LEFT) ||
          (x >= HM_SHED_RIGHT && x < HM_SHED_RIGHT + HM_SHED_WALL_EXTRA));
}

enum {
  HM_SHED_BAG_COL = 3, HM_SHED_BAG_ROW = 9,
  HM_SHED_PAINT_COL = 9, HM_SHED_PAINT_ROW = 12
};

/* Both initial placement and returning an equipped tool must target the
 * same cell. Base tools and their upgrades share their original positions. */
static inline uint16_t hm_shed_slot_x(unsigned item, uint16_t original)
{
  switch (item) {
  case 12: return 13 * 16;             /* grass with the four seed bags */
  case 16: case 21: return 13 * 16;    /* watering can / sprinkler */
  case 24: return 5 * 16;              /* feather with the valuables */
  default: return original;
  }
}
