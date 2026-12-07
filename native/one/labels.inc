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
#include "gfx_fields.h"

#define LBL_CAVE_VA 0x8f6bc00u /* the gfxmenu cave (patch address 0x0936bc00 = eboot vaddr + 0x400000) */
#define LBL_GET_TEXT_OFF 0x1e0u
#define LBL_RET0_OFF 0x1f0u
#define LBL_PTR_VA 0xe7c7fc0u  /* the word the cave reads: our table's address, 0 = none */
#define LBL_TABLE_OFF 0x40u
#define LBL_LOG_OFF 0x4000u /* the widget filter's row log: u32 n, u32 0, then {field, title, description, 0, vtable} */
#define LBL_LOG_MAX 192u
#define LBL_LOG_ROW 24u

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
    return g_gfx_in_place ? LBL_LOG_OFF + 8 + LBL_LOG_MAX * LBL_LOG_ROW : 0; /* the labels, then the filter's log */
}

/* M3B3C_TAIL_FILL: the block, built in the image at dst for the game's address va (eboot base: base) */
void one_tail_fill(uint8_t *dst, uint64_t va, uint64_t cap, uint64_t base);
void one_tail_fill(uint8_t *dst, uint64_t va, uint64_t cap, uint64_t base) {
    if (!g_gfx_in_place || lbl_bytes() > LBL_LOG_OFF || cap < LBL_LOG_OFF + 8 + LBL_LOG_MAX * LBL_LOG_ROW) {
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

/* ---- settings probe (game patch "gfxprobe", diagnostic, 2026-12-07) ----
 * Which code reads the hidden Graphics rows the game's apply function does not copy (Soft Shadows, the ray-traced
 * shadows, ...)? The patch makes the apply function (0x3f73560) store its settings object to PROBE_SLOT_VA. Once the
 * game has applied its settings (at the latest when a value is changed in the menu), this logs the object's address,
 * the shadow rows' values (to check the offsets against the menu) and every word in the eboot's data and bss that
 * points at the object or near it - the global the renderer reaches it through. Read-only apart from the patch. */
#define PROBE_SLOT_VA 0xe7c7fc8u
#define PROBE_DATA_LO 0xa3f0000u /* the eboot's data segment (vaddr) ... */
#define PROBE_DATA_HI 0xe7c8000u /* ... to the end of its bss page */
static int g_gfx_probe; /* patches.inc: the gfxprobe patch is in the game at this launch */


#ifndef LABELS_HOST_TEST /* tests: no ptrace on the host */
/* ---- watchpoints (2026-12-07) - UNUSED: froze the game and restarted the console (see gfx_probe_run) ----
 * Which instructions read the shadow rows the apply function does not copy?
 * The CPU's four debug registers, set on every game thread through ptrace, trap on any access to Soft Shadows and the
 * ray-traced shadow fields. For WATCH_S seconds every trap is noted (the instruction after the access, and which
 * field), then the game is stopped once more, the registers are cleared on every thread and the payload detaches.
 * A thread the game starts during the watch has no watchpoints (harmless). If the attach is refused, nothing else
 * happens. */
#include <errno.h>
#include <signal.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <machine/reg.h>

#define WATCH_S 60
#define WATCH_TRAPS_MAX 5000 /* a field read every frame: enough to know where, before the game slows down */
static int64_t watch_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
#define WATCH_LWP_MAX 512
#define WATCH_RIP_MAX 64
static const struct { const char *name; uint16_t off, len_code; } WATCH[4] = {
    {"shadowSoftShadows", 0xd70, DBREG_DR7_LEN_4},
    {"rtDirectionalShadows", 0xd4c, DBREG_DR7_LEN_4},
    {"rtLocalShadows", 0xd50, DBREG_DR7_LEN_4},
    {"rtLODLightShadows / rtDynamicShadows", 0xd54, DBREG_DR7_LEN_2},
};
static struct { uint64_t rip; uint32_t mask, count; } g_watch_hit[WATCH_RIP_MAX];
static int g_watch_n;

static void watch_note(pid_t pid, uintptr_t base) {
    struct ptrace_lwpinfo pl;
    if (ptrace(PT_LWPINFO, pid, (caddr_t)&pl, sizeof(pl)) != 0)
        return;
    struct reg r;
    struct dbreg dr;
    if (ptrace(PT_GETREGS, pl.pl_lwpid, (caddr_t)&r, 0) != 0 || ptrace(PT_GETDBREGS, pl.pl_lwpid, (caddr_t)&dr, 0) != 0)
        return;
    const uint32_t which = (uint32_t)(dr.dr[6] & DBREG_DR6_BMASK);
    dr.dr[6] = 0;
    (void)ptrace(PT_SETDBREGS, pl.pl_lwpid, (caddr_t)&dr, 0);
    if (!which)
        return; /* a trap that is not ours */
    const uint64_t rip = (uint64_t)r.r_rip - base;
    for (int i = 0; i < g_watch_n; i++)
        if (g_watch_hit[i].rip == rip) {
            g_watch_hit[i].mask |= which;
            g_watch_hit[i].count++;
            return;
        }
    if (g_watch_n < WATCH_RIP_MAX)
        g_watch_hit[g_watch_n++] = (typeof(g_watch_hit[0])){rip, which, 1};
}

/* the debug registers of every thread: set (on = 1) or cleared */
static int watch_set_all(pid_t pid, uint64_t s, int on) {
    static lwpid_t lwp[WATCH_LWP_MAX];
    const int n = ptrace(PT_GETLWPLIST, pid, (caddr_t)lwp, WATCH_LWP_MAX);
    int ok = 0;
    for (int i = 0; i < n; i++) {
        struct dbreg dr;
        memset(&dr, 0, sizeof(dr));
        if (on)
            for (int k = 0; k < 4; k++) {
                dr.dr[k] = s + WATCH[k].off;
                dr.dr[7] |= DBREG_DR7_SET(k, WATCH[k].len_code, DBREG_DR7_RDWR, DBREG_DR7_LOCAL_ENABLE);
            }
        ok += ptrace(PT_SETDBREGS, lwp[i], (caddr_t)&dr, 0) == 0;
    }
    return n < 0 ? -1 : ok;
}

/* wait for the next stop: 1 = stopped (*sig), 0 = none within ms, -1 = the game is gone */
static int watch_wait(pid_t pid, int ms, int *sig) {
    for (int t = 0; t <= ms; t += 5) {
        int st = 0;
        const pid_t w = waitpid(pid, &st, WNOHANG);
        if (w == pid) {
            if (WIFSTOPPED(st)) {
                *sig = WSTOPSIG(st);
                return 1;
            }
            return -1; /* exited or killed */
        }
        if (w < 0)
            return -1;
        sleep_ms(5);
    }
    return 0;
}

static void gfx_watch(pid_t pid, uintptr_t base, uint64_t s) {
    if (ptrace(PT_ATTACH, pid, 0, 0) != 0) {
        out("settings probe: watch: attach refused (errno %d) - no watchpoints\n", errno);
        return;
    }
    int sig = 0;
    if (watch_wait(pid, 5000, &sig) != 1) {
        out("settings probe: watch: the game did not stop after the attach - detaching\n");
        (void)ptrace(PT_DETACH, pid, (caddr_t)1, 0);
        return;
    }
    const int set = watch_set_all(pid, s, 1);
    out("settings probe: watch: watchpoints on %d thread(s) for %d s (Soft Shadows +0xd70, RT +0xd4c/+0xd50/+0xd54)\n",
        set, WATCH_S);
    step("Settings probe: within 60 s, open Settings > Graphics, change Soft Shadows and the Ray-Traced shadow rows, "
         "change them back and leave the menu.");
    (void)ptrace(PT_CONTINUE, pid, (caddr_t)1, 0);
    long traps = 0;
    const int64_t t_end = watch_ms() + WATCH_S * 1000;
    int gone = 0;
    while (watch_ms() < t_end && traps < WATCH_TRAPS_MAX) {
        const int r = watch_wait(pid, 100, &sig);
        if (r < 0) {
            gone = 1;
            break;
        }
        if (r == 0)
            continue;
        if (sig == SIGTRAP) {
            traps++;
            watch_note(pid, base);
            sig = 0;
        } else if (sig == SIGSTOP)
            sig = 0;
        (void)ptrace(PT_CONTINUE, pid, (caddr_t)1, sig);
    }
    if (!gone) { /* stop it once more, clear every thread's registers, let it go */
        kill(pid, SIGSTOP);
        for (int i = 0; i < 200; i++) {
            const int r = watch_wait(pid, 100, &sig);
            if (r < 0) {
                gone = 1;
                break;
            }
            if (r == 0)
                continue;
            if (sig == SIGSTOP)
                break;
            if (sig == SIGTRAP) {
                traps++;
                watch_note(pid, base);
                sig = 0;
            }
            (void)ptrace(PT_CONTINUE, pid, (caddr_t)1, sig);
        }
    }
    if (!gone) {
        const int cleared = watch_set_all(pid, s, 0);
        const int d = ptrace(PT_DETACH, pid, (caddr_t)1, 0);
        out("settings probe: watch: cleared on %d thread(s), detach %s\n", cleared, d == 0 ? "ok" : "FAILED");
    } else
        out("settings probe: watch: the game closed during the watch\n");
    out("settings probe: watch: %ld trap(s), %d place(s):\n", traps, g_watch_n);
    for (int i = 0; i < g_watch_n; i++) {
        char what[160] = "";
        for (int k = 0; k < 4; k++)
            if (g_watch_hit[i].mask & (1u << k))
                snprintf(what + strlen(what), sizeof(what) - strlen(what), "%s%s", what[0] ? ", " : "", WATCH[k].name);
        out("settings probe:   after eboot %#lx  x%u  %s\n", (unsigned long)g_watch_hit[i].rip, g_watch_hit[i].count, what);
    }
}

#else
static void gfx_watch(pid_t pid, uintptr_t base, uint64_t s) { (void)pid; (void)base; (void)s; }
#endif


/* ---- the row log (2026-12-07): which field each settings row really is ----
 * The widget filter (gfxmenu) notes every field's widget the first time it sees it: the field's name hash, the title
 * and description hashes the row has, and the widget's vtable (its kind: toggle, list, slider). This prints each new
 * one with the field's name and place (gfx_fields.h), its value in the settings object s, and the title text (the
 * game's own, or ours from gfx_labels.h) - until the game closes. */
static const char *gfx_label_text(uint32_t h) {
    for (int i = 0; i < GFX_LABEL_N; i++)
        if (GFX_LABELS[i].hash == h)
            return GFX_LABELS[i].text;
    return NULL;
}
static void gfx_rows_log(pid_t pid, uintptr_t base, uint64_t s) {
    if (!g_lbl_table) {
        out("rows: no label table in the game - no row log\n");
        return;
    }
    const uint64_t log = g_lbl_table - LBL_TABLE_OFF + LBL_LOG_OFF;
    step("Settings probe: open Settings > Graphics and scroll down through every row (and the Dev tab).");
    out("rows: logging every settings row the game shows (open Settings > Graphics and scroll through it)\n");
    uint32_t done = 0;
    while (proc_stopped(pid) >= 0 && done < LBL_LOG_MAX) {
        uint32_t n = 0;
        if (rd(pid, log, &n, 4) != 0)
            break;
        for (; done < n && done < LBL_LOG_MAX; done++) {
            struct { uint32_t field, title, desc, pad; uint64_t vt; } r;
            if (rd(pid, log + 8 + (uint64_t)done * LBL_LOG_ROW, &r, sizeof(r)) != 0)
                break;
            const struct gfx_field *f = NULL;
            for (int i = 0; i < GFX_FIELD_N; i++)
                if (GFX_FIELDS[i].hash == r.field)
                    f = &GFX_FIELDS[i];
            uint32_t v = 0;
            const int have_v = f && rd(pid, s + f->off, &v, strcmp(f->type, "bool") == 0 ? 1 : 4) == 0;
            const char *t = r.title ? gfx_label_text(r.title) : "(no title)";
            char where[64] = "", val[32] = "";
            if (f)
                snprintf(where, sizeof(where), "%s +%#x %s", f->group, f->off, f->type);
            if (have_v)
                snprintf(val, sizeof(val), "= %u (%#x)", v, v);
            out("rows: field %08x %-34s [%s] %s | title %08x \"%s\" | desc %08x | widget vtable %#lx\n", r.field,
                f && f->name[0] ? f->name : "?", f ? where : "not a Graphics field", val, r.title,
                t ? t : "(the game's own text)", r.desc, (unsigned long)(r.vt ? r.vt - base : 0));
        }
        sleep_ms(1000);
    }
    out("rows: %u row(s) logged\n", done);
}

static void gfx_probe_run(pid_t pid, uintptr_t base) {
    if (!g_gfx_probe)
        return;
    out("settings probe: waiting for the game to apply its settings (open Settings and change any value)\n");
    uint64_t s = 0;
    while (proc_stopped(pid) >= 0) {
        if (rd(pid, base + PROBE_SLOT_VA, &s, 8) == 0 && s)
            break;
        sleep_ms(500);
    }
    if (!s) {
        out("settings probe: the game closed before it applied its settings\n");
        return;
    }
    const int in_eboot = s >= base && s < base + PROBE_DATA_HI;
    out("settings probe: settings object at %#lx (%s)\n", (unsigned long)s,
        in_eboot ? "inside the eboot image: a static object" : "outside the eboot image: heap");
    static const struct { const char *name; uint16_t off, size; } F[] = {
        {"vSync", 0xc20, 4}, {"anisotropicFiltering", 0xc5c, 4}, {"directionalShadowQuality", 0xc64, 4},
        {"graphicsQualityPreset (float bits)", 0xc70, 4}, {"localShadowQuality", 0xc7c, 4},
        {"rtDirectionalShadows", 0xd4c, 4}, {"rtLocalShadows", 0xd50, 4}, {"rtLODLightShadows", 0xd54, 1},
        {"rtDynamicShadows", 0xd55, 1}, {"shadowAlphaShadowQuality", 0xd60, 4}, {"shadowAlphaTintedShadows", 0xd64, 1},
        {"shadowGrassShadows", 0xd68, 4}, {"shadowLongShadows", 0xd6c, 1}, {"shadowParticleShadows", 0xd6d, 1},
        {"shadowSoftShadows", 0xd70, 4}, {"terrainShadowQuality", 0xd84, 4},
    };
    for (unsigned i = 0; i < sizeof(F) / sizeof(F[0]); i++) {
        uint32_t v = 0;
        if (rd(pid, s + F[i].off, &v, F[i].size) == 0)
            out("settings probe:   +%#x %-36s %u\n", F[i].off, F[i].name, v);
    }
    /* pointers to the object, or to something it is part of (up to 64 KiB before it) */
    static uint64_t chunk[0x2000]; /* 64 KiB */
    int found = 0;
    for (uint64_t va = PROBE_DATA_LO; va < PROBE_DATA_HI && found < 40; va += sizeof(chunk)) {
        const uint64_t n = PROBE_DATA_HI - va < sizeof(chunk) ? PROBE_DATA_HI - va : sizeof(chunk);
        if (rd(pid, base + va, chunk, (size_t)n) != 0)
            continue;
        for (uint64_t k = 0; k < n / 8 && found < 40; k++) {
            const uint64_t q = chunk[k];
            if (q + 0x10000 >= s && q < s + 0x2400) {
                out("settings probe:   eboot %#lx holds %#lx (object %s %#lx)\n", (unsigned long)(va + 8 * k),
                    (unsigned long)q, q >= s ? "+" : "-", (unsigned long)(q >= s ? q - s : s - q));
                found++;
            }
        }
    }
    out("settings probe: %d pointer(s) found in the eboot's data and bss\n", found);
    /* gfx_watch(pid, base, s): NOT CALLED. Console, 2026-12-07 (base PS5 13.60): the game froze the moment the
     * watchpoints went live and the console restarted itself (its watchdog) - debug registers on the game's threads
     * are not safe here. Kept for reference only. */
    (void)gfx_watch;
    gfx_rows_log(pid, base, s);
}
