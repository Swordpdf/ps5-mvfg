/* module_reason.h (included by ps5fg.c; host-tested by tests/module_reason_test.c) - why the module was not started,
 * from the loader report's own text.
 *
 * The module loader (m3b3/m3b3c.c) writes "module: " lines into the report. The reason is the line it stopped at - its
 * first "ABORT: " - and, when it never said that, its first warning or failure. V0.10 TEST 5V: until now the first line
 * holding " failed" won, and the loader's success line "relocations: N RELATIVE, M imports resolved, 0 failed" holds
 * it, so every stop after the relocations was reported as that line (a tester: "Frame generation did not start:
 * relocations: 10636 RELATIVE, 319 imports resolved, 0 failed"). A count of zero is not a failure; an ABORT is. */
#ifndef MODULE_REASON_H
#define MODULE_REASON_H
#include <stddef.h>
#include <string.h>

/* does [l, e) hold `key`, and not only as "0 <key>" (a count of none) */
static int mr_has(const char *l, const char *e, const char *key) {
    const size_t kl = strlen(key);
    for (const char *f = l; (f = strstr(f, key)) != NULL && f + kl <= e; f += kl) {
        if (key[0] == ' ' && f > l && f[-1] == '0' && (f - 1 == l || f[-2] < '0' || f[-2] > '9'))
            continue; /* "0 failed" */
        return 1;
    }
    return 0;
}

/* text = the report; res gets the reason without its "module: " and "ABORT: " / "WARNING: " ("" when there is none) */
static void module_reason_in(const char *text, char *res, size_t cap) {
    if (cap < 1)
        return;
    res[0] = 0;
    if (cap < 2)
        return;
    const char *best = NULL, *best_e = NULL;
    for (const char *l = text; *l;) {
        const size_t len = strcspn(l, "\n");
        const char *e = l + len;
        if (strncmp(l, "module:", 7) == 0) {
            if (mr_has(l, e, "ABORT")) {
                best = l, best_e = e;
                break; /* where the loader stopped */
            }
            if (!best && (mr_has(l, e, "WARNING") || mr_has(l, e, "FAILED") || mr_has(l, e, " failed")))
                best = l, best_e = e;
        }
        l = *e ? e + 1 : e;
    }
    if (!best)
        return;
    const char *s = best + 7;
    while (s < best_e && *s == ' ')
        s++;
    if (best_e - s >= 9 && strncmp(s, "WARNING: ", 9) == 0)
        s += 9;
    else if (best_e - s >= 7 && strncmp(s, "ABORT: ", 7) == 0)
        s += 7;
    size_t n = (size_t)(best_e - s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '.'))
        n--; /* the notification adds its own full stop */
    if (n >= cap)
        n = cap - 1;
    memcpy(res, s, n);
    res[n] = 0;
}
#endif
