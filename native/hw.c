/*
 * hw.c — the console around the decompiled game, for the native build.
 *
 * The game's own code is the C in src/: it runs directly, there is no
 * 65816 anywhere. What the C talks to is the rest of the console, which
 * the game's data needs as it is (the pictures are in the picture chip's
 * formats, the music is a program for the sound chip's processor):
 *   - the picture chip (PPU) and the DMA unit, drawn a line at a time;
 *   - the sound chip (APU: its SPC700 processor runs the game's music
 *     program, its DSP makes the samples);
 *   - the CPU's own registers ($42xx: NMI, the multiplier and divider, the
 *     pads) and the WRAM port ($2180).
 * These come from the recompilation's runner (snesrecomp/runner/src/snes),
 * compiled as they are; this file is the glue: the memory map, the
 * registers, and the functions the decompilation calls for the chips
 * (hm_io_read_live / hm_io_write_live / hm_apu_read / hm_apu_write).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "snes.h"
#include "ppu.h"
#include "dma.h"
#include "apu.h"
#include "dsp.h"
#include "saveload.h"

#include "hm_decomp.h"
#include "hm_vars.h"
#include "hm_ram.h"
#include "mods.h"
#include "helper.h"
#include "native.h"
#include "suitors.h"

/* ── What the decompilation expects (hm_decomp.h) ─────────────────────── */
uint8_t g_ram[0x20000];
const uint8_t *g_rom;
uint8_t *g_hm_dma_regs;               /* NULL: the DMA registers are the chip's */
uint8_t *g_hm_sram;
uint32_t g_hm_sram_size;
int g_hm_io_live = 1;                 /* the chips' registers are really written */
HmApuReplay *g_hm_apu;

/* ── What the runner's chips expect ───────────────────────────────────── */
Snes *g_snes;
Ppu *g_ppu;
int snes_frame_counter;
unsigned char g_snesrecomp_last_hdmaen;
uint64_t g_apu_timer0_total_ticks;
void RtlApuLock(void) {}
void RtlApuUnlock(void) {}

static uint32_t s_rom_size;
static uint16_t s_pad[2];             /* the pads as the auto-read latched them */
static bool s_nmi_flag;               /* RDNMI bit 7 */
static uint64_t s_apu_cycles;         /* run so far */
static bool s_livestock_rendering;

/* ── The memory map (LoROM) ───────────────────────────────────────────── */
static uint8_t hm_cart_read(uint8_t bank, uint16_t a)
{
  uint8_t b = bank & 0x7F;
  if (a >= 0x8000 && b < 0x7E)
    return g_rom[(((uint32_t)(b & 0x3F) << 15) | (a & 0x7FFF)) % s_rom_size];
  if (b >= 0x70 && b < 0x7E && a < 0x8000 && g_hm_sram)
    return g_hm_sram[(((uint32_t)(b & 0xF) << 15) | a) & (g_hm_sram_size - 1)];
  return 0;
}
static void hm_cart_write(uint8_t bank, uint16_t a, uint8_t v)
{
  uint8_t b = bank & 0x7F;
  if (b >= 0x70 && b < 0x7E && a < 0x8000 && g_hm_sram)
    g_hm_sram[(((uint32_t)(b & 0xF) << 15) | a) & (g_hm_sram_size - 1)] = v;
}

/* ── The sound chip ───────────────────────────────────────────────────── */
static void apu_run(uint32_t cycles)
{
  Apu *apu = g_snes->apu;
  for (uint32_t i = 0; i < cycles; i++) apu_cycle(apu);
  s_apu_cycles += cycles;
}
uint64_t native_apu_cycles(void) { return s_apu_cycles; }
void native_apu_run_to(uint64_t target)
{
  if (target > s_apu_cycles) apu_run((uint32_t)(target - s_apu_cycles));
}
uint32_t native_audio_samples(int16_t *out, int frames)
{
  return dsp_getSamples(g_snes->apu->dsp, out, frames);
}
/* A loop waiting for the chip's answer: the chip runs meanwhile, about
 * 4 of its cycles a turn of such a loop. When the waiting adds up to a
 * frame, the frame ends there as on the console (native_lag_frame: the
 * picture, the pads, and the NMI interrupting the wait), so the screen,
 * the sound and the NMI's own work (the pads, the random numbers) keep
 * their pace through long waits. */
void (*g_native_lag_frame)(void);
static uint32_t s_wait;
enum { SPC_PER_FRAME = 17039, SPC_PER_POLL = 4 };
uint8_t hm_apu_read(uint16_t reg)
{
  apu_run(SPC_PER_POLL);
  s_wait += SPC_PER_POLL;
  if (s_wait >= SPC_PER_FRAME && g_native_lag_frame) {
    s_wait = 0;
    g_native_lag_frame();
  }
  return g_snes->apu->outPorts[reg & 3];
}
bool native_nmi_enabled(void) { return g_snes->nmiEnabled; }
void hm_apu_write(uint16_t reg, uint8_t v)
{
  apu_writePortNow(g_snes->apu, (uint8_t)(reg & 3), v);
}

/* ── The CPU's registers ──────────────────────────────────────────────── */
static uint8_t cpu_reg_read(uint16_t reg)
{
  Snes *s = g_snes;
  switch (reg) {
  case 0x4210: { uint8_t v = (uint8_t)(0x02 | (s_nmi_flag ? 0x80 : 0)); s_nmi_flag = false; return v; }
  case 0x4211: return 0;
  case 0x4212: return 0x80;            /* in the vertical blank, the pads read */
  case 0x4213: return 0;
  case 0x4214: return (uint8_t)s->divideResult;
  case 0x4215: return (uint8_t)(s->divideResult >> 8);
  case 0x4216: return (uint8_t)s->multiplyResult;
  case 0x4217: return (uint8_t)(s->multiplyResult >> 8);
  case 0x4218: return (uint8_t)s_pad[0];
  case 0x4219: return (uint8_t)(s_pad[0] >> 8);
  case 0x421A: return (uint8_t)s_pad[1];
  case 0x421B: return (uint8_t)(s_pad[1] >> 8);
  default: return 0;
  }
}
static void cpu_reg_write(uint16_t reg, uint8_t v)
{
  Snes *s = g_snes;
  switch (reg) {
  case 0x4200:
    s->nmiEnabled = v & 0x80; s->vIrqEnabled = v & 0x20; s->hIrqEnabled = v & 0x10;
    s->autoJoyRead = v & 1;
    break;
  case 0x4202: s->multiplyA = v; break;
  case 0x4203: s->multiplyResult = (uint16_t)(s->multiplyA * v); break;
  case 0x4204: s->divideA = (uint16_t)((s->divideA & 0xFF00) | v); break;
  case 0x4205: s->divideA = (uint16_t)((s->divideA & 0x00FF) | v << 8); break;
  case 0x4206:
    if (v == 0) { s->divideResult = 0xFFFF; s->multiplyResult = s->divideA; }
    else { s->divideResult = (uint16_t)(s->divideA / v); s->multiplyResult = (uint16_t)(s->divideA % v); }
    break;
  case 0x4207: s->hTimer = (uint16_t)((s->hTimer & 0x100) | v); break;
  case 0x4208: s->hTimer = (uint16_t)((s->hTimer & 0x0FF) | (v & 1) << 8); break;
  case 0x4209: s->vTimer = (uint16_t)((s->vTimer & 0x100) | v); break;
  case 0x420A: s->vTimer = (uint16_t)((s->vTimer & 0x0FF) | (v & 1) << 8); break;
  case 0x420B: {                       /* a DMA: done at once */
    const DmaChannel *oam = &s->dma->channel[4];
    bool game_oam = (v & 0x10) && oam->bAdr == 4 && oam->aBank == 0x7E &&
                    oam->aAdr == HM_OAM_COPY && oam->size == 0x220;
    uint32_t writes = g_ppu->oamWriteCount;
    dma_startDma(s->dma, v, false);
    while (dma_cycle(s->dma)) {}
    if (s_livestock_rendering && g_ppu->oamWriteCount != writes) {
      if (game_oam) mods_livestock_oam(g_ram);
      else g_ppu->livestockLooks = false;
    }
    break;
  }
  case 0x420C:
    g_snesrecomp_last_hdmaen = v;
    dma_startDma(s->dma, v, true);
    break;
  default: break;
  }
}

/* ── The buses the DMA unit uses (the runner's snes.h) ────────────────── */
uint8_t snes_readBBus(Snes *s, uint8_t adr)
{
  if (adr < 0x40) return ppu_read(g_ppu, adr);
  if (adr < 0x80) return s->apu->outPorts[adr & 3];
  if (adr == 0x80) { uint8_t v = s->ram[s->ramAdr++]; s->ramAdr &= 0x1FFFF; return v; }
  return 0;
}
void snes_writeBBus(Snes *s, uint8_t adr, uint8_t val)
{
  if (adr < 0x40) { ppu_write(g_ppu, adr, val); return; }
  if (adr < 0x80) { apu_writePortNow(s->apu, adr & 3, val); return; }
  switch (adr) {
  case 0x80: s->ram[s->ramAdr] = val; s->ramAdr = (s->ramAdr + 1) & 0x1FFFF; break;
  case 0x81: s->ramAdr = (s->ramAdr & 0x1FF00) | val; break;
  case 0x82: s->ramAdr = (s->ramAdr & 0x100FF) | (uint32_t)val << 8; break;
  case 0x83: s->ramAdr = (s->ramAdr & 0x0FFFF) | (uint32_t)(val & 1) << 16; break;
  }
}
uint8_t snes_read(Snes *s, uint32_t adr)
{
  uint8_t bank = (uint8_t)(adr >> 16);
  uint16_t a = (uint16_t)adr;
  if (bank == 0x7E || bank == 0x7F) return s->ram[((uint32_t)(bank & 1) << 16) | a];
  if ((bank & 0x7F) < 0x40) {
    if (a < 0x2000) return s->ram[a];
    if (a >= 0x2100 && a < 0x2200) return snes_readBBus(s, (uint8_t)a);
    if (a >= 0x4200 && a < 0x4220) return cpu_reg_read(a);
    if (a >= 0x4300 && a < 0x4380) return dma_read(s->dma, a);
  }
  return hm_cart_read(bank, a);
}
void snes_write(Snes *s, uint32_t adr, uint8_t val)
{
  uint8_t bank = (uint8_t)(adr >> 16);
  uint16_t a = (uint16_t)adr;
  if (bank == 0x7E || bank == 0x7F) { s->ram[((uint32_t)(bank & 1) << 16) | a] = val; return; }
  if ((bank & 0x7F) < 0x40) {
    if (a < 0x2000) { s->ram[a] = val; return; }
    if (a >= 0x2100 && a < 0x2200) { snes_writeBBus(s, (uint8_t)a, val); return; }
    if (a >= 0x4200 && a < 0x4220) { cpu_reg_write(a, val); return; }
    if (a >= 0x4300 && a < 0x4380) { dma_write(s->dma, a, val); return; }
  }
  hm_cart_write(bank, a, val);
}

/* ── The decompilation's chip calls (hm_decomp.h) ─────────────────────── */
uint8_t hm_io_read_live(uint16_t reg)
{
  if (reg >= 0x2100 && reg < 0x2200) return snes_readBBus(g_snes, (uint8_t)reg);
  if (reg >= 0x4200 && reg < 0x4220) return cpu_reg_read(reg);
  if (reg >= 0x4300 && reg < 0x4380) return dma_read(g_snes->dma, reg);
  return 0;
}
void hm_io_write_live(uint16_t reg, uint8_t v)
{
  if (reg >= 0x2100 && reg < 0x2200) snes_writeBBus(g_snes, (uint8_t)reg, v);
  else if (reg >= 0x4200 && reg < 0x4220) cpu_reg_write(reg, v);
  else if (reg >= 0x4300 && reg < 0x4380) dma_write(g_snes->dma, reg, v);
}
uint8_t hm_io_read(uint16_t reg) { return cpu_reg_read(reg); }

/* ── Start, frames ────────────────────────────────────────────────────── */
bool native_hw_init(const uint8_t *rom, uint32_t rom_size, uint8_t *sram, uint32_t sram_size, bool mods)
{
  s_livestock_rendering = mods;
  g_rom = rom; s_rom_size = rom_size;   /* use_rom selected the base cartridge */
  g_hm_sram = sram; g_hm_sram_size = sram_size;
  g_snes = calloc(1, sizeof(Snes));
  if (!g_snes) return false;
  g_snes->ram = g_ram;
  g_snes->ppu = g_ppu = ppu_init();
  g_snes->apu = apu_init();
  g_snes->dma = dma_init(g_snes);
  if (!g_ppu || !g_snes->apu || !g_snes->dma) return false;
  ppu_reset(g_ppu);
  apu_reset(g_snes->apu);
  dma_reset(g_snes->dma);
  return true;
}

/* kPpuRenderFlags_*: 1 the fast renderer, 8 no limit of sprites per line */
uint32_t g_native_ppu_flags = 1 | 8;
void native_set_pads(uint16_t pad1, uint16_t pad2) { s_pad[0] = pad1; s_pad[1] = pad2; }

/* The field: from the PPU's state as the frame's code left it, HDMA
 * started from $420C, lines 1-224 (the visible ones) into `pixels`
 * (field_w x 224, 32-bit BGRX). field_w is 256, or wider for widescreen:
 * then the 256 are in the middle and `left` / `right` columns of the
 * margins are drawn (the rest of them black). Then the vertical blank's
 * own work. */
static uint8_t foreground[224][kPpuBufWidth];
static int foreground_start, foreground_end;
/* Preserve the sub-screen at the actor's screen coordinates before HDMA
   advances to the next scanline. Bit 15 selects the half-brightness table. */
static uint16_t actor_sub[224][kPpuBufWidth];
static int8_t actor_math[224];
static uint16_t actor_fixed[224];
static bool actor_uses_sub[224];

uint32_t native_actor_color(int x,int y,uint32_t rgb)
{
  int i=x-foreground_start;
  if ((unsigned)y>=224 || i<0 || x>=foreground_end) return rgb;
  uint16_t sub=actor_uses_sub[y] ? actor_sub[y][i] : actor_fixed[y];
  uint32_t result=rgb&0xff000000u;
  for (int c=0;c<3;c++) {
    int shift=16-c*8;
    int value=((rgb>>(shift+3))&31) + actor_math[y]*(int)((sub>>(c*5))&31);
    if (value<0) value=0;
    if (sub&0x8000) value>>=1;
    result|=(uint32_t)g_ppu->brightnessMult[value>31 ? 31 : value]<<shift;
  }
  return result;
}

bool native_sprite_at(int x,int y)
{
  return x>=foreground_start && x<foreground_end && (unsigned)y<224 &&
         (foreground[y][x-foreground_start]&1);
}

bool native_actor_cover_at(int x,int y)
{
  return x>=foreground_start && x<foreground_end && (unsigned)y<224 &&
         (foreground[y][x-foreground_start]&2);
}

void native_draw_frame(uint8_t *pixels, int field_w, int left, int right, uint32_t *dialogue)
{
  int budget = (field_w - 256) / 2;
  /* The PPU needs equal backing space on either side of its native camera.
   * At map edges the visible viewport can be off-centre in that buffer. */
  static uint32_t scratch[224][kPpuBufWidth];
  /* A display resize can shorten the output after the margins were computed. */
  if (left > 2 * budget) left = 2 * budget;
  if (right > 2 * budget - left) right = 2 * budget - left;
  int render_budget = left > right ? left : right;
  if (render_budget < budget) render_budget = budget;
  bool crop = render_budget > budget;
  uint8_t *target = crop ? (uint8_t *)scratch : pixels;
  size_t pitch = crop ? sizeof scratch[0] : (size_t)field_w * 4;
  uint32_t flags = g_native_ppu_flags | (budget ? 1u : 0u);
  PpuBeginDrawing(g_ppu, target, pitch, flags);
  PpuSetExtraSpace(g_ppu, (uint16_t)render_budget);
  if (budget) {
    PpuSetExtraSideSpace(g_ppu, left, right, 0);
    if (left || right) PpuSetWidescreenLayerClamp(g_ppu, mods_ws_clamp());   /* kept in the 256: BG3 (the text, the clock), more on some screens */
    PpuSetWidescreenLayerMirror(g_ppu, (left || right) ? mods_ws_mirror() : 0);   /* margins reflected from the picture */
  }
  Dma *dma = g_snes->dma;
  dma_startDma(dma, g_snesrecomp_last_hdmaen, true);
  dma_initHdma(dma);
  dma_primeHdmaFirstLine(dma);
  /* a panorama drawn with its camera kept inside it (mods_ws_bg1_camera);
   * the game's own scroll is put back afterwards */
  int lo, hi, keep = -1;
  if (budget && (left || right) && mods_ws_bg1_camera(&lo, &hi)) {
    keep = g_ppu->hScroll[0];
    int hs = keep & 0x1FF;
    if (hs < lo) hs = lo;
    if (hs > hi) hs = hi;
    g_ppu->hScroll[0] = (uint16_t)((keep & ~0x1FF) | hs);
  }
  /* Match the final viewport, including asymmetric margins at map edges. */
  foreground_start=budget-left+mods_ws_offset(left,right);
  bool outside=g_ram[HM_MAP_ID]<4;
  bool visitor=outside && g_cfg.expanded_shed && g_ram[HM_VISIT_TICK];
  bool helper=helper_on_map();
  bool shed = g_cfg.expanded_shed && (mods_visible_map() == 0x26 || mods_visible_map() == 0x22);
  int mx,my,pose;
  bool wedding;
  int actor=suitors_milo_object(&mx,&my,&pose,&wedding);
  int parts[128],count=0;
  uint16_t backup[128];
  if (actor>=0 && actor<40 && !PPU_forcedBlank(g_ppu)) {
    for (int i=0;i<128 && g_hm_oam_pieces[i].object!=0xff;i++) {
      if (g_hm_oam_pieces[i].object!=actor) continue;
      uint32_t oam=g_ppu->oam[i*2]|((uint32_t)g_ppu->oam[i*2+1]<<16);
      if (oam!=g_hm_oam_pieces[i].oam) continue;
      parts[count]=i*2;
      backup[count++]=g_ppu->oam[i*2];
      g_ppu->oam[i*2]=(oam&255)|0xe000;
    }
  }
  /* A farmer can use the bag behind the stall even with Milo disabled.
   * Capture the foreground for both a throw and a tool swap. */
  bool sack=g_cfg.expanded_shed && g_ram[HM_MAP_ID]==HM_BARN_MAP &&
            (g_ram[HM_SACK_POSE] || g_ram[HM_TOOL_BACKPACK]==HM_TOOL_HAY_BAG ||
             g_ram[HM_TOOL_SELECTED]==HM_TOOL_HAY_BAG);
  int mask_width=(count || hm_cottage_picture(g_ram) || helper || visitor || shed || sack) ? 256+left+right : 0;
  foreground_end=foreground_start+mask_width;
  bool barn=g_ram[HM_MAP_ID]==HM_BARN_MAP;
  bool farm_cover=outside && helper;
  if (dialogue) memset(dialogue, 0, (size_t)field_w * 224 * sizeof *dialogue);
  for (int line = 1; line <= 224; line++) {
    g_snes->vPos = (uint16_t)line;
    ppu_runLine(g_ppu, line);
    actor_math[line-1]=(PPU_mathEnabled(g_ppu)&16) && PPU_preventMathMode(g_ppu)!=3
                      ? (PPU_subtractColor(g_ppu) ? -1 : 1) : 0;
    /* Rain and dusk often use a single color for the entire scanline. */
    bool half=PPU_halfColor(g_ppu);
    actor_uses_sub[line-1]=actor_math[line-1] && PPU_addSubscreen(g_ppu);
    actor_fixed[line-1]=actor_math[line-1] ? (g_ppu->fixedColor&0x7fff)|(half ? 0x8000 : 0) : 0;
    if (actor_uses_sub[line-1]) {
      for (int x=0;x<mask_width;x++) {
        int at=kPpuExtraLeftRight-left+x;
        uint16_t sub=g_ppu->bgBuffers[1].data[at];
        uint16_t color=(sub&255) ? PpuPixelColor(g_ppu,sub,at) : g_ppu->fixedColor;
        actor_sub[line-1][x]=(color&0x7fff)|((half && (sub&255)) ? 0x8000 : 0);
      }
    }
    for (int x=0;x<mask_width;x++) {
      int at=kPpuExtraLeftRight-left+x;
      uint8_t mask=(g_ppu->objBuffer.data[at]&255)!=0;
      /* Mode 1 high-priority BG1 covers the player and livestock. Milo
       * is composited later and needs that same per-pixel depth test. */
      if ((barn || farm_cover) && (g_ppu->bgBuffers[0].data[at]>>8)==0xc0) mask|=2;
      foreground[line-1][x]=mask;
    }
    if (dialogue && !PPU_forcedBlank(g_ppu) && PPU_mode(g_ppu) == 1) {
      int dst = budget - left + mods_ws_offset(left,right);
      uint32_t *overlay = dialogue + (line-1)*field_w + dst;
      const uint32_t *rgb = (const uint32_t *)(target + (line-1)*pitch) + render_budget-left;
      bool has_text = false;
      for (int x=0; x<256+left+right; x++) {
        if (((g_ppu->bgBuffers[0].data[kPpuExtraLeftRight-left+x] >> 8) & 15) == 2) {
          overlay[x] = rgb[x] | 0xff000000u;
          has_text = true;
        }
      }
      if (has_text) PpuDrawWorldWithoutText(g_ppu,line);
    }
    dma_doHdma(dma);
  }
  for (int i=0;i<count;i++) g_ppu->oam[parts[i]]=backup[i];
  /* The PPU draws around the native camera. Centre the finished visible
   * span, including sprites and dialogue, without changing world scroll. */
  if (left != budget || right != budget) {
    int span = 256 + left + right;
    int dst = budget - left + mods_ws_offset(left, right);
    for (int y = 0; y < 224; y++) {
      uint32_t *row = (uint32_t *)pixels + (size_t)y * field_w;
      const uint32_t *src = (crop ? scratch[y] : row) + render_budget - left;
      if (row + dst != src) memmove(row + dst, src, (size_t)span * sizeof *row);
      memset(row, 0, (size_t)dst * sizeof *row);
      memset(row + dst + span, 0, (size_t)(field_w - dst - span) * sizeof *row);
    }
  }
  if (count) {
    uint32_t sprite[HELPER_FRAME*HELPER_FRAME];
    /* Event scripts can pan sprites independently of the BG1 scroll.
       Match the camera used by the original pieces in objects.c. */
    int player_y=hm_rd16(g_ram,HM_PLAYER_Y);
    int player_dx=(int)hm_rd16(g_ram,HM_PLAYER_X)-mx;
    bool in_front=player_y>my && player_y-my<40 && abs(player_dx)<32;
    mx+=budget+mods_ws_offset(left,right)-(int16_t)hm_rd16(g_ram,HM_CAMERA_X)-HELPER_FRAME/2;
    my-=(int16_t)hm_rd16(g_ram,HM_CAMERA_Y)+HELPER_FRAME/2;
    if (mods_helper_sprite(pose,pose>=4 ? 7 : 0,sprite))
      for (int y=0;y<HELPER_FRAME;y++) for (int x=0;x<HELPER_FRAME;x++) {
        int u=x+mx,v=y+my;
        uint32_t c=sprite[y*HELPER_FRAME+x];
        if (!c || u<foreground_start || u>=foreground_end || (unsigned)v>=224) continue;
        if (in_front && abs(x-HELPER_FRAME/2-player_dx)<16 && native_sprite_at(u,v)) continue;
        if (wedding && ((c>>8)&255)>((c>>16)&255)+24)
          c=((c>>8)&255)>115 ? 0xfff8f8ff : 0xffb6bcd3;
        ((uint32_t*)pixels)[v*field_w+u]=native_actor_color(u,v,c);
      }
  }
  if (keep >= 0) g_ppu->hScroll[0] = (uint16_t)keep;
  g_snes->vPos = 225;
  ppu_checkOverscan(g_ppu);
  ppu_handleVblank(g_ppu);
  s_nmi_flag = true;
  s_wait = 0;
  snes_frame_counter++;
}

/* ── The whole machine in memory (save states, the endless game) ─────────
 * WRAM, the picture chip, the DMA unit, the sound chip (its RAM, SPC700 and
 * DSP) and the CPU's own registers. The CPU registers of the game's code
 * (HmRegs) are the host's to keep. */
typedef struct { SaveLoadInfo sli; uint8_t *p; size_t pos, cap; bool load, err; } MemSli;
static void mem_func(SaveLoadInfo *i, void *data, size_t n)
{
  MemSli *m = (MemSli *)i;
  if (m->p && m->pos + n > m->cap) { m->err = true; return; }
  if (m->p) { if (m->load) memcpy(data, m->p + m->pos, n); else memcpy(m->p + m->pos, data, n); }
  m->pos += n;
}
#define SL(m, x) mem_func(&(m)->sli, &(x), sizeof(x))
static void machine_saveload(MemSli *m)
{
  Snes *s = g_snes;
  /* Old mod sections have exactly five men. Keep Milo's daily flags and
     hearts in the reserved native RAM instead of shifting later fields. */
  if (!m->load && m->p) hm_wr16(g_ram,HM_MILO_STATE,g_hm_suitor[HM_MILO]);
  mem_func(&m->sli, g_ram, sizeof g_ram);
  if (m->load) g_hm_suitor[HM_MILO]=hm_rd16(g_ram,HM_MILO_STATE);
  SL(m, s->ramAdr); SL(m, s->nmiEnabled); SL(m, s->hIrqEnabled); SL(m, s->vIrqEnabled);
  SL(m, s->autoJoyRead); SL(m, s->hTimer); SL(m, s->vTimer); SL(m, s->multiplyA);
  SL(m, s->multiplyResult); SL(m, s->divideA); SL(m, s->divideResult);
  SL(m, s_nmi_flag); SL(m, s_wait); SL(m, g_snesrecomp_last_hdmaen);
  ppu_saveload(g_ppu, &m->sli);
  dma_saveload(s->dma, &m->sli);
  apu_saveload(s->apu, &m->sli);
}
/* After the machine, the mods' own memory (mods_saveload: the suitors'
 * love, a scene of theirs going on...), then the crop bag's (what is in
 * it: without it a state loaded from before an egg went into the bag
 * gave the egg on the ground and in the bag), then how many of each the
 * bag's places hold, then the cows fed by hand today. A part comes after the ones
 * before it, so a state saved before one was kept is the first parts
 * alone (the machine alone, or without the bag) and still loads: the mods
 * are told which parts it carried (mods_state_loaded). */
static void mods_part(MemSli *m) { mods_saveload(&m->sli); }
static void bag_part(MemSli *m) { mods_bag_saveload(&m->sli); }
static void bag_counts_part(MemSli *m) { mods_bag_counts_saveload(&m->sli); }   /* how many of each */
static void feed_part(MemSli *m) { mods_feed_saveload(&m->sli); }   /* the cows fed by hand */
static void livestock_oam_part(MemSli *m)
{
  /* OAM and its pending WRAM upload can describe different animation frames. */
  SL(m, g_hm_oam_pieces);
  SL(m, g_ppu->livestockOam);
  SL(m, g_ppu->livestockLooks);
}
static void options_part(MemSli *m)
{
  uint8_t bytes[DIARY_OPTIONS_SIZE];
  if (m->p && !m->load) config_diary_snapshot(bytes);
  SL(m, bytes);
  if (m->p && m->load && !m->err && s_livestock_rendering) {
    if (hm_diary_loaded(g_ram)) config_diary_resume(bytes);
    else config_diary_end();
  }
}
static void (*const kParts[])(MemSli *) = {
  machine_saveload, mods_part, bag_part, bag_counts_part, feed_part, livestock_oam_part, options_part,
};
enum { PARTS = sizeof kParts / sizeof kParts[0] };
static size_t part_size(void (*part)(MemSli *))
{
  MemSli m = { { mem_func, NULL }, NULL, 0, 0, false, false };
  part(&m);
  return m.pos;
}
/* how many parts, from the first, a state of this size holds (0: no count fits) */
static int state_parts(size_t size)
{
  size_t sum = 0;
  for (int n = 0; n < PARTS; n++) {
    sum += part_size(kParts[n]);
    if (size == sum) return n + 1;
  }
  return 0;
}
size_t native_state_size(void)
{
  size_t sum = 0;
  for (int n = 0; n < PARTS; n++) sum += part_size(kParts[n]);
  return sum;
}
bool native_state_size_ok(size_t size) { return state_parts(size) != 0; }
bool native_state_save(uint8_t *buf, size_t cap)
{
  MemSli m = { { mem_func, NULL }, buf, 0, cap, false, false };
  for (int n = 0; n < PARTS; n++) kParts[n](&m);
  return !m.err;
}
bool native_state_load(const uint8_t *buf, size_t size)
{
  int parts = state_parts(size);
  if (!parts) return false;
  MemSli m = { { mem_func, NULL }, (uint8_t *)buf, 0, size, true, false };
  for (int n = 0; n < parts; n++) kParts[n](&m);
  if (m.err) return false;
  /* Older states stored the second incubator at the start of the extra
   * sprite pool. Transfer only an identifiable event, never a sprite. */
  if (hm_livestock_expanded(g_ram) && hm_rd16(g_ram,HM_GOBJ_COUNT)<=GOBJ_MAX) {
    unsigned last=HM_EXPANDED_EVENT_SLOTS-1;
    uint8_t *old=g_ram+HM_EXTRA_EVENTS+(last-HM_BASE_EVENT_SLOTS)*64;
    if (old[SLOT_IN_USE]==1 && old[SLOT_NUMBER]==last) {
      memcpy(g_ram+hm_event_address(last),old,64);
      memset(old,0,64);
    }
  }
  if (parts < 6 || !s_livestock_rendering) {
    g_hm_oam_pieces[0].object = 0xFF;
    g_ppu->livestockLooks = false;
  }
  if (parts < 7 && s_livestock_rendering) {
    if (hm_diary_loaded(g_ram)) config_diary_legacy_state(g_hm_sram, g_ram[0x098e] & 1);
    else config_diary_end();
  }
  mods_state_loaded(parts >= 2, parts >= 3, parts >= 4, parts >= 5);
  return true;
}

/* A new start (another ROM, a reset): the chips as at power on. */
void native_hw_reset(const uint8_t *rom, uint32_t rom_size)
{
  g_rom = rom; s_rom_size = rom_size;   /* use_rom selected the base cartridge */
  memset(g_ram, 0, sizeof g_ram);
  g_hm_oam_pieces[0].object = 0xFF;
  ppu_reset(g_ppu);
  apu_reset(g_snes->apu);
  dma_reset(g_snes->dma);
  Snes *s = g_snes;
  s->ramAdr = 0; s->nmiEnabled = s->hIrqEnabled = s->vIrqEnabled = s->autoJoyRead = false;
  s->multiplyA = 0; s->multiplyResult = 0; s->divideA = 0; s->divideResult = 0;
  s_nmi_flag = false; s_wait = 0; g_snesrecomp_last_hdmaen = 0;
  s_pad[0] = s_pad[1] = 0;
}

/* tests (HM_DUMP_VRAM): VRAM, CGRAM, OAM and the high OAM, one after the other */
void native_dump_ppu(FILE *f)
{
  fwrite(g_ppu->vram, 1, sizeof g_ppu->vram, f); fwrite(g_ppu->cgram, 1, sizeof g_ppu->cgram, f);
  fwrite(g_ppu->oam, 1, sizeof g_ppu->oam, f); fwrite(g_ppu->highOam, 1, sizeof g_ppu->highOam, f);
}
