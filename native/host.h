/* host.h — what the launcher (launcher.c) asks of the program (main.c). */
#pragma once
#ifdef __ANDROID__
enum { MOBILE_MENU = 1 };
#else
enum { MOBILE_MENU = 0 };
#endif
#include <stdint.h>
uint32_t host_game_routine(void);
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

/* One frame of input for a menu. */
typedef struct {
  uint16_t pressed;          /* B_* newly pressed this frame (directions repeat when held) */
  uint16_t held;
  bool accept, back;         /* Enter / Space, Escape / Backspace (and the pad's A / B) */
  SDL_Scancode key;          /* a key pressed this frame (for setting the keys), or UNKNOWN */
  int pad_button;            /* a gamepad button pressed this frame, or -1 */
  int mouse_x, mouse_y;      /* on the menu's canvas; -1 when outside */
  bool mouse_moved, click, rclick;
  bool touch;                /* the pointer is a finger (a touch screen) */
  int wheel;                 /* + up, - down */
} UiInput;

void host_apply_video(void);           /* g_cfg's window size, full screen, vsync, picture */
void host_apply_sound(void);           /* g_cfg's volume */
void host_apply_language(void);
bool host_show_button_hints(void);
int host_gamepad_count(void);
const char *host_gamepad_name(int i);
int host_gamepad_current(void);        /* -1: none */
void host_gamepad_select(int i);
bool host_gamepad_down(SDL_GamepadButton b);
const char *host_gamepad_label(SDL_GamepadButton b);   /* "A", "Cross", "LB"... */
void host_rom_dialog(void);             /* the system's "open file" window */
void host_diary_dialog(bool restore);
typedef enum { PICK_IDLE, PICK_WAIT, PICK_ROM, PICK_ZIP, PICK_RESTORED } PickResult;
PickResult host_poll_file(char *out, size_t n);
bool host_running(void);               /* a game is going (not before the first Play) */
const char *host_rom(void);            /* the ROM being played, or "" */
enum { STATE_PREVIEW_W = 96, STATE_PREVIEW_H = 54 };
bool host_state_preview(int slot, uint32_t *pixels);
#include "romcode.h"
/* mod i alone, for the launcher's list of mods: its code and the
 * improvements, and the other mods in mods/ that change the same bytes */
typedef struct {
  int version;           /* the ROM to be played (HM_ROM_USA...; -1 not known) */
  bool fits;             /* the mod is for it */
  RomcodeReport code;     /* (only with the USA ROM) */
  int n;                 /* other mods that change some of the same bytes */
  int with[8];           /* which (modpack_get) */
} ModReport;
bool host_mod_report(int i, ModReport *rep);
bool host_state_info(int slot, char *when, size_t n);
void host_toast(const char *text);
void host_text_sound(void);         /* the game's text-letter sound (menus drawn by the host) */
