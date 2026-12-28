// Makes the pieces of a zip file smaller, one part at a time, with the zlib that comes with macOS.
#include <stdint.h>
#include <stdlib.h>
#include <zlib.h>

// A stream without zlib's own head and tail, as zip files want it. 0 when there is no memory for one.
uint64_t snom_press_open(uint64_t level) {
    z_stream *z = calloc(1, sizeof *z);
    if (z && deflateInit2(z, (int)level, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) { free(z); z = NULL; }
    return (uint64_t)(uintptr_t)z;
}

// Takes all of `raw` and puts what is ready into `out`. After the `last` part, everything is. UINT64_MAX when `out`
// was too small to be sure of that.
uint64_t snom_press_part(uint64_t h, const uint8_t *raw, size_t n, uint64_t last, uint8_t *out, size_t cap) {
    z_stream *z = (z_stream *)(uintptr_t)h;
    if (!z || n > UINT32_MAX || cap > UINT32_MAX) return UINT64_MAX;
    z->next_in = (Bytef *)(uintptr_t)raw; z->avail_in = (uInt)n;
    z->next_out = out; z->avail_out = (uInt)cap;
    int got = deflate(z, last ? Z_FINISH : Z_NO_FLUSH);
    int done = last ? got == Z_STREAM_END : got == Z_OK || (got == Z_BUF_ERROR && n == 0);
    return done && z->avail_in == 0 && z->avail_out > 0 ? cap - z->avail_out : UINT64_MAX;
}

void snom_press_close(uint64_t h) {
    z_stream *z = (z_stream *)(uintptr_t)h;
    if (z) { deflateEnd(z); free(z); }
}
