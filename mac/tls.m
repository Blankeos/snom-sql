// TLS 1.2 through macOS, over a socket Blood has already opened. The socket does not block.
#import <Foundation/Foundation.h>
#import <Security/Security.h>
#import <Security/SecureTransport.h>
#include <errno.h>
#include <unistd.h>
#include <sys/socket.h>

// Secure Transport is deprecated, but it is the only TLS on the Mac that can take over an open socket,
// which is how Postgres, MySQL and SQL Server start TLS.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

typedef struct { SSLContextRef ssl; int fd; OSStatus err; bool wants_write; bool check;
    // SQL Server puts its own 8 byte packet heads around the handshake.
    bool wrap; uint8_t out[16384]; size_t held; uint8_t head[8]; size_t head_len, left; } Tls;

// Sends what the handshake has to say as one SQL Server packet.
static bool flush_wrapped(Tls *t) {
    if (!t->held) return true;
    size_t n = t->held + 8, sent = 0;
    uint8_t *p = t->out;
    p[0] = 0x12; p[1] = 1; p[2] = (uint8_t)(n >> 8); p[3] = (uint8_t)n; p[4] = p[5] = p[6] = p[7] = 0;
    while (sent < n) {
        ssize_t k = send(t->fd, p + sent, n - sent, 0);
        if (k > 0) { sent += (size_t)k; continue; }
        if (k < 0 && errno == EINTR) continue;
        if (k == 0 || errno != EAGAIN) return false;
        fd_set w;
        FD_ZERO(&w);
        FD_SET(t->fd, &w);
        struct timeval tv = { 5, 0 };
        if (select(t->fd + 1, NULL, &w, NULL, &tv) <= 0) return false;
    }
    t->held = 0;
    return true;
}

static OSStatus pull_wrapped(Tls *t, uint8_t *data, size_t *len) {
    size_t want = *len, got = 0;
    if (!flush_wrapped(t)) { *len = 0; return errSSLClosedAbort; }
    while (got < want) {
        bool in_head = t->left == 0;
        ssize_t n = in_head ? recv(t->fd, t->head + t->head_len, 8 - t->head_len, 0)
                            : recv(t->fd, data + got, MIN(want - got, t->left), 0);
        if (n > 0 && in_head) {
            t->head_len += (size_t)n;
            if (t->head_len < 8) continue;
            size_t whole = (size_t)t->head[2] << 8 | t->head[3];
            t->head_len = 0;
            if (whole < 8) { *len = got; return errSSLProtocol; }
            t->left = whole - 8;
            continue;
        }
        if (n > 0) { got += (size_t)n; t->left -= (size_t)n; continue; }
        *len = got;
        if (n == 0) return errSSLClosedGraceful;
        if (errno == EINTR) continue;
        if (errno == EAGAIN) { t->wants_write = false; return errSSLWouldBlock; }
        return errSSLClosedAbort;
    }
    return noErr;
}

static OSStatus pull(SSLConnectionRef c, void *data, size_t *len) {
    Tls *t = (Tls *)c;
    if (t->wrap) return pull_wrapped(t, data, len);
    size_t want = *len, got = 0;
    while (got < want) {
        ssize_t n = recv(t->fd, (char *)data + got, want - got, 0);
        if (n > 0) { got += (size_t)n; continue; }
        *len = got;
        if (n == 0) return errSSLClosedGraceful;
        if (errno == EINTR) continue;
        if (errno == EAGAIN) { t->wants_write = false; return errSSLWouldBlock; }
        return errSSLClosedAbort;
    }
    return noErr;
}

static OSStatus push(SSLConnectionRef c, const void *data, size_t *len) {
    Tls *t = (Tls *)c;
    if (t->wrap) {
        if (t->held + *len + 8 > sizeof t->out) return errSSLProtocol;
        memcpy(t->out + 8 + t->held, data, *len);
        t->held += *len;
        return noErr;
    }
    size_t want = *len, sent = 0;
    while (sent < want) {
        ssize_t n = send(t->fd, (const char *)data + sent, want - sent, 0);
        if (n > 0) { sent += (size_t)n; continue; }
        *len = sent;
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno == EAGAIN) { t->wants_write = true; return errSSLWouldBlock; }
        return errSSLClosedAbort;
    }
    return noErr;
}

/// `how` 1 checks the certificate, 2 wraps the handshake for SQL Server.
uint64_t snom_tls_open(int32_t fd, const uint8_t *host, size_t len, uint64_t how) {
    Tls *t = calloc(1, sizeof(Tls));
    if (!t) return 0;
    t->fd = fd;
    t->check = how & 1;
    t->wrap = how & 2;
    t->ssl = SSLCreateContext(NULL, kSSLClientSide, kSSLStreamType);
    if (!t->ssl) { free(t); return 0; }
    SSLSetIOFuncs(t->ssl, pull, push);
    SSLSetConnection(t->ssl, t);
    SSLSetProtocolVersionMin(t->ssl, kTLSProtocol12);
    SSLSetPeerDomainName(t->ssl, (const char *)host, len);
    if (!t->check) SSLSetSessionOption(t->ssl, kSSLSessionOptionBreakOnServerAuth, true);
    return (uint64_t)t;
}

uint64_t snom_tls_shake(uint64_t h) {
    Tls *t = (Tls *)h;
    for (;;) {
        OSStatus s = SSLHandshake(t->ssl);
        if (s == noErr) {
            if (t->wrap && !flush_wrapped(t)) { t->err = errSSLClosedAbort; return 3; }
            t->wrap = false;
            return 0;
        }
        if (s == errSSLWouldBlock) return t->wants_write ? 2 : 1;
        // Reached only when the caller chose not to check the certificate.
        if (s == errSSLServerAuthCompleted && !t->check) continue;
        t->err = s;
        return 3;
    }
}

int64_t snom_tls_read(uint64_t h, uint8_t *into, size_t cap) {
    Tls *t = (Tls *)h;
    size_t got = 0;
    OSStatus s = SSLRead(t->ssl, into, cap, &got);
    if (got > 0) return (int64_t)got;
    if (s == errSSLWouldBlock) return -1;
    if (s == errSSLClosedGraceful || s == errSSLClosedNoNotify) return 0;
    t->err = s;
    return -2;
}

int64_t snom_tls_write(uint64_t h, const uint8_t *from, size_t len) {
    Tls *t = (Tls *)h;
    // Bytes taken before a block are buffered inside Secure Transport and count as sent; an empty
    // write pushes them out.
    size_t sent = 0;
    OSStatus s = SSLWrite(t->ssl, from, len, &sent);
    while (s == errSSLWouldBlock && sent > 0) {
        fd_set w;
        FD_ZERO(&w);
        FD_SET(t->fd, &w);
        struct timeval tv = { 5, 0 };
        if (select(t->fd + 1, NULL, &w, NULL, &tv) <= 0) { t->err = errSSLClosedAbort; return -2; }
        size_t none = 0;
        s = SSLWrite(t->ssl, NULL, 0, &none);
    }
    if (s == noErr) return (int64_t)sent;
    if (s == errSSLWouldBlock) return -1;
    t->err = s;
    return -2;
}

size_t snom_tls_why(uint64_t h, uint8_t *into, size_t cap) {
    @autoreleasepool {
        Tls *t = (Tls *)h;
        NSString *s = (__bridge_transfer NSString *)SecCopyErrorMessageString(t->err, NULL);
        NSData *d = [(s ?: [NSString stringWithFormat:@"error %d", (int)t->err]) dataUsingEncoding:NSUTF8StringEncoding];
        size_t n = MIN(cap, d.length);
        memcpy(into, d.bytes, n);
        return n;
    }
}

void snom_tls_close(uint64_t h) {
    Tls *t = (Tls *)h;
    if (!t) return;
    SSLClose(t->ssl);
    CFRelease(t->ssl);
    free(t);
}

/// Lets go of TLS without a word to the server, which goes on in plain text.
/// One urgent byte, which overtakes everything else on the line. Oracle listens for it while it works.
int32_t snom_shout(int32_t fd) { return send(fd, "!", 1, MSG_OOB) == 1; }

void snom_tls_drop(uint64_t h) {
    Tls *t = (Tls *)h;
    CFRelease(t->ssl);
    free(t);
}

// RSA with SHA-256, for the tokens Google and Snowflake take. `key` is a PKCS#1 private key in DER.
uint64_t snom_rsa_sign(const uint8_t *key, uint64_t key_len, const uint8_t *text, uint64_t text_len, uint8_t *out, uint64_t cap) {
    NSData *der = [NSData dataWithBytes:key length:key_len], *said = [NSData dataWithBytes:text length:text_len];
    NSDictionary *how = @{ (id)kSecAttrKeyType: (id)kSecAttrKeyTypeRSA, (id)kSecAttrKeyClass: (id)kSecAttrKeyClassPrivate };
    SecKeyRef k = SecKeyCreateWithData((__bridge CFDataRef)der, (__bridge CFDictionaryRef)how, NULL);
    if (!k) return 0;
    NSData *sig = CFBridgingRelease(SecKeyCreateSignature(k, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, (__bridge CFDataRef)said, NULL));
    CFRelease(k);
    if (!sig || sig.length > cap) return 0;
    memcpy(out, sig.bytes, sig.length);
    return sig.length;
}
