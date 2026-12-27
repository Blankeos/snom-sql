// The person's own `ssh`, for databases behind a server. Called from a connection's own thread.
#include <arpa/inet.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include "proc.h"
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

extern char **environ;

typedef struct { pid_t pid; int log; bool done; int code; } Ssh;

void snom_nap(uint64_t ms) { usleep((useconds_t)(ms * 1000)); }

// A port nobody is using right now.
uint64_t snom_free_port(void) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    socklen_t n = sizeof a;
    uint64_t port = 0;
    if (bind(s, (struct sockaddr *)&a, n) == 0 && getsockname(s, (struct sockaddr *)&a, &n) == 0) port = ntohs(a.sin_port);
    close(s);
    return port;
}

// The file of this very program.
static void self(char *out) {
#ifdef __APPLE__
    char path[PATH_MAX];
    uint32_t cap = sizeof path;
    if (_NSGetExecutablePath(path, &cap) != 0 || !realpath(path, out)) out[0] = 0;
#else
    if (!realpath("/proc/self/exe", out)) out[0] = 0;
#endif
}

// Starts `ssh` with arguments that each end in a zero byte. `ask` names the secret that answers
// when ssh wants a password: ssh then runs this very program, which prints it.
uint64_t snom_ssh_start(const uint8_t *args, size_t n, const uint8_t *ask, size_t ask_n) {
    char me[PATH_MAX], pass[PATH_MAX + 16], item[512];
    if (ask_n >= sizeof item - 16) return 0;
    char *copy = malloc(n + 1);
    memcpy(copy, args, n);
    copy[n] = 0;
    char *argv[64] = { "/usr/bin/ssh" };
    int c = 1;
    // For trying things out without the person's own config and known hosts.
    char *config = getenv("SNOM_SSH_CONFIG");
    if (config) { argv[c++] = "-F"; argv[c++] = config; }
    for (size_t i = 0; i < n && c < 63; i += strlen(copy + i) + 1) argv[c++] = copy + i;
    int out[2];
    if (pipe(out) != 0) { free(copy); return 0; }
    fcntl(out[0], F_SETFL, O_NONBLOCK);
    fcntl(out[0], F_SETFD, FD_CLOEXEC);
    size_t count = 0, e = 0;
    for (char **v = environ; *v; v++) count++;
    char **env = calloc(count + 4, sizeof *env);
    for (char **v = environ; *v; v++) if (strncmp(*v, "SSH_ASKPASS", 11) != 0) env[e++] = *v;
    if (ask_n) {
        self(me);
        snprintf(pass, sizeof pass, "SSH_ASKPASS=%s", me);
        snprintf(item, sizeof item, "SNOM_ASK=%.*s", (int)ask_n, (const char *)ask);
        env[e++] = pass;
        env[e++] = "SSH_ASKPASS_REQUIRE=force";
        env[e++] = item;
    }
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, out[1], 2);
    posix_spawnattr_t at;
    posix_spawnattr_init(&at);
    short how = 0;
    only_those(&fa, &how);
    posix_spawnattr_setflags(&at, how);
    Ssh *s = calloc(1, sizeof *s);
    int bad = posix_spawn(&s->pid, argv[0], &fa, &at, argv, env);
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&at);
    free(env);
    free(copy);
    close(out[1]);
    if (bad) { close(out[0]); free(s); return 0; }
    s->log = out[0];
    return (uint64_t)s;
}

// 1 while it runs.
uint64_t snom_ssh_alive(uint64_t h) {
    Ssh *s = (Ssh *)h;
    if (!s->done && waitpid(s->pid, &s->code, WNOHANG) == s->pid) s->done = true;
    return !s->done;
}

size_t snom_ssh_log(uint64_t h, uint8_t *out, size_t cap) {
    ssize_t n = read(((Ssh *)h)->log, out, cap);
    return n > 0 ? (size_t)n : 0;
}

void snom_ssh_stop(uint64_t h) {
    Ssh *s = (Ssh *)h;
    if (!s->done) { kill(s->pid, SIGTERM); waitpid(s->pid, &s->code, 0); }
    close(s->log);
    free(s);
}
