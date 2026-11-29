/* m2inj.c as a function of the one payload (ps5fg.c), with early pre-init patching & runtime config */
#define M2INJ_VERIFY one_verify_game /* checks.inc: verify game build before any write */
#define M2INJ_EARLY one_early        /* checks.inc: PSSR-off + arena-shrink + FPS patch while stopped */
#define POLL_MS 2
#define M2INJ_LOG_PATH "/data/ps5-fg-loader.txt"
#define M2INJ_CONFIG 1
#ifndef FW_ALLOW_UNKNOWN
#define FW_ALLOW_UNKNOWN 1
#endif
#define main m2inj_main
int m2inj_main(void);
#include "m2inj.c"
