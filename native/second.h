/* The Android secondary display, used for the live inventory and menus. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

int android_tv_capabilities(void);
bool android_tv_remote_named(const char *name);
void second_init(void);
void second_apply(void);       /* g_cfg.second_screen changed */
enum { SECOND_LIVE_WIDTH = 256, SECOND_HEIGHT = 224, SECOND_MAX_WIDTH = 720 };
typedef enum { SECOND_DOWN, SECOND_MOVE, SECOND_UP, SECOND_CANCEL } SecondPhase;
typedef struct { SecondPhase phase; int id, x, y; } SecondTouch;
void second_frame(bool accept_touch);  /* draws the live inventory */
void second_present(const uint32_t *pixels, int width);
int second_menu_width(void);
bool second_take_touch(SecondTouch *touch);
void second_clear_touches(void);
bool second_shown(void);
bool second_available(void);   /* the device has another screen (the option shows only then) */
/* tests (HM_SECOND_SHOT): the picture it would show */
void second_render(uint32_t *dst);
