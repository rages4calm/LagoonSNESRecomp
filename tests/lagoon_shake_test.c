/* Screen shake off: exact-table guard, zero/restore on the loaded image and the
 * running copy, and refusal on anything but Lagoon (USA)'s quake table.
 * Usage: lagoon_shake_test <clean Lagoon (USA).sfc> */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/lagoon_shake.c"

const uint8 *g_rom;

static uint8_t *load(const char *path) {
  FILE *f = fopen(path, "rb");
  assert(f);
  uint8_t *rom = malloc(kRomSize);
  assert(rom && fread(rom, 1, kRomSize, f) == kRomSize && fgetc(f) == EOF);
  fclose(f);
  return rom;
}

int main(int argc, char **argv) {
  assert(argc == 2);
  uint8_t *source = load(argv[1]), *original = load(argv[1]), *running = malloc(kRomSize);
  assert(running);
  static const int16_t first[] = {-4, 8, -8, 8};
  for (unsigned i = 0; i < 4; ++i) assert((int16_t)(source[kTable + 2 * i] | source[kTable + 2 * i + 1] << 8) == first[i]);

  /* Default on: nothing changes. */
  assert(LagoonShake_On() && LagoonShake_OnRom(source, kRomSize));
  assert(!memcmp(source, original, kRomSize) && !LagoonShake_TableZeroed(source, kRomSize));

  /* Configured off before the game loads: the loaded image is zeroed and only the table. */
  LagoonShake_Set(0);
  memcpy(source, original, kRomSize);
  assert(LagoonShake_OnRom(source, kRomSize) && LagoonShake_TableZeroed(source, kRomSize));
  for (unsigned i = 0; i < kRomSize; ++i) if (i < kTable || i >= kTable + kTableBytes) assert(source[i] == original[i]);

  /* Live toggles keep the loaded image and the machine's copy in step. */
  memcpy(running, source, kRomSize);
  g_rom = running;
  LagoonShake_Set(1);
  assert(!memcmp(source, original, kRomSize) && !memcmp(running, original, kRomSize));
  LagoonShake_Set(0);
  assert(LagoonShake_TableZeroed(source, kRomSize) && LagoonShake_TableZeroed(running, kRomSize));
  LagoonShake_Set(0); /* repeated choice is a no-op */
  assert(LagoonShake_TableZeroed(running, kRomSize));
  LagoonShake_Set(1);
  assert(!memcmp(running, original, kRomSize));

  /* A different table (another version, a hack) is refused and never touched. */
  memcpy(source, original, kRomSize);
  source[kTable + 1] ^= 1;
  memcpy(running, source, kRomSize);
  assert(!LagoonShake_OnRom(source, kRomSize));
  g_rom = running;
  LagoonShake_Set(1);
  LagoonShake_Set(0);
  assert(source[kTable + 1] == (original[kTable + 1] ^ 1) && !LagoonShake_TableZeroed(running, kRomSize));
  assert(!LagoonShake_OnRom(source, kRomSize - 1) && !LagoonShake_OnRom(NULL, kRomSize));

  puts("PASS screen shake: exact 42-word table guard, off zeroes only $01:DE11..DE64, live toggles keep loaded and running images in step, other tables refused untouched");
  free(source); free(original); free(running);
  return 0;
}
