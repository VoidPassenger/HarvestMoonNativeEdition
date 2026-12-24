/* textbox.h — the game's own text box, drawn by the host (textbox.c):
 * the frame, the letters in the game's font coming one by one with the
 * game's letter sound. Used when someone the game does not know about
 * talks: the wife's offer (wife.c), the Goddess (goddess.c). */
#pragma once
#include <stdbool.h>

#include "host.h"

enum { TEXTBOX_LINES = 3, TEXTBOX_COLUMNS = 27 };   /* what fits in the box */
enum { TEXTBOX_BYTES = 64 };                         /* a line's room: its 27 letters, or 13 in Japanese */

/* Prefer the Japanese ROM's text, then the selected language, then English. */
const char *textbox_words(const char *english);
/* The same for English written over `n` lines (looked up joined by single
 * spaces): shown[i], the lines themselves, or their translation wrapped into
 * `room` ("" a line it leaves empty). */
void textbox_lines(const char *const *english, int n, const char **shown, char (*room)[TEXTBOX_BYTES]);
const char *textbox_translated_lines(const char *const *english, int n);   /* NULL: none */
/* `text` wrapped into lines of the box's width, at most `most`: English at
 * its spaces; Japanese between any two of its letters, but no line starts
 * with 、。！？ー… or a small kana, nor ends with 『, a sentence starts a
 * new line unless it fits on what is left, and one that would run onto the
 * next line goes down whole from a 、 when it can. '\n' ends a line and
 * '\f' a page. Returns the lines written. */
int textbox_wrap(const char *text, char (*lines)[TEXTBOX_BYTES], int most);
/* x (of the 256 columns) of choice i of a row of them on the third line,
 * as the game's: the first at the second column, two columns between each;
 * `english`, the choices before textbox_words */
int textbox_choice_x(const char *const *english, int i);

/* the box, 240 x 64 at (8, 151) of the 256 columns that start at `ox` */
void textbox_frame(int ox);
void textbox_frame_at(int ox,int top);
void textbox_frame_sized(int ox, int top, int height);
/* text at (x, y), at most *left letters of it (*left goes down by those drawn) */
void textbox_text(int x, int y, const char *s, int *left);
/* one of the box's three lines (0-2) */
void textbox_line(int ox, int line, const char *s, int *left);
/* the arrow the game blinks in the corner when there is more to read */
void textbox_more(int ox, unsigned frame);
int textbox_letters(const char *s);

/* The printer: one letter every 4 frames, every frame while A or B is held
 * (or with fast text on), each with the letter sound. Returns true once
 * `total` letters are shown. */
typedef struct { int shown, tick; } TextboxPrinter;
bool textbox_print(TextboxPrinter *p, int total, const UiInput *in);

/* A talk: up to 6 pages of up to 3 lines, each line as the box shows it
 * (no wrapping is done; TEXTBOX_COLUMNS letters at most). A turns the page
 * once it is all printed; after the last page the talk is over. */
typedef struct {
  const char *lines[6][TEXTBOX_LINES];
  int pages, page;
  TextboxPrinter printer;
  unsigned frame;
} TextboxTalk;
bool textbox_offer(const char *intro, const char *question, void (*answered)(int));
enum { TEXTBOX_SWATCHES = 6, TEXTBOX_MAX_COLORS = 36 };
bool textbox_three_choices(const char *first, const char *second, const char *third, void (*answered)(int));
bool textbox_choice(const char *title, const char *first, const char *second, void (*answered)(int));
bool textbox_medicine(unsigned price,unsigned owned,void (*answered)(int));
bool textbox_colors(const char *title, const char *const *names, const uint32_t *colors, int count,
                    const char *confirmation, void (*answered)(int));
void textbox_reply(const char *words);
void textbox_talk_open(TextboxTalk *t);
bool textbox_talk_update(TextboxTalk *t, const UiInput *in);   /* true: over */
void textbox_talk_draw(TextboxTalk *t, uint32_t *dst, int w);
