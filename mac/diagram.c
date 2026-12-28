// Paints a diagram from the marks core/diagram_out.blood packs, and writes it as a PNG.
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>
#include <math.h>
#include <string.h>

typedef struct { const uint8_t *p, *end; int bad; } Marks;

static uint32_t whole(Marks *m) {
    if (m->end - m->p < 4) { m->bad = 1; return 0; }
    uint32_t n; memcpy(&n, m->p, 4); m->p += 4; return n;
}
static CGFloat number(Marks *m) { uint32_t n = whole(m); float f; memcpy(&f, &n, 4); if (!isfinite(f)) { m->bad = 1; return 0; } return f; }
static uint8_t byte_of(Marks *m) { if (m->p >= m->end) { m->bad = 1; return 0; } return *m->p++; }

static CGColorRef ink_of(CGColorSpaceRef space, uint32_t c) {
    CGFloat v[4] = { ((c >> 16) & 255) / 255.0, ((c >> 8) & 255) / 255.0, (c & 255) / 255.0, 1 };
    return CGColorCreate(space, v);
}

static void words(CGContextRef g, Marks *m, CGColorSpaceRef space, CTFontRef fonts[2], CGFloat sizes[2]) {
    CGFloat x = number(m), y = number(m), size = number(m), most = number(m);
    int bold = byte_of(m) != 0, right = byte_of(m) != 0;
    uint32_t ink = whole(m), n = whole(m);
    if (m->bad || (size_t)(m->end - m->p) < n) { m->bad = 1; return; }
    CFStringRef s = CFStringCreateWithBytes(NULL, m->p, n, kCFStringEncodingUTF8, false);
    m->p += n;
    if (!s) return;
    if (!fonts[bold] || sizes[bold] != size) {
        if (fonts[bold]) CFRelease(fonts[bold]);
        fonts[bold] = CTFontCreateUIFontForLanguage(bold ? kCTFontUIFontEmphasizedSystem : kCTFontUIFontSystem, size, NULL);
        sizes[bold] = size;
    }
    CGColorRef c = ink_of(space, ink);
    CFTypeRef keys[] = { kCTFontAttributeName, kCTForegroundColorAttributeName }, values[] = { fonts[bold], c };
    CFDictionaryRef how = CFDictionaryCreate(NULL, (const void **)keys, (const void **)values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef text = CFAttributedStringCreate(NULL, s, how);
    CTLineRef line = CTLineCreateWithAttributedString(text);
    double wide = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
    if (wide > most && most > 0) {
        CFAttributedStringRef dots = CFAttributedStringCreate(NULL, CFSTR("\u2026"), how);
        CTLineRef end = CTLineCreateWithAttributedString(dots);
        CTLineRef cut = CTLineCreateTruncatedLine(line, most, kCTLineTruncationEnd, end);
        if (cut) { CFRelease(line); line = cut; wide = CTLineGetTypographicBounds(line, NULL, NULL, NULL); }
        CFRelease(end); CFRelease(dots);
    }
    CGContextSetTextPosition(g, right ? x - wide : x, y + size * 0.35);
    CTLineDraw(line, g);
    CFRelease(line); CFRelease(text); CFRelease(how); CGColorRelease(c); CFRelease(s);
}

// 0 when it is done, 1 when there is no memory for it, 2 when the file could not be written, 3 when the marks make no sense.
// `sharp` is how many pixels a point gets. A diagram too large for that gets fewer, so that other programs can still open it.
uint64_t snom_paper_png(const uint8_t *marks, size_t n, double x, double y, double w, double h, double sharp, uint64_t ground, const uint8_t *path, size_t path_n) {
    if (!(w > 0 && h > 0 && isfinite(w) && isfinite(h))) return 3;
    double k = fmin(sharp, fmin(16000 / fmax(w, h), sqrt(120e6 / (w * h))));
    size_t pw = (size_t)ceil(w * k), ph = (size_t)ceil(h * k);
    if (!pw || !ph) return 3;
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef g = CGBitmapContextCreate(NULL, pw, ph, 8, 0, space, (CGBitmapInfo)kCGImageAlphaNoneSkipLast);
    if (!g) { CGColorSpaceRelease(space); return 1; }
    CGColorRef c = ink_of(space, (uint32_t)ground);
    CGContextSetFillColorWithColor(g, c);
    CGContextFillRect(g, CGRectMake(0, 0, pw, ph));
    CGColorRelease(c);
    CGContextTranslateCTM(g, 0, ph);
    CGContextScaleCTM(g, k, -k);
    CGContextTranslateCTM(g, -x, -y);
    CGContextSetTextMatrix(g, CGAffineTransformMakeScale(1, -1));
    CGContextSetLineJoin(g, kCGLineJoinRound);
    CTFontRef fonts[2] = { NULL, NULL };
    CGFloat sizes[2] = { 0, 0 };
    Marks m = { marks, marks + n, 0 };
    while (m.p < m.end && !m.bad) {
        uint8_t kind = byte_of(&m);
        if (kind == 1) {
            CGFloat bx = number(&m), by = number(&m), bw = number(&m), bh = number(&m), round = number(&m);
            c = ink_of(space, whole(&m));
            if (!m.bad && bw > 0 && bh > 0) {
                round = fmin(round, fmin(bw, bh) / 2);
                CGPathRef p = CGPathCreateWithRoundedRect(CGRectMake(bx, by, bw, bh), round, round, NULL);
                CGContextAddPath(g, p); CGContextSetFillColorWithColor(g, c); CGContextFillPath(g);
                CGPathRelease(p);
            }
            CGColorRelease(c);
        } else if (kind == 2) {
            CGFloat wide = number(&m);
            c = ink_of(space, whole(&m));
            uint32_t many = whole(&m);
            for (uint32_t i = 0; i < many && !m.bad; i++) {
                CGFloat px = number(&m), py = number(&m);
                if (i) CGContextAddLineToPoint(g, px, py); else CGContextMoveToPoint(g, px, py);
            }
            CGContextSetStrokeColorWithColor(g, c); CGContextSetLineWidth(g, wide); CGContextStrokePath(g);
            CGColorRelease(c);
        } else if (kind == 3) words(g, &m, space, fonts, sizes);
        else m.bad = 1;
    }
    for (int i = 0; i < 2; i++) if (fonts[i]) CFRelease(fonts[i]);
    uint64_t code = m.bad ? 3 : 2;
    if (!m.bad) {
        CGImageRef image = CGBitmapContextCreateImage(g);
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, path, (CFIndex)path_n, false);
        CGImageDestinationRef out = url ? CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, NULL) : NULL;
        if (out && image) {
            double dpi = 72 * k;
            CFNumberRef d = CFNumberCreate(NULL, kCFNumberDoubleType, &dpi);
            const void *dk[] = { kCGImagePropertyDPIWidth, kCGImagePropertyDPIHeight }, *dv[] = { d, d };
            CFDictionaryRef facts = CFDictionaryCreate(NULL, dk, dv, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CGImageDestinationAddImage(out, image, facts);
            if (CGImageDestinationFinalize(out)) code = 0;
            CFRelease(facts); CFRelease(d);
        }
        if (out) CFRelease(out);
        if (url) CFRelease(url);
        CGImageRelease(image);
    }
    CGContextRelease(g); CGColorSpaceRelease(space);
    return code;
}
