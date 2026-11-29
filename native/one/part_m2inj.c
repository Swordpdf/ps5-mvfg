/* m2inj.c as a function of the one payload (gta6fg.c), with its game-version check hook (M2INJ_VERIFY) */
#define M2INJ_VERIFY one_verify_game /* gta6fg.c (checks.inc): the game-version check before any write */
#define M2INJ_EARLY one_early       /* gta6fg.c (checks.inc): the console-mode stub, the moment the game's code is mapped */
#define POLL_MS 2                    /* fast: the stub must be in before the game's start-up code asks (see checks.inc) */
#define main m2inj_main
int m2inj_main(void);
#include "m2inj.c"
