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
#include <fcntl.h>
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
    const size_t la = strlen(a);
    const size_t lb = strlen(b);
    if (la >= n || lb >= n || la + 1 + lb + 1 > n)
        return -1;
    memcpy(out, a, la);
    out[la] = '/';
    memcpy(out + la + 1, b, lb + 1);
    return 0;
}

/* copy a path into a fixed buffer, checking the length like game_path: 0 = fits, -1 = it would be truncated. */
static inline int game_copy(char *out, size_t n, const char *s) {
    const size_t l = strlen(s);
    if (l >= n)
        return -1;
    memcpy(out, s, l + 1);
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
            if (game_copy(out, n, p) != 0)
                continue; /* the caller's buffer is too small for this path: keep looking, do not truncate */
            best = st.st_mtime;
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
    return game_copy(out, n, buf) == 0;
}

/* 1: *out is the folder the game's /data resolves to (<sandbox>/data when it exists, or <sandbox>/download0 when the
 * sandbox has no data); 0: the sandbox is not there yet. A symlink named data is ours (the link below) only when it
 * points at download0; any other data (a real directory, a HEN's own link) is the path the game sees, so writes
 * through it land where the game reads whatever the HEN points at. */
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
            /* the game's own data: a real directory or the HEN's own link. Return the path the game sees, so a
             * write through it lands where the game reads, whatever the HEN points at. */
            struct stat ds;
            if (stat(p, &ds) == 0 && S_ISDIR(ds.st_mode)) {
                if (game_copy(out, n, p) != 0)
                    return GAME_DATA_NOT_READY;
            } else if (game_copy(out, n, "/data") != 0) { /* a broken link or not a folder: the real /data */
                return GAME_DATA_NOT_READY;
            }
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
    if (stat(p, &st) == 0 && S_ISDIR(st.st_mode)) {
        if (game_copy(out, n, p) != 0)
            return GAME_DATA_NOT_READY;
    } else if (game_copy(out, n, "/data") != 0) {
        return GAME_DATA_NOT_READY;
    }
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

/* the layout the pick depends on: 0 = no data and no download0, 1 = our link to download0, 2 = the game's own data
 * (a real directory or another link), 3 = an entry that is not a usable folder (a broken link or a file; the pick
 * keeps /data), 4 = no data entry but download0 is there (the pick decides download0), -1 = no sandbox. The loader
 * re-decides when this changes, so a data entry that appears (or starts resolving) after the first decision is not
 * missed, and neither is a download0 that comes or goes without a data entry. */
static inline int game_data_state(const char *sandbox) {
    char p[1024], tgt[64];
    struct stat st, ds;
    if (!sandbox || !sandbox[0] || stat(sandbox, &st) != 0 || !S_ISDIR(st.st_mode))
        return -1;
    if (game_path(p, sizeof(p), sandbox, "data") != 0)
        return -1;
    if (lstat(p, &st) != 0) {
        char d[1024];
        struct stat dds;
        if (game_path(d, sizeof(d), sandbox, "download0") == 0 && stat(d, &dds) == 0 && S_ISDIR(dds.st_mode))
            return 4;
        return 0;
    }
    if (S_ISLNK(st.st_mode)) {
        const ssize_t r = readlink(p, tgt, sizeof(tgt) - 1);
        if (r > 0) {
            tgt[r] = 0;
            if (strcmp(tgt, "download0") == 0)
                return 1;
        }
    }
    if (stat(p, &ds) != 0 || !S_ISDIR(ds.st_mode))
        return 3;
    return 2;
}

/* Seed the payload's /data/ps5-fg-* switches into the folder the game sees as /data, so the module (which opens
 * /data/... inside the game) reads them. The game's folder wins: a file it already has is left alone, and a name
 * recorded as seeded that is now missing was deleted there (the menu turning it off), so it is not put back. A
 * source file whose size or mtime changed since it was recorded is seeded again (an FTP update). The record is
 * .ps5-fg-seeded, which does not start with ps5-fg- and so is never mirrored. Returns how many were seeded. */
#define GAME_SEED_RECORD ".ps5-fg-seeded"
#define GAME_SEED_MAX 128
struct game_seed_rec {
    char name[64];
    long size;
    long long mtime;
};

static inline int game_seed_find(const struct game_seed_rec *rec, int n, const char *name) {
    for (int i = 0; i < n; i++)
        if (strcmp(rec[i].name, name) == 0)
            return i;
    return -1;
}

static inline int game_data_seed_switches(const char *src, const char *dst, size_t max_bytes) {
    struct game_seed_rec rec[GAME_SEED_MAX];
    int nrec = 0, added = 0;
    char rec_path[1024];
    if (game_path(rec_path, sizeof(rec_path), dst, GAME_SEED_RECORD) != 0)
        return -1;
    struct stat rst;
    if (lstat(rec_path, &rst) != 0 || S_ISREG(rst.st_mode)) {
        FILE *rf = fopen(rec_path, "r"); /* a symlink, a FIFO or a directory is not our record: do not follow or block */
        if (rf) {
            char line[160];
            while (nrec < GAME_SEED_MAX && fgets(line, sizeof(line), rf) != NULL) {
                char nm[64];
                long sz = 0;
                long long mt = 0;
                if (sscanf(line, "%63s %ld %lld", nm, &sz, &mt) != 3)
                    continue;
                snprintf(rec[nrec].name, sizeof(rec[nrec].name), "%s", nm);
                rec[nrec].size = sz;
                rec[nrec].mtime = mt;
                nrec++;
            }
            fclose(rf);
        }
    }
    DIR *d = opendir(src);
    if (!d)
        return -1;
    struct dirent *e;
    size_t total = 0;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' || strncmp(e->d_name, "ps5-fg-", 7) != 0)
            continue;
        char s_path[1024], d_path[1024];
        if (game_path(s_path, sizeof(s_path), src, e->d_name) != 0 ||
            game_path(d_path, sizeof(d_path), dst, e->d_name) != 0)
            continue;
        struct stat st;
        if (stat(s_path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0)
            continue;
        if ((size_t)st.st_size > max_bytes || total + (size_t)st.st_size > max_bytes)
            continue;
        struct stat dst_st;
        if (lstat(d_path, &dst_st) == 0) {
            /* already there (the game's own, or a copy an older build made): record it, so a later switch off in
             * the menu is not undone by seeing it "missing" from a record that never had it */
            /* a name that does not fit is left unrecorded (a truncated one could match a different switch); the
             * file is still handled normally, it just cannot be remembered and will be seeded again next launch */
            if (game_seed_find(rec, nrec, e->d_name) < 0 && nrec < GAME_SEED_MAX &&
                strlen(e->d_name) < sizeof(rec[nrec].name)) {
                memcpy(rec[nrec].name, e->d_name, strlen(e->d_name) + 1);
                rec[nrec].size = (long)st.st_size;
                rec[nrec].mtime = (long long)st.st_mtime;
                nrec++;
            }
            continue; /* the game's own copy: the menu owns it */
        }
        const int idx = game_seed_find(rec, nrec, e->d_name);
        if (idx >= 0 && rec[idx].size == (long)st.st_size && rec[idx].mtime == (long long)st.st_mtime)
            continue; /* seeded before and deleted there since: a menu switch off, not a missing file */
        FILE *in = fopen(s_path, "rb");
        if (!in)
            continue;
        FILE *out = fopen(d_path, "wb");
        if (!out) {
            fclose(in);
            continue;
        }
        char buf[4096];
        size_t r;
        int ok = 1;
        while ((r = fread(buf, 1, sizeof(buf), in)) > 0)
            if (fwrite(buf, 1, r, out) != r) {
                ok = 0;
                break;
            }
        if (ferror(in))
            ok = 0;
        fclose(in);
        if (fclose(out) != 0)
            ok = 0;
        if (!ok) {
            (void)unlink(d_path);
            continue;
        }
        total += (size_t)st.st_size;
        added++;
        if (idx >= 0) {
            rec[idx].size = (long)st.st_size;
            rec[idx].mtime = (long long)st.st_mtime;
        } else if (nrec < GAME_SEED_MAX && strlen(e->d_name) < sizeof(rec[nrec].name)) {
            memcpy(rec[nrec].name, e->d_name, strlen(e->d_name) + 1);
            rec[nrec].size = (long)st.st_size;
            rec[nrec].mtime = (long long)st.st_mtime;
            nrec++;
        }
    }
    closedir(d);
    struct stat wst;
    if (lstat(rec_path, &wst) != 0 || S_ISREG(wst.st_mode)) {
        /* O_NOFOLLOW: a symlink planted in the game's folder must not redirect the record (and a FIFO must not
         * block the payload); a regular record is replaced, as before */
        const int rfd = open(rec_path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0666);
        if (rfd >= 0) {
            FILE *w = fdopen(rfd, "w");
            if (w) {
                for (int i = 0; i < nrec; i++)
                    fprintf(w, "%s %ld %lld\n", rec[i].name, rec[i].size, rec[i].mtime);
                fclose(w);
            } else {
                close(rfd);
            }
        }
    }
    return added;
}

/* 1: name is in the seed record of dst; fills the recorded size/mtime when asked. That folder owns the switch, so
 * its absence there means the menu turned it off, not that it never arrived. A missing or unreadable record says 0
 * (the old /data behaviour). */
static inline int game_data_seed_record(const char *dst, const char *name, long *size, long long *mtime) {
    char rec_path[1024], line[160], nm[64];
    long sz;
    long long mt;
    if (game_path(rec_path, sizeof(rec_path), dst, GAME_SEED_RECORD) != 0)
        return 0;
    struct stat rst;
    if (lstat(rec_path, &rst) == 0 && !S_ISREG(rst.st_mode))
        return 0; /* a symlink, a FIFO or a directory is not our record */
    FILE *rf = fopen(rec_path, "r");
    if (!rf)
        return 0;
    int known = 0;
    while (fgets(line, sizeof(line), rf) != NULL) {
        if (sscanf(line, "%63s %ld %lld", nm, &sz, &mt) != 3)
            continue;
        if (strcmp(nm, name) == 0) {
            if (size)
                *size = sz;
            if (mtime)
                *mtime = mt;
            known = 1;
            break;
        }
    }
    fclose(rf);
    return known;
}

/* 1: switch `name` is on. The game's own folder wins once the seed has recorded that name: a switch missing there
 * was turned off in the menu, so /data must not turn it back on. Before that (no record), /data still counts, as it
 * did before this build. A source changed by FTP while the switch is off is on again: the seed copies it later in
 * this same launch, so gp_on must not wait one boot for it. */
static inline int game_data_switch_on(const char *ddir, const char *fallback, const char *name) {
    char p[1024];
    struct stat st;
    if (ddir && ddir[0] && strcmp(ddir, "/data") != 0) {
        if (game_path(p, sizeof(p), ddir, name) != 0)
            return 0;
        if (stat(p, &st) == 0)
            return 1;
        long rsize = 0;
        long long rmtime = 0;
        if (game_data_seed_record(ddir, name, &rsize, &rmtime)) {
            struct stat src_st;
            if (fallback && fallback[0] && game_path(p, sizeof(p), fallback, name) == 0 &&
                stat(p, &src_st) == 0 &&
                ((long)src_st.st_size != rsize || (long long)src_st.st_mtime != rmtime))
                return 1; /* an FTP change the seed will copy: on now, not next boot */
            return 0; /* seeded before and missing now: the menu turned it off */
        }
    }
    if (!fallback || !fallback[0] || game_path(p, sizeof(p), fallback, name) != 0)
        return 0;
    return stat(p, &st) == 0;
}

#endif
