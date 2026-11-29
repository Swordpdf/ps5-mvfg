/* m2inj.c as a function of the one payload (gta6fg.c), with its game-version check hook (M2INJ_VERIFY) */
#define M2INJ_VERIFY one_verify_game /* gta6fg.c (checks.inc): the game-version check before any write */
#define M2INJ_LOG_PATH "/data/gta6-fg-loader.txt" /* gta6fg.c's LOG_PATH: m2inj's report goes into the same file */
#define main m2inj_main
int m2inj_main(void);
#include "m2inj.c"
