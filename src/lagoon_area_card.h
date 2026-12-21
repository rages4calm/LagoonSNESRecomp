#ifndef LAGOON_AREA_CARD_H
#define LAGOON_AREA_CARD_H
#include <stddef.h>
#include <stdint.h>
/* The original area-name card ("Gold Cave" on black) is drawn while the
 * loader flag $100E is still set. Widescreen's transition hold treats every
 * lit loader field after the outgoing fade as an incoherent register bounce
 * and paints it black, which hid the card. This recognises the card from the
 * game's own 256x224 picture: lit, black everywhere except one short, roughly
 * centred band of at most three colours. A match is shown exactly as the
 * original 4:3 picture shows it, so a false match cannot invent content. */
int LagoonAreaCard_Identify(const uint8_t *native,size_t pitch);
#endif
