/* labels.inc (included by ps5fg.c) - English names for the rows of the hidden Graphics and Dev settings tabs (game
 * patch "gfxmenu", patches/make_xml.py). The game keeps those rows but has no text for them; the patch's cave answers
 * the game's text lookup from a table when the game itself has none. This file builds that table.
 *
 * Where it lives: the tail of the frame generation module's region (m3b3c.c, M3B3C_TAIL_*). The region is the game's
 * own memory, read in by the game's own thread from the image file, so nothing here writes the region from outside -
 * the rule m3b3c keeps since 13.00 wedged on cross-process writes to it. Once it is in and readable, its address goes
 * to the word the cave reads (LBL_PTR_VA, in the eboot's zero tail page): from then on the game finds the names.
 * Before that (title screen, loading) the cave sees 0 and the rows stay blank, as without this.
 *
 * The block, at its address T (all pointers are the game's addresses):
 *   T + 0x00   vtable, 8 slots: slot 2 = the cave's get_text, every other slot its "return 0" (the layout of
 *              VI-Patch's label entries on this build: two destructors, then get_text)
 *   T + 0x40   table: u32 count, u32 0, then per label {u32 hash, u32 0, u64 entry} (what the cave walks)
 *   then       the entries, 16 bytes each: {u64 vtable = T, u64 text}
 *   then       the texts, NUL-terminated
 * The cave's code addresses are fixed by the patch (make_xml.py gfx_menu: +0x1e0 get_text, +0x1f0 return 0). */
#include "gfx_labels.h"

#define LBL_CAVE_VA 0x8f6bc00u /* the gfxmenu cave (patch address 0x0936bc00 = eboot vaddr + 0x400000) */
#define LBL_GET_TEXT_OFF 0x1e0u
#define LBL_RET0_OFF 0x1f0u
#define LBL_PTR_VA 0xe7c7fc0u  /* the word the cave reads: our table's address, 0 = none */
#define LBL_TABLE_OFF 0x40u

static int g_gfx_in_place;      /* patches.inc: the gfxmenu patch is in the game at this launch (applied or already) */
static uint64_t g_lbl_table;    /* the table's address in the game, once built (0 = not built) */

static uint64_t lbl_bytes(void) {
    uint64_t n = LBL_TABLE_OFF + 8 + (uint64_t)GFX_LABEL_N * 16 /* table */ + (uint64_t)GFX_LABEL_N * 16 /* entries */;
    for (int i = 0; i < GFX_LABEL_N; i++)
        n += strlen(GFX_LABELS[i].text) + 1;
    return n;
}

/* M3B3C_TAIL_BYTES: the tail m3b3c adds to the module's region (it rounds it up to its page size) */
uint64_t one_tail_bytes(void);
uint64_t one_tail_bytes(void) {
    return g_gfx_in_place ? lbl_bytes() : 0;
}

/* M3B3C_TAIL_FILL: the block, built in the image at dst for the game's address va (eboot base: base) */
void one_tail_fill(uint8_t *dst, uint64_t va, uint64_t cap, uint64_t base);
void one_tail_fill(uint8_t *dst, uint64_t va, uint64_t cap, uint64_t base) {
    if (!g_gfx_in_place || cap < lbl_bytes()) {
        out("labels: no room (%#lx bytes for %#lx) - the Graphics rows stay without names\n", (unsigned long)cap,
            (unsigned long)lbl_bytes());
        return;
    }
    const uint64_t get_text = base + LBL_CAVE_VA + LBL_GET_TEXT_OFF, ret0 = base + LBL_CAVE_VA + LBL_RET0_OFF;
    for (int k = 0; k < 8; k++) {
        const uint64_t f = k == 2 ? get_text : ret0;
        memcpy(dst + 8 * k, &f, 8);
    }
    const uint32_t count = GFX_LABEL_N, zero = 0;
    memcpy(dst + LBL_TABLE_OFF, &count, 4);
    memcpy(dst + LBL_TABLE_OFF + 4, &zero, 4);
    const uint64_t ent0 = LBL_TABLE_OFF + 8 + (uint64_t)GFX_LABEL_N * 16; /* offsets in the block */
    uint64_t txt = ent0 + (uint64_t)GFX_LABEL_N * 16;
    for (int i = 0; i < GFX_LABEL_N; i++) {
        uint8_t *row = dst + LBL_TABLE_OFF + 8 + (uint64_t)i * 16, *ent = dst + ent0 + (uint64_t)i * 16;
        const uint64_t ent_va = va + ent0 + (uint64_t)i * 16, txt_va = va + txt;
        memcpy(row, &GFX_LABELS[i].hash, 4);
        memcpy(row + 4, &zero, 4);
        memcpy(row + 8, &ent_va, 8);
        memcpy(ent, &va, 8); /* the vtable is the block's start */
        memcpy(ent + 8, &txt_va, 8);
        const size_t n = strlen(GFX_LABELS[i].text) + 1;
        memcpy(dst + txt, GFX_LABELS[i].text, n);
        txt += n;
    }
    g_lbl_table = va + LBL_TABLE_OFF;
    out("labels: %d names for the Graphics and Dev tabs (%lu bytes) built for %#lx\n", GFX_LABEL_N, (unsigned long)txt,
        (unsigned long)va);
}

/* M3B3C_TAIL_DONE: the block is in the game and readable - hand its address to the cave */
void one_tail_done(int pid, uint64_t base);
void one_tail_done(int pid, uint64_t base) {
    if (!g_lbl_table)
        return;
    uint64_t cur = 1;
    if (rd((pid_t)pid, base + LBL_PTR_VA, &cur, 8) != 0 || cur != 0) {
        out("labels: the word at %#x is not free (%#lx) - the Graphics rows stay without names\n", LBL_PTR_VA,
            (unsigned long)cur);
        return;
    }
    const int r = wr((pid_t)pid, base + LBL_PTR_VA, &g_lbl_table, 8);
    out("labels: table at %#lx handed to the game (%s)\n", (unsigned long)g_lbl_table, r == 0 ? "ok" : "write FAILED");
}
