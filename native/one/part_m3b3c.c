/* m3b3c.c as a function of the one payload (ps5fg.c); its embedded module = whatever vk.bin the last m3b3 build made
 * (build.sh checks it is the mvfg one). Its lines also go to the loader log (M3B3C_LOG), marked "module:", and its
 * return value is its verdict (0 ok, 1 stopped before the call, 4 module_start failed, 5 no marker, 6 never returned). */
#include <stdint.h>
#define M3B3C_LOG one_log_module  /* ps5fg.c */
#define M3B3C_CAVE one_cave_thread /* ps5fg.c (cave.inc): the threadblob's place, around other mods (v0.6) */
uintptr_t one_cave_thread(int pid, uintptr_t base);
/* labels.inc (ps5fg.c): the settings labels as a tail of the module's region, read in with the module */
#define M3B3C_TAIL_BYTES one_tail_bytes
#define M3B3C_TAIL_FILL one_tail_fill
#define M3B3C_TAIL_DONE one_tail_done
uint64_t one_tail_bytes(void);
void one_tail_fill(uint8_t *dst, uint64_t va, uint64_t cap, uint64_t base);
void one_tail_done(int pid, uint64_t base);
#define main m3b3c_main
int m3b3c_main(void);
#include "m3b3c.c"
#undef main
/* the blob's size, for cave.inc's layout */
unsigned one_threadblob_len(void);
unsigned one_threadblob_len(void) { return threadblob_blob_len; }
