/* ZIP reader: miniz 3.1.2 (see vendor/miniz/LICENSE). */
#include "romfile.h"
#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#define MINIZ_NO_ARCHIVE_WRITING_APIS
#define MINIZ_NO_DEFLATE_APIS
#define MINIZ_NO_STDIO
#include "vendor/miniz/miniz.c"

enum { MAX_ROM = 8 << 20, MAX_ARCHIVE = 64 << 20 };

static bool strip_header(uint8_t *data, size_t *size)
{
  size_t skip = *size % 1024 == 512 ? 512 : 0;
  if (*size < 0x8000 + skip || *size - skip > MAX_ROM) return false;
  *size -= skip;
  if (skip) memmove(data, data + skip, *size);
  return true;
}

static uint8_t *unpack(const void *data, size_t size, uint32_t *out)
{
  mz_zip_archive zip = {0};
  if (!mz_zip_reader_init_mem(&zip, data, size, 0)) return NULL;
  size_t budget = MAX_ARCHIVE;
  unsigned count = mz_zip_reader_get_num_files(&zip);
  uint8_t *rom = NULL;
  for (unsigned i = 0; count <= 4096 && i < count; i++) {
    mz_zip_archive_file_stat entry;
    if (!mz_zip_reader_file_stat(&zip, i, &entry) || !entry.m_is_supported ||
        entry.m_is_directory || entry.m_uncomp_size > MAX_ROM + 512 ||
        entry.m_uncomp_size < 0x8000) continue;
    const char *ext = strrchr(entry.m_filename, '.');
    if (!ext || (SDL_strcasecmp(ext, ".sfc") && SDL_strcasecmp(ext, ".smc"))) continue;
    size_t n = (size_t)entry.m_uncomp_size;
    if (n > budget) break;
    budget -= n;
    rom = malloc(n);
    if (!rom) break;
    if (mz_zip_reader_extract_to_mem(&zip, i, rom, n, 0) && strip_header(rom, &n) &&
        (!memcmp(rom + 0x7fc0, "HARVEST MOON", 12) || mz_crc32(0,rom,n)==0xD10C3CFAu)) {
      *out = (uint32_t)n;
      break;
    }
    free(rom);
    rom = NULL;
  }
  mz_zip_reader_end(&zip);
  return rom;
}

uint8_t *romfile_read(const char *path, uint32_t *size, bool *zipped)
{
  *size = 0;
  if (zipped) *zipped = false;
  SDL_IOStream *io = SDL_IOFromFile(path, "rb");
  if (!io) return NULL;
  Sint64 length = SDL_GetIOSize(io);
  size_t used = 0, capacity = length > 0 && length <= MAX_ARCHIVE ? (size_t)length : 65536;
  uint8_t *bytes = length <= MAX_ARCHIVE ? malloc(capacity) : NULL;
  while (bytes) {
    size_t count = SDL_ReadIO(io, bytes + used, capacity - used);
    used += count;
    if (!count) {
      if (SDL_GetIOStatus(io) != SDL_IO_STATUS_EOF) { free(bytes); bytes = NULL; }
      break;
    }
    if (used < capacity) continue;
    if (length > 0) break;
    size_t next = SDL_min(capacity * 2, MAX_ARCHIVE + 1);
    uint8_t *larger = next > capacity ? realloc(bytes, next) : NULL;
    if (!larger) { free(bytes); bytes = NULL; break; }
    bytes = larger;
    capacity = next;
  }
  SDL_CloseIO(io);
  if (!bytes) return NULL;
  if (used >= 4 && (!memcmp(bytes, "PK\003\004", 4) || !memcmp(bytes, "PK\005\006", 4))) {
    if (zipped) *zipped = true;
    uint8_t *rom = unpack(bytes, used, size);
    free(bytes);
    return rom;
  }
  if (!strip_header(bytes, &used)) { free(bytes); return NULL; }
  *size = (uint32_t)used;
  return bytes;
}
