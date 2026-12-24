#include "border.h"
#include "config.h"

enum { TILE = 96 };
typedef uint32_t Tile[TILE][TILE];
typedef struct { int x, y; } Point;
typedef struct { uint32_t background, line, accent, detail; } Palette;

static const Palette palettes[BORDER_COUNT] = {
  [BORDER_HENHOUSE] = {0x986246, 0xF4D3A0, 0xD79B77, 0x6D4436},
  [BORDER_ORCHARD]  = {0x304C41, 0x9BB980, 0xD89170, 0x456254},
  [BORDER_WHEAT]    = {0x685131, 0xDCC080, 0xB99254, 0x785F38},
  [BORDER_TILES]    = {0x264559, 0x88AFC0, 0xE3CF9F, 0x3E6175},
  [BORDER_STARS]    = {0x212841, 0xAAB9DD, 0xE6CB96, 0x404E73},
};

static void pixel(Tile tile, int x, int y, uint32_t color)
{
  tile[(y % TILE + TILE) % TILE][(x % TILE + TILE) % TILE] = color;
}

static void line(Tile tile, int x, int y, int end_x, int end_y, uint32_t color)
{
  int dx = SDL_abs(end_x-x), dy = -SDL_abs(end_y-y);
  int sx = x < end_x ? 1 : -1, sy = y < end_y ? 1 : -1;
  int error = dx+dy;
  for (;;) {
    pixel(tile,x,y,color);
    if (x == end_x && y == end_y) return;
    int e = 2*error;
    if (e >= dy) { error += dy; x += sx; }
    if (e <= dx) { error += dx; y += sy; }
  }
}

static void outline(Tile tile, int x, int y, const Point *points, int count, int facing, uint32_t color)
{
  for (int i = 1; i < count; i++)
    line(tile, x+points[i-1].x*facing, y+points[i-1].y, x+points[i].x*facing, y+points[i].y, color);
}

static void diamond(Tile tile, int x, int y, int r, uint32_t color)
{
  line(tile,x,y-r,x+r,y,color);
  line(tile,x+r,y,x,y+r,color);
  line(tile,x,y+r,x-r,y,color);
  line(tile,x-r,y,x,y-r,color);
}

static void henhouse(Tile tile, Palette p)
{
  static const Point hen[] = {
    {-14,1},{-16,-4},{-11,-3},{-10,-7},{-5,-3},{1,-4},{4,-7},{4,-12},
    {7,-15},{8,-12},{11,-15},{12,-11},{15,-9},{14,-7},{18,-6},{14,-4},
    {13,2},{10,7},{5,10},{-6,10},{-12,6},{-14,1}
  };
  static const Point wing[] = {{-7,0},{-3,3},{2,3},{5,0}};
  static const Point egg[] = {{0,-4},{-2,-3},{-4,1},{-4,3},{-2,5},{2,5},{4,3},{4,1},{2,-3},{0,-4}};
  static const Point hens[] = {{23,24},{72,69}}, eggs[] = {{72,19},{21,67},{56,41},{13,93}};
  for (int i = 0; i < SDL_arraysize(hens); i++) {
    int x=hens[i].x, y=hens[i].y, dir=i ? -1 : 1;
    outline(tile,x,y,hen,SDL_arraysize(hen),dir,p.line);
    outline(tile,x,y,wing,SDL_arraysize(wing),dir,p.accent);
    pixel(tile,x+10*dir,y-7,p.line);
    line(tile,x-4,y+10,x-4,y+14,p.line);
    line(tile,x+4,y+10,x+4,y+14,p.line);
    line(tile,x-4,y+14,x-4+3*dir,y+14,p.line);
    line(tile,x+4,y+14,x+4+3*dir,y+14,p.line);
  }
  for (int i = 0; i < SDL_arraysize(eggs); i++)
    outline(tile,eggs[i].x,eggs[i].y,egg,SDL_arraysize(egg),1,p.accent);
  for (int y = 8; y < TILE; y += 24)
    for (int x = 6; x < TILE; x += 19) diamond(tile,x,y,1,p.detail);
}

static void orchard(Tile tile, Palette p)
{
  static const Point sprig[] = {{-12,10},{-9,4},{-4,1},{3,-3},{8,-9}};
  static const Point leaf[] = {{0,0},{1,-5},{4,-9},{10,-10},{9,-5},{5,-2},{0,0}};
  static const Point apple[] = {{0,-3},{-4,-5},{-8,-3},{-9,1},{-7,7},{-3,10},{0,9},
                                 {3,10},{7,7},{9,1},{8,-3},{4,-5},{0,-3}};
  static const Point fruit[] = {{29,27},{71,73}};
  for (int i = 0; i < SDL_arraysize(fruit); i++) {
    int x=fruit[i].x, y=fruit[i].y, dir=i ? -1 : 1;
    outline(tile,x,y,apple,SDL_arraysize(apple),dir,p.accent);
    outline(tile,x,y-6,leaf,SDL_arraysize(leaf),dir,p.line);
    line(tile,x,y-4,x-2*dir,y-10,p.line);
    line(tile,x-5*dir,y,x-5*dir,y+3,p.line);
    outline(tile,x+42,y-12,sprig,SDL_arraysize(sprig),-dir,p.line);
    outline(tile,x+42,y-12,leaf,SDL_arraysize(leaf),-dir,p.detail);
    outline(tile,x+9,y+29,sprig,SDL_arraysize(sprig),dir,p.detail);
  }
  for (int y = 7; y < TILE; y += 23)
    for (int x = 10; x < TILE; x += 22) diamond(tile,x,y,1,p.line);
}

static void wheat(Tile tile, Palette p)
{
  for (int y = 4; y < TILE; y += 12)
    for (int x = 0; x < TILE; x += 12)
      line(tile,x+y,y,x+y+5,y+3,p.detail);
  static const Point starts[] = {{24,26},{72,70}};
  for (int i = 0; i < SDL_arraysize(starts); i++) {
    int x=starts[i].x, y=starts[i].y, dir=i ? -1 : 1;
    for (int s = -1; s <= 1; s++) {
      int top_x=x+s*9, top_y=y+SDL_abs(s)*7;
      uint32_t color=s ? p.accent : p.line;
      line(tile,x+s*2,y+24,top_x,top_y-11,color);
      for (int k = 0; k < 4; k++) {
        int stem_x=top_x-s*k, stem_y=top_y+k*5;
        line(tile,stem_x,stem_y,stem_x-5*dir,stem_y-4,color);
        line(tile,stem_x,stem_y,stem_x+5*dir,stem_y-6,color);
        pixel(tile,stem_x+4*dir,stem_y-6,color);
      }
    }
    line(tile,x-5,y+19,x+5,y+19,p.line);
    line(tile,x-5,y+21,x+5,y+21,p.line);
  }
}

static void blue_tiles(Tile tile, Palette p)
{
  const int step = 24;
  for (int y = 0; y < TILE; y += step) {
    for (int x = 0; x < TILE; x += step) {
      diamond(tile,x,y,step/2,p.detail);
      diamond(tile,x+step/2,y+step/2,step/2,p.detail);
      diamond(tile,x,y,8,p.line);
      diamond(tile,x+step/2,y+step/2,4,p.line);
      line(tile,x-5,y,x+5,y,p.line);
      line(tile,x,y-5,x,y+5,p.line);
      diamond(tile,x,y,2,p.accent);
      pixel(tile,x+step/2,y+step/2,p.accent);
    }
  }
}

static void starry_night(Tile tile, Palette p)
{
  static const Point constellation[] = {{2,26},{15,16},{25,21},{32,7},{40,12}};
  static const Point stars[] = {{15,16},{25,21},{32,7},{78,15},{58,34},{11,64},{41,59},{79,84},{33,88}};
  for (int i = 1; i < SDL_arraysize(constellation); i++)
    line(tile,constellation[i-1].x,constellation[i-1].y,constellation[i].x,constellation[i].y,p.detail);
  for (int i = 0; i < SDL_arraysize(stars); i++) {
    int x=stars[i].x, y=stars[i].y, r=i%3 ? 2 : 3;
    line(tile,x-r,y,x+r,y,p.line);
    line(tile,x,y-r-1,x,y+r+1,p.line);
    pixel(tile,x,y,p.accent);
  }
  for (int y = -8; y <= 8; y++) {
    for (int x = -8; x <= 8; x++)
      if (x*x+y*y <= 64 && (x-4)*(x-4)+(y+3)*(y+3) > 56) pixel(tile,72+x,52+y,p.accent);
  }
  for (int y = 4; y < TILE; y += 13)
    for (int x = (y%11)+2; x < TILE; x += 17) pixel(tile,x,y,p.detail);
}

static void make_tile(Tile tile, int style)
{
  Palette p = palettes[style];
  /* A small grain breaks up the flat colour between the printed motifs. */
  uint32_t seed = 8379;
  for (int y = 0; y < TILE; y++) {
    for (int x = 0; x < TILE; x++) {
      seed = seed*1664525u + 1013904223u;
      int grain = (int)((seed >> 27)%9) - 4;
      tile[y][x] = (uint32_t)((int)p.background + grain*0x010101);
    }
  }
  switch (style) {
  case BORDER_HENHOUSE: henhouse(tile,p); break;
  case BORDER_ORCHARD: orchard(tile,p); break;
  case BORDER_WHEAT: wheat(tile,p); break;
  case BORDER_TILES: blue_tiles(tile,p); break;
  case BORDER_STARS: starry_night(tile,p); break;
  }
}

void border_draw(SDL_Renderer *renderer, int style, SDL_FRect picture, int width, int height)
{
  SDL_SetRenderDrawColor(renderer,0,0,0,255);
  SDL_RenderClear(renderer);
  if (style <= BORDER_BLACK || style >= BORDER_COUNT ||
      (picture.w >= width-0.5f && picture.h >= height-0.5f)) return;

  static SDL_Texture *texture;
  static int cached_style;
  if (!texture || cached_style != style) {
    SDL_DestroyTexture(texture);
    texture = SDL_CreateTexture(renderer,SDL_PIXELFORMAT_XRGB8888,SDL_TEXTUREACCESS_STATIC,TILE,TILE);
    if (!texture) return;
    Tile tile;
    make_tile(tile,style);
    SDL_UpdateTexture(texture,NULL,tile,sizeof tile[0]);
    SDL_SetTextureScaleMode(texture,SDL_SCALEMODE_NEAREST);
    cached_style = style;
  }
  SDL_FRect screen = {0,0,width,height};
  SDL_RenderTextureTiled(renderer,texture,NULL,SDL_max(1.0f,height/480.0f),&screen);
}
