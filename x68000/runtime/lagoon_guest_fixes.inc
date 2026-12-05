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
     * dbra d6 at $F340. Only rewrite exactly that. The disk program carries
     * a relocation for that address at $F33C. Runtimes before 0.6.4 could
     * restore the bytes before the loader had relocated the program, which
     * then added the load address to "6600 FCA2" as well; repair exactly
     * that state too (tst.w d0 followed by the relocated branch). */
    const uint32_t shifted = 0x6600fca2u + LAGOON_BASE;
    /* The jump's own address must already be relocated (above the load
     * address); relocation visits each site once, so restoring is then safe. */
    const bool jump = lagoon_word(ram, LAGOON_SWORD_SITE) == 0x4ef9 &&
        (((uint32_t)lagoon_word(ram, LAGOON_SWORD_SITE + 2) << 16) | lagoon_word(ram, LAGOON_SWORD_SITE + 4)) > LAGOON_BASE;
    const bool corrupted = lagoon_word(ram, LAGOON_SWORD_SITE) == 0x4a40 &&
        lagoon_word(ram, LAGOON_SWORD_SITE + 2) == (shifted >> 16) &&
        lagoon_word(ram, LAGOON_SWORD_SITE + 4) == (shifted & 0xffff);
    if (!(jump || corrupted) ||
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

/* 4. Small guest routines: walking into thin trigger bands, the optional
 * minimum sword damage and the optional EXP/gold multiplier.
 *
 * They live in the expedition's extended-reach sword routine, which is
 * unreachable once fix 2 restores $F33A (244 bytes at $29324). That space is
 * only reused when it still holds exactly that dead routine or one of these
 * routines, and only after $F33A is the original. Each hook site is changed
 * only from its exact original bytes, and put back to them exactly when its
 * option returns to the default, so default play runs the original code at
 * every optional site. The disks and LAGOON.X are never changed.
 *
 * Walking: the player's actor test ($F308) checks only the single line one
 * step ahead, and an actor in the way stops the step before the terrain
 * test that notices exits. With the expedition's three-pixel step (the
 * original is two) Nassel can stop where the next three pixels touch an
 * actor although one or two more pixels would reach an exit, e.g. at y=71
 * below Samson's open door, where he then stalls for good. When the
 * three-pixel step is blocked, the hook tries two and then one pixel and
 * walks the first that is free; only when all three are blocked is the
 * original result used. A wrapper around the player's movement ($11BA2)
 * puts the step back to three before the frame goes on.
 *
 * Minimum damage: the sword does attack - defense ($F062, and $111EE for
 * multi-part enemies) and a random share of it ($F26E); either result <= 0
 * was a clink with no damage. With the option on both become 1 and the hit
 * continues down the normal damage path. Records with a sentinel defense of
 * $1000 or more (boss forms and parts that are meant to be beaten another
 * way, and the shared unused record) still clink exactly as before. Magic
 * keeps its own rules: its zero floor ($F0E2) is also how element immunity
 * (affinity -128) works, so flooring it would break those immunities.
 *
 * Rewards: the program on the disk already carries 2x EXP and gold in the
 * enemy records (build_retrorecomp.py scale_combat_rewards). With a higher
 * rate the two award sites ($F214/$F21E after a sword kill, $11292/$1129C
 * after a magic kill) scale the record's 2x value by rate/2, saturating at
 * $FFFF as the disk patch does. */
#define LAGOON_SPARE 0x29324
#define LAGOON_SPARE_SIZE 0xF4

int lagoon_load_min_damage(void);
int lagoon_load_reward_rate(void);
static bool lagoon_min_damage;
static bool lagoon_instant_text;   /* Text speed: Instant */
static int lagoon_reward_rate = 2;

enum { LAGOON_R_STEP = 0, LAGOON_R_WRAP = 0x56, LAGOON_R_DAMAGE = 0x78, LAGOON_R_PART = 0x8E,
       LAGOON_R_FLOOR = 0xA4, LAGOON_R_EXP = 0xB8, LAGOON_R_GOLD = 0xC4, LAGOON_R_SCALE = 0xD0,
       LAGOON_R_END = 0xE6,
       LAGOON_R_FLAG = 0xF2 /* guest-written: a smaller step is in use this frame */ };

typedef struct { uint8_t b[LAGOON_SPARE_SIZE]; int n; } lagoon_code;

static void lagoon_w(lagoon_code *c, unsigned word) { c->b[c->n++] = (uint8_t)(word >> 8); c->b[c->n++] = (uint8_t)word; }
static void lagoon_l(lagoon_code *c, uint32_t value) { lagoon_w(c, value >> 16); lagoon_w(c, value & 0xffff); }

static void lagoon_build_routines(lagoon_code *c, int rate) {
    const uint32_t base = LAGOON_BASE;
    c->n = 0;
    memset(c->b, 0, sizeof c->b);
    const uint32_t f308 = base + 0xf308, flag = base + LAGOON_SPARE + LAGOON_R_FLAG;
    /* step: the original test; if blocked at step 3, try 2 and then 1. */
    lagoon_w(c, 0x4eb9); lagoon_l(c, f308);                      /* jsr actor test */
    lagoon_w(c, 0xb2fc); lagoon_w(c, 0x0000); lagoon_w(c, 0x6736); /* cmpa.w #0,a1; beq.s result */
    lagoon_w(c, 0x0c28); lagoon_w(c, 0x0003); lagoon_w(c, 0x000d); /* cmpi.b #3,13(a0) */
    lagoon_w(c, 0x662e); lagoon_w(c, 0x2f09);                     /* bne.s result; save a1 */
    for (int step = 2; step >= 1; --step) {
        lagoon_w(c, 0x117c); lagoon_w(c, (unsigned)step); lagoon_w(c, 0x000d); /* move.b #step,13(a0) */
        lagoon_w(c, 0x4eb9); lagoon_l(c, f308);
        lagoon_w(c, 0xb2fc); lagoon_w(c, 0x0000);
        lagoon_w(c, step == 2 ? 0x6720 : 0x670e);                 /* beq.s smaller */
    }
    lagoon_w(c, 0x117c); lagoon_w(c, 0x0003); lagoon_w(c, 0x000d); /* all blocked: step 3 */
    lagoon_w(c, 0x225f);                                          /* original result */
    lagoon_w(c, 0xb2fc); lagoon_w(c, 0x0000); lagoon_w(c, 0x4e75); /* result: cmpa.w #0,a1; rts */
    lagoon_w(c, 0x588f); lagoon_w(c, 0x50f9); lagoon_l(c, flag);  /* smaller: drop a1; st flag */
    lagoon_w(c, 0xb2fc); lagoon_w(c, 0x0000); lagoon_w(c, 0x4e75);
    /* wrap: the player's movement, then step 3 again if a smaller one was used. */
    lagoon_w(c, 0x2f00); lagoon_w(c, 0x4eb9); lagoon_l(c, base + 0x11bc8); /* save d0; movement */
    lagoon_w(c, 0x4a39); lagoon_l(c, flag); lagoon_w(c, 0x670e);  /* tst.b flag; beq.s done */
    lagoon_w(c, 0x13fc); lagoon_w(c, 0x0003); lagoon_l(c, base + 0x402e + 13); /* player step = 3 */
    lagoon_w(c, 0x4239); lagoon_l(c, flag);                       /* clr.b flag */
    lagoon_w(c, 0x201f); lagoon_w(c, 0x4e75);                     /* done: restore d0; rts */
    /* damage / part damage: attack - defense; a sentinel defense keeps the
     * clink (returns 0); otherwise at least 1, then the random share, at
     * least 1. The caller's original ble/bra test the returned flags. */
    for (int part = 0; part < 2; ++part) {
        lagoon_w(c, 0x3039); lagoon_l(c, base + 0x4d08);          /* move.w attack,d0 */
        lagoon_w(c, part ? 0x906a : 0x906b); lagoon_w(c, part ? 0x0006 : 0x0010); /* sub.w defense,d0 */
        lagoon_w(c, part ? 0x6e0c : 0x6e22);                      /* bgt.s roll */
        lagoon_w(c, part ? 0x0c6a : 0x0c6b); lagoon_w(c, 0x1000); lagoon_w(c, part ? 0x0006 : 0x0010);
        lagoon_w(c, part ? 0x6412 : 0x6428);                      /* bcc.s zero (sentinel) */
        lagoon_w(c, part ? 0x4e71 : 0x6016);                      /* bra.s one / fall through */
    }
    lagoon_w(c, 0x7001);                                          /* one: moveq #1,d0 */
    lagoon_w(c, 0x4eb9); lagoon_l(c, base + 0xf26e);              /* roll: random share */
    lagoon_w(c, 0x4a40); lagoon_w(c, 0x6e02); lagoon_w(c, 0x7001); lagoon_w(c, 0x4e75);
    lagoon_w(c, 0x7000); lagoon_w(c, 0x4e75);                     /* zero: moveq #0,d0; rts */
    /* EXP / gold: record value (already 2x) * rate / 2, saturated at $FFFF. */
    lagoon_w(c, 0x302b); lagoon_w(c, 0x0012); lagoon_w(c, 0x6112); /* move.w 18(a3),d0; bsr.s scale */
    lagoon_w(c, 0x4ef9); lagoon_l(c, base + 0x1120);              /* original EXP award */
    lagoon_w(c, 0x302b); lagoon_w(c, 0x0014); lagoon_w(c, 0x6106); /* move.w 20(a3),d0; bsr.s scale */
    lagoon_w(c, 0x4ef9); lagoon_l(c, base + 0x10e6);              /* original gold award */
    lagoon_w(c, 0xc0fc); lagoon_w(c, (unsigned)rate);             /* scale: mulu.w #rate,d0 */
    lagoon_w(c, 0xe288);                                          /* lsr.l #1,d0 */
    lagoon_w(c, 0xb0bc); lagoon_l(c, 0xffff);                     /* cmp.l #$FFFF,d0 */
    lagoon_w(c, 0x6306);                                          /* bls.s done */
    lagoon_w(c, 0x203c); lagoon_l(c, 0xffff);                     /* move.l #$FFFF,d0 */
    lagoon_w(c, 0x4e75);
}

static bool lagoon_ram_equal(const uint8_t *ram, int offset, const uint8_t *bytes, int n) {
    for (int i = 0; i < n; ++i)
        if (lagoon_byte(ram, offset + i) != bytes[i]) return false;
    return true;
}

static void lagoon_ram_write(uint8_t *ram, int offset, const uint8_t *bytes, int n) {
    for (int i = 0; i < n; ++i)
        ram[(LAGOON_BASE + offset + i) ^ 1] = bytes[i]; /* host word order */
}

/* Hook site: switch between its exact original bytes and the hook. */
static void lagoon_hook_site(uint8_t *ram, int site, const lagoon_code *original, const lagoon_code *hook, bool on) {
    const lagoon_code *from = on ? original : hook, *to = on ? hook : original;
    if (lagoon_ram_equal(ram, site, from->b, from->n)) lagoon_ram_write(ram, site, to->b, to->n);
}

/* Every glyph is copied to text VRAM by $A80C before its call at $A836
 * to $A868. This common routine handles ordinary delays, animated glyphs,
 * and the expedition's $A896 delay hook. Returning here bypasses ALL three
 * without changing drawing, script execution, or the separate page/key wait.
 * Do not patch only $A8EE/$A9AC: whole branches bypass those tests.
 * This hook is independent of the sword/spare-block hooks. */
static void lagoon_text_timing(uint8_t *ram) {
    const uint32_t base = LAGOON_BASE;
    lagoon_code o, h;
    /* Undo the partial Instant patches from 0.6.7 states first. */
    static const struct { int site; unsigned original, hook, disp; bool wide; } instant[] = {
        {0xa8ee, 0x6700, 0x6000, 0x00b0, true}, {0xa9ac, 0x673c, 0x603c, 0, false}};
    for (int i = 0; i < 2; ++i) {
        o.n = h.n = 0;
        lagoon_w(&o, 0x4a39); lagoon_l(&o, base + 0x16175); lagoon_w(&o, instant[i].original);
        lagoon_w(&h, 0x4a39); lagoon_l(&h, base + 0x16175); lagoon_w(&h, instant[i].hook);
        if (instant[i].wide) { lagoon_w(&o, instant[i].disp); lagoon_w(&h, instant[i].disp); }
        lagoon_hook_site(ram, instant[i].site, &o, &h, false);
    }
    o.n = h.n = 0;
    lagoon_w(&o, 0x4a39); lagoon_l(&o, base + 0x16127);
    lagoon_w(&h, 0x4e75); lagoon_w(&h, 0x4e71); lagoon_w(&h, 0x4e71);
    lagoon_hook_site(ram, 0xa868, &o, &h, lagoon_instant_text);
}

/* Successful modal-resource delivery still used the stock 41-VSync hold.
 * Shops start their music before this path returns to construct the window;
 * ordinary portraits use it too. Keep one VSync, all readiness checks, and
 * the separate retry wait at $60CA. Never shorten the story-script timers. */
static void lagoon_modal_timing(uint8_t *ram) {
    lagoon_code o, h;
    o.n = 0;
    lagoon_w(&o, 0x4a39); lagoon_l(&o, LAGOON_BASE + 0x71d1);
    lagoon_w(&o, 0x671e);
    lagoon_w(&o, 0x4a39); lagoon_l(&o, LAGOON_BASE + 0x71d2);
    lagoon_w(&o, 0x6704); lagoon_w(&o, 0x6100); lagoon_w(&o, 0xfea2);
    lagoon_w(&o, 0x6100); lagoon_w(&o, 0x345c);
    lagoon_w(&o, 0x6100); lagoon_w(&o, 0x0968);
    lagoon_w(&o, 0x6100); lagoon_w(&o, 0x3468);
    lagoon_w(&o, 0x4cdf); lagoon_w(&o, 0x7fff); lagoon_w(&o, 0x4e75);
    h = o; h.b[0x1e] = 0xfe; h.b[0x1f] = 0x80;
    lagoon_hook_site(ram, 0x60d8, &o, &h, true);
}

#ifdef LAGOON_ATLAS_PREVIEW
static uint32_t lagoon_stack_long(const uint8_t *ram, uint32_t address);
static unsigned lagoon_modal_wait_frames;
static void lagoon_observe_modal_wait(void) {
    uint32_t regs[18]; core.get_cpu(regs);
    const uint8_t *ram = core.get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    size_t size = core.get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
    uint32_t sp = regs[17];
    bool waiting = ram && !(sp & 1u) && sp < size && size - sp >= 12 &&
        regs[0] >= LAGOON_BASE + 0x5f76 && regs[0] <= LAGOON_BASE + 0x5f8a &&
        (lagoon_stack_long(ram, sp) == LAGOON_BASE + 0x60f8 ||
         (lagoon_stack_long(ram, sp) == LAGOON_BASE + 0x9566 &&
          lagoon_stack_long(ram, sp + 8) == LAGOON_BASE + 0x60f8));
    static unsigned run;
    if (waiting) { ++run; ++lagoon_modal_wait_frames; }
    else if (run) { fprintf(stderr, "[modal-wait] frames=%u end=%llu\n", run, (unsigned long long)input_frame); run = 0; }
}
#endif

static void lagoon_guest_routines(uint8_t *ram) {
    static const uint8_t dead[] = {0x4a, 0x40, 0x66, 0x00, 0x00, 0xea, 0x0c, 0x29, 0x00, 0x04, 0x00, 0x07,
                                   0x66, 0x00, 0x00, 0xda, 0x0c, 0x28, 0x00, 0x02, 0x00, 0x0e, 0x66, 0x00, 0x00, 0xd0};
    static const uint8_t sword_original[] = {0x4a, 0x40, 0x66, 0x00, 0xfc, 0xa2};
    const uint32_t base = LAGOON_BASE;
    /* The relocated "lea $402E.l,a1" at $F31E proves where the program sits. */
    if (!lagoon_ram_equal(ram, LAGOON_SWORD_SITE, sword_original, 6) ||
        lagoon_word(ram, 0xf31e) != 0x43f9 ||
        (((uint32_t)lagoon_word(ram, 0xf320) << 16) | lagoon_word(ram, 0xf322)) != base + 0x402e ||
        lagoon_word(ram, LAGOON_SPARE + LAGOON_SPARE_SIZE) != 0xb3fc) /* hit_player follows */
        return;
    lagoon_code code;
    int rate = SDL_clamp(lagoon_reward_rate, 2, 8);
    lagoon_build_routines(&code, rate);
    if (!lagoon_ram_equal(ram, LAGOON_SPARE, code.b, LAGOON_R_END)) {
        bool ours = false;
        for (int r = 2; r <= 8 && !ours; ++r) {
            lagoon_code other;
            lagoon_build_routines(&other, r);
            ours = lagoon_ram_equal(ram, LAGOON_SPARE, other.b, LAGOON_R_END);
        }
        if (!ours && !lagoon_ram_equal(ram, LAGOON_SPARE, dead, sizeof dead)) return;
        lagoon_ram_write(ram, LAGOON_SPARE, code.b, ours ? LAGOON_R_END : LAGOON_SPARE_SIZE);
    }
    lagoon_code o, h;
    /* Walking, always on. First the wrapper (move.l d0,-(sp); bsr.b $11BC8;
     * move.l (sp)+,d0; rts at $11BA2), then, only once it is in place, the
     * step test (bsr.w $F308; cmpa.w #0,a1 at $11BF0). */
    o.n = h.n = 0;
    lagoon_w(&o, 0x2f00); lagoon_w(&o, 0x6122); lagoon_w(&o, 0x201f); lagoon_w(&o, 0x4e75);
    lagoon_w(&h, 0x4ef9); lagoon_l(&h, base + LAGOON_SPARE + LAGOON_R_WRAP); lagoon_w(&h, 0x4e71);
    lagoon_hook_site(ram, 0x11ba2, &o, &h, true);
    if (lagoon_ram_equal(ram, 0x11ba2, h.b, h.n)) {
        o.n = h.n = 0;
        lagoon_w(&o, 0x6100); lagoon_w(&o, 0xd716); lagoon_w(&o, 0xb2fc); lagoon_w(&o, 0x0000);
        lagoon_w(&h, 0x4eb9); lagoon_l(&h, base + LAGOON_SPARE + LAGOON_R_STEP); lagoon_w(&h, 0x4e71);
        lagoon_hook_site(ram, 0x11bf0, &o, &h, true);
    }
    /* Damage: move.w $4D08.l,d0; sub.w defense,d0 -> jsr routine; then
     * ble.s to the original clink, else bra.s to the original hit. */
    static const struct { int site; uint32_t defense, branches; int routine; } damage[] = {
        {0xf062, 0x906b0010, 0x6f18600a, LAGOON_R_DAMAGE}, {0x111ee, 0x906a0006, 0x6f126006, LAGOON_R_PART}};
    for (int i = 0; i < 2; ++i) {
        o.n = h.n = 0;
        lagoon_w(&o, 0x3039); lagoon_l(&o, base + 0x4d08); lagoon_l(&o, damage[i].defense);
        lagoon_w(&h, 0x4eb9); lagoon_l(&h, base + LAGOON_SPARE + damage[i].routine); lagoon_l(&h, damage[i].branches);
        lagoon_hook_site(ram, damage[i].site, &o, &h, lagoon_min_damage);
    }
    /* Rewards: move.w 18/20(a3),d0; jsr award -> jsr routine; nop; nop. */
    static const struct { int site, field, award, routine; } reward[] = {
        {0xf214, 0x12, 0x1120, LAGOON_R_EXP}, {0xf21e, 0x14, 0x10e6, LAGOON_R_GOLD},
        {0x11292, 0x12, 0x1120, LAGOON_R_EXP}, {0x1129c, 0x14, 0x10e6, LAGOON_R_GOLD}};
    for (int i = 0; i < 4; ++i) {
        o.n = h.n = 0;
        lagoon_w(&o, 0x302b); lagoon_w(&o, (unsigned)reward[i].field);
        lagoon_w(&o, 0x4eb9); lagoon_l(&o, base + reward[i].award);
        lagoon_w(&h, 0x4eb9); lagoon_l(&h, base + LAGOON_SPARE + reward[i].routine);
        lagoon_w(&h, 0x4e71); lagoon_w(&h, 0x4e71);
        lagoon_hook_site(ram, reward[i].site, &o, &h, rate != 2);
    }

}

static void lagoon_guest_fixes(void) {
    if (lagoon_guest_fixes_off || (input_frame & 7)) return; /* Scripts load over several frames. */
    uint8_t *ram = (uint8_t *)core.get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if (!ram || core.get_memory_size(RETRO_MEMORY_SYSTEM_RAM) < LAGOON_BASE + LAGOON_SPARE + LAGOON_SPARE_SIZE) return;
    /* Only the loaded game program, never the logo/prologue loaders. */
    if (lagoon_word(ram, 0) != 0x6100 || lagoon_word(ram, 2) != 0x5efe ||
        lagoon_word(ram, 4) != 0x6100 || lagoon_word(ram, 6) != 0x5bd4) return;
    /* ...and only once the loader has relocated it: the "lea $402E.l,a1" at
     * $F31E then holds its load address. Patching earlier lets relocation
     * add the load address to restored bytes. */
    if (lagoon_word(ram, 0xf31e) != 0x43f9 ||
        (((uint32_t)lagoon_word(ram, 0xf320) << 16) | lagoon_word(ram, 0xf322)) != LAGOON_BASE + 0x402e) return;
    /* Human68k applies the relocation table in ascending order. Several
     * rewritten sites, and the spare block the routines are written into,
     * hold relocated longs, so wait for the table's last entry: $2955E,
     * the "jsr $5F76" at the end of the enhanced program's extension. */
    if (lagoon_word(ram, 0x2955c) != 0x4eb9 ||
        (((uint32_t)lagoon_word(ram, 0x2955e) << 16) | lagoon_word(ram, 0x29560)) != LAGOON_BASE + 0x5f76) return;
    lagoon_text_timing(ram);
    lagoon_modal_timing(ram);
    lagoon_original_sword(ram);
    lagoon_fix_text(ram);
    lagoon_giles_leaves(ram);
    lagoon_guest_routines(ram);
}
