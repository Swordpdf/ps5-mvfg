/* m2inj.c as a function of the one payload (ps5fg.c), with early pre-init patching & opt-in config */
#define M2INJ_VERIFY one_verify_game /* checks.inc: strict game-version check before any write */
#define M2INJ_EARLY one_early        /* checks.inc: PSSR-off + optional arena-shrink/FPS while stopped */
#define POLL_MS 2
#define M2INJ_LOG_PATH "/data/ps5-fg-loader.txt"
#define M2INJ_CONFIG 1
#define main m2inj_main
int m2inj_main(void);
#include "m2inj.c"
