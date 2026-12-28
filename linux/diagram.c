// Paints a diagram from the marks core/diagram_out.blood packs, and writes it as a PNG. mac/diagram.c does the same with
// the Mac's own drawing. Everything in a diagram is opaque: boxes with round corners, lines and words.
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

typedef struct { const uint8_t *p, *end; int bad; } Marks;
typedef struct { uint8_t *px; int w, h; double x, y, k; } Paper;

static uint32_t whole(Marks *m) {
    if (m->end - m->p < 4) { m->bad = 1; return 0; }
    uint32_t n; memcpy(&n, m->p, 4); m->p += 4; return n;
}
static double number(Marks *m) { uint32_t n = whole(m); float f; memcpy(&f, &n, 4); if (!isfinite(f)) { m->bad = 1; return 0; } return f; }
static uint8_t byte_of(Marks *m) { if (m->p >= m->end) { m->bad = 1; return 0; } return *m->p++; }

// `hypot` would need a newer system than the rest of the app does.
static double length(double x, double y) { return sqrt(x * x + y * y); }

// How much of a pixel is covered, from 0 to 1, by ink on top of what is there.
static void blend(Paper *g, int x, int y, double part, uint32_t c) {
    if (x < 0 || y < 0 || x >= g->w || y >= g->h || part <= 0) return;
    if (part > 1) part = 1;
    uint8_t *p = g->px + ((size_t)y * (size_t)g->w + (size_t)x) * 3;
    for (int i = 0; i < 3; i++) p[i] = (uint8_t)lround(p[i] + ((int)((c >> (16 - 8 * i)) & 255) - p[i]) * part);
}

static int within(double v, int most) { return v < 0 ? 0 : v > most ? most : (int)v; }

static void box(Paper *g, double x, double y, double w, double h, double round, uint32_t c) {
    x = (x - g->x) * g->k; y = (y - g->y) * g->k; w *= g->k; h *= g->k; round = fmin(round * g->k, fmin(w, h) / 2);
    double cx = x + w / 2, cy = y + h / 2;
    int x1 = within(ceil(x + w) + 1, g->w), y1 = within(ceil(y + h) + 1, g->h);
    for (int j = within(floor(y) - 1, g->h); j < y1; j++) for (int i = within(floor(x) - 1, g->w); i < x1; i++) {
        double dx = fabs(i + 0.5 - cx) - w / 2 + round, dy = fabs(j + 0.5 - cy) - h / 2 + round;
        double far = length(fmax(dx, 0), fmax(dy, 0)) + fmin(fmax(dx, dy), 0) - round;
        blend(g, i, j, 0.5 - far, c);
    }
}

// How much of the pixel at (x, y) a stretch of line covers.
static double cover(const double a[2], const double b[2], double half, double x, double y) {
    double dx = b[0] - a[0], dy = b[1] - a[1], len = dx * dx + dy * dy, px = x - a[0], py = y - a[1];
    double t = len > 0 ? fmin(fmax((px * dx + py * dy) / len, 0), 1) : 0;
    return fmin(fmax(half + 0.5 - length(px - t * dx, py - t * dy), 0), 1);
}

// From `a` to `b`. `was` is where the line came from before `a`: what it covered there is not covered twice.
static void line(Paper *g, const double *was, const double a[2], const double b[2], double half, uint32_t c) {
    double r = half + 1;
    int x0 = within(floor(fmin(a[0], b[0]) - r), g->w), x1 = within(ceil(fmax(a[0], b[0]) + r), g->w);
    int y0 = within(floor(fmin(a[1], b[1]) - r), g->h), y1 = within(ceil(fmax(a[1], b[1]) + r), g->h);
    for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
        double part = cover(a, b, half, i + 0.5, j + 0.5), had = was && part > 0 ? cover(was, a, half, i + 0.5, j + 0.5) : 0;
        if (part > had) blend(g, i, j, (part - had) / (1 - had), c);
    }
}

// ---- Words. The first font of each weight, and others found for letters it does not have.

enum { FACES = 12 };
typedef struct { FT_Library lib; FT_Face face[FACES]; int bold[FACES], many; } Fonts;

static FT_Face open_face(Fonts *f, int bold, uint32_t letter) {
    if (f->many == FACES) return NULL;
    FcPattern *want = FcPatternCreate();
    FcPatternAddString(want, FC_FAMILY, (const FcChar8 *)"sans-serif");
    FcPatternAddInteger(want, FC_WEIGHT, bold ? FC_WEIGHT_SEMIBOLD : FC_WEIGHT_REGULAR);
    FcPatternAddBool(want, FC_SCALABLE, FcTrue);
    if (letter) { FcCharSet *set = FcCharSetCreate(); FcCharSetAddChar(set, letter); FcPatternAddCharSet(want, FC_CHARSET, set); FcCharSetDestroy(set); }
    FcConfigSubstitute(NULL, want, FcMatchPattern);
    FcDefaultSubstitute(want);
    FcResult r = FcResultNoMatch;
    FcPattern *got = FcFontMatch(NULL, want, &r);
    FcChar8 *file = NULL;
    int which = 0;
    FT_Face face = NULL;
    if (got && FcPatternGetString(got, FC_FILE, 0, &file) == FcResultMatch) {
        FcPatternGetInteger(got, FC_INDEX, 0, &which);
        if (FT_New_Face(f->lib, (const char *)file, which, &face)) face = NULL;
    }
    if (got) FcPatternDestroy(got);
    FcPatternDestroy(want);
    if (face && letter && !FT_Get_Char_Index(face, letter)) { FT_Done_Face(face); face = NULL; }
    if (face) { f->face[f->many] = face; f->bold[f->many++] = bold; }
    return face;
}

static FT_Face face_for(Fonts *f, int bold, uint32_t letter) {
    FT_Face first = NULL;
    for (int i = 0; i < f->many; i++) if (f->bold[i] == bold) { if (!first) first = f->face[i]; if (FT_Get_Char_Index(f->face[i], letter)) return f->face[i]; }
    if (!first) { first = open_face(f, bold, 0); if (first && FT_Get_Char_Index(first, letter)) return first; }
    FT_Face other = open_face(f, bold, letter);
    return other ? other : first;
}

static uint32_t next_letter(const uint8_t **s, const uint8_t *end) {
    uint8_t a = *(*s)++;
    int more = a >= 0xf0 ? 3 : a >= 0xe0 ? 2 : a >= 0xc0 ? 1 : 0;
    uint32_t c = more == 3 ? a & 7u : more == 2 ? a & 15u : more ? a & 31u : a;
    while (more-- && *s < end) c = c << 6 | (*(*s)++ & 63u);
    return c;
}

// How far a letter goes, in pixels. Painted when there is paper.
static double letter(Fonts *f, Paper *g, int bold, double size, uint32_t c, double x, double y, uint32_t ink) {
    FT_Face face = face_for(f, bold, c);
    if (!face || FT_Set_Char_Size(face, 0, (FT_F26Dot6)lround(size * 64), 72, 72)) return 0;
    if (FT_Load_Char(face, c, FT_LOAD_NO_HINTING)) return 0;
    double wide = (double)face->glyph->linearHoriAdvance / 65536;
    if (!g) return wide;
    // Between two pixels too, so that letters stand evenly.
    double left = floor(x);
    if (face->glyph->format == FT_GLYPH_FORMAT_OUTLINE) FT_Outline_Translate(&face->glyph->outline, (FT_Pos)lround((x - left) * 64), 0);
    if (FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL)) return wide;
    FT_Bitmap *b = &face->glyph->bitmap;
    if (b->pixel_mode != FT_PIXEL_MODE_GRAY) return wide;
    for (unsigned j = 0; j < b->rows; j++) for (unsigned i = 0; i < b->width; i++)
        blend(g, (int)left + face->glyph->bitmap_left + (int)i, (int)lround(y) - face->glyph->bitmap_top + (int)j, b->buffer[(int)j * b->pitch + (int)i] / 255.0, ink);
    return wide;
}

static void words(Paper *g, Fonts *f, Marks *m) {
    double x = number(m), y = number(m), size = number(m) * g->k, most = number(m) * g->k;
    int bold = byte_of(m) != 0, right = byte_of(m) != 0;
    uint32_t ink = whole(m), n = whole(m);
    if (m->bad || (size_t)(m->end - m->p) < n) { m->bad = 1; return; }
    const uint8_t *s = m->p, *end = s + n, *cut = end;
    m->p = end;
    double wide = 0, dots = 0;
    for (const uint8_t *q = s; q < end;) wide += letter(f, NULL, bold, size, next_letter(&q, end), 0, 0, 0);
    if (wide > most && most > 0) {
        dots = letter(f, NULL, bold, size, 0x2026, 0, 0, 0);
        wide = 0;
        for (const uint8_t *q = s; q < end;) {
            const uint8_t *was = q;
            double step = letter(f, NULL, bold, size, next_letter(&q, end), 0, 0, 0);
            if (wide + step + dots > most) { cut = was; break; }
            wide += step;
        }
    }
    x = (x - g->x) * g->k - (right ? wide + dots : 0);
    y = (y - g->y) * g->k + size * 0.35;
    while (s < cut) x += letter(f, g, bold, size, next_letter(&s, end), x, y, ink);
    if (dots > 0) letter(f, g, bold, size, 0x2026, x, y, ink);
}

// ---- The file

static void put32(uint8_t *p, uint32_t n) { p[0] = (uint8_t)(n >> 24); p[1] = (uint8_t)(n >> 16); p[2] = (uint8_t)(n >> 8); p[3] = (uint8_t)n; }

static int chunk(FILE *f, const char *name, const uint8_t *data, uint32_t n) {
    uint8_t head[8], tail[4];
    put32(head, n); memcpy(head + 4, name, 4);
    uLong sum = crc32(crc32(0, NULL, 0), head + 4, 4);
    if (n) sum = crc32(sum, data, n);
    put32(tail, (uint32_t)sum);
    return fwrite(head, 1, 8, f) == 8 && fwrite(data, 1, n, f) == n && fwrite(tail, 1, 4, f) == 4;
}

static int write_png(const Paper *g, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    uint8_t head[13] = { 0 }, dpi[9] = { 0 }, out[1 << 15];
    put32(head, (uint32_t)g->w); put32(head + 4, (uint32_t)g->h); head[8] = 8; head[9] = 2;
    uint32_t metre = (uint32_t)lround(72 * g->k / 0.0254);
    put32(dpi, metre); put32(dpi + 4, metre); dpi[8] = 1;
    int good = fwrite("\x89PNG\r\n\x1a\n", 1, 8, f) == 8 && chunk(f, "IHDR", head, 13) && chunk(f, "pHYs", dpi, 9);
    z_stream z = { 0 };
    size_t row = (size_t)g->w * 3;
    uint8_t *line = malloc(row + 1);
    good = good && line && deflateInit(&z, 6) == Z_OK;
    if (good) {
        for (int y = 0; good && y < g->h; y++) {
            // Each row as the difference to the one above it, which makes a diagram small.
            const uint8_t *now = g->px + row * (size_t)y;
            line[0] = 2;
            for (size_t i = 0; i < row; i++) line[i + 1] = (uint8_t)(now[i] - (y ? now[i - row] : 0));
            z.next_in = line; z.avail_in = (uInt)(row + 1);
            int last = y == g->h - 1 ? Z_FINISH : Z_NO_FLUSH;
            do {
                z.next_out = out; z.avail_out = sizeof out;
                if (deflate(&z, last) == Z_STREAM_ERROR) { good = 0; break; }
                uint32_t n = (uint32_t)(sizeof out - z.avail_out);
                if (n) good = good && chunk(f, "IDAT", out, n);
            } while (good && z.avail_out == 0);
        }
        deflateEnd(&z);
    }
    free(line);
    good = good && chunk(f, "IEND", out, 0);
    return fclose(f) == 0 && good;
}

// 0 when it is done, 1 when there is no memory for it, 2 when the file could not be written, 3 when the marks make no sense.
// `sharp` is how many pixels a point gets. A diagram too large for that gets fewer, so that other programs can still open it.
uint64_t snom_paper_png(const uint8_t *marks, size_t n, double x, double y, double w, double h, double sharp, uint64_t ground, const uint8_t *path, size_t path_n) {
    if (!(w > 0 && h > 0 && isfinite(w) && isfinite(h))) return 3;
    double k = fmin(sharp, fmin(16000 / fmax(w, h), sqrt(120e6 / (w * h))));
    Paper g = { NULL, (int)ceil(w * k), (int)ceil(h * k), x, y, k };
    char name[4096];
    if (path_n >= sizeof name) return 2;
    memcpy(name, path, path_n); name[path_n] = 0;
    Fonts f = { 0 };
    g.px = malloc((size_t)g.w * (size_t)g.h * 3);
    if (!g.px || FT_Init_FreeType(&f.lib)) { free(g.px); return 1; }
    for (size_t i = 0, all = (size_t)g.w * (size_t)g.h * 3; i < all; i++) g.px[i] = (uint8_t)(ground >> (16 - 8 * (i % 3)));
    Marks m = { marks, marks + n, 0 };
    while (m.p < m.end && !m.bad) {
        uint8_t kind = byte_of(&m);
        if (kind == 1) {
            double bx = number(&m), by = number(&m), bw = number(&m), bh = number(&m), round = number(&m);
            uint32_t c = whole(&m);
            if (!m.bad && bw > 0 && bh > 0) box(&g, bx, by, bw, bh, round, c);
        } else if (kind == 2) {
            double half = number(&m) * k / 2, at[3][2] = { { 0 } };
            uint32_t c = whole(&m), many = whole(&m);
            for (uint32_t i = 0; i < many && !m.bad; i++) {
                memmove(at[0], at[1], sizeof at[0] * 2);
                at[2][0] = (number(&m) - x) * k; at[2][1] = (number(&m) - y) * k;
                if (i && !m.bad) line(&g, i > 1 ? at[0] : NULL, at[1], at[2], half, c);
            }
        } else if (kind == 3) words(&g, &f, &m);
        else m.bad = 1;
    }
    uint64_t code = m.bad ? 3 : write_png(&g, name) ? 0 : 2;
    for (int i = 0; i < f.many; i++) FT_Done_Face(f.face[i]);
    FT_Done_FreeType(f.lib);
    free(g.px);
    return code;
}
