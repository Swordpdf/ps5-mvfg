/* game_data_dir.h - where the game's own /data is (issues #76, #79). No PS5 headers: built by the loader and by a
 * host test (native/m3b3/tests/game_data_test.c).
 *
 * With a HEN that does not bind /data into the game's sandbox, the in-game thread's open("/data/...") fails:
 * /mnt/sandbox/<TITLE>_000 has app0/, download0/, ... and no data/. The module and the thread open /data/... by
 * absolute path, so instead of rewriting every path: create "data" inside the sandbox as a link to download0 (which
 * the game can write) and keep writing through it from the host side. The link costs no space (the sandbox root is a
 * small tmpfs) and a real /data, when the sandbox has one, is left exactly as it was. */
#ifndef GAME_DATA_DIR_H
#define GAME_DATA_DIR_H

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include <time.h>

#define GAME_DATA_NOT_READY 0 /* the sandbox is not there: the game is not up, nothing decided */
#define GAME_DATA_PICKED 1

/* "<a>/<b>" with the length checked first: no format string, so nothing can be truncated silently. 0 = fits. */
static inline int game_path(char *out, size_t n, const char *a, const char *b) {
    const size_t la = strnlen(a, n);
    const size_t lb = strlen(b);
    if (la >= n || lb >= n || la + 1 + lb + 1 > n)
        return -1;
    memcpy(out, a, la);
    out[la] = '/';
    memcpy(out + la + 1, b, lb + 1);
    return 0;
}

/* the running game's sandbox: /mnt/sandbox/<TITLE>_NNN. The index changes at every launch and a stale one can
 * stay behind (empty, or with a link from a previous session), so take the newest <TITLE>_* that has a download0.
 * 1: *out is that folder; 0: none found (the game is not up). */
static inline int game_data_find(const char *root, const char *title, char *out, size_t n) {
    DIR *d = opendir(root);
    if (!d)
        return 0;
    const size_t tl = strlen(title);
    struct dirent *e;
    time_t best = 0;
    int found = 0;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' || strncmp(e->d_name, title, tl) != 0 || e->d_name[tl] != '_')
            continue;
        char p[1024], dl[1024];
        struct stat st;
        if (game_path(p, sizeof(p), root, e->d_name) != 0 || game_path(dl, sizeof(dl), p, "download0") != 0)
            continue;
        if (stat(dl, &st) != 0 || !S_ISDIR(st.st_mode))
            continue;
        if (stat(p, &st) != 0)
            continue;
        if (!found || st.st_mtime >= best) {
            best = st.st_mtime;
            snprintf(out, n, "%s", p);
            found = 1;
        }
    }
    closedir(d);
    return found;
}

/* the sandbox by pid: /proc/<pid>/root is where the game runs, so it names this launch's sandbox even when an older
 * one is newer on disk. 1: *out is a sandbox with a download0; 0: not available (other OS, or not a sandbox). */
static inline int game_data_find_pid(int pid, char *out, size_t n) {
    char p[64], buf[768];
    struct stat st;
    snprintf(p, sizeof(p), "/proc/%d/root", pid);
    const ssize_t r = readlink(p, buf, sizeof(buf) - 1);
    if (r <= 0)
        return 0;
    buf[r] = 0;
    if (!strstr(buf, "/sandbox/"))
        return 0;
    char dl[832];
    if (game_path(dl, sizeof(dl), buf, "download0") != 0)
        return 0;
    if (stat(dl, &st) != 0 || !S_ISDIR(st.st_mode))
        return 0;
    snprintf(out, n, "%s", buf);
    return 1;
}

/* 1: *out is the folder the game's /data resolves to ("/data", or <sandbox>/download0 when the sandbox has no data);
 * 0: the sandbox is not there yet. A symlink named data is ours (the link below) only when it points at download0;
 * any other data (a real directory, a HEN's own link) means the game already sees /data. */
static inline int game_data_pick(const char *sandbox, char *out, size_t n) {
    struct stat st, lst;
    char p[1024], tgt[64];
    if (stat(sandbox, &st) != 0 || !S_ISDIR(st.st_mode))
        return GAME_DATA_NOT_READY;
    if (game_path(p, sizeof(p), sandbox, "data") != 0)
        return GAME_DATA_NOT_READY;
    if (lstat(p, &lst) == 0) {
        int ours = 0;
        if (S_ISLNK(lst.st_mode)) {
            const ssize_t r = readlink(p, tgt, sizeof(tgt) - 1);
            if (r > 0) {
                tgt[r] = 0;
                ours = strcmp(tgt, "download0") == 0;
            }
        }
        if (!ours) {
            snprintf(out, n, "/data");
            return GAME_DATA_PICKED;
        }
        /* our link, but a previous launch's sandbox may still be here with no download0 behind it:
         * that is not a decision, the game's own sandbox is created at launch - ask again later */
        {
            char d[1024];
            struct stat ds;
            if (game_path(d, sizeof(d), sandbox, "download0") != 0)
                return GAME_DATA_NOT_READY;
            if (stat(d, &ds) != 0 || !S_ISDIR(ds.st_mode))
                return GAME_DATA_NOT_READY;
        }
    }
    if (game_path(p, sizeof(p), sandbox, "download0") != 0)
        return GAME_DATA_NOT_READY;
    if (stat(p, &st) == 0 && S_ISDIR(st.st_mode))
        snprintf(out, n, "%s", p);
    else
        snprintf(out, n, "/data");
    return GAME_DATA_PICKED;
}

#define GAME_DATA_PRESENT 0     /* a data entry is already there (a real one, or the link from before) */
#define GAME_DATA_LINKED 1      /* the link was created */
#define GAME_DATA_LINK_FAILED (-1)
#define GAME_DATA_NO_DOWNLOAD0 (-2)
#define GAME_DATA_NO_SANDBOX (-3)

/* create <sandbox>/data -> download0 when the sandbox has no data */
static inline int game_data_link(const char *sandbox) {
    struct stat st;
    char p[1024];
    if (stat(sandbox, &st) != 0 || !S_ISDIR(st.st_mode))
        return GAME_DATA_NO_SANDBOX;
    if (game_path(p, sizeof(p), sandbox, "data") != 0)
        return GAME_DATA_NO_SANDBOX;
    if (lstat(p, &st) == 0)
        return GAME_DATA_PRESENT;
    if (game_path(p, sizeof(p), sandbox, "download0") != 0)
        return GAME_DATA_NO_DOWNLOAD0;
    if (stat(p, &st) != 0 || !S_ISDIR(st.st_mode))
        return GAME_DATA_NO_DOWNLOAD0;
    if (game_path(p, sizeof(p), sandbox, "data") != 0)
        return GAME_DATA_LINK_FAILED;
    if (symlink("download0", p) != 0) {
        if (errno == EEXIST && lstat(p, &st) == 0)
            return GAME_DATA_PRESENT;
        return GAME_DATA_LINK_FAILED;
    }
    return GAME_DATA_LINKED;
}

/* Seed the payload's small /data/ps5-fg-* switches into the folder the game sees as /data, so the module (which
 * opens /data/... inside the game) reads them. One way only, and never over an existing file: the game's folder is
 * where the in-game menu writes (and deletes) switches, so its copy wins; this only fills in what it does not have.
 * A switch removed from the real /data therefore stays until the menu turns it off. Returns how many were copied,
 * or -1 when the source cannot be read. */
static inline int game_data_seed_switches(const char *src, const char *dst, size_t max_bytes) {
    DIR *d = opendir(src);
    if (!d)
        return -1;
    struct dirent *e;
    int n = 0;
    size_t total = 0;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' || strncmp(e->d_name, "ps5-fg-", 7) != 0)
            continue;
        char s[1024], t[1024];
        struct stat st, st_dst;
        if (game_path(s, sizeof(s), src, e->d_name) != 0 || game_path(t, sizeof(t), dst, e->d_name) != 0)
            continue;
        if (stat(s, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0)
            continue;
        if ((size_t)st.st_size > max_bytes || total + (size_t)st.st_size > max_bytes)
            continue;
        if (lstat(t, &st_dst) == 0)
            continue; /* the game's copy already has it: it wins */
        FILE *in = fopen(s, "rb");
        if (!in)
            continue;
        FILE *out = fopen(t, "wb");
        if (!out) {
            fclose(in);
            continue;
        }
        char buf[4096];
        size_t r;
        int ok = 1;
        while ((r = fread(buf, 1, sizeof(buf), in)) > 0) {
            if (fwrite(buf, 1, r, out) != r) {
                ok = 0;
                break;
            }
        }
        if (ferror(in))
            ok = 0;
        fclose(in);
        if (fclose(out) != 0)
            ok = 0;
        if (!ok) {
            (void)unlink(t);
            continue;
        }
        total += (size_t)st.st_size;
        n++;
    }
    closedir(d);
    return n;
}

#endif
