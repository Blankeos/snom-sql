#include "embed.h"
#include <errno.h>
#include <sys/time.h>

static void *work(void *arg) {
    Embed *e = arg;
    int s = e->batch(e);
    pthread_mutex_lock(&e->lock);
    e->state = s;
    e->ready = true;
    pthread_cond_signal(&e->done);
    pthread_mutex_unlock(&e->lock);
    return NULL;
}

/// Starts working on the next batch of rows.
uint64_t snom_embed_go(uint64_t h) {
    Embed *e = (Embed *)h;
    e->rows.len = 0;
    e->ready = false;
    e->running = pthread_create(&e->thread, NULL, work, e) == 0;
    return e->running;
}

/// Waits up to `ms`. 0 still busy, 1 rows and more to come, 2 rows and done, 3 failed.
uint64_t snom_embed_wait(uint64_t h, uint64_t ms) {
    Embed *e = (Embed *)h;
    if (!e->running) return 3;
    struct timeval now;
    gettimeofday(&now, NULL);
    uint64_t us = (uint64_t)now.tv_usec + ms * 1000;
    struct timespec until = { now.tv_sec + (time_t)(us / 1000000), (long)(us % 1000000) * 1000 };
    pthread_mutex_lock(&e->lock);
    while (!e->ready) if (pthread_cond_timedwait(&e->done, &e->lock, &until) == ETIMEDOUT) break;
    bool ready = e->ready;
    pthread_mutex_unlock(&e->lock);
    if (!ready) return 0;
    pthread_join(e->thread, NULL);
    e->running = false;
    return (uint64_t)e->state;
}

void snom_embed_stop(uint64_t h) { Embed *e = (Embed *)h; e->interrupt(e); }

/// 0 rows, 1 heads.
uint64_t snom_embed_size(uint64_t h, uint64_t which) { Embed *e = (Embed *)h; return which ? e->heads.len : e->rows.len; }

void snom_embed_copy(uint64_t h, uint64_t which, uint8_t *out, size_t cap) {
    Embed *e = (Embed *)h;
    Pack *p = which ? &e->heads : &e->rows;
    memcpy(out, p->at, p->len < cap ? p->len : cap);
}

/// 0 rows changed, 1 where the error is (from 1, 0 unknown), 2 whether rows were left behind, 3 columns.
uint64_t snom_embed_fact(uint64_t h, uint64_t which) {
    Embed *e = (Embed *)h;
    switch (which) {
        case 0: return e->changes;
        case 1: return (uint64_t)(e->error_at + 1);
        case 2: return e->more;
        default: return e->width;
    }
}

uint64_t snom_embed_error(uint64_t h, uint8_t *out, size_t cap) {
    Embed *e = (Embed *)h;
    size_t n = strlen(e->error);
    if (n > cap) n = cap;
    memcpy(out, e->error, n);
    return n;
}

// Where `~` is. Threads of Blood may not read the environment themselves.
uint64_t snom_embed_home(uint8_t *out, size_t cap) {
    const char *h = getenv("HOME");
    size_t n = h ? strlen(h) : 0;
    if (n > cap) return 0;
    if (n) memcpy(out, h, n);
    return n;
}

// One flag for each lane. The window raises it and the lane's thread looks at it, so it has to be atomic.
static _Atomic uint64_t flags[64];
uint64_t snom_flag(uint64_t lane) { return lane < 64 ? flags[lane] : 0; }
void snom_flag_raise(uint64_t lane, uint64_t up) { if (lane < 64) flags[lane] = up; }
