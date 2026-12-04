/* Host test of VRR pacing's arithmetic (native/m3b3/vrr_pacing.h, /data/ps5-fg-vrr-pacing): the real-frame interval
 * (median / latest of the jobs' ready times, hitches and pauses), the lag, the cap on a job's step and the skip.
 *   bash native/m3b3/tests/run_vrr_pacing_test.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../vrr_pacing.h"

static int g_fail;
#define CHECK(c, ...)                                                                                                  \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(c))                                                                                                      \
        {                                                                                                              \
            g_fail++;                                                                                                  \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                                \
            printf(__VA_ARGS__);                                                                                       \
            printf("\n");                                                                                              \
        }                                                                                                              \
    } while (0)

#define TSC_HZ 1596291048ull /* a console's sceKernelGetTscFrequency */
static uint64_t vb_for(double hz) { return (uint64_t)((double)TSC_HZ / hz + 0.5); }

/* VRR pacing (pm_vrr_*): the interval, the lag, the cap and the skip */
static uint64_t ms_t(double ms) { return (uint64_t)(ms * (double)TSC_HZ / 1000.0 + 0.5); }
static void vrr_tests(void)
{
    const uint64_t vb = vb_for(119.88), lo = 3 * vb, gap = 3 * ms_t(25.0);
    struct pm_vrr v;
    pm_vrr_reset(&v);
    CHECK(pm_vrr_interval(&v) == 0 && pm_vrr_lag(&v) == 0, "empty: no interval, no lag");
    /* steady 30 fps, early timing (started 6 ms after ready) */
    uint64_t r = ms_t(1000.0);
    for (int i = 0; i < 8; i++, r += ms_t(33.3))
        pm_vrr_job(&v, r, r + ms_t(6.0), lo, gap);
    const uint64_t t30 = pm_vrr_interval(&v);
    CHECK(t30 == ms_t(33.3) || t30 + 1 == ms_t(33.3) || t30 == ms_t(33.3) + 1, "30 fps: T %llu", (unsigned long long)t30);
    CHECK(pm_vrr_lag(&v) == ms_t(6.0), "early lag 6 ms");
    /* fps rises to 40: the latest interval wins at once (no overshoot), the median follows */
    pm_vrr_job(&v, r, r + ms_t(6.0), lo, gap);
    r += ms_t(26.0);
    pm_vrr_job(&v, r, r + ms_t(6.0), lo, gap);
    CHECK(pm_vrr_interval(&v) <= ms_t(26.0) + 1, "fps up: T follows the shorter interval at once");
    /* one long frame (a hitch, 60 ms): the median keeps T, the latest does not lengthen it */
    pm_vrr_reset(&v);
    r = ms_t(1000.0);
    for (int i = 0; i < 6; i++, r += ms_t(30.0))
        pm_vrr_job(&v, r, r, lo, gap);
    r += ms_t(30.0);
    pm_vrr_job(&v, r, r, lo, gap);
    const uint64_t th = pm_vrr_interval(&v);
    CHECK(th <= ms_t(30.0) + 1 && th + 1 >= ms_t(30.0), "a 60 ms hitch: T stays 30 ms (%llu)", (unsigned long long)th);
    /* a pause (menu, 500 ms) is not counted; an interval under 3 vblanks is raised to 3 */
    const uint32_t before = v.n_iv;
    r += ms_t(500.0);
    pm_vrr_job(&v, r, r, lo, gap);
    CHECK(v.n_iv == before, "a 500 ms pause is not an interval");
    r += ms_t(10.0);
    pm_vrr_job(&v, r, r, lo, gap);
    CHECK(v.iv[(v.n_iv - 1) % PM_VRR_HIST] == lo, "a 10 ms interval counts as 3 vblanks");
    /* the lag: the smallest recent one (a backlog does not raise it); late timing about one interval */
    pm_vrr_reset(&v);
    r = ms_t(1000.0);
    for (int i = 0; i < 20; i++, r += ms_t(33.3))
        pm_vrr_job(&v, r, r + ms_t(i % 4 == 3 ? 50.0 : 38.0), lo, gap);
    CHECK(pm_vrr_lag(&v) == ms_t(38.0), "late lag: the uncongested 38 ms, not a backlogged 50");

    bool capped = false;
    const uint64_t T = ms_t(33.3), m = ms_t(2.0);
    /* on time (first flip 4 ms after ready + lag, its copy): T / 3, not capped */
    uint64_t st = pm_vrr_step(T, 2, r, ms_t(6.0), r + ms_t(10.0), m, vb, &capped);
    CHECK(st == T / 3 && !capped, "on time: step T/3 (%llu), not capped", (unsigned long long)st);
    /* late timing, on time: lag 38 ms, first flip 42 ms after ready: still T / 3 */
    st = pm_vrr_step(T, 2, r, ms_t(38.0), r + ms_t(42.0), m, vb, &capped);
    CHECK(st == T / 3 && !capped, "late timing on time: T/3");
    /* behind (the first flip 12 ms late): shortened so the real flip lands by ready + lag + T - margin */
    const uint64_t first = r + ms_t(6.0) + ms_t(12.0);
    st = pm_vrr_step(T, 2, r, ms_t(6.0), first, m, vb, &capped);
    CHECK(capped && st < T / 3, "behind: capped (%llu < %llu)", (unsigned long long)st, (unsigned long long)(T / 3));
    CHECK(first + 2 * st <= r + ms_t(6.0) + T - m, "behind: the last flip lands by the next job's start");
    CHECK(st == 0 || st >= vb, "a step is 0 or at least one vblank");
    /* far behind: under one vblank -> back to back */
    st = pm_vrr_step(T, 2, r, ms_t(6.0), r + ms_t(6.0) + ms_t(25.0), m, vb, &capped);
    CHECK(st == 0 && capped, "far behind: back to back");
    /* 40 fps at 120 Hz: T / 3 is one vblank, kept */
    st = pm_vrr_step(3 * vb, 2, r, 0, r, 0, vb, &capped);
    CHECK(st == vb && !capped, "40 fps: one vblank");
    /* no interval yet, or no generated frames: back to back */
    CHECK(pm_vrr_step(0, 2, r, 0, r, m, vb, &capped) == 0, "no T: 0");
    CHECK(pm_vrr_step(T, 0, r, 0, r, m, vb, &capped) == 0, "real only: 0");
    /* the skip: only a queued job whose ready + lag has passed */
    CHECK(!pm_vrr_next_due(false, r, 0, r + T), "nothing queued: wait");
    CHECK(!pm_vrr_next_due(true, r, ms_t(38.0), r + ms_t(20.0)), "late timing: queued but not due yet: wait");
    CHECK(pm_vrr_next_due(true, r, ms_t(6.0), r + ms_t(7.0)), "queued and due: skip the waits");
}
int main(void)
{
    vrr_tests();
    printf("%s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
