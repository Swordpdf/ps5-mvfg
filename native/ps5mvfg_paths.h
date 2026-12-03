/* ps5mvfg_paths.h - every file this project owns on the console lives under one folder:
 *
 *   /data/ps5-mvfg/             settings flags, runtime state, player patches and the Lossless.dll folder
 *   /data/ps5-mvfg/logs/        every log, diagnostic dump and capture
 *   /data/ps5-mvfg/ps5-lsfg/    Lossless.dll and the loader's module image
 *   /data/ps5-mvfg/ps5-fg-patches/  the player's XML patches
 *
 * The one path outside it is read-only input from another tool: the PS Patch System's
 * /data/user/patches/xml_prospero/PPSA38500.xml (native/one/user_patches.inc).
 *
 * Every console writer includes this file and calls ps5mvfg_mkdirs() before its first write. The driver reaches it as
 * "../native/ps5mvfg_paths.h"; the module build copies it next to the staged sources in /tmp (native/m3b3/setup.sh). */
#ifndef PS5MVFG_PATHS_H
#define PS5MVFG_PATHS_H

#define PS5MVFG_DIR        "/data/ps5-mvfg"
#define PS5MVFG_LOG_DIR    PS5MVFG_DIR "/logs"
#define PS5MVFG_LSFG_DIR   PS5MVFG_DIR "/ps5-lsfg"
#define PS5MVFG_PATCH_DIR  PS5MVFG_DIR "/ps5-fg-patches"
#define PS5MVFG_PRESET_DIR PS5MVFG_DIR "/ps5-fg-presets"

/* path of a settings flag / runtime file in the root folder */
#define PS5MVFG_FILE(name)  PS5MVFG_DIR "/" name
/* path of a log, dump or capture in the logs folder */
#define PS5MVFG_LOG(name)   PS5MVFG_LOG_DIR "/" name
/* Lossless.dll / module.img */
#define PS5MVFG_ASSET(name) PS5MVFG_LSFG_DIR "/" name

#ifndef PS5MVFG_NO_MKDIR
#include <sys/stat.h>
/* create the folders every writer expects. Safe to call more than once; the payload and each standalone tool call
 * it before their first write. The in-game module calls it too (it can be loaded without the payload). */
static inline void ps5mvfg_mkdirs(void) {
    (void)mkdir(PS5MVFG_DIR, 0777);
    (void)mkdir(PS5MVFG_LOG_DIR, 0777);
    (void)mkdir(PS5MVFG_LSFG_DIR, 0777);
    (void)mkdir(PS5MVFG_PATCH_DIR, 0777);
    (void)mkdir(PS5MVFG_PRESET_DIR, 0777);
}
#endif

#endif /* PS5MVFG_PATHS_H */