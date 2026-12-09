/* Host test of the "did not start" reason (native/one/module_reason.h).
 *   bash native/one/tests/run_module_reason_test.sh */
#include <stdio.h>
#include <string.h>

#include "../module_reason.h"

static int g_fail;
static void is(const char *what, const char *report, const char *want) {
    char got[200];
    memset(got, '#', sizeof(got));
    module_reason_in(report, got, sizeof(got));
    if (strcmp(got, want) != 0) {
        printf("FAIL %s: got \"%s\", want \"%s\"\n", what, got, want);
        g_fail++;
    }
}

int main(void) {
    /* 1. the tester's report: the relocations went well, the loader stopped after them */
    is("an ABORT after the relocations",
       "ps5-fg: the game started\n"
       "module: relocations: 10636 RELATIVE, 319 imports resolved, 0 failed\n"
       "module: ABORT: cannot write /data/ps5-fg/state/module.img (errno 13)\n"
       "module: m3b2c: done\n",
       "cannot write /data/ps5-fg/state/module.img (errno 13)");
    /* 2. a count of none is no reason; a real count is */
    is("no failure at all", "module: relocations: 10636 RELATIVE, 319 imports resolved, 0 failed\nmodule: started\n", "");
    is("imports that failed", "module: relocations: 10636 RELATIVE, 317 imports resolved, 2 failed\n",
       "relocations: 10636 RELATIVE, 317 imports resolved, 2 failed");
    is("ten failed is not none", "module: relocations: 1 RELATIVE, 1 imports resolved, 10 failed\n",
       "relocations: 1 RELATIVE, 1 imports resolved, 10 failed");
    /* 3. the stop wins over a warning before it; with no stop the first warning or failure is it */
    is("a warning, then the stop", "module: WARNING: the game cannot reach /data\nmodule: ABORT: install writes failed\n",
       "install writes failed");
    is("the first warning", "x\nmodule: fine\nmodule: WARNING: one.\nmodule: the second FAILED\n", "one");
    is("a failure in words", "module: the image read failed (errno 5)\n", "the image read failed (errno 5)");
    /* 4. only the loader's own lines, whole lines, Windows line ends, no last newline */
    is("other lines", "ps5-fg: FAILED to arm\nm2inj: ABORT\n", "");
    is("a key on the next line", "module: fine\nABORT: not the loader's\n", "");
    is("CRLF", "module: ABORT: no PT_DYNAMIC\r\nmodule: done\r\n", "no PT_DYNAMIC");
    is("no last newline", "module: ABORT: GOT swap failed", "GOT swap failed");
    is("an empty report", "", "");
    /* 5. the result fits what it is given */
    {
        char small[8];
        module_reason_in("module: ABORT: 0123456789\n", small, sizeof(small));
        if (strcmp(small, "0123456") != 0)
            printf("FAIL a short buffer: \"%s\"\n", small), g_fail++;
        char one[1] = {'#'};
        module_reason_in("module: ABORT: x\n", one, sizeof(one));
        if (one[0] != 0)
            printf("FAIL a one-byte buffer\n"), g_fail++;
    }
    printf(g_fail ? "module_reason_test: %d FAILED\n" : "module_reason_test: PASS\n", g_fail);
    return g_fail != 0;
}
