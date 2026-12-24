/* Standalone stamina regression test. No ROM or save needed.
 * cc -std=c11 -O2 -Inative -Isrc native/tests/endurance.c src/stamina.c -o endurance-test
 */
#include <assert.h>
#include <string.h>
#include "hm_decomp.h"
#include "hm_ram.h"
#include "hm_vars.h"

uint8_t *g_hm_sram;
uint32_t g_hm_sram_size;
const uint8_t *g_hm_rom_dirty;
void hm_RNGReturn0toA(uint8_t *ram,HmRegs *r)
{
  (void)ram;
  r->a=0; /* first lunch */
}

void hm_rom_run(uint8_t *ram,HmRegs *regs,uint32_t pc)
{
  (void)ram; (void)regs; (void)pc;
  assert(0);
}

static uint8_t ram[0x20000];

static void change(int points)
{
  HmRegs r={0};
  r.a=(uint8_t)points;
  r.n=points<0;
  hm_ChangeStamina(ram,&r);
}

static void work(int maximum,int cost,int bonus)
{
  memset(ram,0,sizeof ram);
  ram[HM_MAX_STAMINA]=ram[HM_CURRENT_STAMINA]=maximum;
  g_hm_endurance=bonus;
  int unlimited=bonus==HM_UNLIMITED_STAMINA;
  int uses=unlimited ? 500 : (maximum*(100+bonus)+100*cost-1)/(100*cost);
  for (int i=1;i<=uses;i++) {
    change(-cost);
    int left=unlimited ? maximum : maximum-(i*cost*100)/(100+bonus);
    assert(ram[HM_CURRENT_STAMINA]==(left>0 ? left : 0));
    assert(ram[HM_MAX_STAMINA]==maximum);
    assert(!!(hm_rd16(ram,HM_GAME_STATE)&8)==(left<=0));
  }
  HmRegs lunch={.s=0x1fff};
  ram[HM_HOUR]=12;
  hm_HaveLunch(ram,&lunch);
  assert(ram[HM_CURRENT_STAMINA]==(unlimited ? maximum : 20));
  assert(!(hm_rd16(ram,HM_GAME_STATE)&8));
}

int main(void)
{
  static const int levels[]={0,23,25,50,75,HM_UNLIMITED_STAMINA};
  for (unsigned i=0;i<sizeof levels/sizeof levels[0];i++)
    for (int max=100;max<=200;max+=10)
      for (int cost=1;cost<=8;cost*=2) work(max,cost,levels[i]);

  work(100,1,25);
  change(100);
  assert(!ram[HM_STAMINA_FRACTION]);
  change(-1);
  hm_wr16(ram,HM_FLAGS_60,8);
  change(-8);
  hm_wr16(ram,HM_FLAGS_60,0);
  change(-4);
  assert(ram[HM_CURRENT_STAMINA]==96);
  return 0;
}
