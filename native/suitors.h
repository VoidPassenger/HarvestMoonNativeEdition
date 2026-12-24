/* suitors.h — the men of the town who can be courted (an improvement, off
 * by default): their hearts, gifts and lines. suitors.c. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "host.h"

void suitors_frame(void);                    /* the end of every frame: on or off, a new day */
void suitors_reset(void);                    /* a new game, a reset, another ROM */
typedef struct SaveLoadInfo SaveLoadInfo;
void suitors_saveload(SaveLoadInfo *i);      /* their part of a save state (native/mods.c) */
void suitors_state_loaded(bool kept);        /* a state was loaded; kept: it had their part */
uint16_t suitors_pad(uint16_t pad);          /* the buttons the game is given: A in front of him talks */
bool suitors_dialog_wanted(void);            /* he was just spoken to */
void suitors_dialog_open(void);
unsigned suitors_dialog_controls(void);
bool suitors_dialog_update(const UiInput *in);   /* true: the talk is over */
void suitors_dialog_draw(uint32_t *dst, int w);

/* for the pause menu's second page of hearts (pause.c) */
int suitors_count(void);
bool suitors_milo_bound(void);
bool suitors_milo_available(void);
void suitors_milo_chat(void);
void suitors_milo_greeting(void);
void suitors_milo_gift(void);
int suitors_milo_object(int *x,int *y,int *dir,bool *wedding);
int suitors_who_in_slot(uint32_t at);         /* candidate index for an event slot, or -1 */
const char *suitors_name(int who);
int suitors_love(int who);                   /* 0-1000 */
uint32_t suitors_face(int who);              /* his head's tiles in the ROM */
bool suitors_is_husband(int who);
bool suitors_taken(void);                    /* engaged or married to one of them (goddess.c's proposal) */
