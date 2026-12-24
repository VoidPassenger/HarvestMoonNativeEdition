/* One read-only request per launch. The worker publishes an immutable
 * release and only the main thread handles reminders and user input. */
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef struct {
  char version[32], name[192], notes[16384], url[256];
} Release;

void update_check_start(void);
const Release *update_latest(void);
bool update_prompt_due(void);
void update_dismiss(void);
void update_notes(const Release *r,const char *lang,char *out,size_t capacity);
