// Databases that live inside this process: SQLite (mac/sqlite.c) and DuckDB (mac/duck.c).
// Each one runs a statement on its own thread, so the caller can keep looking whether it should stop.
#pragma once
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *at; size_t len, cap; } Pack;

typedef struct Embed {
    // Runs until the batch is full, the rows end, or something goes wrong. 1 more to come, 2 done, 3 failed.
    int (*batch)(struct Embed *e);
    void (*interrupt)(struct Embed *e);
    void *db, *stmt, *extra;
    Pack rows, heads;      // cells: kind, length, bytes; heads: name and type, each ended by 0
    char error[2048];
    int64_t error_at;      // byte offset in the statement, -1 when unknown
    uint64_t limit, given; // rows to give at most, 0 for all
    uint64_t width, changes, at;
    bool more, running, ready;
    int state;
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t done;
} Embed;

static inline void pack_put(Pack *p, const void *from, size_t n) {
    if (p->len + n > p->cap) {
        p->cap = (p->len + n) * 2 + 4096;
        p->at = realloc(p->at, p->cap);
    }
    if (n) memcpy(p->at + p->len, from, n);
    p->len += n;
}
static inline void pack_cell(Pack *p, uint8_t kind, const void *from, uint32_t n) {
    uint8_t head[5] = { kind, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)(n >> 24) };
    pack_put(p, head, 5);
    pack_put(p, from, n);
}
#define BATCH_BYTES (4u << 20)
