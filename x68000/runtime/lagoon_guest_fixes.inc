/* Corrections applied to the loaded game in guest RAM, not to the disks.
 *
 * The X68000 game boots from each player's User Disk, which setup copies from
 * the System disk together with the event scripts and LAGOON.X. Editing the
 * disks would change the RetroRecomp source identity (and so the save folder
 * RecompLauncher backs up) and leave existing User Disks unchanged. Instead,
 * both corrections below are made after the game is in memory, each one only
 * when the exact expected bytes are present, so anything unexpected is left
 * alone and existing saves and quick states keep working.
 *
 * Setup's opening-route RAM comparison against the unmodified player checks
 * the host, so it runs with --lagoon-no-guest-fixes (lagoon_guest_fixes_off). */

static bool lagoon_guest_fixes_off;

/* 1. Text: four unclear passages in nleseul's English 0.9b event scripts.
 * Every replacement has exactly the original length and keeps each line's NUL
 * terminator and control bytes, so script offsets, jumps and the interpreter
 * state are unchanged. A passage is only rewritten when its complete original
 * text, including neighbouring lines, is present. Check these against the real
 * scripts with: x68000/tools/lagoon_script.py --inputs <disks> check-fixes */

#define LAGOON_TEXT_FIX(file, before, after) \
    { file, before, after, sizeof(before) - 1 }

static const struct {
    const char *file, *before, *after;
    size_t length;
} lagoon_text_fixes[] = {
    /* Voloh: a stray "Mark" broke the list of the three castles. */
    LAGOON_TEXT_FIX("ELF02",
        "pLagoon Castle is home\0pto the King; Mark\0pPhilips Castle is home\0",
        "pLagoon Castle is home\0pto the King;     \0pPhilips Castle is home\0"),
    /* Gnome village: the hero's home town is Atland everywhere else. */
    LAGOON_TEXT_FIX("GNOME02",
        "pMonsters showed up\0pin Altand, and\0pthey've captured\0",
        "pMonsters showed up\0pin Atland, and\0pthey've captured\0"),
    /* Gnome cave: "ascend the into the heavens". */
    LAGOON_TEXT_FIX("GNOME06",
        "pwill be able to\0pascend the into the\0pheavens.\0",
        "pwill be able to\0pascend into the    \0pheavens.\0"),
    /* Mayor: the patch called the money "this small sum, should help you
     * prepare yourself" and never said to buy gear; the script hands over
     * the letter and 350 gold, not equipment. Also drops the stray brackets
     * in "[letter to Prince / Phil]ips". */
    LAGOON_TEXT_FIX("ATLAND00",
        "poffer you, but this\0p[letter to Prince\0pPhil]ips, and this\0"
        "psmall sum, should\0phelp you prepare\0pyourself for the\0",
        "poffer you, but this\0pletter to Prince \0pPhilips, and this \0"
        "pgold. Buy a sword\0parmor and shield\0pwith it for your\0"),
    /* Giles: "with this" meant the Potion, which the rescue no longer takes. */
    LAGOON_TEXT_FIX("GOLD03",
        "pable to return to\0ptown with this.\0",
        "pable to return to\0ptown on my own.\0"),
};

/* The loaded event script sits in the program's work area; measured at
 * LAGOON_BASE+$202E. Search a bounded window rather than trusting one address. */
#define LAGOON_TEXT_WINDOW 0x10000u

static void lagoon_fix_text(uint8_t *ram) {
    for (size_t i = 0; i < sizeof lagoon_text_fixes / sizeof *lagoon_text_fixes; ++i) {
        const char *before = lagoon_text_fixes[i].before, *after = lagoon_text_fixes[i].after;
        size_t length = lagoon_text_fixes[i].length;
        for (size_t at = 0; at + length <= LAGOON_TEXT_WINDOW; ++at) {
            if (lagoon_byte(ram, (int)at) != (uint8_t)before[0]) continue;
            size_t n = 1;
            while (n < length && lagoon_byte(ram, (int)(at + n)) == (uint8_t)before[n]) ++n;
            if (n != length) continue;
            for (n = 0; n < length; ++n)
                ram[(LAGOON_BASE + at + n) ^ 1] = (uint8_t)after[n]; /* host word order */
            at += length - 1;
        }
    }
}

/* 2. Sword: the original X68000 sword contact.
 * The expedition build hooks the sword contact test at $F33A with a jump to
 * an extended-reach routine (x68000/tools/lagoon_qol.py "sword": 38-pixel tip
 * and four pixels of lateral cleave). That reach suits the SNES port's swing,
 * but the original X68000 swing doesn't need it and players found the
 * extended hitbox wrong, e.g. against walls. Restore the original six bytes
 * (tst.w d0 / bne.w $EFE0) so contact is exactly the original game's. The
 * routine left behind is unreachable; nothing else in it changes. */
#define LAGOON_SWORD_SITE 0xF33A

static void lagoon_original_sword(uint8_t *ram) {
    /* Patched: jmp.l <routine> (4EF9 + address), followed by the original
     * dbra d6 at $F340. Only rewrite exactly that. */
    if (lagoon_word(ram, LAGOON_SWORD_SITE) != 0x4ef9 ||
        lagoon_word(ram, LAGOON_SWORD_SITE + 6) != 0x51ce ||
        lagoon_word(ram, LAGOON_SWORD_SITE + 8) != 0xffe4) return;
    static const uint8_t original[6] = {0x4a, 0x40, 0x66, 0x00, 0xfc, 0xa2};
    for (int n = 0; n < 6; ++n)
        ram[(LAGOON_BASE + LAGOON_SWORD_SITE + n) ^ 1] = original[n]; /* host word order */
}

/* 3. Giles leaves after the potion-free rescue.
 * The rescue (GOLD03 +$12A) sets event flag 1 bit 0, which is saved; the
 * room's own init skips spawning Giles once it is set, so the original game
 * only removes him when the room reloads and he sat on until then. Once the
 * thank-you dialogue has closed, move his live actor far outside the room,
 * as the next room load would leave things. The actor list ($402E, 16-byte
 * entries) ends at the first entry with x and y both 0 and other tables are
 * indexed by slot, so the entry is neither zeroed nor removed. */
#define LAGOON_SCRIPT 0x202E
#define LAGOON_ACTORS 0x402E

static void lagoon_put_word(uint8_t *ram, int offset, unsigned value) {
    ram[(LAGOON_BASE + offset) ^ 1] = (uint8_t)(value >> 8);       /* host word order */
    ram[(LAGOON_BASE + offset + 1) ^ 1] = (uint8_t)value;
}

static void lagoon_giles_leaves(uint8_t *ram) {
    static const uint8_t potion_free[] = {0x1c, 0x00, 0x23, 0x00, 0x0a, 0x01, 0x01, 0x01, 0xf6};
    static const uint8_t thanks_jump[] = {0x10, 0x01, 0x2a};
    for (int n = 0; n < (int)sizeof potion_free; ++n)
        if (lagoon_byte(ram, LAGOON_SCRIPT + 0x3c + n) != potion_free[n]) return;
    for (int n = 0; n < (int)sizeof thanks_jump; ++n)
        if (lagoon_byte(ram, LAGOON_SCRIPT + 0x45 + n) != thanks_jump[n]) return;
    if (!(lagoon_byte(ram, 0x4cae + 1) & 1) || lagoon_byte(ram, 0x4d2f)) return;
    for (int slot = 1; slot < 32; ++slot) {
        const int actor = LAGOON_ACTORS + slot * 16;
        if (!lagoon_word(ram, actor) && !lagoon_word(ram, actor + 2)) return;
        if (lagoon_word(ram, actor + 4) != 0x3e || lagoon_byte(ram, actor + 6) != 0x10 ||
            lagoon_byte(ram, actor + 7) != 3) continue;
        lagoon_put_word(ram, actor, 0x7f00);
        lagoon_put_word(ram, actor + 2, 0x7f00);
    }
}

static void lagoon_guest_fixes(void) {
    if (lagoon_guest_fixes_off || (input_frame & 7)) return; /* Scripts load over several frames. */
    uint8_t *ram = (uint8_t *)core.get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if (!ram || core.get_memory_size(RETRO_MEMORY_SYSTEM_RAM) < LAGOON_BASE + LAGOON_TEXT_WINDOW) return;
    /* Only the loaded game program, never the logo/prologue loaders. */
    if (lagoon_word(ram, 0) != 0x6100 || lagoon_word(ram, 2) != 0x5efe ||
        lagoon_word(ram, 4) != 0x6100 || lagoon_word(ram, 6) != 0x5bd4) return;
    lagoon_original_sword(ram);
    lagoon_fix_text(ram);
    lagoon_giles_leaves(ram);
}
