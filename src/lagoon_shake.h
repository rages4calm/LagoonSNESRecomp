#pragma once
/* Optional "screen shake off" (Options -> Display, [Lagoon] ScreenShake).
 * Contributed idea and table by gabbycat4 (github.com/gabbycat4/LagoonSNESRecomp).
 *
 * The boss quake ($01:DDAD) copies 42 words from the ROM table at $01:DE11
 * (-4,+8,-8,+8 ... +1) into the vertical scroll/sprite offsets $90/$92. Off =
 * that table reads as zeros: the quake still starts, plays its sound and runs
 * its 42 steps; only the picture stays still. No other code reads the table,
 * and both the native blocks and the interpreter read it from the live image,
 * so no game logic, timing or save data changes. */
#include <stddef.h>
#include <stdint.h>
/* After every source check of the original image: remember the authentic
 * table (refused unless it matches exactly), then apply the current choice. */
int LagoonShake_OnRom(uint8_t *rom, size_t size);
/* Host/main thread with the game paused: on = original quake, off = still
 * picture. Applies to the running image at once when it is known. */
void LagoonShake_Set(int on);
int LagoonShake_On(void);
/* 1 when the quake table in this image is all zeros (shake off). */
int LagoonShake_TableZeroed(const uint8_t *rom, size_t size);
