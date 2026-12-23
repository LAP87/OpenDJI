/*
 * mod_resource_redirect — the first real odji-mod (original code, MIT).
 *
 * Redirects stock asset paths to our own files under /vendor/odji/resources/
 * inside the goggles' UI process, by interposing the libc file calls. This is
 * the same public pattern tinkerglass documents for its background/font/sounds
 * mods (see mods/NOTICE) — the code here is written from scratch, no
 * tinkerglass/natartos code copied.
 *
 * Rules file: on N3 legacy layout /vendor/odji/resources/redirect.conf, on
 * G3 1400/1600 <state>/resources/redirect.conf (state=/data/local/odji);
 * override with ODJI_REDIRECT_CONF for host tests:
 *
 *     # comment lines start with #
 *     /vendor/etc/fonts/dji_font.png=/vendor/odji/resources/my_font.png
 *     /vendor/etc/sounds/=/vendor/odji/resources/sounds/
 *
 * One rule per line, STOCK=OURS. A rule whose stock side ends with '/' is a
 * prefix rule: every path under it is rewritten the same way.
 *
 * Safety properties:
 *   - READ-ONLY redirection: write opens (O_WRONLY/O_RDWR/O_CREAT/O_TRUNC/
 *     O_APPEND, fopen "w"/"a" modes) always go to the STOCK path, never to the
 *     resource tree. The UI can never write into our files through a redirect.
 *   - A redirect target must exist and be readable, otherwise the stock path
 *     is used untouched (a missing resource file degrades to stock behaviour).
 *   - Rules are loaded once at init(); hooks after that only read them.
 *   - All hooks log to <state>/resource-redirect.log (N3 defaults to
 *     /data/local/tmp/odji), override with ODJI_REDIRECT_LOG, capped so a hot
 *     path cannot fill /data.
 *
 * Interposition scope (important, verified on host in mods/tests):
 *   A dlopen()ed library CANNOT retroactively re-bind the host binary's
 *   already-resolved libc calls. So redirection only applies when this .so is
 *   in LD_PRELOAD itself. mods/host/install_mods.py adds it to the LD_PRELOAD
 *   list automatically (after libodji_loader.so) when it is present in the
 *   build; when loaded only via the loader's dlopen it still loads and logs,
 *   but cannot redirect. That limitation is inherent to ELF interposition, not
 *   to this mod.
 *
 *   Path rule (caught by the host test): glibc dedupes dlopen by PATH. The
 *   LD_PRELOAD path and the loader's mods-dir path must be the SAME FILE PATH,
 *   otherwise the .so is mapped twice with two private rule sets and the
 *   hooks bind to the copy with no rules. install_mods.py preloads
 *   $DEV_ROOT/mod_resource-redirect.so — the same path the loader discovers
 *   — so there is one instance with one rule set.  On G3 1600/1400 the
 *   state dir is /data/local/odji (system_data_file).
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <dlfcn.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/syscall.h>

#include "../../api.h"

#define MAX_RULES 256
#define MAX_PATH 512
#define LOG_CAP 400

/* The interposed symbols MUST be exported: the whole mechanism is LD_PRELOAD
 * symbol interposition, and the framework build uses -fvisibility=hidden. */
#define RR_EXPORT __attribute__((visibility("default")))

typedef struct {
    char stock[MAX_PATH];
    char ours[MAX_PATH];
    size_t stock_len;
    int prefix; /* rule ends with '/' */
} rr_rule_t;

static rr_rule_t g_rules[MAX_RULES];
static int g_nrules;
static int g_loaded;
static FILE *g_log;
static int g_log_lines;
/* map_path() writes into a caller-owned stack buffer: no __thread/emutls in a
 * preloaded library (bionic's emutls runtime deadlocks if called before libc
 * init finishes, and the early __open_2/stat hooks fire during startup). */

static int  (*real_open)(const char *, int, ...);
static int  (*real_open2)(const char *, int);
static FILE *(*real_fopen)(const char *, const char *);
static int  (*real_access)(const char *, int);
static int  (*real_stat)(const char *, struct stat *);

/* Resolve the next implementation only once the constructor has finished.
 * Before then (libc/linker startup calls __open_2/stat), raw syscalls avoid
 * dlsym and any interposition recursion.  After construction, forwarding to
 * RTLD_NEXT preserves the LD_PRELOAD chain (e.g. resource-redirect -> background
 * -> libc). */
static void *rr_next_sym(void **slot, const char *name)
{
    void *p = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
    if (p) return p;
    p = dlsym(RTLD_NEXT, name);
    if (p) __atomic_store_n(slot, p, __ATOMIC_RELEASE);
    return p;
}

static int rr_ready(void)
{
    return __atomic_load_n(&g_loaded, __ATOMIC_ACQUIRE) != 0;
}

static int rr_raw_open(const char *path, int flags, mode_t mode)
{
    return (int)syscall(SYS_openat, -100 /* AT_FDCWD */, path, flags, mode);
}

static int rr_raw_access(const char *path, int amode)
{
#ifdef SYS_faccessat
    return (int)syscall(SYS_faccessat, -100, path, amode, 0);
#else
    return (int)syscall(SYS_access, path, amode);
#endif
}

static int rr_raw_stat(const char *path, struct stat *buf)
{
#ifdef SYS_newfstatat
    return (int)syscall(SYS_newfstatat, -100, path, buf, 0);
#else
    return (int)syscall(SYS_fstatat, -100, path, buf, 0);
#endif
}

static int rr_fopen_flags(const char *mode)
{
    int plus = strchr(mode, '+') != NULL;
    int flags;
    switch (mode[0]) {
        case 'r': flags = plus ? O_RDWR : O_RDONLY; break;
        case 'w': flags = O_CREAT | O_TRUNC | (plus ? O_RDWR : O_WRONLY); break;
        case 'a': flags = O_CREAT | O_APPEND | (plus ? O_RDWR : O_WRONLY); break;
        default: errno = EINVAL; return -1;
    }
    if (strchr(mode, 'x')) flags |= O_EXCL;
    if (strchr(mode, 'e')) flags |= O_CLOEXEC;
    return flags;
}

static FILE *rr_fopen_raw(const char *path, const char *mode)
{
    int flags = rr_fopen_flags(mode);
    if (flags < 0) return NULL;
    int fd = rr_raw_open(path, flags, 0666);
    if (fd < 0) return NULL;
    char fdm[3] = { mode[0], strchr(mode, '+') ? '+' : 0, 0 };
    FILE *f = fdopen(fd, fdm);
    if (!f) close(fd);
    return f;
}

static void logline(const char *fmt, ...)
{
    va_list ap;
    if (!g_log || g_log_lines >= LOG_CAP) return;
    fprintf(g_log, "[%ld] ", (long)time(NULL));
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
    g_log_lines++;
}

static const char *conf_path(void)
{
    const char *p = getenv("ODJI_REDIRECT_CONF");
    static char buf[MAX_PATH];
    if (p && *p) return p;
    /* N3 keeps /vendor/odji/resources; G3 stages under the state dir. */
    const char *sd = odji_state_dir();
    if (!strcmp(sd, ODJI_LEGACY_STATE_DIR))
        return "/vendor/odji/resources/redirect.conf";
    if (odji_state_path(buf, sizeof buf, "resources/redirect.conf") != 0)
        return "/vendor/odji/resources/redirect.conf";
    return buf;
}

static const char *log_path(void)
{
    const char *p = getenv("ODJI_REDIRECT_LOG");
    static char buf[MAX_PATH];
    if (p && *p) return p;
    if (odji_state_path(buf, sizeof buf, "resource-redirect.log") != 0)
        return "/data/local/tmp/odji/resource-redirect.log";
    return buf;
}

/* Returns the replacement path, or NULL to keep the stock path.
 * All probes use raw syscalls: an interposed open/access/stat call can happen
 * before constructors (e.g. from libc/linker startup) and resolving RTLD_NEXT
 * with dlsym there deadlocks on bionic. */
static const char *map_path(const char *path, char *out, size_t outn)
{
    int i;
    if (!path || !out || outn == 0 ||
        !__atomic_load_n(&g_loaded, __ATOMIC_ACQUIRE)) return NULL;
    for (i = 0; i < g_nrules; i++) {
        rr_rule_t *r = &g_rules[i];
        const char *tail;
        char cand[MAX_PATH];
        if (r->prefix) {
            if (strncmp(path, r->stock, r->stock_len) != 0) continue;
            tail = path + r->stock_len;
            if (snprintf(cand, sizeof cand, "%s%s", r->ours, tail)
                >= (int)sizeof cand) continue;
        } else {
            if (strcmp(path, r->stock) != 0) continue;
            snprintf(cand, sizeof cand, "%s", r->ours);
        }
        if (rr_raw_access(cand, R_OK) == 0) {
            logline("redirect: %s -> %s", path, cand);
            if (strlen(cand) + 1 > outn) return NULL;
            memcpy(out, cand, strlen(cand) + 1);
            return out;
        }
        logline("miss (target unreadable): %s -> %s", path, cand);
    }
    return NULL;
}

/* Bionic constructors must not re-enter an interposed symbol or dlsym: the
 * LD_PRELOAD constructor runs before the linker is ready for lazy binding and
 * deadlocks if it calls through our own fopen/open wrappers.  Open the log
 * and rules with a raw syscall + fdopen (neither is interposed). */
static void load_rules(void)
{
    int cfd = rr_raw_open(conf_path(), O_RDONLY | O_CLOEXEC, 0644);
    FILE *f = cfd >= 0 ? fdopen(cfd, "r") : NULL;
    char line[2 * MAX_PATH];
    if (!f) { if (cfd >= 0) close(cfd); __atomic_store_n(&g_loaded, 1, __ATOMIC_RELEASE); return; } /* no rules file = pass-through, still valid */
    while (fgets(line, sizeof line, f) && g_nrules < MAX_RULES) {
        char *eq, *nl;
        rr_rule_t *r;
        nl = line + strlen(line);
        while (nl > line && (nl[-1] == '\n' || nl[-1] == '\r')) *--nl = 0;
        if (line[0] == '#' || line[0] == 0) continue;
        eq = strchr(line, '=');
        if (!eq || eq == line || eq[1] == 0) { logline("bad rule: %s", line); continue; }
        r = &g_rules[g_nrules];
        *eq = 0;
        if (strlen(line) >= MAX_PATH || strlen(eq + 1) >= MAX_PATH) { logline("rule too long: %s", line); continue; }
        strcpy(r->stock, line);
        strcpy(r->ours, eq + 1);
        r->stock_len = strlen(r->stock);
        r->prefix = r->stock_len > 0 && r->stock[r->stock_len - 1] == '/';
        g_nrules++;
    }
    fclose(f);
    __atomic_store_n(&g_loaded, 1, __ATOMIC_RELEASE);
    logline("rules loaded: %d from %s", g_nrules, conf_path());
}

/* ── Interposed entry points ──────────────────────────────────────────── */

static int is_read_only(int flags)
{
    int acc = flags & O_ACCMODE;
    if (acc != O_RDONLY) return 0;
    if (flags & (O_TRUNC | O_APPEND)) return 0;
    return 1;
}

RR_EXPORT int open(const char *path, int flags, ...)
{
    mode_t mode = 0;
    char mapped[MAX_PATH];
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_list ap;
        va_start(ap, flags);
        mode = (mode_t)va_arg(ap, int);
        va_end(ap);
    }
    if (!rr_ready()) return rr_raw_open(path, flags, mode);
    const char *r = is_read_only(flags) ? map_path(path, mapped, sizeof mapped) : NULL;
    const char *target = r ? r : path;
    void *fn = rr_next_sym((void **)&real_open, "open");
    if (fn) return real_open(target, flags, mode);
    return rr_raw_open(target, flags, mode);
}

#ifdef __GLIBC__
RR_EXPORT int open64(const char *path, int flags, ...)
{
    mode_t mode = 0;
    char mapped[MAX_PATH];
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_list ap;
        va_start(ap, flags);
        mode = (mode_t)va_arg(ap, int);
        va_end(ap);
    }
    if (!rr_ready()) return rr_raw_open(path, flags, mode);
    const char *r = is_read_only(flags) ? map_path(path, mapped, sizeof mapped) : NULL;
    const char *target = r ? r : path;
    void *fn = rr_next_sym((void **)&real_open, "open");
    if (fn) return real_open(target, flags, mode);
    return rr_raw_open(target, flags, mode);
}
#endif

RR_EXPORT int __open_2(const char *path, int flags)
{
    char mapped[MAX_PATH];
    if (!rr_ready()) return rr_raw_open(path, flags, 0);
    const char *r = is_read_only(flags) ? map_path(path, mapped, sizeof mapped) : NULL;
    const char *target = r ? r : path;
    void *fn2 = rr_next_sym((void **)&real_open2, "__open_2");
    if (fn2) return real_open2(target, flags);
    void *fn = rr_next_sym((void **)&real_open, "open");
    if (fn) return real_open(target, flags, 0);
    return rr_raw_open(target, flags, 0);
}

RR_EXPORT FILE *fopen(const char *path, const char *mode)
{
    char mapped[MAX_PATH];
    if (!rr_ready()) return rr_fopen_raw(path, mode);
    if (strchr(mode, 'w') || strchr(mode, 'a') || strchr(mode, '+'))
        return rr_fopen_raw(path, mode);
    const char *r = map_path(path, mapped, sizeof mapped);
    const char *target = r ? r : path;
    void *fn = rr_next_sym((void **)&real_fopen, "fopen");
    if (fn) return real_fopen(target, mode);
    return rr_fopen_raw(target, mode);
}

#ifdef __GLIBC__
RR_EXPORT FILE *fopen64(const char *path, const char *mode)
{
    return fopen(path, mode);
}
#endif

RR_EXPORT int access(const char *path, int amode)
{
    char mapped[MAX_PATH];
    if (!rr_ready()) return rr_raw_access(path, amode);
    if (amode != R_OK) {
        void *fn = rr_next_sym((void **)&real_access, "access");
        if (fn) return real_access(path, amode);
        return rr_raw_access(path, amode);
    }
    const char *r = map_path(path, mapped, sizeof mapped);
    const char *target = r ? r : path;
    void *fn = rr_next_sym((void **)&real_access, "access");
    if (fn) return real_access(target, amode);
    return rr_raw_access(target, amode);
}

RR_EXPORT int stat(const char *path, struct stat *buf)
{
    char mapped[MAX_PATH];
    if (!rr_ready()) return rr_raw_stat(path, buf);
    const char *r = map_path(path, mapped, sizeof mapped);
    const char *target = r ? r : path;
    void *fn = rr_next_sym((void **)&real_stat, "stat");
    if (fn) return real_stat(target, buf);
    return rr_raw_stat(target, buf);
}

#ifdef __GLIBC__
RR_EXPORT int stat64(const char *path, struct stat64 *buf)
{
    return stat(path, (struct stat *)buf);
}
#endif

/* ── odji-mod plumbing ────────────────────────────────────────────────── */

static int mod_init(void)
{
    /* The loader dlopen()s us from the mods dir AND install_mods.py puts us
     * in LD_PRELOAD. glibc dedupes dlopen by PATH, so both must use the same
     * path or the file is mapped twice with two private rule sets (caught by
     * mods/tests on the host). Even then the loader calls init() once per
     * dlopen, so guard anyway: */
    if (__atomic_load_n(&g_loaded, __ATOMIC_ACQUIRE)) { logline("resource-redirect: init called again, skipped"); return 0; }
    int lfd = rr_raw_open(log_path(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);
    g_log = lfd >= 0 ? fdopen(lfd, "a") : NULL; /* raw open avoids dlsym during constructor */
    if (!g_log) { if (lfd >= 0) close(lfd); return 1; }
    load_rules();
    logline("resource-redirect: init, rules=%d", g_nrules);
    return 0; /* pass-through mode (no rules) is still a valid state */
}

/* Direct-preload support: the E420Z loader starts the UI from dji_services
 * with LD_PRELOAD=<this .so> (no odji loader to call init). The constructor
 * loads the rules; mod_init's g_loaded guard makes the loader's later call a
 * no-op. */
__attribute__((constructor)) static void rr_ctor(void)
{
    mod_init();
}

static void mod_exit(void)
{
    if (g_log) { logline("resource-redirect: exit"); fclose(g_log); g_log = NULL; }
}

static int mod_menu(const char *label, odji_menu_cb cb, void *user)
{
    (void)label; (void)cb; (void)user;
    logline("resource-redirect: menu register requested (bridge not implemented yet)");
    return 0;
}

static const odji_mod_t MOD = {
    .name = "resource-redirect",
    .version = "0.1.0",
    .api_version = ODJI_MOD_API_VERSION,
    .init = mod_init,
    .exit = mod_exit,
    .register_menu = mod_menu,
};

ODJI_MOD_API_EXPORT const odji_mod_t *odji_mod_entry(void)
{
    return &MOD;
}
