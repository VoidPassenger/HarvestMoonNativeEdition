/* Standalone, no ROM or save needed.
 * cc -std=c11 -Inative -Isrc native/tests/workshop.c -o workshop-test
 */
#include <assert.h>
#include <string.h>
#include "hm_decomp.h"
#include "hm_vars.h"

bool g_hm_big_shed, g_hm_cottage_on;
static uint8_t ram[0x20000];

static void set_day(unsigned n)
{
  ram[HM_DAY]=(n-1)%30+1;
  ram[HM_SEASON]=((n-1)/30)%4;
  ram[HM_YEAR]=(n-1)/120;
  ram[HM_HOUR]=6;
  assert(hm_farm_day(ram)==(int)n);
}

static void visits(void)
{
  g_hm_big_shed=g_hm_cottage_on=true;
  for (unsigned day=1;day<=360;day++) {
    set_day(day);
    ram[HM_SACK_STAGE]=ram[HM_HELPER_STATUS]=0;
    assert(!hm_helper_has_sack(ram));
    assert(hm_helper_visit_due(ram)==(day==10));
    assert(!hm_sack_visit_due(ram));
    ram[HM_HELPER_STATUS]=HM_HELPER_HIRED;
    hm_wr16(ram,HM_SACK_DATE,day+1);
    assert(!hm_sack_visit_due(ram));
    for (unsigned wait=1;wait<5;wait++) {
      set_day(day+wait);
      assert(!hm_sack_visit_due(ram));
    }
    set_day(day+5);
    assert(hm_sack_visit_due(ram));
    ram[HM_HOUR]=12;
    assert(!hm_sack_visit_due(ram));
    ram[HM_SACK_STAGE]=HM_SACK_ANNOUNCED;
    hm_wr16(ram,HM_SACK_DATE,day+5);
    assert(!hm_helper_has_sack(ram));
    for (unsigned wait=0; wait<=4; wait++) {
      set_day(day+5+wait);
      assert(!hm_sack_visit_due(ram));
      assert(hm_sack_on_sale(ram)==(wait>=3));
    }
    ram[HM_SACK_STAGE]=HM_SACK_BOUGHT;
    assert(!hm_helper_has_sack(ram));
    assert(!hm_sack_on_sale(ram));
    assert(hm_sack_visit_due(ram));
    ram[HM_SACK_STAGE]=HM_SACK_GIFTED;
    assert(hm_helper_has_sack(ram));
    g_hm_big_shed=false;
    assert(!hm_helper_has_sack(ram));
    g_hm_big_shed=true;
    assert(hm_helper_has_sack(ram));
    assert(!hm_sack_visit_due(ram));
  }
  ram[HM_SACK_STAGE]=0;
  hm_wr16(ram,HM_SACK_DATE,0); /* old diary */
  assert(hm_sack_visit_due(ram));
  g_hm_cottage_on=false;
  assert(!hm_sack_visit_due(ram));
  g_hm_cottage_on=true;
  g_hm_big_shed=false;
  assert(!hm_sack_visit_due(ram));
  ram[HM_SACK_STAGE]=HM_SACK_ANNOUNCED;
  assert(!hm_sack_on_sale(ram));
  assert(!hm_helper_has_sack(ram));
}

static void paint(void)
{
  g_hm_big_shed=true;
  for (unsigned color=1;color<=HM_PAINT_COLORS;color++) {
    memset(ram,0,sizeof ram);
    ram[HM_PAINT_CAN]=color;
    hm_arrange_paints(ram);
    assert(ram[HM_SHELF]==color);
    assert(hm_paint_owned(ram)==hm_paint_color_bit(color));
    memset(ram+HM_PAINT_OWNED,255,HM_PAINT_OWNED_BYTES);
    hm_wr16(ram,HM_PAINT_OWNED_HIGH,0xffff);
    ram[HM_SHELF+1]=color; /* duplicate from a migrated save */
    hm_arrange_paints(ram);
    uint64_t mask=0;
    for (unsigned i=0;i<HM_SHELF_SLOTS;i++) {
      uint64_t bit=hm_paint_color_bit(ram[hm_shelf_slot(i)]);
      assert(bit && !(bit&mask));
      mask|=bit;
    }
    assert(mask==hm_paint_owned(ram));
    ram[HM_PAINT_CAN]=ram[HM_SHELF+3];
    hm_arrange_paints(ram);
    assert(ram[HM_SHELF]==color && ram[HM_PAINT_CAN]==ram[HM_SHELF+3]);
  }
}

/* A fifth color must not overwrite the sack or the saved visitor data. */
static void fifth_can(void)
{
  memset(ram,0,sizeof ram);
  g_hm_big_shed=true;
  const uint8_t old[]={17,1,26,8,HM_SACK_GIFTED,0x23,1,1,12};
  memcpy(ram+HM_WORKSHOP,old,sizeof old);
  ram[HM_PAINT_CAN]=26;
  ram[HM_NEXT_INTERACTION]=77;
  uint64_t owned=0;
  for (unsigned i=0;i<4;i++) owned|=hm_paint_color_bit(old[i]);
  hm_set_paint_owned(ram,owned);
  hm_arrange_paints(ram);
  assert(!hm_paint_shelf_full(ram) && !ram[hm_shelf_slot(4)]);
  assert(hm_paint_owned(ram)==owned);
  for (unsigned i=1;i<=HM_PAINT_COLORS;i++) {
    uint64_t bit=hm_paint_color_bit(i);
    if (bit&owned) continue;
    ram[HM_PAINT_CAN]=i;
    hm_set_paint_owned(ram,owned|bit);
    hm_arrange_paints(ram);
    assert(hm_paint_shelf_full(ram) && ram[hm_shelf_slot(4)]==i);
    assert(hm_paint_owned(ram)==(owned|bit));
    assert(ram[HM_PAINT_CAN]==i && ram[HM_NEXT_INTERACTION]==77);
    assert(!memcmp(ram+HM_WORKSHOP,old,sizeof old));
  }
  hm_set_paint_owned(ram,owned);
  hm_arrange_paints(ram);
  assert(!hm_paint_shelf_full(ram) && ram[HM_PAINT_CAN]==old[0]);
}

static void bag_slots(void)
{
  g_hm_big_shed=true;
  ram[HM_MAP_ID]=0x26;
  ram[HM_SACK_STAGE]=HM_SACK_ANNOUNCED;
  assert(!hm_sack_guide(ram));
  ram[HM_SACK_STAGE]=HM_SACK_BOUGHT;
  assert(hm_sack_guide(ram));
  for (unsigned saved=SACK_LEGACY;saved<=SACK_PACK;saved++) {
    for (int i=0;i<4;i++) {
      ram[HM_TOOL_SELECTED]=i&1;
      ram[HM_TOOL_BACKPACK]=i&2;
      ram[HM_SACK_WORN]=saved;
      ram[HM_SACK_HAY]=7;
      hm_restore_sack_slot(ram);
      hm_restore_sack_slot(ram);
      bool hand=!(i&1) && saved!=SACK_PACK;
      bool pack=!(i&2) && (saved==SACK_PACK || (saved==SACK_LEGACY && !hand));
      assert(ram[HM_TOOL_SELECTED]==(hand ? HM_TOOL_HAY_BAG : (i&1)));
      assert(ram[HM_TOOL_BACKPACK]==(pack ? HM_TOOL_HAY_BAG : (i&2)));
      assert(!ram[HM_SACK_WORN] && ram[HM_SACK_HAY]==7);
    }
  }
  g_hm_big_shed=false;
  assert(!hm_sack_guide(ram));
}

int main(void)
{
  visits();
  paint();
  fifth_can();
  bag_slots();
  return 0;
}
