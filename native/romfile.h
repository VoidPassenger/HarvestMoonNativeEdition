#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Returns malloc-owned, headerless ROM bytes. */
uint8_t *romfile_read(const char *path, uint32_t *size, bool *zipped);
