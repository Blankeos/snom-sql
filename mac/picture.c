// Pictures kept in a database. macOS reads them, which knows every kind and checks them; only a small copy is made.
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <math.h>

static int64_t number(CFDictionaryRef d, CFStringRef key) {
    int64_t n = 0;
    CFNumberRef v = d ? CFDictionaryGetValue(d, key) : NULL;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberSInt64Type, &n);
    return n;
}

// Draws the first picture in `raw` into `out`, at most `most` pixels each way: four bytes a pixel, not multiplied by
// how solid it is. `size` gets the width and height drawn and then the real ones. 0 when it cannot be read, 2 when
// it is too large to try.
uint64_t snom_picture(const uint8_t *raw, size_t n, uint64_t most, uint8_t *out, size_t cap, uint8_t *size, size_t size_cap) {
    if (n == 0 || most == 0 || most > 4096 || size_cap < 16) return 0;
    uint32_t facts[4] = { 0 };
    uint64_t did = 0;
    CFDataRef data = CFDataCreateWithBytesNoCopy(NULL, raw, (CFIndex)n, kCFAllocatorNull);
    CGImageSourceRef src = data ? CGImageSourceCreateWithData(data, NULL) : NULL;
    CFDictionaryRef props = src && CGImageSourceGetCount(src) > 0 ? CGImageSourceCopyPropertiesAtIndex(src, 0, NULL) : NULL;
    int64_t w = number(props, kCGImagePropertyPixelWidth), h = number(props, kCGImagePropertyPixelHeight);
    if (w > 0 && h > 0 && w < 1000000 && h < 1000000) {
        facts[2] = (uint32_t)w; facts[3] = (uint32_t)h;
        // A tiny file can claim to be enormous. This is a quarter of a gigabyte once it is unpacked.
        if (w * h > 64000000) did = 2; else {
            int64_t side = (int64_t)most;
            CFNumberRef limit = CFNumberCreate(NULL, kCFNumberSInt64Type, &side);
            const void *keys[] = { kCGImageSourceCreateThumbnailFromImageAlways, kCGImageSourceCreateThumbnailWithTransform, kCGImageSourceThumbnailMaxPixelSize };
            const void *values[] = { kCFBooleanTrue, kCFBooleanTrue, limit };
            CFDictionaryRef how = CFDictionaryCreate(NULL, keys, values, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CGImageRef small = CGImageSourceCreateThumbnailAtIndex(src, 0, how);
            size_t sw = small ? CGImageGetWidth(small) : 0, sh = small ? CGImageGetHeight(small) : 0;
            if (sw > 0 && sh > 0 && sw <= most && sh <= most && sw * sh * 4 <= cap) {
                memset(out, 0, sw * sh * 4);
                CGColorSpaceRef rgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
                CGContextRef c = CGBitmapContextCreate(out, sw, sh, 8, sw * 4, rgb, (uint32_t)kCGImageAlphaPremultipliedLast | (uint32_t)kCGBitmapByteOrder32Big);
                if (c) {
                    CGContextDrawImage(c, CGRectMake(0, 0, sw, sh), small);
                    CGContextRelease(c);
                    for (size_t i = 0; i < sw * sh * 4; i += 4) {
                        uint32_t a = out[i + 3];
                        if (a == 0 || a == 255) continue;
                        for (int k = 0; k < 3; k++) { uint32_t x = (out[i + k] * 255u + a / 2) / a; out[i + k] = (uint8_t)(x > 255 ? 255 : x); }
                    }
                    facts[0] = (uint32_t)sw; facts[1] = (uint32_t)sh;
                    did = 1;
                }
                CGColorSpaceRelease(rgb);
            }
            if (small) CGImageRelease(small);
            CFRelease(how);
            CFRelease(limit);
        }
    }
    for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) size[i * 4 + k] = (uint8_t)(facts[i] >> (8 * k));
    if (props) CFRelease(props);
    if (src) CFRelease(src);
    if (data) CFRelease(data);
    return did;
}
