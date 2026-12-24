#pragma once
#include "hm_decomp.h"

enum WorkshopAction { WS_NONE, WS_BUY, WS_PAINT, WS_BAG, WS_LOAD, WS_LOAD_SIGN, WS_FEED, WS_THROW };
bool workshop_bag_stored(void);
enum WorkshopAction workshop_action(void);
uint8_t workshop_paint_color(void);
uint16_t workshop_pad(uint16_t pad,const HmRegs *regs);
void workshop_restock(void);
void workshop_draw(uint32_t *pixels,int width,uint32_t *dialogue);
