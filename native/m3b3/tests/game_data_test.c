/* game_data_test.c - host test of game_data_dir.h (where the game's own /data is, issues #76 and #79).
 * Builds fake sandbox trees in a temporary directory; needs no PS5 SDK. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../game_data_dir.h"

static int fails;

static void check(int cond, const char *what) {
    if (!cond) {
        printf("FAIL: %s\n", what);
        fails++;
    }
}

int main(void) {
    const char *const tmp = getenv("TMPDIR");
    /* The child buffers are larger than any fake sandbox path built below, so GCC's -Wformat-truncation can see
     * that these paths fit (no suppression needed). */
    char root[768], sb[1600], p[2048], q[2048], out[2048];
    struct stat st;
    snprintf(root, sizeof(root), "%sgame-data-XXXXXX", tmp && *tmp ? tmp : "/tmp/");
    if (!mkdtemp(root)) {
        perror("mkdtemp");
        return 2;
    }

    /* 1. the game is not up: nothing is decided, and the caller keeps /data */
    snprintf(sb, sizeof(sb), "%s/none", root);
    check(game_data_pick(sb, out, sizeof(out)) == GAME_DATA_NOT_READY, "no sandbox: pick is not ready");
    check(game_data_link(sb) == GAME_DATA_NO_SANDBOX, "no sandbox: link says there is no sandbox");

    /* 2. a sandbox with download0 and no data: the game's /data is the sandbox's download0 */
    snprintf(sb, sizeof(sb), "%s/PPSA38500_000", root);
    mkdir(sb, 0777);
    snprintf(p, sizeof(p), "%s/download0", sb);
    mkdir(p, 0777);
    check(game_data_pick(sb, out, sizeof(out)) == GAME_DATA_PICKED, "download0 only: pick decided");
    check(strcmp(out, p) == 0, "download0 only: pick is the sandbox's download0");
    check(game_data_state(sb) == 4, "download0 only: state says download0 is there without data");

    /* the link is created once, and pick still says download0: the link is ours, not a real /data */
    check(game_data_link(sb) == GAME_DATA_LINKED, "download0 only: link created");
    check(game_data_link(sb) == GAME_DATA_PRESENT, "download0 only: the second call finds the link");
    snprintf(q, sizeof(q), "%s/data", sb);
    check(lstat(q, &st) == 0 && S_ISLNK(st.st_mode), "download0 only: data is a link");
    check(game_data_state(sb) == 1, "after the link: state says it is ours");
    check(game_data_pick(sb, out, sizeof(out)) == GAME_DATA_PICKED, "after the link: pick decided");
    check(strcmp(out, p) == 0, "after the link: pick is still the sandbox's download0");

    /* and a folder written through the game's /data lands in download0 */
    snprintf(q, sizeof(q), "%s/data/ps5-lsfg", sb);
    check(mkdir(q, 0777) == 0, "after the link: mkdir through /data");
    snprintf(q, sizeof(q), "%s/download0/ps5-lsfg", sb);
    check(stat(q, &st) == 0 && S_ISDIR(st.st_mode), "after the link: the folder is in download0");

    /* 3. a sandbox with a real data directory (a HEN binds it): the pick is the path the game sees, and nothing is linked */
    snprintf(sb, sizeof(sb), "%s/with-data_000", root);
    mkdir(sb, 0777);
    snprintf(p, sizeof(p), "%s/download0", sb);
    mkdir(p, 0777);
    snprintf(p, sizeof(p), "%s/data", sb);
    mkdir(p, 0777);
    check(game_data_pick(sb, out, sizeof(out)) == GAME_DATA_PICKED, "real data: pick decided");
    snprintf(p, sizeof(p), "%s/data", sb);
    check(strcmp(out, p) == 0, "real data: pick is the sandbox's data (the path the game sees)");
    check(game_data_state(sb) == 2, "real data: state says the game has its own");
    check(game_data_link(sb) == GAME_DATA_PRESENT, "real data: nothing to link");

    /* 4. a data link that is not ours (points elsewhere): follow the path the game sees, and do not touch the link */
    snprintf(sb, sizeof(sb), "%s/foreign-link_000", root);
    mkdir(sb, 0777);
    snprintf(p, sizeof(p), "%s/download0", sb);
    mkdir(p, 0777);
    snprintf(p, sizeof(p), "%s/app0", sb);
    mkdir(p, 0777);
    snprintf(p, sizeof(p), "%s/data", sb);
    check(symlink("app0", p) == 0, "foreign link: created");
    check(game_data_pick(sb, out, sizeof(out)) == GAME_DATA_PICKED, "foreign link: pick decided");
    snprintf(p, sizeof(p), "%s/data", sb);
    check(strcmp(out, p) == 0, "foreign link: pick is the sandbox's data link");
    check(game_data_link(sb) == GAME_DATA_PRESENT, "foreign link: not replaced");
    /* a write through the picked path must land where the game reads (here, the link's target) */
    check(game_path(q, sizeof(q), out, "seen-by-both") == 0, "foreign link: build the probe path");
    FILE *ff = fopen(q, "w");
    check(ff != NULL, "foreign link: write through the picked path");
    if (ff) fclose(ff);
    snprintf(q, sizeof(q), "%s/app0/seen-by-both", sb);
    check(stat(q, &st) == 0, "foreign link: the game and the payload see the same files");

    /* 5. a sandbox with neither data nor download0: /data, and nothing to link */
    snprintf(sb, sizeof(sb), "%s/empty_000", root);
    mkdir(sb, 0777);
    check(game_data_pick(sb, out, sizeof(out)) == GAME_DATA_PICKED, "empty sandbox: pick decided");
    check(strcmp(out, "/data") == 0, "empty sandbox: pick is /data");
    check(game_data_state(sb) == 0, "empty sandbox: state says neither data nor download0");
    check(game_data_link(sb) == GAME_DATA_NO_DOWNLOAD0, "empty sandbox: nothing to link");

    /* 6. the index changes at every launch (seen on a base PS5 12.02): _000 is an empty leftover and the
     * game is _001; the other title's sandbox is ignored, and with two live ones the newest wins */
    {
        char r2[1024], a[1600], b[1600], c[1600], d[1600];
        snprintf(r2, sizeof(r2), "%s/mnt-sandbox", root);
        mkdir(r2, 0777);
        snprintf(a, sizeof(a), "%s/PPSA38500_000", r2);
        mkdir(a, 0777);
        snprintf(b, sizeof(b), "%s/PPSA38500_001", r2);
        mkdir(b, 0777);
        snprintf(p, sizeof(p), "%s/download0", b);
        mkdir(p, 0777);
        snprintf(c, sizeof(c), "%s/OTHER_001", r2);
        mkdir(c, 0777);
        snprintf(p, sizeof(p), "%s/download0", c);
        mkdir(p, 0777);
        check(game_data_find(r2, "PPSA38500", out, sizeof(out)) == 1, "find: one live sandbox");
        check(strcmp(out, b) == 0, "find: skips the empty _000 and the other title");
        /* a second live sandbox, newer: it is the one the game is running in */
        snprintf(d, sizeof(d), "%s/PPSA38500_002", r2);
        mkdir(d, 0777);
        snprintf(p, sizeof(p), "%s/download0", d);
        mkdir(p, 0777);
        {
            struct timespec ts[2];
            ts[0].tv_sec = ts[1].tv_sec = 2000000000; /* far future: newer than _001 */
            ts[0].tv_nsec = ts[1].tv_nsec = 0;
            (void)utimensat(AT_FDCWD, d, ts, 0);
        }
        check(game_data_find(r2, "PPSA38500", out, sizeof(out)) == 1, "find: two live sandboxes");
        check(strcmp(out, d) == 0, "find: the newest live sandbox wins");
        check(game_data_find(r2, "NOPE_000", out, sizeof(out)) == 0, "find: no sandbox for another title");
    }

    /* 7. the module opens /data/... inside the game: the payload's small ps5-fg-* switches are copied into the
     *    folder the game sees, and nothing else (no big files, no folders, no other names) */
    {
        char src[1024], dst[1024], a[1600], b[1600], buf[64];
        snprintf(src, sizeof(src), "%s/real-data", root);
        mkdir(src, 0777);
        snprintf(dst, sizeof(dst), "%s/game-data", root);
        mkdir(dst, 0777);
        snprintf(a, sizeof(a), "%s/ps5-fg-mvfgonly", src);
        FILE *f = fopen(a, "w");
        check(f != NULL, "mirror: create an empty switch");
        if (f) fclose(f);
        snprintf(a, sizeof(a), "%s/ps5-fg-lsfg", src);
        f = fopen(a, "w");
        check(f != NULL, "mirror: create a switch with content");
        if (f) { fputs("1\n", f); fclose(f); }
        snprintf(a, sizeof(a), "%s/notes.txt", src);
        f = fopen(a, "w");
        if (f) { fputs("x\n", f); fclose(f); }
        snprintf(a, sizeof(a), "%s/ps5-fg-big", src);
        f = fopen(a, "w");
        if (f) { /* larger than the budget: must be skipped */
            for (int i = 0; i < 2048; i++) fputs("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\n", f);
            fclose(f);
        }
        snprintf(a, sizeof(a), "%s/ps5-fg-dir", src);
        mkdir(a, 0777);
        /* a switch the game folder already has: its copy wins, even if the real /data no longer has it */
        snprintf(a, sizeof(a), "%s/ps5-fg-old", dst);
        f = fopen(a, "w");
        if (f) { fputs("1\n", f); fclose(f); }

        check(game_data_seed_switches(src, dst, 64u << 10) == 2, "mirror: two small switches copied");
        snprintf(b, sizeof(b), "%s/ps5-fg-mvfgonly", dst);
        check(stat(b, &st) == 0, "mirror: the empty switch is there");
        snprintf(b, sizeof(b), "%s/ps5-fg-lsfg", dst);
        f = fopen(b, "r");
        check(f != NULL, "mirror: the second switch is there");
        if (f) {
            check(fgets(buf, sizeof(buf), f) && strcmp(buf, "1\n") == 0, "mirror: its content matches");
            fclose(f);
        }
        snprintf(b, sizeof(b), "%s/notes.txt", dst);
        check(stat(b, &st) != 0, "mirror: other files are not copied");
        snprintf(b, sizeof(b), "%s/ps5-fg-big", dst);
        check(stat(b, &st) != 0, "mirror: a file over the budget is not copied");
        snprintf(b, sizeof(b), "%s/ps5-fg-dir", dst);
        check(stat(b, &st) != 0, "mirror: folders are not copied");
        snprintf(b, sizeof(b), "%s/ps5-fg-old", dst);
        check(stat(b, &st) == 0, "seed: a switch the game folder already has is kept (its copy wins)");
        /* the game's own copy is never overwritten, even with a different value */
        snprintf(a, sizeof(a), "%s/ps5-fg-mvfgonly", dst);
        f = fopen(a, "w");
        if (f) { fputs("game\n", f); fclose(f); }
        (void)game_data_seed_switches(src, dst, 64u << 10);
        f = fopen(a, "r");
        check(f != NULL, "seed: the game's copy is still there");
        if (f) {
            check(fgets(buf, sizeof(buf), f) && strcmp(buf, "game\n") == 0, "seed: the game's copy keeps its value");
            fclose(f);
        }
    }

    /* 8. the menu turns a seeded switch off by deleting it: the next launch must not put it back; an FTP change to
     *    the source (another size) seeds it again */
    {
        char src[1024], dst[1024], a[1600], b[1600];
        snprintf(src, sizeof(src), "%s/real-2", root);
        mkdir(src, 0777);
        snprintf(dst, sizeof(dst), "%s/game-2", root);
        mkdir(dst, 0777);
        snprintf(a, sizeof(a), "%s/ps5-fg-stats", src);
        FILE *f = fopen(a, "w");
        check(f != NULL, "record: create the switch");
        if (f) { fputs("1\n", f); fclose(f); }
        check(game_data_seed_switches(src, dst, 64u << 10) == 1, "record: first launch seeds it");
        snprintf(b, sizeof(b), "%s/ps5-fg-stats", dst);
        check(stat(b, &st) == 0, "record: the game folder has it");
        check(unlink(b) == 0, "record: the menu turns it off (deletes it)");
        check(game_data_seed_switches(src, dst, 64u << 10) == 0, "record: the next launch does not seed it again");
        check(stat(b, &st) != 0, "record: it stays off");
        f = fopen(a, "w"); /* an FTP update: same name, new content (another size) */
        check(f != NULL, "record: update the source");
        if (f) { fputs("1\n2\n", f); fclose(f); }
        check(game_data_seed_switches(src, dst, 64u << 10) == 1, "record: a changed source is seeded again");
        check(stat(b, &st) == 0, "record: the updated switch is back");
    }

    /* 9. a switch already in the game folder before this build (an older copy) is recorded without copying it, so
     *    the first time the menu turns it off after the update it is respected */
    {
        char src[1024], dst[1024], a[1600], b[1600];
        snprintf(src, sizeof(src), "%s/real-3", root);
        mkdir(src, 0777);
        snprintf(dst, sizeof(dst), "%s/game-3", root);
        mkdir(dst, 0777);
        snprintf(a, sizeof(a), "%s/ps5-fg-hud", src);
        FILE *f = fopen(a, "w");
        check(f != NULL, "update: create the source switch");
        if (f) { fputs("1\n", f); fclose(f); }
        snprintf(b, sizeof(b), "%s/ps5-fg-hud", dst);
        f = fopen(b, "w");
        check(f != NULL, "update: the game folder already has it");
        if (f) { fputs("1\n", f); fclose(f); }
        check(game_data_seed_switches(src, dst, 64u << 10) == 0, "update: nothing copied (it is already there)");
        check(unlink(b) == 0, "update: the menu turns it off");
        check(game_data_seed_switches(src, dst, 64u << 10) == 0, "update: it is not seeded back after the update");
        check(stat(b, &st) != 0, "update: it stays off");
    }

    /* 10. the menu's switch off wins over the seeded copy in /data once the seed recorded the name */
    {
        char src[1024], dst[1024], a[1600];
        struct stat src_st;
        snprintf(src, sizeof(src), "%s/real-4", root);
        mkdir(src, 0777);
        snprintf(dst, sizeof(dst), "%s/game-4", root);
        mkdir(dst, 0777);
        snprintf(a, sizeof(a), "%s/ps5-fg-patch-x", src);
        FILE *f = fopen(a, "w");
        check(f != NULL, "switch: create the source copy");
        if (f) fclose(f);
        check(game_data_switch_on(dst, src, "ps5-fg-patch-x") == 1, "switch: before the seed, /data counts");
        check(game_data_seed_switches(src, dst, 64u << 10) == 1, "switch: seeded");
        check(stat(a, &src_st) == 0, "switch: remember the source mtime");
        check(game_data_switch_on(dst, src, "ps5-fg-patch-x") == 1, "switch: on after the seed");
        snprintf(a, sizeof(a), "%s/ps5-fg-patch-x", dst);
        check(unlink(a) == 0, "switch: the menu turns it off");
        check(game_data_switch_on(dst, src, "ps5-fg-patch-x") == 0,
              "switch: off in the game folder beats the seeded /data copy");
        /* the in-game menu creates a directory, not a file */
        snprintf(a, sizeof(a), "%s/ps5-fg-patch-d", dst);
        check(mkdir(a, 0777) == 0, "switch: the menu creates a directory");
        check(game_data_switch_on(dst, src, "ps5-fg-patch-d") == 1, "switch: a directory is an enabled switch");
        check(rmdir(a) == 0, "switch: remove the directory switch");
        /* a touch (only the mtime changes) is not a new switch: the hash is the same and the menu off stands */
        snprintf(a, sizeof(a), "%s/ps5-fg-patch-x", src);
        {
            struct timespec ts[2];
            ts[0].tv_sec = ts[1].tv_sec = src_st.st_mtime + 100;
            ts[0].tv_nsec = ts[1].tv_nsec = 0;
            check(utimensat(AT_FDCWD, a, ts, 0) == 0, "switch: touch the source");
        }
        check(game_data_switch_on(dst, src, "ps5-fg-patch-x") == 0,
              "switch: a metadata-only change does not re-enable it");
        check(game_data_seed_switches(src, dst, 64u << 10) == 0,
              "switch: the seed does not copy a metadata-only change");
        /* a real content change with the same size and the old mtime is still detected by the hash */
        snprintf(a, sizeof(a), "%s/ps5-fg-patch-x", src);
        f = fopen(a, "w");
        check(f != NULL, "switch: FTP update of the source");
        if (f) { fputs("2\n", f); fclose(f); }
        {
            struct timespec ts[2];
            ts[0].tv_sec = ts[1].tv_sec = src_st.st_mtime;
            ts[0].tv_nsec = ts[1].tv_nsec = 0;
            check(utimensat(AT_FDCWD, a, ts, 0) == 0, "switch: keep the old mtime");
        }
        check(game_data_switch_on(dst, src, "ps5-fg-patch-x") == 1,
              "switch: a content change is on before the next seed, even with the same size and mtime");
        check(game_data_seed_switches(src, dst, 64u << 10) == 1,
              "switch: the seed copies a real content change");
        snprintf(a, sizeof(a), "%s/ps5-fg-patch-x", dst);
        check(stat(a, &st) == 0, "switch: the changed switch is in the game folder");
        /* a source switch the record does not know yet (a later FTP file) still counts until the next seed */
        snprintf(a, sizeof(a), "%s/ps5-fg-patch-y", src);
        f = fopen(a, "w");
        check(f != NULL, "switch: a later source switch");
        if (f) fclose(f);
        check(game_data_switch_on(dst, src, "ps5-fg-patch-y") == 1,
              "switch: a name the record does not know falls back to /data");
        check(game_data_seed_switches(src, dst, 64u << 10) == 1, "switch: seed the later source switch");
        /* a FIFO with a switch name is not a switch and must not block the check */
        snprintf(a, sizeof(a), "%s/ps5-fg-patch-z", src);
        check(mkfifo(a, 0666) == 0, "switch: create a FIFO");
        check(game_data_switch_on(dst, src, "ps5-fg-patch-z") == 0, "switch: a FIFO is not a switch");
        check(game_data_seed_switches(src, dst, 64u << 10) == 0, "switch: the seed skips a FIFO");
    }

    printf("%s\n", fails ? "game_data_test: FAILED" : "game_data_test: all checks passed");
    return fails ? 1 : 0;
}
