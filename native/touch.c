/*
 * touch.c — on-screen controls for touch screens, in the look of the game's
 * menus: parchment buttons with a wooden rim and a switchable directional pad.
 *
 * They are drawn at the game's own pixel size (the screen's height is 224
 * of them). Controls are anchored to the full display. Auto (the default): they show when the screen is
 * touched and hide when keys or a gamepad are used (the AYN Thor's own
 * buttons); on a phone with no gamepad they are there from the start.
 *
 * Several fingers at once. A finger that lands on the cross stays on it
 * (it may slide anywhere: the direction is from the cross's middle, eight
 * ways); one on A B X Y holds that action until release. A touch on the
 * field, with mouse controls on, is the mouse: a tap a left click, a drag
 * the left button held (walking after the finger), a long press (half a
 * second, still) a right click.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "touch.h"
#include "pause.h"
#include "mods.h"
#include "config.h"
#include "ui.h"
#include "native.h"
#include "hm_decomp.h"
#include "hm_ram.h"
#include "hm_vars.h"

enum { LH = 224, LW_MAX = 720, FINGERS = 10 };
enum { E_DPAD, E_A, E_B, E_X, E_Y, E_START, E_MENU, E_BAG, E_LAUNCHER, E_FAST, E_MODE, E_L, E_R, E_SELECT, NE };
enum { R_NONE, R_DPAD, R_FACE, R_BTN, R_MENU, R_LAUNCHER, R_BAG, R_FAST, R_MODE, R_WALK, R_FIELD };
typedef struct { int x, y, w, h; } Box;            /* the round ones: (x, y) the middle, w the radius */
typedef struct {
  bool on; SDL_FingerID id; int role; uint16_t mask;
  float lx, ly, lx0, ly0;                          /* overlay pixels */
  int stick_x, stick_y;
  float wx, wy;                                    /* window pixels */
  uint64_t t0; bool moved, held, right;
} Finger;

static struct {
  bool visible;
  TouchFieldFn field;
  int lw, gx0, gx1;                                /* the overlay's width; the picture's columns */
  Box e[NE];
  Finger f[FINGERS];
  int request;
  uint64_t clear_at;
  uint32_t px[LW_MAX * LH];
  SDL_Texture *tex;
  int tex_w, tex_h;
  uint32_t previous[LW_MAX * LH];
  bool uploaded;
} ts;

static const uint16_t kFace[4] = { B_A, B_B, B_X, B_Y };

static bool snes_layout(void) { return !g_cfg.context_buttons && !g_cfg.classic_touch_hud; }
static const uint16_t classic_masks[]={B_L,B_R,B_SELECT};


static bool touch_walk_enabled(void)
{
#ifdef SDL_PLATFORM_ANDROID
  return g_cfg.context_buttons && g_cfg.touch_walk;
#else
  return false;
#endif
}

static bool choice_pad(void)
{
  int mode=g_ram[HM_INPUT_STATE];
  return g_cfg.context_buttons && (mode==3 || mode==5 ||
         (mode==2 && (g_ram[HM_TEXT_BOX_STATE]&0x10)));
}

static bool show_bag(void)
{
  uint8_t items[9];
  return g_cfg.crop_bag && mods_bag_items(items,NULL)>0;
}

static int control_size(int i)
{
  return (touch_placement(&g_cfg,i)->size*g_cfg.touch_size*105+5000)/10000;
}

int touch_overlay_width(int out_w,int out_h)
{
  return SDL_clamp(out_h>0 ? (int)lroundf((float)out_w*LH/out_h) : 256,256,LW_MAX);
}

static void layout(int out_w, int out_h, SDL_FRect game)
{
  ts.lw=touch_overlay_width(out_w,out_h);
  ts.gx0=out_w>0 ? (int)lroundf(game.x*ts.lw/out_w) : 0;
  ts.gx1=out_w>0 ? (int)lroundf((game.x+game.w)*ts.lw/out_w) : ts.lw;
  int cl=44, cr=ts.lw-44;
  Box *e = ts.e;
  e[E_MODE] = (Box){ cl + 25, 181, 7, 0 };
  e[E_DPAD] = (Box){ cl, 132, 33, 0 };
  e[E_A] = (Box){ cr + 23, 132, 12, 0 };
  e[E_B] = (Box){ cr, 155, 12, 0 };
  e[E_X] = (Box){ cr, 109, 12, 0 };
  e[E_Y] = (Box){ cr - 23, 132, 12, 0 };
  e[E_MENU] = (Box){ cl - 16, 49, 12, 0 };
  e[E_BAG] = (Box){ cr - 33, 162, e[E_A].w, 0 };
  float unit=g_cfg.touch_size/100.f;
  int menu_x=ts.lw-(int)lroundf((41+HUD_SIDE_INSET)*unit);
  int fast_x=ts.lw-(int)lroundf((15+HUD_SIDE_INSET)*unit);
  int row=(int)lroundf(15*unit);
  e[E_L]=(Box){cl,row,12,0};
  e[E_R]=(Box){cr,row,12,0};
  if (snes_layout() && (!touch_placement(&g_cfg,E_L)->hidden || !touch_placement(&g_cfg,E_R)->hidden)) {
    int shoulder_size=SDL_max(touch_placement(&g_cfg,E_L)->hidden ? 0 : control_size(E_L),
                              touch_placement(&g_cfg,E_R)->hidden ? 0 : control_size(E_R));
    int shortcut_size=SDL_max(control_size(E_LAUNCHER),control_size(E_FAST));
    row+=(12*shoulder_size+99)/100+(12*shortcut_size+99)/100+2;
  }
  e[E_LAUNCHER] = (Box){ menu_x, row, 12, 0 };
  e[E_FAST] = (Box){ fast_x, row, 12, 0 };
  e[E_START] = (Box){ cr, 198, 24, 8 };
  e[E_SELECT]=(Box){cl,198,24,8};
  for (int i=0; i<NE; i++) {
    const struct TouchPlacement *p=touch_placement(&g_cfg,i);
    int rx=(e[i].w*control_size(i)+99)/100;
    int ry=(i==E_START || i==E_SELECT) ? (8*control_size(i)+99)/100 : rx;
    if (p->x>=0) e[i].x=p->x*(ts.lw-1)/1000;
    if (p->y>=0) e[i].y=p->y*(LH-1)/1000;
    e[i].x=SDL_clamp(e[i].x,rx,ts.lw-1-rx);
    e[i].y=SDL_clamp(e[i].y,ry,LH-1-ry);
  }
}

static bool control_hit(int i,float x,float y)
{
  const struct TouchPlacement *p=touch_placement(&g_cfg,i);
  if (p->hidden) return false;
  const Box *b=&ts.e[i];
  float dx=(x-b->x)*100/control_size(i), dy=(y-b->y)*100/control_size(i);
  if (i==E_START || i==E_SELECT) return fabsf(dx)<=27 && fabsf(dy)<=11;
  int r=b->w+(i>=E_MENU && i!=E_MODE ? 1 : 6);
  return dx*dx+dy*dy<=r*r;
}
/* One finger owns the moving base until release. Layout always starts at home. */
static void follow_stick(void)
{
  for (int i=0;i<FINGERS;i++) {
    if (ts.f[i].on && ts.f[i].role==R_DPAD) {
      ts.e[E_DPAD].x=ts.f[i].stick_x;
      ts.e[E_DPAD].y=ts.f[i].stick_y;
      break;
    }
  }
}

enum ActionIcon { HIDDEN, CLASSIC, TALK, HAND, GIFT, BOOT, TOOL, CAST, REEL, ACCEPT, BACK, DIARY, SPRING_IN, SPRING_OUT, BUY };

static enum ActionIcon facing_object(int px, int py, int dx, int dy, bool carrying,
                                     bool counter_in_front)
{
  int reach = counter_in_front ? 12 : 16;
  for (int i=0; i<0x31; i++) {
    const uint8_t *slot=g_ram+0xb586+i*64;
    if (!(slot[SLOT_IN_USE]&1) || !(slot[SLOT_FLAGS]&1) || (slot[SLOT_FLAGS]&0x40)) continue;
    int sx=hm_rd16(slot,SLOT_X)-px, sy=hm_rd16(slot,SLOT_Y)-py;
    int ahead=sx*dx+sy*dy;
    if (ahead<0 || abs(sx*dy-sy*dx)>12) continue;
    /* The first day's introductions at a counter require approaching the
     * person. Later, the original event reach can extend across the counter. */
    if (counter_in_front ? ahead>reach : abs(ahead-reach)>12) continue;
    if (i>=0x16 && i<0x30) return HAND;
    return carrying && g_ram[HM_ITEM_ON_HAND] ? GIFT : TALK;
  }
  return carrying ? HAND : HIDDEN;
}

static enum ActionIcon facing_action(uint16_t state)
{
  static const int dx[]={0,0,1,-1}, dy[]={1,-1,0,0};
  unsigned dir=hm_rd16(g_ram,HM_PLAYER_DIRECTION)&3;
  int px=hm_rd16(g_ram,HM_PLAYER_X), py=hm_rd16(g_ram,HM_PLAYER_Y);
  bool carrying=(state&0x0812)!=0;
  int tx=px+dx[dir]*7, ty=py+dy[dir]*7;
  int width=g_ram[HM_MAP_WIDTH]==1 ? 16 : g_ram[HM_MAP_WIDTH]==2 ? 32 : 64;
  int index=(ty/16)*width+tx/16;
  if (tx<0 || ty<0 || tx/16>=width || index>=4096 || (hm_rd16(g_ram,HM_FLAGS_5C)&8))
    return carrying ? HAND : HIDDEN;
  unsigned type=g_ram[HM_MAP_TILES+index];
  uint32_t table=hm_rd16(g_ram,HM_TILE_PROPS)+(g_ram[HM_TILE_PROPS_BANK]<<16);
  uint32_t props=table+4*type;
  unsigned sides=hm_bus_rd8(g_ram,props+3), flags=hm_bus_rd8(g_ram,props+1);
  unsigned collision=hm_bus_rd8(g_ram,props+2), season=g_ram[HM_SEASON]&3;
  bool day_one=!(hm_rd16(g_ram,HM_FLAGS_68)&1);
  bool solid=(collision&1) || (collision&((tx&8) ? 4 : 2)) || (collision&((ty&8) ? 16 : 8));
  if (!(sides&(1u<<dir)) || !(sides&(16u<<season))) type=0;
  if (carrying) return facing_object(px,py,dx[dir],dy[dir],true,day_one && solid);
  if (hm_rd16(g_ram,HM_FLAGS_60)&6) return type==0xf5 ? SPRING_OUT : HIDDEN;
  if (type>=0xf0) {
    if (!(flags&1)) return HIDDEN;
    switch (hm_bus_rd8(g_ram,props)) {
    case 0x14: case 0x26: case 0x2d: case 0x33: case 0x36: case 0x3f: return DIARY;
    case 0x2e: return day_one ? HIDDEN : BUY;  /* the livestock counter opens after the introduction */
    case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2b: case 0x2c:
    case 0x2f: case 0x30: case 0x31: case 0x32: case 0x34:
    case 0x37: case 0x38: case 0x39: case 0x3a: case 0x3b: case 0x3c:
    case 0x3d: case 0x3e: case 0x51: case 0x52: return BUY;
    case 0x41: return SPRING_IN;
    default: return HAND;
    }
  }
  if (type>=0xe0) return HIDDEN;
  if (type>=0xd0) return TALK;
  if (type>=0xc0) return hm_door_has_notice(g_ram,props) ? TALK : HIDDEN;
  if (season>=2 && ((type&~1u)==0x38 || (type&~1u)==0x52 || (type&~1u)==0x60 || (type&~1u)==0x6e))
    return HIDDEN;
  if (type && (flags&0x80)) {
    unsigned item=hm_bus_rd8(g_ram,PICK_UP_ITEMS+4*type+season);
    return (item>=0x44 && item<=0x56) || (item>=0x1b && item<=0x1d) ? BUY : HAND;
  }
  unsigned ground_collision=type ? collision : hm_bus_rd8(g_ram,table+2);
  if (ground_collision&1) return HIDDEN;  /* PressAOnTile stops before checking event objects */
  return facing_object(px,py,dx[dir],dy[dir],false,day_one && solid);
}

static enum ActionIcon face_icon(int i,bool preview)
{
  if (!g_cfg.context_buttons) return CLASSIC;
  if (preview) return i==E_A ? TALK : i==E_B ? BOOT : i==E_Y ? TOOL : CLASSIC;
  int mode=g_ram[HM_INPUT_STATE];
  if (mode!=1) {
    if (i==E_A && (mode==3 || mode==5 || (mode==2 && (g_ram[HM_TEXT_BOX_STATE]&0x3d)))) return ACCEPT;
    if (i==E_B && mode==5) return BACK;
    return HIDDEN;
  }
  uint16_t state=hm_rd16(g_ram,HM_GAME_STATE), action=hm_rd16(g_ram,HM_PLAYER_ACTION);
  if (!g_rom || !(state&0x4000) || (state&0x1000) || (hm_rd16(g_ram,HM_FLAGS_5C)&0x20)) return HIDDEN;
  if (action==0x11 || action==0x12) return i==E_Y ? REEL : HIDDEN;
  if (action==3 || hm_bus_rd8(g_ram,HM_ROM(0x84c7b6)+action)) return HIDDEN;
  if (i==E_B) return BOOT;
  if (i==E_A) return facing_action(state);
  if (i!=E_Y || (state&0x812)) return HIDDEN;
  if (action==0xf) return CAST;
  return g_ram[HM_TOOL_SELECTED] && !(hm_rd16(g_ram,HM_FLAGS_60)&0x8000) ? TOOL : HIDDEN;
}

static int face_at(float x, float y)
{
  for (int i = 0; i < 4; i++) if (face_icon(E_A+i,false)!=HIDDEN && control_hit(E_A + i,x,y)) return i;
  return -1;
}
static uint16_t dpad_dir(float x, float y)
{
  float dx = x - ts.e[E_DPAD].x, dy = y - ts.e[E_DPAD].y;
  float dead=(g_cfg.analog_stick ? 4 : 6)*control_size(E_DPAD)/100.f;
  if (dx * dx + dy * dy < dead*dead) return 0;                    /* the middle: nothing */
  float ax = fabsf(dx), ay = fabsf(dy);
  uint16_t m = 0;
  if (ax > ay * 0.42f) m |= dx < 0 ? B_LEFT : B_RIGHT;        /* eight ways */
  if (ay > ax * 0.42f) m |= dy < 0 ? B_UP : B_DOWN;
  return m;
}

/* what a finger landing at (x, y) does */
static void land(Finger *f)
{
  float x = f->lx, y = f->ly;
  f->role = R_NONE; f->mask = 0;
  if (mods_intro_touch_only() || mods_controls_waiting()) return;
  if (ts.visible) {
    if (!choice_pad() && !touch_walk_enabled() && control_hit(E_MODE,x,y)) {
      f->role = R_MODE;

      return;
    }
    int k = face_at(x, y);
    if (k==0 && g_cfg.context_buttons && g_ram[HM_INPUT_STATE]==2 &&
        (g_ram[HM_TEXT_BOX_STATE]&0x3d)==1) {
      hm_reveal_page=true;
      return;
    }
    if (k >= 0) { f->role = R_FACE; f->mask = kFace[k]; return; }
    if (snes_layout()) {
      for (int i=E_L;i<=E_SELECT;i++) if (control_hit(i,x,y)) {
        f->role=R_BTN; f->mask=classic_masks[i-E_L]; return;
      }
    }
    if (mods_start_available() && control_hit(E_START,x,y)) { f->role = R_BTN; f->mask = B_START; return; }
    if (show_bag() && control_hit(E_BAG,x,y)) { f->role = R_BAG; return; }
    if (control_hit(E_LAUNCHER,x,y)) { f->role = R_LAUNCHER; ts.request = 2; return; }
    if (control_hit(E_FAST,x,y)) { f->role = R_FAST; return; }
    Box *pad=&ts.e[E_DPAD];
    float dx=x-pad->x, dy=y-pad->y;
    float reach=pad->w*control_size(E_DPAD)/100.f;
    float capture_radius=reach*1.8f;
    bool near=!g_cfg.placement[E_DPAD].hidden &&
              dx*dx+dy*dy<=capture_radius*capture_radius;
    if ((!touch_walk_enabled() || choice_pad()) && (control_hit(E_DPAD,x,y) || near)) {
      for (int i=0;i<FINGERS;i++)
        if (ts.f[i].on && ts.f[i].role==R_DPAD) return;
      if (near && dx*dx+dy*dy>reach*reach) {
        int radius=(int)ceilf(reach);
        pad->x=SDL_clamp((int)lroundf(x),radius,ts.lw-1-radius);
        pad->y=SDL_clamp((int)lroundf(y),radius,LH-1-radius);
      }
      f->stick_x=pad->x; f->stick_y=pad->y;
      f->role=R_DPAD; f->mask=dpad_dir(x,y);
      return;
    }
  }
  if (touch_walk_enabled() && g_ram[HM_INPUT_STATE]==1 && x>=ts.gx0 && x<ts.gx1 && ts.field) {
    f->role=R_WALK;
    return;
  }
  if (g_cfg.mouse && ts.field && x >= ts.gx0 && x < ts.gx1) {
    f->role = R_FIELD;
    ts.field(f->wx, f->wy, 0, false);
  }
}

static Finger *finger(SDL_FingerID id, bool make)
{
  for (int i = 0; i < FINGERS; i++) if (ts.f[i].on && ts.f[i].id == id) return &ts.f[i];
  if (!make) return NULL;
  for (int i = 0; i < FINGERS; i++)
    if (!ts.f[i].on) { memset(&ts.f[i], 0, sizeof ts.f[i]); ts.f[i].on = true; ts.f[i].id = id; return &ts.f[i]; }
  return NULL;
}

void touch_init(bool show_at_start, TouchFieldFn field)
{
  ts.field = field;
  ts.visible = g_cfg.touch == TOUCH_ALWAYS || (g_cfg.touch == TOUCH_AUTO && show_at_start);
}

void touch_event(const SDL_Event *ev, int win_w, int win_h, int out_w, int out_h, SDL_FRect game)
{
  if (ev->type != SDL_EVENT_FINGER_DOWN && ev->type != SDL_EVENT_FINGER_MOTION &&
      ev->type != SDL_EVENT_FINGER_UP && ev->type != SDL_EVENT_FINGER_CANCELED) return;
  if (ev->tfinger.touchID == SDL_MOUSE_TOUCHID) return;            /* the mouse, as a finger: not here */
  layout(out_w, out_h, game);
  follow_stick();
  bool down = ev->type == SDL_EVENT_FINGER_DOWN;
  Finger *f = finger(ev->tfinger.fingerID, down);
  if (!f) return;
  f->lx = ev->tfinger.x * ts.lw; f->ly = ev->tfinger.y * LH;
  f->wx = ev->tfinger.x * win_w; f->wy = ev->tfinger.y * win_h;
  uint64_t now = SDL_GetTicks();
  if (down) {
    if (g_cfg.touch != TOUCH_OFF && !ts.visible) ts.visible = true;
    f->lx0 = f->lx; f->ly0 = f->ly; f->t0 = now;
    land(f);
    return;
  }
  if (ev->type == SDL_EVENT_FINGER_MOTION) {
    float dx = f->lx - f->lx0, dy = f->ly - f->ly0;
    if (dx * dx + dy * dy > 36.0f) f->moved = true;
    switch (f->role) {
    case R_DPAD: f->mask = dpad_dir(f->lx, f->ly); break;
    case R_FIELD:
      if (f->moved && !f->held && !f->right) { f->held = true; ts.field(f->wx, f->wy, 1, true); }
      else ts.field(f->wx, f->wy, 0, false);
      break;
    default: break;
    }
    return;
  }
  /* Commit a short tap on release so holding only hides the switch. */
  if (f->role==R_MODE && ev->type==SDL_EVENT_FINGER_UP && !f->moved &&
      control_hit(E_MODE,f->lx,f->ly)) {
    if (now-f->t0>=650) g_cfg.placement[E_MODE].hidden=1;
    else g_cfg.analog_stick=!g_cfg.analog_stick;
    config_save();
  }
  /* up, or taken away by the system */
  if (f->role==R_WALK && ev->type==SDL_EVENT_FINGER_UP && !f->moved && g_ram[HM_INPUT_STATE]==1)
    ts.field(f->wx,f->wy,3,true);
  if (f->role == R_FIELD) {
    if (f->held) ts.field(f->wx, f->wy, 1, false);
    else if (!f->right && ev->type == SDL_EVENT_FINGER_UP) { ts.field(f->wx, f->wy, 1, true); ts.field(f->wx, f->wy, 1, false); }
    ts.clear_at = now + 700;
  }
  f->on = false;
}

void touch_frame(void)
{
  uint64_t now = SDL_GetTicks();
  bool field_down = false;
  for (int i = 0; i < FINGERS; i++) {
    Finger *f = &ts.f[i];
    if (f->on && f->role==R_MODE && !f->moved && now-f->t0>=650) {
      g_cfg.placement[E_MODE].hidden=1;
      f->role=R_NONE;
      config_save();
    }
    if (!f->on || f->role != R_FIELD) continue;
    field_down = true;
    if (!f->moved && !f->held && !f->right && now - f->t0 >= 500) {   /* a long press: the right button */
      f->right = true;
      ts.field(f->wx, f->wy, 2, true);
      ts.field(f->wx, f->wy, 2, false);
    }
  }
  if (ts.clear_at && now >= ts.clear_at && !field_down) {
    ts.clear_at = 0;
    if (ts.field) ts.field(-1, -1, 0, false);
  }
}

uint16_t touch_pad(void)
{
  uint16_t m = 0;
  for (int i = 0; i < FINGERS; i++)
    if (ts.f[i].on && (ts.f[i].role == R_DPAD || ts.f[i].role == R_FACE || ts.f[i].role == R_BTN)) m |= ts.f[i].mask;
  return m;
}
static bool role_held(int role)
{
  for (int i = 0; i < FINGERS; i++) if (ts.f[i].on && ts.f[i].role == role) return true;
  return false;
}
bool touch_bag(void) { return role_held(R_BAG); }
bool touch_fast(void) { return role_held(R_FAST); }
int touch_request(void) { int r = ts.request; ts.request = 0; return r; }
void touch_input_seen(uint16_t pad)
{
  if (!pad || g_cfg.touch != TOUCH_AUTO || !ts.visible) return;
  for (int i = 0; i < FINGERS; i++) if (ts.f[i].on) return;
  ts.visible = false;
}
void touch_release_all(void)
{
  for (int i = 0; i < FINGERS; i++) ts.f[i].on = false;
  ts.request = 0;
}
bool touch_visible(void) { return ts.visible && g_cfg.touch != TOUCH_OFF && !mods_intro_touch_only() && !mods_controls_waiting(); }

/* ── Drawing ───────────────────────────────────────────────────────────── */
static void disc(int cx, int cy, int r, uint32_t c)
{
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++)
      if (x * x + y * y <= r * r + r) ui_px(cx + x, cy + y, c);
}
/* A capsule made of two semicircles and a straight middle. */
static void capsule(int x,int y,int w,int h,uint32_t color)
{
  int r = (w<h ? w : h)/2;
  disc(x+r,y+r,r,color);
  disc(x+w-1-r,y+h-1-r,r,color);
  if (w>h) ui_rect(x+r,y,w-2*r,h,color);
  if (h>w) ui_rect(x,y+r,w,h-2*r,color);
}

static void cross_surface(int cx,int cy,int arm,int reach,uint32_t color)
{
  capsule(cx-reach,cy-arm,2*reach+1,2*arm+1,color);
  capsule(cx-arm,cy-reach,2*arm+1,2*reach+1,color);
}

static void cross(const Box *b, uint16_t held)
{
  int cx=b->x, cy=b->y;
  disc(cx,cy,31,C_WOOD_EDGE);
  disc(cx,cy,29,C_PAPER);
  disc(cx,cy,5,C_PAPER_DARK);
  for (int k=0; k<5; k++) {
    ui_hline(cx-k,cy-24+k,2*k+1,(held&B_UP) ? C_GOLD : C_WOOD_DARK);
    ui_hline(cx-k,cy+24-k,2*k+1,(held&B_DOWN) ? C_GOLD : C_WOOD_DARK);
    ui_vline(cx-24+k,cy-k,2*k+1,(held&B_LEFT) ? C_GOLD : C_WOOD_DARK);
    ui_vline(cx+24-k,cy-k,2*k+1,(held&B_RIGHT) ? C_GOLD : C_WOOD_DARK);
  }
}

static void stick(const Box *b)
{
  int cx=b->x, cy=b->y;
  disc(cx,cy,31,C_WOOD_EDGE);
  disc(cx,cy,29,C_PAPER);
  disc(cx,cy,22,C_PAPER_DARK);
  for (int i=0; i<FINGERS; i++) {
    if (!ts.f[i].on || ts.f[i].role!=R_DPAD) continue;
    float dx=(ts.f[i].lx-ts.e[E_DPAD].x)*100/control_size(E_DPAD);
    float dy=(ts.f[i].ly-ts.e[E_DPAD].y)*100/control_size(E_DPAD);
    float length=sqrtf(dx*dx+dy*dy);
    float scale=length>19 ? 19/length : 1;
    cx+=(int)lroundf(dx*scale);
    cy+=(int)lroundf(dy*scale);
    break;
  }
  ui_badge(cx,cy,C_WOOD_EDGE,C_PAPER);
  ui_hline(cx-4,cy-6,7,C_CREAM);
}

static void system_button(const Box *b,bool held,const char *label)
{
  capsule(b->x,b->y,b->w+1,b->h+1,C_WOOD_EDGE);
  capsule(b->x+2,b->y+2,b->w-3,b->h-3,held ? C_PAPER_DARK : C_PAPER);
  ui_text_c(UI_SMALL,b->x+b->w/2,b->y+b->h-5,label,C_WOOD_EDGE);
}
static void art(int x, int y, const char *const *rows, int n, uint32_t ink, uint32_t fill)
{
  for (int j = 0; j < n; j++)
    for (int i = 0; rows[j][i]; i++)
      if (rows[j][i] == '#') ui_px(x + i, y + j, ink);
      else if (rows[j][i] == 'c') ui_px(x + i, y + j, fill);
}
/* An ivory dial with a wooden rim, four hour marks and a pixel pictogram. */
static void shortcut_dial(const Box *b, bool held)
{
  ui_badge(b->x,b->y,C_WOOD_EDGE,held ? C_PAPER_DARK : C_PAPER);
  for (int side=-1; side<=1; side+=2) {
    ui_rect(b->x+side*9-1,b->y-1,2,3,C_WOOD_LIGHT);
    ui_rect(b->x-1,b->y+side*9-1,3,2,C_WOOD_LIGHT);
  }
}
static void icon_menu(const Box *b, bool held)     /* the pause menu: its grid of slots */
{
  shortcut_dial(b,held);
  int x = b->x - 7, y = b->y - 4;
  for (int j = 0; j < 2; j++)
    for (int i = 0; i < 3; i++) {
      ui_rect(x + i * 5, y + j * 5, 4, 4, C_INK);
      ui_rect(x + i * 5 + 1, y + j * 5 + 1, 2, 2, j ? C_WOOD_LIGHT : C_PAPER_DARK);
    }
}
static void icon_bag(const Box *b, bool held)      /* the crop bag: a sack */
{
  static const char *sack[10] = { "...##...", "..#cc#..", "...##...", "..#cc#..", ".#cccc#.",
                                  "#cccccc#", "#cccccc#", "#cccccc#", ".#cccc#.", "..####.." };
  shortcut_dial(b,held);
  art(b->x-4,b->y-5, sack, 10, C_INK, C_WOOD_LIGHT);
}
static void icon_launcher(const Box *b, bool held) /* the launcher: three lines */
{
  shortcut_dial(b,held);
  static const char *book[] = {
    ".####..####.", "######.#####", "#cccc##cccc#", "#cccc##cccc#",
    "#cccc##cccc#", "#cccc##cccc#", "######.#####", ".####..####."
  };
  art(b->x-6,b->y-4,book,8,C_WOOD_EDGE,C_WOOD_LIGHT);
}
static void icon_fast(const Box *b, bool held)     /* fast forward: two arrows */
{
  shortcut_dial(b,held);
  static const char *arrows[] = {
    "#.....#.....","##....##....","#c#...#c#...","#cc#..#cc#..","#ccc#.#ccc#.",
    "#cc#..#cc#..","#c#...#c#...","##....##....","#.....#....."
  };
  art(b->x-5,b->y-4,arrows,9,C_WOOD_EDGE,C_GOLD);
}

static void action_art(enum ActionIcon icon,int x,int y)
{
  static const char *const shapes[][11]={
    [DIARY]={".########..",".#cccccc##.",".#c####c##.",".#cccccc##.",".#c###cc##.",".#cccccc##.",".#########.",".#ccccccc#.",".#########."},
    [SPRING_IN]={".....#.....",".....#.....","...#c#c#...","....#c#....",".....#.....","...........",".##..##..##","#cc##cc##c#",".#########."},
    [SPRING_OUT]={".......####",".......#cc#","......##cc#",".....##c###","....##c##.#","...##c##..#","...####...#","..........#","##..##..###"},
    [BUY]={".....#.....","...#####...","..#cc#cc#..","..#cc#.....","...#####...",".....#cc#..","..#cc#cc#..","...#####...",".....#....."},
    [TALK]={"..########.","##cccccccc#","#ccccccccc#","#c#cc#cc#c#","#ccccccccc#",".###cc####.","...#c#.....","...##......"},
    [HAND]={"....##.....","..###c###..","..#c#c#c###","..#cccccc#c","#.#ccccccc#","#c#ccccccc#",".#ccccccc#.","..#ccccc#..","...#####..."},
    [GIFT]={"..##..##...",".#cc##cc#..","..######...","###########","#ccc###ccc#","###########",".#cc###cc#.",".#cc###cc#.",".#########."},
    [BOOT]={".######....",".#cccc#....",".#c##c#....",".#cccc#....",".#ccc#.....","#ccccc####.","#ccccccccc#","###########"},
    [CAST]={".......###.",".....##..#.","....#....#.","...#.....#.","..#......#.",".#.......#.","##.......c.","#........#."},
    [REEL]={".....#.....","....###....","...##c##...",".....#.....",".....#.....","..##.#.....",".#cc###....","..####....."},
    [ACCEPT]={".........##","........##.",".......##..",".##...##...","..##.##....","...###.....","....#......"},
    [BACK]={"....##.....","...##......","..##.......",".#########.","..##.......","...##......","....##....."}
  };
  if (icon==TOOL) { tool_icon(x-8,y-8,g_ram[HM_TOOL_SELECTED] ? g_ram[HM_TOOL_SELECTED] : 1); return; }
  const char *const *rows=shapes[icon];
  int count=0; while (rows[count]) count++;
  art(x-5,y-count/2,rows,count,C_WOOD_EDGE,icon==GIFT ? C_GOLD : C_WOOD_LIGHT);
}

static void control_art(int i,int x,int y,bool pressed,uint16_t held,bool preview)
{
  Box b={x,y,12,0};
  static const char *const letters[]={"A","B","X","Y"};
  switch (i) {
  case E_DPAD: if (g_cfg.analog_stick && (preview || !choice_pad())) stick(&b); else cross(&b,held); break;
  case E_MODE:
    disc(x,y,7,C_WOOD_EDGE);
    disc(x,y,6,pressed ? C_PAPER_DARK : C_PAPER);
    if (g_cfg.analog_stick) cross_surface(x,y,1,4,C_WOOD_DARK);
    else { disc(x,y,3,C_WOOD_EDGE); disc(x,y,2,C_WOOD_LIGHT); }
    break;
  case E_L: case E_R:
    shortcut_dial(&b,pressed);
    ui_text_c(UI_BODY,x,y+5,i==E_L ? "L" : "R",C_WOOD_EDGE);
    break;
  case E_SELECT: case E_START:
    b=(Box){x-24,y-8,48,16};
    system_button(&b,pressed,i==E_START ? "START" : "SELECT");
    break;
  case E_MENU: icon_menu(&b,pressed); break;
  case E_BAG: icon_bag(&b,pressed); break;
  case E_LAUNCHER: icon_launcher(&b,pressed); break;
  case E_FAST: icon_fast(&b,pressed); break;
  default:
    shortcut_dial(&b,pressed);
    enum ActionIcon icon=face_icon(i,preview);
    if (icon==CLASSIC) ui_text_c(UI_BODY,x,y+5,letters[i-E_A],C_WOOD_EDGE);
    else if (icon!=HIDDEN) action_art(icon,x,y);
  }
}

static bool control_shown(int i,bool preview)
{
  if (!preview && ((i==E_DPAD && touch_walk_enabled() && !choice_pad()) ||
      (i==E_MODE && (touch_walk_enabled() || choice_pad())))) return false;
  return (i<E_L || snes_layout()) && !touch_placement(&g_cfg,i)->hidden && i!=E_MENU && (i!=E_BAG || (preview ? g_cfg.crop_bag : show_bag()));
}

static int preview_field=256;

void touch_center(int i,int *x,int *y)
{
  if (i>=HUD_PORTRAIT) {
    SDL_Rect r=gameplay_badge_rect(i,preview_field,true);
    *x=r.x+r.w/2; *y=r.y+r.h/2;
    return;
  }
  *x=ts.e[i].x;
  *y=ts.e[i].y;
}

void touch_move(int i,int x,int y)
{
  if (i>=HUD_PORTRAIT) {
    SDL_Rect r=gameplay_badge_rect(i,preview_field,true);
    struct TouchPlacement *p=touch_placement(&g_cfg,i);
    x=SDL_clamp(x,r.w/2,preview_field-r.w+r.w/2);
    y=SDL_clamp(y,r.h/2,LH-r.h+r.h/2);
    p->x=(x*1000+(preview_field-1)/2)/(preview_field-1);
    p->y=(y*1000+(LH-1)/2)/(LH-1);
    return;
  }
  const Box *b=&ts.e[i];
  int rx=(b->w*control_size(i)+99)/100;
  int ry=(i==E_START || i==E_SELECT) ? (8*control_size(i)+99)/100 : rx;
  struct TouchPlacement *p=touch_placement(&g_cfg,i);
  p->x=(SDL_clamp(x,rx,ts.lw-1-rx)*1000+(ts.lw-1)/2)/(ts.lw-1);
  p->y=(SDL_clamp(y,ry,LH-1-ry)*1000+(LH-1)/2)/(LH-1);
}

int touch_pick(int x,int y)
{
  if (g_cfg.context_buttons) {
    int id=gameplay_badge_pick(x,y,preview_field,true);
    if (id>=0) return id;
  }
  for (int i=NE-1;i>=0;i--) if (control_shown(i,true) && control_hit(i,x,y)) return i;
  return -1;
}

/* Composite straight-alpha pixels, including over the opaque sidebars. */
static void draw_controls(bool preview)
{
  static const int roles[]={R_DPAD,R_FACE,R_FACE,R_FACE,R_FACE,R_BTN,R_MENU,R_BAG,R_LAUNCHER,R_FAST,R_MODE};
  uint16_t held=touch_pad();
  for (int i=0;i<NE;i++) {
    if (!control_shown(i,preview) || (i==E_START && !preview && !mods_start_available())) continue;
    if (i>=E_A && i<=E_Y && face_icon(i,preview)==HIDDEN) continue;
    bool pressed=i>=E_A && i<=E_Y ? (held & kFace[i-E_A])!=0 : i>=E_L ? (held&classic_masks[i-E_L])!=0 : i==E_START ? (held&B_START)!=0 : role_held(roles[i]);
    unsigned alpha=255*(100-g_cfg.touch_transparency)*
                   (100-touch_placement(&g_cfg,i)->transparency)/10000;
    if (!alpha) continue;
    int size=control_size(i), cx=ts.e[i].x, cy=ts.e[i].y;
    if (size==100 && alpha==255) { control_art(i,cx,cy,pressed,held,preview); continue; }
    uint32_t stamp[65*65]={0};
    uint32_t *target=g_ui_px;
    int w=g_ui_w,h=g_ui_h;
    ui_target(stamp,65,65);
    control_art(i,32,32,pressed,held,preview);
    ui_target(target,w,h);
    int radius=(32*size+50)/100;
    for (int y=-radius;y<=radius;y++)
      for (int x=-radius;x<=radius;x++) {
        int sx=32+(int)lroundf(x*100.f/size), sy=32+(int)lroundf(y*100.f/size);
        if ((unsigned)sx>=65 || (unsigned)sy>=65 || !stamp[sy*65+sx]) continue;
        if ((unsigned)(cx+x)>=(unsigned)w || (unsigned)(cy+y)>=(unsigned)h) continue;
        uint32_t *at=&target[(cy+y)*w+cx+x];
        *at=ui_over(stamp[sy*65+sx],*at,alpha);
      }
  }
}

void touch_preview(int width,int selected)
{
  layout(width,LH,(SDL_FRect){0,0,width,LH});
  draw_controls(true);
  preview_field=width;
  if (g_cfg.context_buttons) gameplay_badges_draw(g_ui_px,width,preview_field,0,true);
  if (selected>=HUD_PORTRAIT) {
    int x,y; touch_center(selected,&x,&y); ui_hand(x-8,y);
  } else if (selected>=0 && control_shown(selected,true)) ui_hand(ts.e[selected].x-8,ts.e[selected].y);
}

int touch_shortcut_rows(void)
{
  return touch_visible() && (!g_cfg.placement[E_LAUNCHER].hidden || !g_cfg.placement[E_FAST].hidden);
}

void touch_draw(SDL_Renderer *r, int out_w, int out_h, SDL_FRect game,bool show_icons)
{
  if ((!touch_visible() && !show_icons) || out_h <= 0) return;
  layout(out_w, out_h, game);
  follow_stick();
  int lw = ts.lw;
  memset(ts.px, 0, sizeof(uint32_t) * (size_t)lw * LH);
  ui_target(ts.px, lw, LH);
  if (show_icons) gameplay_corner_icons(ts.px,lw);
  if (touch_visible()) draw_controls(false);

  if (g_cfg.filter == 3) {
    for (int y=0; y<LH; y++)
      for (int x=0; x<lw; x++) {
        uint32_t *pixel = &ts.px[y*lw+x];
        if (*pixel) *pixel = ui_green_pixel(*pixel,x,y);
      }
  }
  int factor = g_cfg.smooth ? 4 : 1;
  int tw = lw*factor, th = LH*factor;
  if (!ts.tex || ts.tex_w != tw || ts.tex_h != th) {
    SDL_DestroyTexture(ts.tex);
    ts.tex = SDL_CreateTexture(r,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,tw,th);
    if (!ts.tex) return;
    SDL_SetTextureBlendMode(ts.tex,SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(ts.tex,g_cfg.smooth ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    ts.tex_w = tw;
    ts.tex_h = th;
    ts.uploaded = false;
  }
  size_t bytes = (size_t)lw*LH*sizeof(uint32_t);
  if (!ts.uploaded || memcmp(ts.previous,ts.px,bytes)) {
    bool updated;
    if (g_cfg.smooth) {
      static uint32_t *scaled;
      static size_t capacity;
      if (capacity < bytes*20) {
        uint32_t *next = SDL_realloc(scaled,bytes*20);
        if (!next) return;
        scaled = next;
        capacity = bytes*20;
      }
      uint32_t *out = scaled + lw*LH*4;
      ui_scale2x(ts.px,lw,LH,scaled);
      ui_scale2x(scaled,lw*2,LH*2,out);
      updated = SDL_UpdateTexture(ts.tex,NULL,out,tw*4);
    } else {
      updated = SDL_UpdateTexture(ts.tex,NULL,ts.px,tw*4);
    }
    if (!updated) return;
    memcpy(ts.previous,ts.px,bytes);
    ts.uploaded = true;
  }
  SDL_FRect dst = { 0, 0, (float)out_w, (float)out_h };
  SDL_RenderTexture(r, ts.tex, NULL, &dst);
}
