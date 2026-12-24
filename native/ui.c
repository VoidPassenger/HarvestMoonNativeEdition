/* ui.c — drawing for the native build's own screens (see ui.h).
 *
 * The frames, slots and type follow the recompilation's pause menu
 * (HarvestMoonSNESRecomp, hm_pause.c): the same wood and parchment, the
 * same pixel fonts (Pixelify Sans and Tiny5, SIL Open Font License, see
 * fonts/) and item icons (original drawings, hm_icons.h). The night farm
 * behind the launcher is drawn here from plain shapes: no game graphics. */
#include <math.h>
#include <string.h>

#include "ui.h"
#include "hm_pixfont.h"
#include "hm_icons.h"

uint32_t *g_ui_px;
int g_ui_w, g_ui_h;

void ui_target(uint32_t *px, int w, int h) { g_ui_px = px; g_ui_w = w; g_ui_h = h; }

void ui_badge(int cx, int cy, uint32_t edge, uint32_t fill)
{
  for (int y=-12; y<=12; y++) for (int x=-12; x<=12; x++) {
    int r = x*x+y*y;
    if (r <= 144) ui_px(cx+x,cy+y,r > 121 ? edge : fill);
  }
}

void ui_rect(int x, int y, int w, int h, uint32_t c)
{
  if (!(c >> 24)) return;
  int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
  int x1 = x + w > g_ui_w ? g_ui_w : x + w, y1 = y + h > g_ui_h ? g_ui_h : y + h;
  for (int j = y0; j < y1; j++)
    for (int i = x0; i < x1; i++) g_ui_px[j * g_ui_w + i] = c;
}
void ui_hline(int x, int y, int w, uint32_t c) { ui_rect(x, y, w, 1, c); }
void ui_vline(int x, int y, int h, uint32_t c) { ui_rect(x, y, 1, h, c); }
void ui_dim(int x, int y, int w, int h, int shift)
{
  int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
  int x1 = x + w > g_ui_w ? g_ui_w : x + w, y1 = y + h > g_ui_h ? g_ui_h : y + h;
  uint32_t m = shift == 1 ? 0x7F7F7F : shift == 2 ? 0x3F3F3F : 0x1F1F1F;
  for (int j = y0; j < y1; j++)
    for (int i = x0; i < x1; i++) {
      uint32_t *p = &g_ui_px[j * g_ui_w + i];
      *p = 0xFF000000u | ((*p >> shift) & m);
    }
}

void ui_frame(int x, int y, int w, int h, uint32_t fill)
{
  ui_rect(x + 2, y, w - 4, h, C_WOOD_EDGE);
  ui_rect(x, y + 2, w, h - 4, C_WOOD_EDGE);
  ui_rect(x + 1, y + 1, w - 2, h - 2, C_WOOD_EDGE);
  ui_rect(x + 2, y + 1, w - 4, h - 2, C_WOOD);
  ui_rect(x + 1, y + 2, w - 2, h - 4, C_WOOD);
  ui_hline(x + 2, y + 1, w - 4, C_WOOD_SHINE);
  ui_hline(x + 2, y + 2, w - 4, C_WOOD_LIGHT);
  ui_vline(x + 1, y + 2, h - 4, C_WOOD_LIGHT);
  ui_hline(x + 2, y + h - 2, w - 4, C_WOOD_DARK);
  ui_vline(x + w - 2, y + 2, h - 4, C_WOOD_DARK);
  for (int i = x + 6; i < x + w - 6; i += 9) ui_px(i, y + 2, C_WOOD), ui_px(i + 3, y + h - 3, C_WOOD_DARK);
  ui_rect(x + 3, y + 3, w - 6, h - 6, C_WOOD_EDGE);
  ui_rect(x + 4, y + 4, w - 8, h - 8, fill);
  if (fill == C_PAPER) {
    ui_hline(x + 4, y + 4, w - 8, C_PAPER_DARK);
    ui_vline(x + 4, y + 5, h - 9, C_PAPER_DARK);
  }
}

void ui_slot(int x, int y, int sz, uint32_t c, uint32_t cdark, bool sel)
{
  ui_rect(x + 1, y, sz - 2, sz, C_WOOD_EDGE);
  ui_rect(x, y + 1, sz, sz - 2, C_WOOD_EDGE);
  ui_rect(x + 1, y + 1, sz - 2, sz - 2, c);
  ui_hline(x + 2, y + sz - 2, sz - 4, cdark);
  ui_vline(x + sz - 2, y + 2, sz - 4, cdark);
  ui_rect(x + 3, y + 3, sz - 6, sz - 6, C_WOOD_EDGE);
  ui_rect(x + 4, y + 4, sz - 8, sz - 8, sel ? C_SELECT : C_PAPER);
  ui_hline(x + 4, y + 4, sz - 8, sel ? C_GOLD : C_PAPER_DARK);
}

void ui_icon(int x, int y, uint8_t id)
{
  if (id == 0 || id >= HM_ICON_COUNT) return;
  ui_image(x, y, kHmIcons[id], 16, 16);
}
void ui_image(int x, int y, const uint32_t *p, int w, int h)
{
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) ui_px(x + i, y + j, p[j * w + i]);
}

static void draw_hand(int x, int y, bool left)
{
  static const char hand[][12] = {
    "....##.....", "...#ww#####", "..#wwwwwww#", "##wwwwccss#",
    "#b#www####.", "#b#wwwcs#..", "#d#cccs#...", "##sssss#...", "..#####...."
  };
  for (int j = 0; j < 9; j++) for (int i = 0; i < 11; i++) {
    char c = hand[j][i];
    if (c == '.') continue;
    ui_px(x + (left ? 10 - i : i), y + j - 1, c == '#' ? C_WOOD_EDGE : c == 'b' ? C_BLUE :
          c == 'd' ? C_BLUE_DARK : c == 'w' ? UI_RGB(0xFFFFFF) : c == 'c' ? C_CREAM : C_PAPER_LINE);
  }
}

void ui_hand(int x, int y) { draw_hand(x - 3, y, false); }
void ui_hand_left(int x, int y) { draw_hand(x, y, true); }

void ui_heart_pixels(int x, int y, uint32_t fill, uint32_t outline, uint32_t shine)
{
  static const char *art[6] = { ".##.##.", "#######", "#######", ".#####.", "..###..", "...#..." };
  for (int j = 0; j < 6; j++)
    for (int i = 0; i < 7; i++) {
      if (art[j][i] != '#') continue;
      bool edge = j == 0 || i == 0 || i == 6 || art[j - 1][i] != '#' || (j < 5 && art[j + 1][i] != '#') ||
                  art[j][i - 1] != '#' || art[j][i + 1] != '#';
      ui_px(x + i, y + j, edge ? outline : fill);
    }
  if (shine) ui_px(x + 2, y + 1, shine);
}

void ui_heart(int x, int y, uint32_t fill, bool full)
{
  ui_heart_pixels(x, y, full ? fill : C_PAPER_DARK, C_WOOD_EDGE, full ? C_CREAM : 0);
}

void ui_checker(void)
{
  int ox = (g_ui_w - 256) / 2;
  for (int y = 0; y < g_ui_h; y++)
    for (int x = 0; x < g_ui_w; x++)
      g_ui_px[y * g_ui_w + x] = ((((x - ox) >> 4) ^ (y >> 4)) & 1) ? C_CHECK_B : C_CHECK_A;
}

void ui_switch(int x, int y, bool on)
{
  ui_rect(x+2,y,16,9,C_WOOD_EDGE);
  ui_rect(x,y+2,20,5,C_WOOD_EDGE);
  ui_rect(x+1,y+1,18,7,C_WOOD_EDGE);
  ui_rect(x+2,y+1,16,7,on ? C_GREEN_DARK : C_WOOD);
  ui_rect(x+1,y+2,18,5,on ? C_GREEN : C_PAPER_LINE);
  int k=on ? x+11 : x+1;
  ui_rect(k,y,8,9,C_WOOD_EDGE);
  ui_rect(k+1,y+1,6,7,C_WOOD_SHINE);
  ui_rect(k+1,y+1,6,5,C_CREAM);
  if (on) {
    ui_px(x+4,y+4,C_CREAM);
    for (int j=0;j<4;j++) ui_px(x+5+j,y+5-j,C_CREAM);
  } else ui_hline(x+12,y+4,4,C_WOOD_DARK);
}
void ui_bar(int x, int y, int w, int v, int max)
{
  if (max < 1) max=1;
  if (v<0) v=0;
  if (v>max) v=max;
  int offset=(w-5)*v/max;
  ui_rect(x,y,w,5,C_WOOD_EDGE);
  ui_rect(x+1,y+1,w-2,3,C_PAPER_DARK);
  ui_rect(x+1,y+1,offset+1,3,C_GREEN);
  ui_hline(x+1,y+1,offset+1,UI_RGB(0x92C84C));
  ui_rect(x+offset,y-2,5,9,C_WOOD_EDGE);
  ui_rect(x+offset+1,y-1,3,7,C_AMBER);
  ui_rect(x+offset+1,y-1,3,2,C_CREAM);
}

/* ── Text ────────────────────────────────────────────────────────────── */
static const HmPixFont *font(int f) { return f == UI_SMALL ? &kPix_small : &kPix_body; }

uint32_t ui_utf8_next(const char **p)
{
  const unsigned char *s8 = (const unsigned char *)*p;
  uint32_t c = s8[0];
  int n = 1;
  if (c >= 0xF0 && s8[1] && s8[2] && s8[3]) { c = ((c & 7) << 18) | ((s8[1] & 63) << 12) | ((s8[2] & 63) << 6) | (s8[3] & 63); n = 4; }
  else if (c >= 0xE0 && s8[1] && s8[2]) { c = ((c & 15) << 12) | ((s8[1] & 63) << 6) | (s8[2] & 63); n = 3; }
  else if (c >= 0xC0 && s8[1]) { c = ((c & 31) << 6) | (s8[1] & 63); n = 2; }
  *p += n;
  return c;
}
static const HmPixGlyph *glyph(const HmPixFont *f, uint32_t cp)
{
  for (int i = 0; i < f->n; i++) if (f->g[i].cp == cp) return &f->g[i];
  for (int i = 0; i < f->n; i++) if (f->g[i].cp == '?') return &f->g[i];
  return &f->g[0];
}
const uint16_t *ui_glyph_rows(uint32_t cp, int *width, int *height)
{
  const HmPixGlyph *g = glyph(&kPix_body, cp);
  *width = g->adv;
  *height = kPix_body.h;
  return g->cp == cp ? kPix_body.rows + g->off : NULL;
}
/* Face-button glyphs fit one small-font line, including its descender. */
static void pad_glyph(int x,int y,unsigned id)
{
  static const unsigned char marks[8][7]={
    {0,17,10,4,10,17,0}, {28,34,65,65,65,34,28},
    {63,33,33,33,33,33,63}, {8,8,20,20,34,34,127},
    {0,14,17,31,17,17,0}, {0,30,17,30,17,30,0},
    {0,17,10,4,10,17,0}, {0,17,10,4,4,4,0}
  };
  static const uint32_t ink[]={0x82bcff,0xff847c,0xffa2d3,0x74ebcf,
                              0x99f277,0xff7965,0x76caff,0xffdf57};
  int size=id==1 || id==3 ? 7 : id==2 ? 6 : 5;
  for (int j=0;j<10;j++) {
    int edge=j==0 || j==9 ? 2 : j==1 || j==8 ? 1 : 0;
    ui_hline(x+edge,y-8+j,10-2*edge,UI_RGB(0x24222c));
  }
  for (int j=0;j<7;j++) for (int i=0;i<size;i++)
    if (marks[id][j]&(1<<(size-1-i))) ui_px(x+(10-size)/2+i,y-7+j,UI_RGB(ink[id]));
}

int ui_text_w(int fi, const char *t)
{
  const HmPixFont *f = font(fi);
  int w = 0;
  while (*t) {
    uint32_t cp=ui_utf8_next(&t);
    w+=cp>=0xe000 && cp<0xe008 ? 11 : glyph(f,cp)->adv;
  }
  return w;
}
static int text_scaled(const HmPixFont *f, int x, int y, const char *t, uint32_t col, int k)
{
  int top = y - f->ascent * k;
  while (*t) {
    uint32_t cp=ui_utf8_next(&t);
    if (cp>=0xe000 && cp<0xe008) {
      pad_glyph(x,y,cp-0xe000);
      x+=11*k;
      continue;
    }
    const HmPixGlyph *g = glyph(f, cp);
    for (int j = 0; j < f->h; j++) {
      uint16_t bits = f->rows[g->off + j];
      for (int i = 0; bits; i++, bits >>= 1)
        if (bits & 1) {
          if (k == 1) ui_px(x + i, top + j, col);
          else ui_rect(x + i * k, top + j * k, k, k, col);
        }
    }
    x += g->adv * k;
  }
  return x;
}
int ui_text(int f, int x, int y, const char *t, uint32_t col) { return text_scaled(font(f), x, y, t, col, 1); }
int ui_text_sh(int f, int x, int y, const char *t, uint32_t col)
{
  ui_text(f, x + 1, y + 1, t, C_WOOD_EDGE);
  return ui_text(f, x, y, t, col);
}
void ui_text_r(int f, int rx, int y, const char *t, uint32_t col) { ui_text(f, rx - ui_text_w(f, t), y, t, col); }
void ui_text_c(int f, int cx, int y, const char *t, uint32_t col) { ui_text(f, cx - ui_text_w(f, t) / 2, y, t, col); }
int ui_text_big_w(const char *t) { return 2 * ui_text_w(UI_BODY, t); }
int ui_text_big(int x, int y, const char *t, uint32_t col, uint32_t edge)
{
  for (int dy = -2; dy <= 2; dy += 2)
    for (int dx = -2; dx <= 2; dx += 2)
      if (dx || dy) text_scaled(&kPix_body, x + dx, y + dy, t, edge, 2);
  text_scaled(&kPix_body, x + 2, y + 4, t, edge, 2);
  return text_scaled(&kPix_body, x, y, t, col, 2);
}
static int text_wrap(int fi, int x, int y, int w, int lh, int max, const char *t, uint32_t col, bool draw)
{
  const HmPixFont *f = font(fi);
  int lines = 0;
  while (*t && lines < max) {
    /* the longest run of whole words that fits */
    const char *p = t, *cut = NULL;
    int width = 0;
    while (*p && *p != '\n') {
      const char *q = p;
      uint32_t cp = ui_utf8_next(&q);
      int a = glyph(f, cp)->adv;
      if (width + a > w) break;
      width += a;
      if (cp == ' ') cut = p;
      p = q;
    }
    const char *end = (!*p || *p == '\n' || !cut) ? p : cut;
    if (draw) {
      char line[256];
      size_t n = (size_t)(end - t);
      if (n >= sizeof line) n = sizeof line - 1;
      memcpy(line, t, n); line[n] = 0;
      text_scaled(f, x, y + lines * lh, line, col, 1);
    }
    lines++;
    t = end;
    while (*t == ' ' || *t == '\n') t++;
  }
  return lines;
}

int ui_text_wrap(int fi, int x, int y, int w, int lh, int max, const char *t, uint32_t col)
{
  return text_wrap(fi, x, y, w, lh, max, t, col, true);
}

int ui_text_wrap_lines(int fi, int w, int max, const char *t)
{
  return text_wrap(fi, 0, 0, w, 0, max, t, 0, false);
}

/* ── The farm by day ─────────────────────────────────────────────────── */
static uint32_t hash(uint32_t x)
{
  x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
  return x;
}
static uint32_t mix(uint32_t a, uint32_t b, int t, int n)   /* a..b, t of n */
{
  int r = (int)((a >> 16) & 255), g = (int)((a >> 8) & 255), bl = (int)(a & 255);
  int r2 = (int)((b >> 16) & 255), g2 = (int)((b >> 8) & 255), b2 = (int)(b & 255);
  r += (r2 - r) * t / n; g += (g2 - g) * t / n; bl += (b2 - bl) * t / n;
  return 0xFF000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)bl;
}
static const uint8_t kBayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

void ui_scene(uint32_t t)
{
  int W = g_ui_w, H = g_ui_h;
  int horizon = H * 62 / 100;
  /* the sky: bands of blue, lighter towards the hills, dithered into each
   * other as the console would */
  static const uint32_t sky[] = { 0x3A6ED8, 0x4478DC, 0x4E84E0, 0x5A90E6, 0x689EEA,
                                  0x78ACEE, 0x8ABAF2, 0x9CC8F4, 0xB0D6F6 };
  enum { NSKY = sizeof sky / sizeof sky[0] };
  for (int y = 0; y < horizon; y++) {
    int pos = y * (NSKY - 1) * 16 / horizon;
    int band = pos >> 4, frac = pos & 15;
    for (int x = 0; x < W; x++) {
      int b = band + (frac > kBayer[y & 3][x & 3]);
      if (b >= NSKY) b = NSKY - 1;
      g_ui_px[y * W + x] = UI_RGB(sky[b]);
    }
  }
  /* white clouds drifting slowly past, each a few round puffs */
  for (int c = 0; c < 4; c++) {
    uint32_t h = hash((uint32_t)c * 7919 + 11);
    int len = 40 + (int)(h % 30), cy = 14 + c * 17 + (int)((h >> 8) % 8);
    int cx = (int)((t / (6 + c * 2) + (h >> 12) % (uint32_t)W) % (uint32_t)(W + 2 * len)) - len;
    for (int k = 0; k < 4; k++) {
      int px = cx + k * len / 4 + 6, py = cy - (k == 1 || k == 2 ? 4 : 0), r = (k == 1 || k == 2) ? 9 : 6;
      for (int y = py - r; y <= py + r + 2; y++)
        for (int x = px - r - 2; x <= px + r + 2; x++) {
          if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)horizon) continue;
          int dx = x - px, dy = y - py;
          if (dx * dx + dy * dy * 2 > r * r * 2) continue;
          g_ui_px[y * W + x] = dy > r / 2 ? UI_RGB(0xD8E6F6) : UI_RGB(0xFFFFFF);
        }
    }
  }
  /* far hills, then near ones */
  for (int x = 0; x < W; x++) {
    int h1 = horizon - 14 - (int)(9 * sin(x * 0.021 + 1.3) + 5 * sin(x * 0.057));
    int h2 = horizon - 4 - (int)(6 * sin(x * 0.033 + 4.1) + 3 * sin(x * 0.11));
    for (int y = h1; y < H; y++) if (y >= 0) g_ui_px[y * W + x] = UI_RGB(0x6C9C8C);
    for (int y = h2; y < H; y++) if (y >= 0) g_ui_px[y * W + x] = UI_RGB(0x3E8A3A);
  }
  /* the field: furrows running towards the hills */
  for (int y = horizon; y < H; y++) {
    int depth = y - horizon;
    for (int x = 0; x < W; x++) {
      int u = (x - W / 2) * 16 / (depth + 8);
      bool furrow = ((u % 6) + 6) % 6 == 0;
      uint32_t c = depth < 6 ? 0x4A9A38 : furrow ? 0x4E9232 : 0x62B040;
      if (!furrow && ((x * 7 + y * 13) % 23) == 0) c = 0x86CC58;
      g_ui_px[y * W + x] = UI_RGB(c);
    }
  }
  /* a tree on the left, the barn and its silo */
  int base = horizon + 2;
  int tx = W * 8 / 100;
  ui_rect(tx + 6, base - 18, 3, 18, UI_RGB(0x6A4426));
  for (int j = -16; j <= 16; j++)
    for (int i = -14; i <= 14; i++)
      if (i * i * 2 + j * j * 3 < 260 + (int)(hash((uint32_t)(i * 31 + j)) % 60))
        ui_px(tx + 7 + i, base - 30 + j, UI_RGB(i + j < -6 ? 0x4CA444 : 0x2E7A2E));
  int bx = W * 18 / 100, bw = 46, bh = 26;
  ui_rect(bx, base - bh, bw, bh, UI_RGB(0xC83A2A));                 /* walls */
  for (int y = base - bh; y < base; y += 3) ui_hline(bx, y, bw, UI_RGB(0xA82E22));
  for (int j = 0; j < 14; j++) ui_rect(bx - 3 + j, base - bh - j, bw + 6 - 2 * j, 1, UI_RGB(0x7A2418));   /* roof */
  ui_rect(bx + 16, base - 16, 14, 16, UI_RGB(0xF4ECDC));             /* the door, white trim */
  ui_rect(bx + 17, base - 15, 12, 15, UI_RGB(0xA82E22));
  for (int k = 0; k < 12; k++) { ui_px(bx + 17 + k, base - 15 + k * 15 / 12, UI_RGB(0xF4ECDC)); ui_px(bx + 28 - k, base - 15 + k * 15 / 12, UI_RGB(0xF4ECDC)); }
  ui_rect(bx + 20, base - bh - 8, 6, 5, UI_RGB(0x3A2A24));            /* the loft's window */
  ui_rect(bx + 22, base - bh - 8, 1, 5, UI_RGB(0x7A2418));
  int sx = bx + bw + 4;
  ui_rect(sx, base - 34, 14, 34, UI_RGB(0xC4CAD4));                  /* silo */
  for (int y = base - 34; y < base; y += 4) ui_hline(sx, y, 14, UI_RGB(0xA4ACB8));
  ui_vline(sx + 11, base - 34, 34, UI_RGB(0xA4ACB8));
  for (int j = 0; j < 7; j++) ui_rect(sx + j / 2, base - 34 - 7 + j, 14 - j, 1, UI_RGB(0x7C8494));
  /* the fence in front */
  int fy = H - 22;
  for (int x = 0; x < W; x += 12) {
    ui_rect(x, fy, 3, 16, UI_RGB(0x8A5A30));
    ui_rect(x, fy, 3, 1, UI_RGB(0xC08A4A));
  }
  ui_rect(0, fy + 3, W, 2, UI_RGB(0xA06C3A));
  ui_rect(0, fy + 10, W, 2, UI_RGB(0xA06C3A));
  ui_hline(0, fy + 3, W, UI_RGB(0xC89A5A));
  ui_hline(0, fy + 10, W, UI_RGB(0xC89A5A));
  /* butterflies over the field */
  for (int i = 0; i < 5; i++) {
    uint32_t h = hash((uint32_t)i * 977 + 3);
    double a = t * 0.013 + (h & 255) * 0.1;
    int x = (int)(h % (uint32_t)W) + (int)(14 * sin(a + i));
    int y = horizon + 6 + (int)((h >> 9) % (uint32_t)(H - horizon - 26)) + (int)(5 * cos(a * 1.7));
    uint32_t col = (h >> 20) & 1 ? UI_RGB(0xFFFFFF) : UI_RGB(0xF8E058);
    bool open = ((t / 6 + (h >> 22)) & 1) != 0;              /* the wings flap */
    ui_px(x, y, UI_RGB(0x3A3020));
    if (open) { ui_px(x - 1, y - 1, col); ui_px(x + 1, y - 1, col); ui_px(x - 1, y, col); ui_px(x + 1, y, col); }
    else { ui_px(x, y - 1, col); ui_px(x, y - 2, col); }
  }
}

/* On translucent paper the sky can change the background by a few shades
 * between adjacent pixels. Treat them as one surface when testing a corner,
 * or EPX can carve a hole in a one-pixel stroke as a cloud passes behind it.
 * Always copy an original colour, including its alpha. */
static inline bool same_surface(uint32_t a,uint32_t b)
{
  if (a==b) return true;
  int r=(int)((a>>16)&255)-(int)((b>>16)&255);
  int g=(int)((a>>8)&255)-(int)((b>>8)&255);
  int blue=(int)(a&255)-(int)(b&255);
  return !((a^b)>>24) && r>=-32 && r<=32 && g>=-32 && g<=32 && blue>=-32 && blue<=32;
}

/* Filter "Smooth": Scale2x (EPX) twice, so 4 times the picture with its
 * diagonals rounded and its edges kept sharp (no blur across a colour
 * change), then a soft scale to the screen. */
static inline void scale2x(const uint32_t *src, int w, int h, uint32_t *dst, bool menu)
{
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      uint32_t p = src[y * w + x];
      uint32_t a = y > 0 ? src[(y - 1) * w + x] : p, d = y < h - 1 ? src[(y + 1) * w + x] : p;
      uint32_t c = x > 0 ? src[y * w + x - 1] : p, b = x < w - 1 ? src[y * w + x + 1] : p;
      uint32_t e0 = p, e1 = p, e2 = p, e3 = p;
      if (menu && a != d && c != b) {
        if (!same_surface(a,d) && !same_surface(c,b)) {
          if (same_surface(c,a)) e0 = c;
          if (same_surface(a,b)) e1 = b;
          if (same_surface(c,d)) e2 = c;
          if (same_surface(d,b)) e3 = b;
        }
      } else if (a != d && c != b) {
        if (c == a) e0 = c;
        if (a == b) e1 = b;
        if (c == d) e2 = c;
        if (d == b) e3 = b;
      }
      uint32_t *o = dst + (size_t)(2 * y) * (2 * w) + 2 * x;
      o[0] = e0; o[1] = e1; o[2 * w] = e2; o[2 * w + 1] = e3;
    }
}

void ui_scale2x(const uint32_t *src, int w, int h, uint32_t *dst)
{
  scale2x(src,w,h,dst,false);
}

void ui_scale2x_menu(const uint32_t *src, int w, int h, uint32_t *dst)
{
  scale2x(src,w,h,dst,true);
}

UiRegion ui_scale4x_changed(const uint32_t *src,const uint32_t *previous,int w,int h,
                            uint32_t *tmp,uint32_t *out,bool menu)
{
  int l=0,t=0,r=w,b=h;
  if (previous) {
    l=w; t=h; r=b=0;
    for (int y=0;y<h;++y) {
      const uint32_t *a=src+y*w,*old=previous+y*w;
      if (!memcmp(a,old,w*sizeof *a)) continue;
      if (y<t) t=y;
      b=y+1;
      int x=0;
      while (x<l && a[x]==old[x]) ++x;
      l=x;
      x=w;
      while (x>r && a[x-1]==old[x-1]) --x;
      r=x;
    }
    if (!b) return (UiRegion){0};
    /* Cover both passes' dependencies, then include an input halo so
       artificial crop edges never change a pixel sent to the renderer. */
    l=l>2 ? l-2 : 0; r=r<w-2 ? r+2 : w;
    t=t>2 ? t-2 : 0; b=b<h-2 ? b+2 : h;
  }
  int x0=l>2 ? l-2 : 0, x1=r<w-2 ? r+2 : w;
  int y0=t>2 ? t-2 : 0, y1=b<h-2 ? b+2 : h;
  int sw=x1-x0,sh=y1-y0;
  const uint32_t *input=src+y0*w;
  if (sw!=w) {
    for (int y=0;y<sh;++y)
      memcpy(out+y*sw,input+y*w+x0,sw*sizeof *out);
    input=out;
  }
  scale2x(input,sw,sh,tmp,menu);
  scale2x(tmp,sw*2,sh*2,out,menu);
  UiRegion region={4*l,4*t,4*(r-l),4*(b-t)};
  /* GLES on older TVs may otherwise repack every row of the texture. */
  int skip=16*(t-y0)*sw+4*(l-x0);
  if (skip || region.w!=4*sw)
    for (int y=0;y<region.h;++y)
      memmove(out+y*region.w,out+skip+y*4*sw,region.w*sizeof *out);
  return region;
}

uint32_t ui_over(uint32_t src,uint32_t dst,unsigned alpha)
{
  unsigned back=(dst>>24)*(255-alpha)/255, out=alpha+back;
  if (!out) return 0;
  uint32_t color=out<<24;
  for (int shift=0;shift<=16;shift+=8)
    color|=((((src>>shift)&255)*alpha+((dst>>shift)&255)*back)/out)<<shift;
  return color;
}

uint32_t ui_green_pixel(uint32_t c,int x,int y)
{
  static const uint32_t shade[4] = { 0x0F380F, 0x306230, 0x8BAC0F, 0x9BBC0F };
  static const uint8_t bayer[4] = { 0, 8, 12, 4 };
  int l = (int)(((c >> 16 & 255)*30 + (c >> 8 & 255)*59 + (c & 255)*11)/100);
  int v = (l*3 + bayer[(x&1) | (y&1)<<1]*3)/255;
  return (c & 0xff000000u) | shade[v > 3 ? 3 : v];
}
