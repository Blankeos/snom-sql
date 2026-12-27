// What both kinds of helper programs need: where programs live, and everything one has started.
#pragma once
#include <dirent.h>
#include <fcntl.h>
#include <ftw.h>
#include <limits.h>
#include <spawn.h>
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

static inline bool runs(const char *path) { struct stat s; return stat(path, &s) == 0 && S_ISREG(s.st_mode) && access(path, X_OK) == 0; }

static inline size_t add_dir(char *list, size_t n, size_t cap, const char *dir) {
    size_t l = strlen(dir);
    if (dir[0] != '/' || n + l + 2 > cap) return n;
    if (n) list[n++] = ':';
    memcpy(list + n, dir, l + 1);
    return n + l;
}

// The person's own PATH, then where tools usually live: an app opened with a click is not told about those.
static inline void search_path(char *list, size_t cap) {
    size_t n = 0;
    list[0] = 0;
    const char *own = getenv("PATH"), *home = getenv("HOME");
    char *copy = strdup(own ? own : ""), *rest = copy, *one;
    while ((one = strsep(&rest, ":"))) n = add_dir(list, n, cap, one);
    free(copy);
    static const char *mine[] = { ".local/bin", ".bun/bin", ".opencode/bin", ".cargo/bin", ".volta/bin", ".npm-global/bin", "Library/pnpm", ".local/share/pnpm", ".deno/bin", "go/bin", ".local/share/mise/shims", ".asdf/shims" };
    char dir[PATH_MAX];
#ifdef __APPLE__
    n = add_dir(list, n, cap, "/opt/homebrew/bin");
#else
    n = add_dir(list, n, cap, "/home/linuxbrew/.linuxbrew/bin");
    n = add_dir(list, n, cap, "/snap/bin");
#endif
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

// A program that is started gets the files it is given and no others.
static inline void only_those(posix_spawn_file_actions_t *files, short *how) {
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
    (void)files;
    *how |= POSIX_SPAWN_CLOEXEC_DEFAULT;
#else
    (void)how;
    posix_spawn_file_actions_addclosefrom_np(files, 3);
#endif
}

// A process and when it began, because a number alone may be given to somebody else's program.
typedef struct { pid_t pid; uint64_t began; } Kin;

#ifndef __APPLE__
// What Linux says about a process: who started it, and when.
static inline bool stat_of(pid_t pid, pid_t *parent, uint64_t *when) {
    char path[64], line[1024];
    snprintf(path, sizeof path, "/proc/%d/stat", pid);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    ssize_t n = read(fd, line, sizeof line - 1);
    close(fd);
    if (n <= 0) return false;
    line[n] = 0;
    // The name comes before these, and may hold anything, also a bracket.
    char *rest = strrchr(line, ')');
    unsigned long long at;
    if (!rest || sscanf(rest + 1, " %*c %d %*d %*d %*d %*d %*u %*u %*u %*u %*u %*u %*u %*d %*d %*d %*d %*d %*d %llu", parent, &at) != 2) return false;
    *when = at;
    return true;
}
#endif

static inline uint64_t began(pid_t pid) {
#ifdef __APPLE__
    struct proc_bsdinfo i;
    if (proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &i, sizeof i) == sizeof i) return i.pbi_start_tvsec * 1000000 + i.pbi_start_tvusec;
#else
    pid_t parent;
    uint64_t when;
    if (stat_of(pid, &parent, &when)) return when;
#endif
    return 0;
}

// Everything below a process, also what moved itself to another group.
static inline int family(pid_t pid, Kin *out, int n, int cap) {
#ifdef __APPLE__
    pid_t kids[256];
    int got = proc_listchildpids(pid, kids, sizeof kids);
    for (int i = 0; i < got && n < cap; i++) { out[n++] = (Kin){ kids[i], began(kids[i]) }; n = family(kids[i], out, n, cap); }
#else
    DIR *all = opendir("/proc");
    struct dirent *e;
    while (all && n < cap && (e = readdir(all))) {
        pid_t kid = atoi(e->d_name), parent;
        uint64_t when;
        if (kid > 1 && stat_of(kid, &parent, &when) && parent == pid) { out[n++] = (Kin){ kid, when }; n = family(kid, out, n, cap); }
    }
    if (all) closedir(all);
#endif
    return n;
}

// For `nftw`, from the bottom up. A link is removed, not followed.
static inline int drop(const char *path, const struct stat *s, int kind, struct FTW *f) { (void)s; (void)kind; (void)f; remove(path); return 0; }
