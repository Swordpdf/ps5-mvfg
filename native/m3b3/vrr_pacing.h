/* vrr_pacing.h - VRR pacing's arithmetic (/data/ps5-fg-vrr-pacing), kept apart from the module's state so that the host
 * test (native/m3b3/tests/vrr_pacing_test.c, run_vrr_pacing_test.sh) runs the very code the module runs.
 * loop_label_inline.inc includes it; nothing here reads a global, calls the system or allocates. C and C++. */
#ifndef VRR_PACING_H
#define VRR_PACING_H
#include <stdbool.h>
#include <stdint.h>

/* ---- VRR pacing (2026-12-04, /data/ps5-fg-vrr-pacing): a job's flips spread over the real-frame interval ----
 * On a VRR screen a waiting flip ends the frame after one vblank of the output mode, so flips sent back to back go out
 * one vblank apart and the real frame holds the rest of the interval. The present thread instead puts flip k of a job
 * at (its first flip) + k * step. Times are tsc ticks.
 *  - T, the real-frame interval: from the jobs' ready times (when the worker queued them, at the game's rate in either
 *    timing) - not from when the present thread got to them, which drifts once it is behind. The median of the last
 *    PM_VRR_HIST intervals, or the latest when shorter: a step a little short costs nothing, one too long pushes the
 *    next job back (t54 at EARLY: fps rising under a lagging average).
 *  - lag: a job's present start minus its ready time when the present thread was not behind - the least of the last
 *    PM_VRR_LAGS jobs. About one interval with the late timing (the block runs a frame later), a few ms with early.
 *  - the cap: the job's last flip lands by ready + lag + T - margin, where the next job is due to start; the step
 *    shrinks to fit (counted as capped), under one vblank it is 0 (back to back, as without the switch).
 *  - the skip: once the next job is queued and due (its ready + lag has passed) the remaining waits go. */
#define PM_VRR_HIST 5
#define PM_VRR_LAGS 16
struct pm_vrr
{
    uint64_t iv[PM_VRR_HIST];
    uint32_t n_iv;
    uint64_t lag[PM_VRR_LAGS];
    uint32_t n_lag;
    uint64_t last_ready;
};
static inline void pm_vrr_reset(struct pm_vrr *v)
{
    for (uint32_t i = 0; i < PM_VRR_HIST; i++)
        v->iv[i] = 0;
    for (uint32_t i = 0; i < PM_VRR_LAGS; i++)
        v->lag[i] = 0;
    v->n_iv = v->n_lag = 0;
    v->last_ready = 0;
}
/* a job: queued at ready, its present started at start. lo: the shortest interval counted (gens + 1 vblanks);
 * an interval over max_gap is a pause (menus, a reset) and not counted */
static inline void pm_vrr_job(struct pm_vrr *v, uint64_t ready, uint64_t start, uint64_t lo, uint64_t max_gap)
{
    if (v->last_ready && ready > v->last_ready)
    {
        uint64_t d = ready - v->last_ready;
        if (d < lo)
            d = lo;
        if (d <= max_gap)
            v->iv[v->n_iv++ % PM_VRR_HIST] = d;
    }
    v->last_ready = ready;
    v->lag[v->n_lag++ % PM_VRR_LAGS] = start > ready ? start - ready : 0;
}
/* T: the median of the recent intervals (the lower middle of an even count), or the latest when shorter; 0 = none */
static inline uint64_t pm_vrr_interval(const struct pm_vrr *v)
{
    const uint32_t m = v->n_iv < PM_VRR_HIST ? v->n_iv : PM_VRR_HIST;
    if (!m)
        return 0;
    uint64_t s[PM_VRR_HIST];
    for (uint32_t i = 0; i < m; i++)
    {
        uint64_t x = v->iv[i];
        uint32_t j = i;
        for (; j > 0 && s[j - 1] > x; j--)
            s[j] = s[j - 1];
        s[j] = x;
    }
    const uint64_t med = s[(m - 1) / 2], latest = v->iv[(v->n_iv - 1) % PM_VRR_HIST];
    return latest < med ? latest : med;
}
/* the smallest of the recent lags (0 = none yet) */
static inline uint64_t pm_vrr_lag(const struct pm_vrr *v)
{
    const uint32_t m = v->n_lag < PM_VRR_LAGS ? v->n_lag : PM_VRR_LAGS;
    uint64_t best = 0;
    for (uint32_t i = 0; i < m; i++)
        if (i == 0 || v->lag[i] < best)
            best = v->lag[i];
    return best;
}
/* the step between a job's flips, once its first went out at first: T / (gens + 1), shortened so that flip gens lands by
 * ready + lag + T - margin (*capped); 0 = back to back (no T, no generated frames, or a step under one vblank vb) */
static inline uint64_t pm_vrr_step(uint64_t t, uint32_t gens, uint64_t ready, uint64_t lag, uint64_t first,
                                   uint64_t margin, uint64_t vb, bool *capped)
{
    *capped = false;
    if (!t || !gens)
        return 0;
    uint64_t step = t / ((uint64_t)gens + 1);
    const uint64_t end = ready + lag + (t > margin ? t - margin : 0);
    if (first + step * gens > end)
    {
        step = end > first ? (end - first) / gens : 0;
        *capped = true;
    }
    return step < vb ? 0 : step;
}
/* the next job is queued and due to start: the remaining waits of this one go */
static inline bool pm_vrr_next_due(bool queued, uint64_t next_ready, uint64_t lag, uint64_t now)
{
    return queued && next_ready + lag <= now;
}

#endif /* VRR_PACING_H */
