// What both kinds of helper programs need: where programs live on a Mac, and everything one has started.
#pragma once
#include <dirent.h>
#include <fcntl.h>
#include <ftw.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <libproc.h>
#endif

static bool runs(const char *path) { struct stat s; return stat(path, &s) == 0 && S_ISREG(s.st_mode) && access(path, X_OK) == 0; }

static size_t add_dir(char *list, size_t n, size_t cap, const char *dir) {
    size_t l = strlen(dir);
    if (dir[0] != '/' || n + l + 2 > cap) return n;
    if (n) list[n++] = ':';
    memcpy(list + n, dir, l + 1);
    return n + l;
}

// The person's own PATH, then where tools usually live: an app opened from the Dock is not told about those.
static void search_path(char *list, size_t cap) {
    size_t n = 0;
    list[0] = 0;
    const char *own = getenv("PATH"), *home = getenv("HOME");
    char *copy = strdup(own ? own : ""), *rest = copy, *one;
    while ((one = strsep(&rest, ":"))) n = add_dir(list, n, cap, one);
    free(copy);
    static const char *mine[] = { ".local/bin", ".bun/bin", ".opencode/bin", ".cargo/bin", ".volta/bin", ".npm-global/bin", "Library/pnpm", ".local/share/pnpm", ".deno/bin", "go/bin", ".local/share/mise/shims", ".asdf/shims" };
    char dir[PATH_MAX];
    n = add_dir(list, n, cap, "/opt/homebrew/bin");
    n = add_dir(list, n, cap, "/usr/local/bin");
    if (home) {
        for (size_t i = 0; i < sizeof mine / sizeof *mine; i++) { snprintf(dir, sizeof dir, "%s/%s", home, mine[i]); n = add_dir(list, n, cap, dir); }
        // nvm keeps one folder for each version of node. The newest is the best guess.
        snprintf(dir, sizeof dir, "%s/.nvm/versions/node", home);
        DIR *d = opendir(dir);
        if (d) {
            int best[3] = { -1, 0, 0 };
            struct dirent *e;
            while ((e = readdir(d))) {
                int v[3] = { 0, 0, 0 };
                if (sscanf(e->d_name, "v%d.%d.%d", &v[0], &v[1], &v[2]) == 3 && (v[0] > best[0] || (v[0] == best[0] && (v[1] > best[1] || (v[1] == best[1] && v[2] > best[2]))))) memcpy(best, v, sizeof v);
            }
            closedir(d);
            if (best[0] >= 0) { snprintf(dir, sizeof dir, "%s/.nvm/versions/node/v%d.%d.%d/bin", home, best[0], best[1], best[2]); n = add_dir(list, n, cap, dir); }
        }
    }
    static const char *base[] = { "/usr/bin", "/bin", "/usr/sbin", "/sbin" };
    for (int i = 0; i < 4; i++) n = add_dir(list, n, cap, base[i]);
}

// A process and when it began, because a number alone may be given to somebody else's program.
typedef struct { pid_t pid; uint64_t began; } Kin;

static uint64_t began(pid_t pid) {
#ifdef __APPLE__
    struct proc_bsdinfo i;
    if (proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &i, sizeof i) == sizeof i) return i.pbi_start_tvsec * 1000000 + i.pbi_start_tvusec;
#else
    (void)pid;
#endif
    return 0;
}

// Everything below a process, also what moved itself to another group.
static int family(pid_t pid, Kin *out, int n, int cap) {
#ifdef __APPLE__
    pid_t kids[256];
    int got = proc_listchildpids(pid, kids, sizeof kids);
    for (int i = 0; i < got && n < cap; i++) { out[n++] = (Kin){ kids[i], began(kids[i]) }; n = family(kids[i], out, n, cap); }
#else
    (void)pid; (void)out; (void)cap;
#endif
    return n;
}

// For `nftw`, from the bottom up. A link is removed, not followed.
static int drop(const char *path, const struct stat *s, int kind, struct FTW *f) { (void)s; (void)kind; (void)f; remove(path); return 0; }
