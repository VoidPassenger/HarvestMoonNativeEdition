/* Compare incremental uploads with two complete Scale2x passes.
 * cc -O2 -ffunction-sections -fdata-sections -Inative native/tests/scale_regions.c native/ui.c -Wl,--gc-sections -lm -o scale_regions
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ui.h"

enum { W=398,H=224,N=W*H };
static uint32_t old[N],pixels[N],tmp[4*N],out[16*N],expected[16*N],texture[16*N];
static unsigned rng=123;
static unsigned next_value(void) { return rng=rng*1664525u+1013904223u; }

static void check(int w,int h,bool menu)
{
  for (int frame=0;frame<96;frame++) {
    int n=w*h;
    if (frame==0 || frame==93) {
      for (int i=0;i<n;i++) pixels[i]=(next_value()>>29)*0x21122112u;
    } else if (frame%7) {
      int x=next_value()%w,y=next_value()%h;
      if (frame<=4) { x=(frame&1) ? w-1 : 0; y=(frame&2) ? h-1 : 0; }
      pixels[y*w+x]^=0xff879562;
      if (frame>4 && !(frame&1)) pixels[next_value()%n]^=0x80808080;
    }
    UiRegion r=ui_scale4x_changed(pixels,frame ? old : NULL,w,h,tmp,out,menu);
    assert(r.x>=0 && r.y>=0 && r.x+r.w<=4*w && r.y+r.h<=4*h);
    if (frame && !(frame%7)) assert(!r.w && !r.h);
    for (int i=0;i<r.h;i++)
      memcpy(texture+(r.y+i)*4*w+r.x,out+i*r.w,r.w*sizeof *out);
    void (*scale)(const uint32_t *,int,int,uint32_t *)=menu ? ui_scale2x_menu : ui_scale2x;
    scale(pixels,w,h,tmp);
    scale(tmp,w*2,h*2,expected);
    assert(!memcmp(texture,expected,16*n*sizeof *texture));
    memcpy(old,pixels,n*sizeof *old);
  }
}

int main(void)
{
  for (int menu=0;menu<=1;menu++) {
    check(1,1,menu); check(1,9,menu); check(17,1,menu);
    check(2,3,menu); check(35,47,menu);
    check(256,H,menu); check(W,H,menu);
  }
  puts("Scale4x: incremental and full images match.");
}
