/* Optional device-side per-mod enable markers: <state>/enabled/<so>.
 * Fail-closed: if the enabled/ dir is absent or unreadable (ENOENT, EACCES,
 * EMFILE, ...), NO mod is enabled; if it exists, only mods with a marker
 * load. install_mods.py materializes markers for the mods it installs on a
 * fresh install; mod_toggle.py / odji_ctl.py manage them afterwards.
 * Header-only so the host test can exercise the same logic as the loader.
 * MIT, original code. */
#ifndef ODJI_LOADER_MARKER_H
#define ODJI_LOADER_MARKER_H

#include <dirent.h>
#include <stdio.h>
#include <unistd.h>

static inline int odji_marker_enabled(const char *state_dir, const char *name)
{
    char dir[512], p[1024];
    snprintf(dir, sizeof dir, "%s/enabled", state_dir);
    DIR *d = opendir(dir);
    if (!d) return 0; /* fail-closed: absent/unreadable dir => no mods */
    closedir(d);
    snprintf(p, sizeof p, "%s/%s", dir, name);
    return access(p, F_OK) == 0;
}

#endif /* ODJI_LOADER_MARKER_H */
