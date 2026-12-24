/*
 * animals.c — where the barn and the coop live in RAM.
 *
 * GetCowPointer ($83:C9A7) and GetChickenPointer ($83:C995): A = slot,
 * returns the long pointer $7E:xxxx to that animal's record in $72-$74.
 * Cows are 16-byte records at $7E:C1C6, chickens 8-byte records at $7E:C286.
 */
#include <string.h>
#include "hm_decomp.h"
#include "hm_ram.h"   /* from the recompilation project */
#include "hm_vars.h"

/* ── Names of the memory locations used here ──────────────────────────────
 * The shared variables (HM_...) are named in hm_vars.h and hm_ram.h. */

/* $7E / $80 are scratch, a different thing in each routine: */
#define HAPPINESS_CHANGE   0x7E      /* AddCowHappiness: the change */
#define OLD_HAPPINESS      0x80      /* AddCowHappiness: the happiness before it */
#define NEW_ANIMAL_SOURCE  0x7E      /* AddNewChicken / AddNewCow: where it comes from (A) */
#define MUL_FACTOR         0x7E      /* StartEnding: Multiply16's second factor, then the
                                      * dividend (DivisionUnsigned) */
#define DIVISOR            0x80      /* StartEnding: DivisionUnsigned's divisor */

/* ROM tables */
HmLivestockOffer (*g_hm_livestock_offer)(void);
void (*g_hm_livestock_work_text)(bool finished);
bool (*g_hm_house_finished_text)(void);

bool g_hm_big_shed, g_hm_cottage_on;
void hm_reset_livestock(uint8_t *ram)
{
  memset(ram + HM_LIVESTOCK_DATA, 0, HM_EXTRA_EVENTS - HM_LIVESTOCK_DATA);
  for (unsigned i = HM_BASE_EVENT_SLOTS; i < HM_EXPANDED_EVENT_SLOTS; ++i)
    memset(ram + hm_event_address(i), 0, 64);
}

uint32_t hm_feed_bits(const uint8_t *ram, bool cow)
{
  uint32_t bits = hm_rd16(ram, cow ? HM_COW_TROUGHS : HM_CHICKEN_TROUGHS);
  if (hm_livestock_expanded(ram)) bits |= (uint32_t)hm_rd16(ram, HM_EXTRA_FEED + (cow ? 0 : 2)) << 16;
  return bits;
}

bool hm_fill_trough(uint8_t *ram, bool cow, unsigned index)
{
  unsigned offset = index < 16 ? (cow ? HM_COW_TROUGHS : HM_CHICKEN_TROUGHS) : HM_EXTRA_FEED + (cow ? 0 : 2);
  uint16_t bit = (uint16_t)(1u << (index & 15));
  uint16_t old = hm_rd16(ram, offset);
  if (old & bit) return false;
  hm_wr16(ram, offset, old | bit);
  ++ram[cow ? HM_COWS_FED : HM_CHICKENS_FED];
  return true;
}

unsigned hm_cow_trough(const uint8_t *ram, unsigned index, uint8_t status)
{
  if (hm_livestock_expanded(ram) && (status & 0xC0))
    return HM_LIVESTOCK_LIMIT + ((ram[hm_cow_record(index) + COW_DAILY] & HM_COW_LEFT_MATERNITY) != 0);
  return status & 0x40 ? hm_livestock_limit(ram) : index;
}

int hm_cow_maternity_available(const uint8_t *ram)
{
  unsigned flags = hm_rd16(ram, HM_FLAGS_64);
  if (!hm_livestock_expanded(ram)) return flags & 0x0004 ? -1 : 0;
  if (flags & 0x0008) return -1;  /* let the pending naming scene finish */
  unsigned occupied = 0;
  for (unsigned n = 0; n < HM_LIVESTOCK_LIMIT; n++) {
    const uint8_t *cow = ram + hm_cow_record(n);
    if ((cow[0] & 1) && ((cow[0] & 0xC0) || (cow[COW_DAILY] & 0x80)))
      occupied |= cow[COW_DAILY] & HM_COW_LEFT_MATERNITY ? 2 : 1;
  }
  return !(occupied & 1) ? 0 : !(occupied & 2) ? 1 : -1;
}

void hm_trough_position(bool cow, bool expanded, unsigned index, int *x, int *y)
{
  static const int rows[] = {15, 13, 9, 7, 5};
  static const int columns[] = {8 + HM_BARN_LEFT_PEN_SHIFT, 5 + HM_BARN_LEFT_PEN_SHIFT, 22, 19};
  if (!expanded) {
    uint32_t table = cow ? HM_ROM(0x81B0ED) : HM_ROM(0x81B19F);
    *x = hm_bus_rd16(NULL, table + index * 4);
    *y = hm_bus_rd16(NULL, table + index * 4 + 2);
  } else if (!cow) {
    *x = (int)(HM_COOP_FEED_FIRST + index) * 16;
    *y = HM_COOP_FEED_ROW * 16;
  } else if (index >= HM_LIVESTOCK_LIMIT) {
    *x = index == HM_LIVESTOCK_LIMIT ? 200 + HM_LIVESTOCK_WING : HM_BARN_LEFT_MATERNITY_COLUMN * 16 + 8;
    *y = 360;
  } else {
    *x = columns[index / 5] * 16 + 8;
    *y = rows[index % 5] * 16 + 8;
  }
}

int hm_trough_index(unsigned map, unsigned x, unsigned y)
{
  if (map != HM_BARN_MAP && map != HM_COOP_MAP) return -1;
  bool cow = map == HM_BARN_MAP;
  for (unsigned i = 0; i < HM_LIVESTOCK_LIMIT + (cow ? HM_BARN_MATERNITY_STALLS : 0); i++) {
    int tx, ty;
    hm_trough_position(cow, true, i, &tx, &ty);
    if (x / 16 == (unsigned)tx / 16 && y / 16 == (unsigned)ty / 16) return (int)i;
  }
  return -1;
}

void hm_animal_home(const uint8_t *ram, bool cow, unsigned index, uint16_t *x, uint16_t *y)
{
  uint32_t table = cow ? COW_PLACES : CHICKEN_PLACES;
  if (!hm_livestock_expanded(ram) || (!cow && index < HM_BASE_HENS)) {
    *x = hm_bus_rd16((uint8_t *)ram, table + index * 4);
    *y = hm_bus_rd16((uint8_t *)ram, table + index * 4 + 2);
  } else if (cow) {
    int tx, ty;
    hm_trough_position(true, true, index, &tx, &ty);
    *x = (uint16_t)(tx + (index >= HM_LIVESTOCK_LIMIT ? 16 : (index / 5 & 1) ? -32 : 32));
    *y = (uint16_t)(ty - (index >= HM_LIVESTOCK_LIMIT ? 16 : 2));
  } else {
    unsigned extra = index - HM_BASE_HENS;
    *x = (uint16_t)(232 + extra % 4 * 24);
    *y = (uint16_t)(120 + extra / 4 * 32);
  }
}

bool hm_hen_egg(const uint8_t *ram, unsigned index)
{
  return (hm_rd16(ram, index < 16 ? HM_HEN_EGGS : HM_EXTRA_EGGS) & (1u << (index & 15))) != 0;
}

void hm_set_hen_egg(uint8_t *ram, unsigned index, bool laid)
{
  unsigned offset = index < 16 ? HM_HEN_EGGS : HM_EXTRA_EGGS;
  uint16_t bit = (uint16_t)(1u << (index & 15)), bits = hm_rd16(ram, offset);
  hm_wr16(ram, offset, laid ? bits | bit : bits & (uint16_t)~bit);
}

static void slot_pointer(uint8_t *ram, HmRegs *r, uint16_t base, unsigned shift)
{
  uint16_t ptr = (uint16_t)((uint16_t)(r->a << shift) + base);
  hm_dp_w16(ram, r, HM_ANIMAL_PTR, ptr);
  *hm_dp(ram, r, HM_ANIMAL_PTR_BANK) = 0x7E;
  r->a = (uint16_t)((ptr & 0xFF00) | 0x7E);   /* SEP #$20; LDA #$7E keeps B */
}

void hm_GetCowPointer(uint8_t *ram, HmRegs *r)    {
  HM_ROM_ENTRY(ram, r, 0x83C9A7);
  if (hm_livestock_expanded(ram) && r->a < hm_livestock_limit(ram)) {
    unsigned address = hm_cow_record(r->a);
    hm_dp_w16(ram, r, HM_ANIMAL_PTR, (uint16_t)address);
    uint8_t bank = (uint8_t)(0x7E + (address >> 16));
    *hm_dp(ram, r, HM_ANIMAL_PTR_BANK) = bank;
    r->a = (uint16_t)((address & 0xFF00) | bank);
  } else slot_pointer(ram, r, HM_COW_DATA & 0xFFFF, 4); }
void hm_GetChickenPointer(uint8_t *ram, HmRegs *r) {
  HM_ROM_ENTRY(ram, r, 0x83C995);
  if (hm_livestock_expanded(ram) && r->a < hm_chicken_slots(ram)) {
    unsigned address = hm_chicken_record(r->a);
    hm_dp_w16(ram, r, HM_ANIMAL_PTR, (uint16_t)address);
    uint8_t bank = (uint8_t)(0x7E + (address >> 16));
    *hm_dp(ram, r, HM_ANIMAL_PTR_BANK) = bank;
    r->a = (uint16_t)((address & 0xFF00) | bank);
  } else slot_pointer(ram, r, HM_CHICKEN_DATA & 0xFFFF, 3); }

/* ─────────────────────────────────────────────────────────────────────────
 * AddCowHappiness ($84:A5D4, JSL, RTL; a local label inside the event
 * command Event_CowFrame in HM-Decomp). $72-$74 = the cow's record
 * (GetCowPointer), A = signed change. Byte +4 of the record is the cow's
 * happiness, kept in 0..255.
 * Leftovers: $7E = change, $80 = old happiness, Y = 4. A = old + change
 * with its low byte replaced by the stored value when it was clamped;
 * C = 0 when it fits, 1 when it went over 255, the add's carry when it went
 * below 0.
 * CowFeedingAndStatus calls it with -8, -16, -24 (not fed), -12 (gets
 * sick) and -30.
 * ───────────────────────────────────────────────────────────────────────── */
void hm_AddCowHappiness(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x84A5D4);
  uint16_t change = r->a;
  hm_dp_w16(ram, r, HAPPINESS_CHANGE, change);
  r->y = COW_HAPPINESS;
  uint32_t at = hm_dp_long(ram, r, HM_ANIMAL_PTR, COW_HAPPINESS);
  uint16_t old = hm_bus_rd8(ram, at);
  hm_dp_w16(ram, r, OLD_HAPPINESS, old);
  uint32_t sum = (uint32_t)old + change;
  uint16_t a = (uint16_t)sum;
  if (a & 0x8000) {                     /* below 0 */
    hm_bus_wr8(ram, at, 0);
    r->a = a & 0xFF00;
    r->c = sum > 0xFFFF;
  } else if (a >= 256) {                /* over 255 */
    hm_bus_wr8(ram, at, 255);
    r->a = (uint16_t)((a & 0xFF00) | 0xFF);
    r->c = 1;
  } else {
    hm_bus_wr8(ram, at, (uint8_t)a);
    r->a = a;
    r->c = 0;
  }
}

/* ─────────────────────────────────────────────────────────────────────────
 * CowFeedingAndStatus ($83:BC5A, JSL, RTL; no compiled body: it runs in the
 * recompiler's interpreter). The animals' night, called from NightReset.
 *
 * Cow record (16 bytes, GetCowPointer):
 *   +0 status: 01 exists, 02 newborn calf, 04 calf, 08 adult, 10 cranky,
 *              20 sick, 40 pregnant, 80 just gave birth
 *   +1 flags (bits 0-2 are daily and cleared every night; 80 = got the
 *      miracle potion today)
 *   +2 where it is (map; $27 = barn, 0-3 = the farm)
 *   +3 a counter: days as a calf, days left cranky / sick / pregnant
 *   +4 happiness (AddCowHappiness)   +5 days out of the barn (cranky at 10)
 * Chicken record (8 bytes, GetChickenPointer):
 *   +0 status: 01 exists, 02 egg, 04 chick, 08 hen, 10 hungry
 *   +1 where it is ($28 = coop, 0-3 = the farm)   +2 a counter
 *
 * 1. Feeding (skipped when $7F1F60 bit 0 is set), cows 0..11 that are not
 *    newborn calves:
 *    - Calves on the farm just graze (eat one grown grass tile).
 *    - Grown cows in the barn are fed if their stall has fodder ($0932, one
 *      bit per stall; pregnant cows use stall 12).
 *    - Grown cows on the farm graze; with no grass, or in the rain, they go
 *      hungry; snow, hurricane and the winter storm cost happiness.
 *    - A hungry cow loses happiness and may fall sick (1 in 4 hungry, 1 in
 *      2 in snow or hurricane, 1 in 8 in the winter storm) unless pregnant,
 *      given the potion or already sick: then happiness -12, and the
 *      player's happiness -30; sick for 7 days.
 *    - Then a cow 10 days out of the barn, or one left out ($7F1F5A bit
 *      $1000: 1 in 16, -8 happiness; or $0196 bit $0400) turns cranky for
 *      3 days (happiness -30).
 * 2. Growing up, cows 0..11 (always): daily flags cleared; a newborn calf
 *    becomes a calf after 14 days, a calf an adult after 21 ($7F1F6E bit
 *    $1000 is set on growing up and for every adult). Cranky and sick days
 *    count down; a cow sick to the end dies (unless tomorrow is a festival,
 *    or $0196 has 0002/0008/0010): cow_N - 1, $7F1F6E bit $0040 (funeral),
 *    $0937 = which cow. A cow given the potion becomes pregnant; a
 *    pregnant cow counts down with the global $7F1F12 and gives birth in
 *    the barn: $7F1F64 bit 8, and $7F1F2B = 20 / 50 / 100 by happiness
 *    (below 96 / below 192 / higher).
 * 3. Chickens, feeding (skipped like 1): a chicken with no stage dies
 *    (chicks_N - 1, player's happiness -30); hens in the coop eat from the
 *    feed box ($0931); on the farm they graze; unfed hens get hungry. On
 *    a $0196 $0410 night one hen left outside (not in the coop) is lost.
 * 4. Chickens, growing (always): an egg hatches after 3 nights if there is
 *    room (fewer than 12 chickens), a chick becomes a hen after 7.
 * 5. Chickens, eggs: $7F1F45 = one bit per hen in the coop that is not
 *    hungry (table $83:CA78); hungry hens count down instead.
 * 6. If $7F1F68 bit $0100, $7F1F32 counts up to 21.
 * ───────────────────────────────────────────────────────────────────────── */
#define COW_EXISTS      0x01
#define COW_NEWBORN     0x02
#define COW_CALF        0x04
#define COW_ADULT       0x08
#define COW_CRANKY      0x10
#define COW_SICK        0x20
#define COW_PREGNANT    0x40
#define COW_GAVE_BIRTH  0x80
#define COW_POTION      0x80   /* in +1 */
#define MAP_BARN        0x27
#define MAP_COOP        0x28
#define HEN_EXISTS      0x01
#define HEN_EGG         0x02
#define HEN_CHICK       0x04
#define HEN_ADULT       0x08
#define HEN_HUNGRY      0x10

unsigned hm_fill_test_hens(uint8_t *ram, const uint8_t *names, bool balance_breeds)
{
  unsigned slots = hm_chicken_slots(ram);
  unsigned white = 0, brown = 0;
  if (balance_breeds) {
    for (unsigned i = 0; i < slots; i++) {
      const uint8_t *hen = ram + hm_chicken_record(i);
      /* Eggs reserve a record but do not count towards the flock until they hatch. */
      if ((hen[ANIMAL_STATUS] & (HEN_EXISTS | HEN_EGG)) != HEN_EXISTS) continue;
      if (hen[CHICKEN_BREED] == HM_ISA_BROWN) brown++;
      else white++;
    }
  }

  unsigned added = 0;
  for (unsigned i = 0; i < slots && ram[HM_CHICKEN_N] < hm_livestock_limit(ram); i++) {
    uint8_t *hen = ram + hm_chicken_record(i);
    if (hen[ANIMAL_STATUS] & HEN_EXISTS) continue;
    uint16_t x, y;
    hm_animal_home(ram, false, i, &x, &y);
    memset(hen, 0, 8);
    hen[ANIMAL_STATUS] = HEN_EXISTS | HEN_ADULT;
    hen[CHICKEN_MAP] = HM_COOP_MAP;
    if (balance_breeds && brown < white) {
      hen[CHICKEN_BREED] = HM_ISA_BROWN;
      brown++;
    } else {
      white++;
    }
    hm_wr16(hen, CHICKEN_X, x);
    hm_wr16(hen, CHICKEN_Y, y);
    hm_set_hen_egg(ram, i, false);
    hm_wr16(ram, hm_livestock_timer(false, i), 0);
    ram[HM_TEST_HEN_NAMES + i] = names[added++];
    ram[HM_CHICKEN_N]++;
  }
  return added;
}

static bool sick_cow(const uint8_t *cow)
{
  return (cow[ANIMAL_STATUS] & (COW_EXISTS | COW_SICK)) == (COW_EXISTS | COW_SICK);
}

unsigned hm_sick_cows_in_barn(const uint8_t *ram)
{
  unsigned count = 0;
  for (unsigned i=0; i<hm_livestock_limit(ram); ++i) {
    const uint8_t *cow = ram + hm_cow_record(i);
    if (cow[COW_MAP] == HM_BARN_MAP && sick_cow(cow)) ++count;
  }
  return count;
}

bool hm_has_sick_cows(const uint8_t *ram)
{
  for (unsigned i=0; i<hm_livestock_limit(ram); ++i)
    if (sick_cow(ram + hm_cow_record(i))) return true;
  return false;
}

bool hm_cure_sick_cows(uint8_t *ram)
{
  bool cured = false;
  for (unsigned i=0; i<hm_livestock_limit(ram); ++i) {
    uint8_t *cow = ram + hm_cow_record(i);
    if (!sick_cow(cow)) continue;
    cow[ANIMAL_STATUS] &= ~COW_SICK;
    /* The same counter also tracks growth, pregnancy and crankiness. */
    if (!(cow[ANIMAL_STATUS] & (COW_NEWBORN | COW_CALF | COW_PREGNANT | COW_CRANKY)))
      cow[COW_DAYS] = 0;
    cured = true;
  }
  return cured;
}

unsigned hm_fill_cows(uint8_t *ram, const uint8_t *names)
{
  unsigned limit = hm_livestock_limit(ram);
  unsigned added = 0;
  for (unsigned i = 0; i < limit && ram[HM_COW_N] < limit; i++) {
    uint8_t *cow = ram + hm_cow_record(i);
    if (cow[ANIMAL_STATUS] & COW_EXISTS) continue;
    uint16_t x, y;
    hm_animal_home(ram, true, i, &x, &y);
    memset(cow, 0, 16);
    cow[ANIMAL_STATUS] = COW_EXISTS | COW_ADULT;
    cow[COW_MAP] = HM_BARN_MAP;
    hm_wr16(cow, COW_X, x);
    hm_wr16(cow, COW_Y, y);
    memcpy(cow + COW_NAME, names + 4 * added, 4);
    hm_wr16(ram, hm_livestock_timer(true, i), 0);
    added++;
    ram[HM_COW_N]++;
  }
  if (added) hm_wr16(ram, HM_FLAGS_6E, hm_rd16(ram, HM_FLAGS_6E) | 0x1000);
  return added;
}

void hm_restore_livestock_animals(uint8_t *ram)
{
  unsigned cows = 0, hens = 0;
  bool incubating = false;
  for (unsigned i = 0; i < HM_BASE_COWS; i++) {
    uint8_t *cow = ram + hm_cow_record(i);
    if (!(cow[0] & COW_EXISTS)) continue;
    cows++;
    cow[COW_DAILY] &= ~HM_COW_LEFT_MATERNITY;
    if (cow[COW_MAP] == HM_BARN_MAP) {
      uint16_t x, y;
      hm_animal_home(ram, true, i, &x, &y);
      hm_wr16(cow, COW_X, x);
      hm_wr16(cow, COW_Y, y);
    }
  }
  for (unsigned i = 0; i < HM_BASE_HENS; i++) {
    uint8_t *hen = ram + hm_chicken_record(i);
    if (!(hen[0] & HEN_EXISTS)) continue;
    if (hen[0] & HEN_EGG) incubating = true;
    else if (hens < HM_BASE_COWS) hens++;
    else hen[0] = 0;
  }
  ram[HM_COW_N] = (uint8_t)cows;
  ram[HM_CHICKEN_N] = (uint8_t)hens;
  if (!incubating) hm_wr16(ram, HM_FLAGS_6E, hm_rd16(ram, HM_FLAGS_6E) & ~0x2000u);
  hm_wr16(ram, HM_HEN_EGGS, hm_rd16(ram, HM_HEN_EGGS) & ((1u << HM_BASE_HENS) - 1));
}

static uint8_t s_nowhere;
/* [$72],Y: a field of the animal record; LDY #off first, as the game does. */
static uint8_t *field(uint8_t *ram, HmRegs *r, uint8_t off)
{
  r->y = off;
  uint8_t *p = hm_bus_ram(ram, hm_dp_long(ram, r, HM_ANIMAL_PTR, off));
  return p ? p : &s_nowhere;
}

typedef void (*HmRoutine)(uint8_t *ram, HmRegs *r);
static void call(uint8_t *ram, HmRegs *r, uint16_t ret, uint8_t bank, HmRoutine fn)
{
  hm_jsl(ram, r, ret, bank);
  fn(ram, r);
  hm_rtl(ram, r);
}
static void cow_happiness(uint8_t *ram, HmRegs *r, int16_t change, uint16_t ret)
{
  r->a = (uint16_t)change;
  call(ram, r, ret, 0x84, hm_AddCowHappiness);
}
static void player_happiness(uint8_t *ram, HmRegs *r, int16_t change, uint16_t ret)
{
  r->a = (uint16_t)change;
  call(ram, r, ret, 0x83, hm_AddPlayerHappiness);
}
static bool one_in(uint8_t *ram, HmRegs *r, uint8_t n, uint16_t ret)
{
  r->a = (uint16_t)((r->a & 0xFF00) | n);
  call(ram, r, ret, 0x80, hm_RNGReturn0toA);
  return (uint8_t)r->a == 0;
}
static void graze(uint8_t *ram, HmRegs *r, uint16_t ret) { call(ram, r, ret, 0x82, hm_CowEatsGrass); }
static bool grass_eaten(const uint8_t *ram) { return hm_rd16(ram, HM_GROWN_GRASS_N) != 0; }
static uint16_t weather_flags(const uint8_t *ram) { return hm_rd16(ram, HM_WEATHER_FLAGS); }

/* PHX; PHX; TXA; JSL Get...Pointer; PLX (one copy of X stays pushed). */
static void animal_begin(uint8_t *ram, HmRegs *r, uint16_t i, uint16_t ret, HmRoutine get)
{
  hm_push8(ram, r, (uint8_t)(i >> 8)); hm_push8(ram, r, (uint8_t)i);
  hm_push8(ram, r, (uint8_t)(i >> 8)); hm_push8(ram, r, (uint8_t)i);
  r->a = i;
  call(ram, r, ret, 0x83, get);
  hm_pull8(ram, r); hm_pull8(ram, r);
}
static void animal_end(uint8_t *ram, HmRegs *r)    /* PLX at the bottom */
{
  hm_pull8(ram, r); hm_pull8(ram, r);
}

/* 1. ── feeding the cows ── */
static void cow_cranky(uint8_t *ram, HmRegs *r)
{
  if (*field(ram, r, ANIMAL_STATUS) & COW_PREGNANT) return;
  if (*field(ram, r, COW_DAILY) & COW_POTION) return;
  if (*field(ram, r, ANIMAL_STATUS) & COW_SICK) return;
  *field(ram, r, ANIMAL_STATUS) |= COW_CRANKY;
  *field(ram, r, COW_DAYS) = 3;
  *field(ram, r, COW_HITS) = 0;
  cow_happiness(ram, r, -30, 0xBE2B);
}

static void cow_after_meal(uint8_t *ram, HmRegs *r)
{
  if (*field(ram, r, COW_HITS) == 10) { cow_cranky(ram, r); return; }
  if (hm_rd16(ram, HM_FLAGS_5A) & 0x1000) {
    if (*field(ram, r, COW_MAP) == MAP_BARN) return;
    if (one_in(ram, r, 16, 0xBDC8)) {
      cow_happiness(ram, r, -8, 0xBDD3);
      cow_cranky(ram, r);
      return;
    }
  }
  /* GAME BUG: when we got here through the 1-in-16 roll above (cow outside,
   * $7F1F5A bit $1000, roll not 0), RNGReturn0toA has left X in 8-bit mode
   * and nothing sets it back to 16 bits. If $0196 bit $0400 is also set,
   * the next instruction, LDY.W #$0002 at $83:BDE1, runs with an 8-bit X:
   * the CPU takes A0 02 as the whole instruction and the leftover 00 is a
   * BRK. The game goes off the rails there. The rewrite does what the code
   * meant (check the map, maybe turn cranky); that case is left out of the
   * comparison. */
  if (!(weather_flags(ram) & 0x0400)) return;
  if (*field(ram, r, COW_MAP) == MAP_BARN) return;
  cow_cranky(ram, r);
}

/* Hungry: lose happiness, then 1 in `sick_odds` of falling sick. */
static void cow_hungry(uint8_t *ram, HmRegs *r, int16_t change, uint16_t ret, uint8_t sick_odds)
{
  cow_happiness(ram, r, change, ret);
  if (one_in(ram, r, sick_odds, 0xBD56) &&
      !(*field(ram, r, ANIMAL_STATUS) & COW_PREGNANT) &&
      !(*field(ram, r, COW_DAILY) & COW_POTION) &&
      !(*field(ram, r, ANIMAL_STATUS) & COW_SICK)) {
    *field(ram, r, ANIMAL_STATUS) |= COW_SICK;
    *field(ram, r, COW_DAYS) = 7;
    cow_happiness(ram, r, -12, 0xBD94);
    player_happiness(ram, r, -30, 0xBD9D);
  }
  cow_after_meal(ram, r);
}

static void feed_cow(uint8_t *ram, HmRegs *r, uint16_t i)
{
  uint8_t status = *field(ram, r, ANIMAL_STATUS);
  if (!(status & COW_EXISTS) || (status & COW_NEWBORN)) return;
  if (*field(ram, r, ANIMAL_STATUS) & COW_CALF) {
    if (*field(ram, r, COW_MAP) < 4) graze(ram, r, 0xBE3E);
    return;
  }
  if (*field(ram, r, COW_MAP) == MAP_BARN) {
    uint16_t stall = (uint16_t)hm_cow_trough(ram, i, *field(ram, r, ANIMAL_STATUS));
    if (hm_feed_bits(ram, true) & (1u << stall))
      cow_after_meal(ram, r);
    else
      cow_hungry(ram, r, -8, 0xBD18, 4);
    return;
  }
  if (*field(ram, r, COW_MAP) >= 4) { cow_hungry(ram, r, -8, 0xBD18, 4); return; }
  graze(ram, r, 0xBCE3);
  uint16_t w = weather_flags(ram);
  if (!grass_eaten(ram) || (w & 0x0002)) cow_hungry(ram, r, -8, 0xBD18, 4);
  else if (w & 0x0008) cow_hungry(ram, r, -16, 0xBD28, 2);
  else if (w & 0x0010) cow_hungry(ram, r, -24, 0xBD38, 2);
  else if (w & 0x0200) cow_hungry(ram, r, -8, 0xBD48, 8);
  else cow_after_meal(ram, r);
}

/* 2. ── the cows grow up ── */
static void cow_birth(uint8_t *ram, HmRegs *r)
{
  if (*field(ram, r, COW_MAP) != MAP_BARN) return;
  /* The game has one birth scene. Cows due together wait for the next night. */
  if (hm_livestock_expanded(ram) && (hm_rd16(ram, HM_FLAGS_64) & 0x0008)) return;
  hm_wr16(ram, HM_FLAGS_64, hm_rd16(ram, HM_FLAGS_64) | 0x0008);
  uint8_t *status = field(ram, r, ANIMAL_STATUS);
  *status = (uint8_t)((*status | COW_GAVE_BIRTH) & ~COW_PREGNANT);
  ram[HM_NEWBORN_HAPPINESS] = 20;
  uint8_t happiness = *field(ram, r, COW_HAPPINESS);
  if (happiness >= 192) ram[HM_NEWBORN_HAPPINESS] = 100;
  else if (happiness >= 96) ram[HM_NEWBORN_HAPPINESS] = 50;
}

static void cow_dies_if_sick(uint8_t *ram, HmRegs *r, uint16_t i)
{
  if (weather_flags(ram) & 0x001A) return;
  if (ram[HM_WEATHER_TOMORROW] >= 6) return;       /* festival tomorrow */
  *field(ram, r, ANIMAL_STATUS) = 0;
  ram[HM_COW_N]--;
  hm_wr16(ram, HM_FLAGS_6E, hm_rd16(ram, HM_FLAGS_6E) | 0x0040);
  ram[HM_DEAD_COW] = (uint8_t)i;
}

static void cow_grows(uint8_t *ram, HmRegs *r, uint16_t i)
{
  if (!(*field(ram, r, ANIMAL_STATUS) & COW_EXISTS)) return;
  (void)field(ram, r, COW_HAPPINESS);              /* LDA happiness, unused */
  *field(ram, r, COW_DAILY) &= 0xF8;
  uint8_t status = *field(ram, r, ANIMAL_STATUS);
  if (status & COW_NEWBORN) {
    if (++*field(ram, r, COW_DAYS) == 14) {
      *field(ram, r, COW_DAYS) = 0;
      uint8_t *s = field(ram, r, ANIMAL_STATUS);
      *s = (uint8_t)((*s | COW_CALF) & ~COW_NEWBORN);
    }
    return;
  }
  if (*field(ram, r, ANIMAL_STATUS) & COW_CALF) {
    if (++*field(ram, r, COW_DAYS) == 21) {
      *field(ram, r, COW_DAYS) = 0;
      uint8_t *s = field(ram, r, ANIMAL_STATUS);
      *s = (uint8_t)((*s | COW_ADULT) & ~COW_CALF);
      *field(ram, r, COW_DAYS) = 0;
      hm_wr16(ram, HM_FLAGS_6E, hm_rd16(ram, HM_FLAGS_6E) | 0x1000);
    }
    return;
  }
  hm_wr16(ram, HM_FLAGS_6E, hm_rd16(ram, HM_FLAGS_6E) | 0x1000);
  if (*field(ram, r, ANIMAL_STATUS) & COW_CRANKY) {
    if (--*field(ram, r, COW_DAYS) == 0) *field(ram, r, ANIMAL_STATUS) &= ~COW_CRANKY;
    return;
  }
  if (*field(ram, r, ANIMAL_STATUS) & COW_SICK) {
    uint8_t *days = field(ram, r, COW_DAYS);
    if (*days == 0 || --*days == 0) cow_dies_if_sick(ram, r, i);
    return;
  }
  if (*field(ram, r, COW_DAILY) & COW_POTION) {
    *field(ram, r, ANIMAL_STATUS) |= COW_PREGNANT;
    *field(ram, r, COW_DAILY) &= 0x7F;
    return;
  }
  if (!(*field(ram, r, ANIMAL_STATUS) & COW_PREGNANT)) return;
  uint8_t *days = field(ram, r, COW_DAYS);
  if (*days != 0) {
    (*days)--;
    if (hm_livestock_expanded(ram) ? *days != 0 : --ram[HM_PREGNANCY_DAYS] != 0) return;
  }
  cow_birth(ram, r);
}

/* 3. ── feeding the chickens ── */
static void feed_hen(uint8_t *ram, HmRegs *r)
{
  if (!(*field(ram, r, ANIMAL_STATUS) & HEN_EXISTS)) return;
  if (!(*field(ram, r, ANIMAL_STATUS) & (HEN_EGG | HEN_CHICK | HEN_ADULT))) {
    *field(ram, r, ANIMAL_STATUS) = 0;              /* no stage: it dies */
    ram[HM_CHICKEN_N]--;
    player_happiness(ram, r, -30, 0xC083);
  }
  if (!(*field(ram, r, ANIMAL_STATUS) & HEN_ADULT)) return;
  bool fed;
  if (*field(ram, r, CHICKEN_MAP) == MAP_COOP) {
    if (ram[HM_CHICKENS_FED]) { ram[HM_CHICKENS_FED]--; return; }
    fed = false;
  } else if (*field(ram, r, CHICKEN_MAP) >= 4) {
    fed = false;
  } else {
    graze(ram, r, 0xC0BB);
    fed = grass_eaten(ram) && !(weather_flags(ram) & 0x020A);
  }
  if (!fed) {
    *field(ram, r, ANIMAL_STATUS) |= HEN_HUNGRY;
    *field(ram, r, CHICKEN_DAYS) = 3;
  }
  if (!(weather_flags(ram) & 0x0410)) return;
  if (hm_rd16(ram, HM_FLAGS_6E) & 0x0020) return;  /* only one per night */
  if (*field(ram, r, CHICKEN_MAP) >= 4) return;
  *field(ram, r, ANIMAL_STATUS) = HEN_EXISTS;      /* lost: dies tomorrow */
  hm_wr16(ram, HM_FLAGS_6E, hm_rd16(ram, HM_FLAGS_6E) | 0x0020);
}

/* 4. ── the chickens grow up ── */
static void hen_grows(uint8_t *ram, HmRegs *r)
{
  if (!(*field(ram, r, ANIMAL_STATUS) & HEN_EXISTS)) return;
  if (*field(ram, r, ANIMAL_STATUS) & HEN_EGG) {
    uint8_t *nights = field(ram, r, CHICKEN_DAYS);
    if (*nights != 3 && ++*nights != 3) return;
    if (ram[HM_CHICKEN_N] >= hm_livestock_limit(ram)) return;          /* no room: keeps waiting */
    *field(ram, r, CHICKEN_DAYS) = 0;
    uint8_t *s = field(ram, r, ANIMAL_STATUS);
    *s = (uint8_t)((*s | HEN_CHICK) & 0xBD);
    bool expanded = hm_livestock_expanded(ram);
    uint32_t pos = hm_dp_long(ram, r, HM_ANIMAL_PTR, CHICKEN_X);
    unsigned row = expanded ? hm_coop_incubator_row(hm_bus_rd16(ram, pos + 2)) : HM_COOP_INCUBATOR_LOWER;
    hm_bus_wr16(ram, pos, expanded ? (HM_COOP_INCUBATOR_COLUMN - 1) * 16 + 8 : 0x00D8);
    hm_bus_wr16(ram, pos + 2, row * 16 + 8);
    r->y = CHICKEN_Y;
    ram[HM_CHICKEN_N]++;
    if (!expanded || !hm_coop_incubators(ram))
      hm_wr16(ram, HM_FLAGS_6E, hm_rd16(ram, HM_FLAGS_6E) & 0xDFFF);
    return;
  }
  if (!(*field(ram, r, ANIMAL_STATUS) & HEN_CHICK)) return;
  if (++*field(ram, r, CHICKEN_DAYS) != 7) return;
  *field(ram, r, CHICKEN_DAYS) = 0;
  uint8_t *s = field(ram, r, ANIMAL_STATUS);
  *s = (uint8_t)((*s | HEN_ADULT) & ~HEN_CHICK);
  *field(ram, r, CHICKEN_DAYS) = 0;
}

/* 5. ── who lays an egg tomorrow ── */
static void hen_lays(uint8_t *ram, HmRegs *r, uint16_t i)
{
  if (!(*field(ram, r, ANIMAL_STATUS) & HEN_EXISTS)) return;
  if (!(*field(ram, r, ANIMAL_STATUS) & HEN_ADULT)) return;
  if (*field(ram, r, ANIMAL_STATUS) & HEN_HUNGRY) {
    uint8_t *nights = field(ram, r, CHICKEN_DAYS);
    if (--*nights == 0) *field(ram, r, ANIMAL_STATUS) &= ~HEN_HUNGRY;
    return;
  }
  if (*field(ram, r, CHICKEN_MAP) != MAP_COOP) return;
  hm_set_hen_egg(ram, i, true);
  hm_wr16(ram, HM_FLAGS_6E, hm_rd16(ram, HM_FLAGS_6E) | 0x0400);
}

void hm_CowFeedingAndStatus(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x83BC5A);
  bool feeding = !(hm_rd16(ram, HM_FLAGS_60) & 0x0001);
  if (feeding) {
    for (uint16_t i = 0; i < hm_livestock_limit(ram); i++) {
      animal_begin(ram, r, i, 0xBC73, hm_GetCowPointer);
      feed_cow(ram, r, i);
      animal_end(ram, r);
    }
  }
  hm_wr16(ram, HM_FLAGS_6E, hm_rd16(ram, HM_FLAGS_6E) & 0xEFBF);
  for (uint16_t i = 0; i < hm_livestock_limit(ram); i++) {
    animal_begin(ram, r, i, 0xBE63, hm_GetCowPointer);
    cow_grows(ram, r, i);
    animal_end(ram, r);
  }
  if (!(hm_rd16(ram, HM_FLAGS_60) & 0x0001)) {
    hm_wr16(ram, HM_FLAGS_6E, hm_rd16(ram, HM_FLAGS_6E) & 0xFFDF);
    for (uint16_t i = 0; i < hm_chicken_slots(ram); i++) {
      animal_begin(ram, r, i, 0xC04C, hm_GetChickenPointer);
      feed_hen(ram, r);
      animal_end(ram, r);
    }
  }
  for (uint16_t i = 0; i < hm_chicken_slots(ram); i++) {
    animal_begin(ram, r, i, 0xC132, hm_GetChickenPointer);
    hen_grows(ram, r);
    animal_end(ram, r);
  }
  hm_wr16(ram, HM_HEN_EGGS, 0);
  if (hm_livestock_expanded(ram)) hm_wr16(ram, HM_EXTRA_EGGS, 0);
  hm_wr16(ram, HM_FLAGS_6E, hm_rd16(ram, HM_FLAGS_6E) & 0xFBFF);
  for (uint16_t i = 0; i < hm_chicken_slots(ram); i++) {
    animal_begin(ram, r, i, 0xC207, hm_GetChickenPointer);
    hen_lays(ram, r, i);
    animal_end(ram, r);
  }

  r->x = (uint16_t)hm_chicken_slots(ram);
  r->c = 1;                                        /* CPX #13 matched */
  r->a = hm_rd16(ram, HM_FLAGS_68) & 0x0100;
  if (r->a) {
    uint8_t v = ram[HM_HORSE_AGE];
    r->c = v >= 0x15;
    if (v != 0x15) ram[HM_HORSE_AGE] = ++v;
    r->a = (uint16_t)(0x0100 | v);
  }
}

/* ─────────────────────────────────────────────────────────────────────────
 * New animals. Both look for the first free record (bit 0 of its status
 * clear), clear it and fill it in; A = 0 if there was room, 1 if not (13
 * chickens / 12 cows). Neither touches the animal counts $7F1F0A/0B: the
 * callers do.
 * ───────────────────────────────────────────────────────────────────────── */
/* the search: X = first free slot (or `slots` if none), $72 = its record */
static uint16_t free_slot(uint8_t *ram, HmRegs *r, uint16_t slots, uint16_t ret,
                          void (*pointer)(uint8_t *, HmRegs *))
{
  uint16_t x = 0;
  do {
    hm_push8(ram, r, (uint8_t)(x >> 8)); hm_push8(ram, r, (uint8_t)x);   /* PHX */
    r->a = r->x = x;                                                     /* TXA */
    hm_jsl(ram, r, ret, 0x83);
    pointer(ram, r);
    hm_rtl(ram, r);
    hm_pull8(ram, r); hm_pull8(ram, r);                                  /* PLX */
    r->y = ANIMAL_STATUS;
    uint8_t in_use = hm_bus_rd8(ram, hm_dp_long(ram, r, HM_ANIMAL_PTR, ANIMAL_STATUS)) & 1;
    r->a = (uint16_t)((r->a & 0xFF00) | in_use);
    if (!in_use) break;
    x++;
  } while (x != slots);
  r->x = x;
  r->c = x >= slots;                                                     /* CPX */
  return x;
}
static void put8(uint8_t *ram, HmRegs *r, uint16_t at, uint8_t v)
{
  r->y = at;
  hm_bus_wr8(ram, hm_dp_long(ram, r, HM_ANIMAL_PTR, at), v);
}
static void put16(uint8_t *ram, HmRegs *r, uint16_t at, uint16_t v)
{
  r->y = at;
  hm_bus_wr16(ram, hm_dp_long(ram, r, HM_ANIMAL_PTR, at), v);
}
/* its place from a table of (x, y) words: TXA; ASL; ASL; TAX ... */
static void spawn_from_table(uint8_t *ram, HmRegs *r, uint32_t table,
                             uint16_t at_x, uint16_t at_y)
{
  uint16_t slot = r->x;
  uint16_t x = (uint16_t)(slot << 2);
  r->c = (slot >> 14) & 1;                               /* the second ASL */
  uint16_t px, py;
  hm_animal_home(ram, table == COW_PLACES, slot, &px, &py);
  put16(ram, r, at_x, px);
  x = (uint16_t)(x + 2);
  r->a = py;
  put16(ram, r, at_y, r->a);
  r->x = x;
}

/* ─────────────────────────────────────────────────────────────────────────
 * AddNewChicken ($83:C807, JSL, RTL). A = where it comes from:
 *   1 bought: status $09, at its slot's place in the coop ($83:CA10);
 *   2 hatched: status $09, +1 = season + 4, at (238, 318);
 *   anything else: status $43, at (E8, B8).
 * +1 is first set to $28 (the coop map), +2 to 0.
 * ───────────────────────────────────────────────────────────────────────── */
void hm_AddNewChicken(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x83C807);
  uint16_t source = r->a;
  hm_dp_w16(ram, r, NEW_ANIMAL_SOURCE, source);
  uint16_t slot = free_slot(ram, r, (uint16_t)hm_chicken_slots(ram), 0xC815, hm_GetChickenPointer);
  if (slot == hm_chicken_slots(ram)) { r->a = 1; return; }

  ram[HM_TEST_HEN_NAMES + slot] = 0;
  for (uint16_t y = 0; y < 8; y++) put8(ram, r, y, 0);
  r->y = 8; r->c = 1;                                    /* CPY #8 */
  put8(ram, r, CHICKEN_MAP, 0x28);
  put8(ram, r, CHICKEN_DAYS, 0x00);
  r->a = 0;
  r->c = source >= 1;                                    /* CMP #1 */
  if (source == 1) {
    put8(ram, r, ANIMAL_STATUS, 0x09);
    spawn_from_table(ram, r, CHICKEN_PLACES, CHICKEN_X, CHICKEN_Y);
  } else if (r->c = source >= 2, source == 2) {          /* CMP #2 */
    put8(ram, r, ANIMAL_STATUS, 0x09);
    uint8_t s = ram[HM_SEASON];
    r->c = (unsigned)s + 4 > 0xFF;                       /* CLC; ADC #4 */
    put8(ram, r, CHICKEN_MAP, (uint8_t)(s + 4));
    put16(ram, r, CHICKEN_X, 0x0238);
    put16(ram, r, CHICKEN_Y, 0x0318);
  } else {
    put8(ram, r, ANIMAL_STATUS, 0x43);
    if (hm_livestock_expanded(ram)) {
      put16(ram, r, CHICKEN_X, HM_COOP_INCUBATOR_COLUMN * 16 + 8);
      put16(ram, r, CHICKEN_Y, hm_coop_incubator_row(hm_rd16(ram, HM_TILE_IN_FRONT_Y)) * 16 + 8);
      r->x = slot;
    } else {
      put16(ram, r, CHICKEN_X, 0x00E8);
      put16(ram, r, CHICKEN_Y, 0x00B8);
    }
  }
  r->a = 0;
}

void hm_set_new_chicken_breed(uint8_t *ram, HmRegs *r)
{
  if (!r->a) hm_bus_wr8(ram, hm_dp_long(ram, r, HM_ANIMAL_PTR, CHICKEN_BREED), HM_ISA_BROWN);
}

/* ─────────────────────────────────────────────────────────────────────────
 * AddNewCow ($83:C8DC, JSL, RTL). A = 0 bought, anything else born. The
 * record: status $05 (a young cow), +2 = $27 (the barn), pregnancy,
 * happiness and +5 = 0, and its slot's place in the barn ($83:CA44). A
 * calf born on the farm is a baby (status $03), starts with the happiness
 * the birth left in $7F1F2B, and gives the player +70 happiness.
 * ───────────────────────────────────────────────────────────────────────── */
void hm_AddNewCow(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x83C8DC);
  uint16_t source = r->a;
  hm_dp_w16(ram, r, NEW_ANIMAL_SOURCE, source);
  uint16_t slot = free_slot(ram, r, (uint16_t)hm_livestock_limit(ram), 0xC8EA, hm_GetCowPointer);
  if (slot == hm_livestock_limit(ram)) { r->a = 1; return; }

  for (uint16_t y = 0; y < 16; y++) put8(ram, r, y, 0);
  r->c = 1;                                              /* CPY #$10 */
  put8(ram, r, COW_MAP, 0x27);
  put8(ram, r, COW_DAYS, 0);
  put8(ram, r, COW_HAPPINESS, 0);
  put8(ram, r, COW_HITS, 0);
  put8(ram, r, COW_DAILY, 0);
  put8(ram, r, ANIMAL_STATUS, 0x05);
  r->a = 0x0005;
  if (source != 0) {                                     /* born */
    put8(ram, r, ANIMAL_STATUS, 0x03);
    put8(ram, r, COW_HAPPINESS, ram[HM_NEWBORN_HAPPINESS]);
    r->a = 70;
    hm_jsl(ram, r, 0xC96C, 0x83);
    hm_AddPlayerHappiness(ram, r);
    hm_rtl(ram, r);
  }
  spawn_from_table(ram, r, COW_PLACES, COW_X, COW_Y);
  r->a = 0;
}

/* ─────────────────────────────────────────────────────────────────────────
 * PlaceAnimalsOnMap ($83:C296, JSL, RTL; CODE_83C296 in HM-Decomp). On
 * entering a map: every chicken, cow, the dog and the horse that is on
 * this map gets its event script started (StartScriptAtTileInFront) at its place
 * ($0985/$0987 = where).
 *
 * "On this map" groups the maps: an animal on map m shows on map t when
 *   m 00-03 and t 00-03 (the farm, any season),  m 04-07 and t 04-07,
 *   m 08-0F and t 0C-0F,  m 10-13 and t 10-13,  m 14-17 and t 15-17,
 *   m 31+ and t 31+,  otherwise only m = t.
 * (The horse's test lacks the 14-17 group: a horse on maps 14-17 shows
 * only on that very map.)
 *
 * Chickens (13; skipped if status bit $20): event $24 + n with script
 *   0 (bit $02; then the script's byte [$CC] = 3), 1 (bit $04),
 *   2 (bit $08; $093B + 2n = 0) or $5F; at the record's +4/+6.
 * Cows (12): in the barn (map $27) at their stall ($83:CA44; entry 12 for
 *   a cow with status bits $C0), elsewhere at the record's +8/+A. Event
 *   $18 + n with script 3 (bit $02), 4 (bit $04), or for bit $08: 8 (bit
 *   $40), 7 ($20), 6 ($10), 5 (bit $80, which is then cleared); scripts
 *   $17 / $2F / 9 instead of 3 / 4 / 5 when $0196 bit 1 (rain) is set and
 *   the cow is not in the barn. Then $0953 + 2n = 0.
 * The dog (owned: $7F1F68 bit $80; not while game state bit $0800): event
 *   $16 script $11 at $7F1F2C/2E on map $7F1F30; $7F1F58 = 1, $0938 = 0.
 * The horse (owned: $7F1F68 bit $0100; not while game state bit $0010):
 *   event $17 at (110, 140) on map $7F1F31, script $10 when grown
 *   ($7F1F32 = $15) or $13 as a foal; $0939 = 0.
 * Registers are left as the last path set them (they are compared).
 * ───────────────────────────────────────────────────────────────────────── */
static uint8_t lda8(HmRegs *r, uint8_t v)
{
  r->a = (uint16_t)((r->a & 0xFF00) | v);
  return v;
}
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

/* the map test; the animal's map is loaded again before each compare
 * (from the record with LDY #y_m, or from a fixed address: y_m = NO_Y) */
#define NO_Y 0xFFFF
static bool same_place(HmRegs *r, uint8_t m, uint8_t t, uint16_t y_m, int groups)
{
  static const struct { uint8_t below, lo, hi; } GROUP[5] = {
    { 0x04, 0x00, 0x04 }, { 0x08, 0x04, 0x08 }, { 0x10, 0x0C, 0x10 },
    { 0x14, 0x10, 0x14 }, { 0x18, 0x15, 0x18 } };
  for (int g = 0; g < groups; g++) {
    if (y_m != NO_Y) r->y = y_m;
    lda8(r, m);
    r->c = m >= GROUP[g].below;
    if (m < GROUP[g].below) {
      lda8(r, t);
      if (g > 0) {
        r->c = t >= GROUP[g].lo;
        if (t < GROUP[g].lo) return false;
      }
      r->c = t >= GROUP[g].hi;
      return t < GROUP[g].hi;
    }
  }
  if (y_m != NO_Y) r->y = y_m;
  lda8(r, m);
  r->c = m >= 0x31;
  if (m >= 0x31) {
    lda8(r, t);
    r->c = t >= 0x31;
    return t >= 0x31;
  }
  if (y_m != NO_Y) r->y = y_m;
  lda8(r, m);
  r->c = m >= t;                                         /* CMP $22 */
  return m == t;
}

bool hm_pet_on_map(const uint8_t *ram, bool horse)
{
  HmRegs comparison = {0};
  return same_place(&comparison, ram[horse ? HM_HORSE_MAP : HM_DOG_MAP],
                    ram[HM_MAP_ID], NO_Y, horse ? 4 : 5);
}


static uint8_t record8(uint8_t *ram, HmRegs *r, uint16_t at)
{
  return hm_bus_rd8(ram, hm_dp_long(ram, r, HM_ANIMAL_PTR, at));
}
static uint16_t record16(uint8_t *ram, HmRegs *r, uint16_t at)
{
  return hm_bus_rd16(ram, hm_dp_long(ram, r, HM_ANIMAL_PTR, at));
}
/* LDY #0; LDA [$72]; AND #bit */
static uint8_t status_bit(uint8_t *ram, HmRegs *r, uint8_t bit)
{
  r->y = ANIMAL_STATUS;
  return lda8(r, record8(ram, r, ANIMAL_STATUS) & bit);
}
/* REP; LDA [$72],Y (+x / +y) into $0985 / $0987 */
static void place_from_record(uint8_t *ram, HmRegs *r, uint16_t at)
{
  r->y = at;     r->a = record16(ram, r, at);     hm_wr16(ram, HM_TILE_IN_FRONT_X, r->a);
  r->y = at + 2; r->a = record16(ram, r, at + 2); hm_wr16(ram, HM_TILE_IN_FRONT_Y, r->a);
}
/* TXA; CLC; ADC #base; LDX #0; (LDY script); JSL StartScriptAtTileInFront */
static void start_script(uint8_t *ram, HmRegs *r, uint16_t n, bool cow, uint16_t script,
                         uint16_t ret)
{
  r->c = 0;
  r->a = (uint16_t)hm_livestock_event(cow, n);
  r->x = 0; r->y = script;
  hm_jsl(ram, r, ret, 0x84);
  hm_StartScriptAtTileInFront(ram, r);
  hm_rtl(ram, r);
}
/* PLA; PHA; ASL; TAX; STZ base,X (16-bit) */
static void clear_word_of_slot(uint8_t *ram, HmRegs *r, bool cow)
{
  uint16_t n = pull16(ram, r);
  push16(ram, r, n);
  r->c = n >> 15;
  r->a = r->x = (uint16_t)(n << 1);
  hm_wr16(ram, hm_livestock_timer(cow, n), 0);
}

static void place_chickens(uint8_t *ram, HmRegs *r, uint8_t map)
{
  for (uint16_t n = 0; n < hm_chicken_slots(ram); n++) {
    push16(ram, r, n); push16(ram, r, n);                /* PHX; PHX */
    r->a = r->x = n;
    hm_jsl(ram, r, 0xC2A3, 0x83);
    hm_GetChickenPointer(ram, r);
    hm_rtl(ram, r);
    r->x = pull16(ram, r);                               /* PLX */
    if (!status_bit(ram, r, 0x01) || status_bit(ram, r, 0x20)) goto next;
    if (!same_place(r, record8(ram, r, CHICKEN_MAP), map, CHICKEN_MAP, 5)) goto next;
    place_from_record(ram, r, CHICKEN_X);
    if (map == HM_COOP_MAP && hm_livestock_expanded(ram)) {
      uint16_t px = hm_rd16(ram, HM_TILE_IN_FRONT_X), py = hm_rd16(ram, HM_TILE_IN_FRONT_Y);
      /* Older layouts could leave hens below the restored south wall. */
      if (status_bit(ram, r, HEN_EGG)) {
        hm_wr16(ram, HM_TILE_IN_FRONT_X, HM_COOP_INCUBATOR_COLUMN * 16 + 8);
        hm_wr16(ram, HM_TILE_IN_FRONT_Y, hm_coop_incubator_row(py) * 16 + 8);
      } else if (px >= (HM_COOP_ROOM_TILES - 1) * 16 ||
          py < (HM_COOP_FEED_ROW + 1) * 16 || py >= HM_COOP_EXIT_ROW * 16) {
        hm_animal_home(ram, false, n, &px, &py);
        hm_wr16(ram, HM_TILE_IN_FRONT_X, px);
        hm_wr16(ram, HM_TILE_IN_FRONT_Y, py);
      }
    }
    if (status_bit(ram, r, 0x02)) {
      start_script(ram, r, r->x, false, 0, 0xC39D);
      r->y = 0;
      lda8(r, 3);
      hm_bus_wr8(ram, hm_dp_long(ram, r, HM_EVENT_SLOT, 0), 3); /* STA [$CC],Y */
    } else if (status_bit(ram, r, 0x04)) {
      start_script(ram, r, r->x, false, 1, 0xC3C6);
    } else if (status_bit(ram, r, 0x08)) {
      start_script(ram, r, r->x, false, 2, 0xC3E4);
      clear_word_of_slot(ram, r, false);
    } else {
      start_script(ram, r, r->x, false, 0x5F, 0xC400);
    }
  next:
    r->x = (uint16_t)(pull16(ram, r) + 1);               /* PLX; INX */
    r->c = r->x >= hm_chicken_slots(ram);
  }
}

/* raining ($0196 bit 1) and the cow not in the barn: the wet script */
static uint16_t cow_script(uint8_t *ram, HmRegs *r, uint16_t wet, uint16_t dry)
{
  r->a = hm_rd16(ram, HM_WEATHER_FLAGS) & 0x0002;
  if (r->a) {
    r->y = COW_MAP;
    uint8_t m = lda8(r, record8(ram, r, COW_MAP));
    r->c = m >= 0x27;
    if (m != 0x27) return wet;
  }
  return dry;
}

static void place_cows(uint8_t *ram, HmRegs *r, uint8_t map)
{
  for (uint16_t n = 0; n < hm_livestock_limit(ram); n++) {
    push16(ram, r, n); push16(ram, r, n);
    r->a = r->x = n;
    hm_jsl(ram, r, 0xC418, 0x83);
    hm_GetCowPointer(ram, r);
    hm_rtl(ram, r);
    r->x = pull16(ram, r);
    if (!status_bit(ram, r, 0x01)) goto next;
    lda8(r, map);
    r->c = map >= 0x27;
    if (map == 0x27) {                                   /* in the barn */
      r->y = COW_MAP;
      uint8_t m = lda8(r, record8(ram, r, COW_MAP));
      r->c = m >= 0x27;
      if (m != 0x27) goto next;
      push16(ram, r, r->x);                              /* PHX */
      r->y = ANIMAL_STATUS;
      uint8_t status = record8(ram, r, ANIMAL_STATUS);
      uint16_t stall = hm_livestock_expanded(ram) ? (uint16_t)hm_cow_trough(ram, r->x, status)
                       : (status & 0xC0) ? HM_BASE_COWS : r->x;
      uint16_t px, py;
      hm_animal_home(ram, true, stall, &px, &py);
      r->x = (uint16_t)(stall << 2);
      r->c = (stall >> 14) & 1;                          /* ASL; ASL */
      r->y = COW_X;
      r->a = px;
      hm_wr16(ram, HM_TILE_IN_FRONT_X, r->a);
      r->x = (uint16_t)(r->x + 2);
      r->y = COW_Y;
      r->a = py;
      hm_wr16(ram, HM_TILE_IN_FRONT_Y, r->a);
      r->x = pull16(ram, r);                             /* PLX */
    } else {
      if (!same_place(r, record8(ram, r, COW_MAP), map, COW_MAP, 5)) goto next;
      place_from_record(ram, r, COW_X);
    }

    uint16_t script, ret;            /* one JSL per branch: its own return */
    if (status_bit(ram, r, 0x02)) {
      script = cow_script(ram, r, 0x17, 3); ret = 0xC565;
    } else if (status_bit(ram, r, 0x04)) {
      script = cow_script(ram, r, 0x2F, 4); ret = 0xC5A9;
    } else if (status_bit(ram, r, 0x08)) {
      ret = 0xC631;
      if (status_bit(ram, r, 0x80)) {
        r->y = ANIMAL_STATUS;
        uint8_t st = lda8(r, record8(ram, r, ANIMAL_STATUS) & 0x7F);
        hm_bus_wr8(ram, hm_dp_long(ram, r, HM_ANIMAL_PTR, ANIMAL_STATUS), st);
        script = 5;
      } else if (status_bit(ram, r, 0x40)) script = 8;
      else if (status_bit(ram, r, 0x20)) script = 7;
      else if (status_bit(ram, r, 0x10)) script = 6;
      else script = cow_script(ram, r, 9, 5);
    } else {
      goto next;
    }
    start_script(ram, r, r->x, true, script, ret);
    clear_word_of_slot(ram, r, true);
  next:
    r->x = (uint16_t)(pull16(ram, r) + 1);
    r->c = r->x >= hm_livestock_limit(ram);
  }
}

void hm_PlaceAnimalsOnMap(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x83C296);
  uint8_t map = *hm_dp(ram, r, HM_MAP_ID);
  place_chickens(ram, r, map);
  place_cows(ram, r, map);

  /* the dog */
  if ((r->a = hm_rd16(ram, HM_FLAGS_68) & 0x0080)
      && !(r->a = hm_dp_r16(ram, r, HM_GAME_STATE) & 0x0800)
      && same_place(r, ram[HM_DOG_MAP], map, NO_Y, 5)) {
    r->a = hm_rd16(ram, HM_DOG_X); hm_wr16(ram, HM_TILE_IN_FRONT_X, r->a);
    r->a = hm_rd16(ram, HM_DOG_Y); hm_wr16(ram, HM_TILE_IN_FRONT_Y, r->a);
    r->a = 0x0016; r->x = 0; r->y = 0x0011;
    hm_jsl(ram, r, 0xC725, 0x84);
    hm_StartScriptAtTileInFront(ram, r);
    hm_rtl(ram, r);
    r->a = 1;
    hm_wr16(ram, HM_DOG_MOOD, 1);
    ram[HM_DOG_TIMER] = 0;
  }

  /* the horse */
  if ((r->a = hm_rd16(ram, HM_FLAGS_68) & 0x0100)
      && !(r->a = hm_dp_r16(ram, r, HM_GAME_STATE) & 0x0010)
      && same_place(r, ram[HM_HORSE_MAP], map, NO_Y, 4)) {
    r->a = 0x0110; hm_wr16(ram, HM_TILE_IN_FRONT_X, 0x0110);
    r->a = 0x0140; hm_wr16(ram, HM_TILE_IN_FRONT_Y, 0x0140);
    r->y = 0x0013;
    uint8_t age = lda8(r, ram[HM_HORSE_AGE]);
    r->c = age >= 0x15;
    if (age == 0x15) r->y = 0x0010;                      /* grown */
    r->a = 0x0017; r->x = 0;
    hm_jsl(ram, r, 0xC800, 0x84);
    hm_StartScriptAtTileInFront(ram, r);
    hm_rtl(ram, r);
    ram[HM_HORSE_TIMER] = 0;
  }
}

/* ─────────────────────────────────────────────────────────────────────────
 * UnusedBarnCoopCheck ($83:C9BA, JSL, RTL) and the routine right after its
 * RTL ($83:C9E5): how many chickens (of 13) / cows (of 12) there are, the
 * records whose bit 0 of the first byte is set. Nothing calls them (an early
 * version of the count; the game counts elsewhere).
 * Leftovers: A = Y = the count, X = 13 / 12, C = 1 (CPX).
 * ───────────────────────────────────────────────────────────────────────── */
static void count_animals(uint8_t *ram, HmRegs *r, uint16_t slots, uint16_t ret,
                          void (*pointer)(uint8_t *, HmRegs *))
{
  uint16_t count = 0;
  for (uint16_t x = 0; x != slots; x++) {
    hm_push8(ram, r, (uint8_t)(count >> 8)); hm_push8(ram, r, (uint8_t)count);  /* PHY */
    hm_push8(ram, r, (uint8_t)(x >> 8)); hm_push8(ram, r, (uint8_t)x);          /* PHX */
    r->a = x;                                                                   /* TXA */
    hm_jsl(ram, r, ret, 0x83);
    pointer(ram, r);
    hm_rtl(ram, r);
    hm_pull8(ram, r); hm_pull8(ram, r);                                         /* PLX */
    hm_pull8(ram, r); hm_pull8(ram, r);                                         /* PLY */
    if (hm_bus_rd8(ram, hm_dp_long(ram, r, HM_ANIMAL_PTR, ANIMAL_STATUS)) & 1) count++;
  }
  r->x = slots;
  r->y = count;
  r->a = count;                                                                 /* TYA */
  r->c = 1;
}
void hm_UnusedBarnCoopCheck(uint8_t *ram, HmRegs *r) {
  HM_ROM_ENTRY(ram, r, 0x83C9BA);
  count_animals(ram, r, 13, 0xC9C8, hm_GetChickenPointer); }
void hm_UnusedBarnCheck(uint8_t *ram, HmRegs *r)     {
  HM_ROM_ENTRY(ram, r, 0x83C9E5);
  count_animals(ram, r, 12, 0xC9F3, hm_GetCowPointer); }

/* ─────────────────────────────────────────────────────────────────────────
 * StartEnding ($83:F4D8, JSR, RTS; reached with a JMP on summer 30 of year
 * 3, the last day): the start of the ending. Starts event script $2E in
 * slot 0 (StartEventScriptLong), clears $0196 and $7F1F47 and sets
 * $7F1F5E bit 1. The cow the ending shows is the one with the highest
 * byte +04 (affection), the last one on a tie; its name (+0C-+0F) goes to
 * $0889-$088F, one letter per word (all $B1, blank, if there is no cow),
 * and $09B5 = its +04. Then the ranch's development: the farm count
 * (CalculateFarmDevelopment) x 10 / $127 (295 developed tiles = 10 %),
 * at most 100 (%), in $7F1F56.
 * Leftovers: $7E / $80 of the division, A = the percentage, C from the
 * last compare; X = 12, Y and $72-$74 of the last cow and the math.
 * ───────────────────────────────────────────────────────────────────────── */
void hm_StartEnding(uint8_t *ram, HmRegs *r)
{
  HM_ROM_ENTRY(ram, r, 0x83F4D8);
  r->a = 0; r->x = 0x002E; r->y = 0;
  call(ram, r, 0xF4E6, 0x84, hm_StartEventScriptLong);
  hm_bus_wr16(ram, (uint32_t)r->db << 16 | HM_WEATHER_FLAGS, 0);
  r->a = (uint16_t)(hm_bus_rd16(ram, WRAM_LONG(HM_FLAGS_5E)) | 0x0002);
  hm_bus_wr16(ram, WRAM_LONG(HM_FLAGS_5E), r->a);
  r->a &= 0xFF00;
  hm_bus_wr8(ram, WRAM_LONG(HM_ENDING_STEP), 0);
  hm_bus_wr8(ram, (uint32_t)r->db << 16 | HM_FESTIVAL_BEST, 0);
  r->a = 0x00B1;
  for (uint16_t i = 0; i < 4; i++)
    hm_bus_wr16(ram, ((uint32_t)r->db << 16 | HM_TEXT_NAME) + 2u * i, 0x00B1);
  for (uint16_t cow = 0; cow != hm_livestock_limit(ram); cow++) {
    hm_push8(ram, r, (uint8_t)(cow >> 8)); hm_push8(ram, r, (uint8_t)cow);   /* PHX */
    r->a = cow;
    call(ram, r, 0xF521, 0x83, hm_GetCowPointer);
    r->a = (uint16_t)((r->a & 0xFF00) | (*field(ram, r, ANIMAL_STATUS) & 0x01));
    if (r->a & 0xFF) {
      uint8_t love = *field(ram, r, COW_HAPPINESS);
      uint8_t best = hm_bus_rd8(ram, (uint32_t)r->db << 16 | HM_FESTIVAL_BEST);
      r->a = (uint16_t)((r->a & 0xFF00) | love);
      r->c = love >= best;
      if (r->c) {
        hm_bus_wr8(ram, (uint32_t)r->db << 16 | HM_FESTIVAL_BEST, love);
        for (uint16_t i = 0; i < 4; i++) {
          r->a = *field(ram, r, (uint8_t)(COW_NAME + i));  /* LDA #0; XBA; LDA */
          hm_bus_wr16(ram, ((uint32_t)r->db << 16 | HM_TEXT_NAME) + 2u * i, r->a);
        }
      }
    }
    uint8_t lo = hm_pull8(ram, r);                           /* PLX */
    r->x = (uint16_t)(lo | hm_pull8(ram, r) << 8);
    r->x = (uint16_t)(cow + 1);
    r->c = 1;
  }
  call(ram, r, 0xF57F, 0x82, hm_CalculateFarmDevelopment);
  hm_dp_w16(ram, r, MUL_FACTOR, hm_bus_rd16(ram, WRAM_LONG(HM_RANCH_DEVELOPMENT)));
  r->a = 0x000A;
  /* the flags Multiply16 saves (PHP): 16-bit, N = Z = V = 0 (the last
   * ADC of CalculateFarmDevelopment cannot overflow), C = 1 (its last
   * CPY), D and I as on entry */
  uint8_t keep_p = r->p;
  r->p = (uint8_t)((r->p & 0x0C) | 0x01);
  call(ram, r, 0xF58E, 0x83, hm_Multiply16);
  r->p = keep_p;
  hm_dp_w16(ram, r, MUL_FACTOR, r->a);
  r->a = 0x0127;
  hm_dp_w16(ram, r, DIVISOR, 0x0127);
  call(ram, r, 0xF59B, 0x83, hm_DivisionUnsigned);
  hm_bus_wr16(ram, WRAM_LONG(HM_RANCH_DEVELOPMENT), r->a);
  r->c = r->a >= 0x0064;
  if (r->c) { r->a = 0x0064; hm_bus_wr16(ram, WRAM_LONG(HM_RANCH_DEVELOPMENT), 0x0064); }
}
unsigned hm_coop_incubator_row(unsigned y)
{
  return y / 16 <= HM_COOP_INCUBATOR_UPPER + 1 ? HM_COOP_INCUBATOR_UPPER : HM_COOP_INCUBATOR_LOWER;
}

unsigned hm_coop_incubators(const uint8_t *ram)
{
  unsigned occupied = 0;
  for (unsigned n = 0; n < hm_chicken_slots(ram); n++) {
    unsigned record = hm_chicken_record(n);
    if ((ram[record] & (HEN_EXISTS | HEN_EGG)) == (HEN_EXISTS | HEN_EGG))
      occupied |= 1u << hm_coop_incubator_row(hm_rd16(ram, record + CHICKEN_Y));
  }
  return occupied;
}
