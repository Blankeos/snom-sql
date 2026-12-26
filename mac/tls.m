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

typedef struct { SSLContextRef ssl; int fd; OSStatus err; bool wants_write; bool check; } Tls;

static OSStatus pull(SSLConnectionRef c, void *data, size_t *len) {
    Tls *t = (Tls *)c;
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

uint64_t snom_tls_open(int32_t fd, const uint8_t *host, size_t len, uint64_t check) {
    Tls *t = calloc(1, sizeof(Tls));
    if (!t) return 0;
    t->fd = fd;
    t->check = check != 0;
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
        if (s == noErr) return 0;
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
