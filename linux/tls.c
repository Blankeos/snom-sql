// TLS through the system's OpenSSL, over a socket Blood has already opened. The socket does not block.
// The certificates it trusts are the ones the distribution keeps.
#include <arpa/inet.h>
#include <errno.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

typedef struct { SSL *ssl; int fd; char why[256]; bool wants_write, check;
    // SQL Server puts its own 8 byte packet heads around the handshake.
    bool wrap; uint8_t out[16384]; size_t held; uint8_t head[8]; size_t head_len, left; } Tls;

static bool wait_for(int fd, short what) {
    struct pollfd p = { fd, what, 0 };
    int n;
    do n = poll(&p, 1, 5000); while (n < 0 && errno == EINTR);
    return n > 0;
}

// Sends what the handshake has to say as one SQL Server packet.
static bool flush_wrapped(Tls *t) {
    if (!t->held) return true;
    size_t n = t->held + 8, sent = 0;
    uint8_t *p = t->out;
    p[0] = 0x12; p[1] = 1; p[2] = (uint8_t)(n >> 8); p[3] = (uint8_t)n; p[4] = p[5] = p[6] = p[7] = 0;
    while (sent < n) {
        ssize_t k = send(t->fd, p + sent, n - sent, MSG_NOSIGNAL);
        if (k > 0) { sent += (size_t)k; continue; }
        if (k < 0 && errno == EINTR) continue;
        if (k == 0 || errno != EAGAIN || !wait_for(t->fd, POLLOUT)) return false;
    }
    t->held = 0;
    return true;
}

// OpenSSL reads and writes through these two. -1 with a "retry" flag means the line is not ready.
static int pull(BIO *b, char *data, int want) {
    Tls *t = BIO_get_data(b);
    BIO_clear_retry_flags(b);
    if (want <= 0) return 0;
    if (t->wrap && !flush_wrapped(t)) return -1;
    for (;;) {
        bool in_head = t->wrap && t->left == 0;
        size_t most = t->wrap && t->left < (size_t)want ? t->left : (size_t)want;
        ssize_t n = in_head ? recv(t->fd, t->head + t->head_len, 8 - t->head_len, 0) : recv(t->fd, data, most, 0);
        if (n > 0 && in_head) {
            t->head_len += (size_t)n;
            if (t->head_len < 8) continue;
            size_t whole = (size_t)t->head[2] << 8 | t->head[3];
            t->head_len = 0;
            if (whole < 8) return -1;
            t->left = whole - 8;
            continue;
        }
        if (n > 0) { if (t->wrap) t->left -= (size_t)n; return (int)n; }
        if (n == 0) return 0;
        if (errno == EINTR) continue;
        if (errno == EAGAIN) { t->wants_write = false; BIO_set_retry_read(b); }
        return -1;
    }
}

static int push(BIO *b, const char *data, int len) {
    Tls *t = BIO_get_data(b);
    BIO_clear_retry_flags(b);
    if (len <= 0) return 0;
    if (t->wrap) {
        if (t->held + (size_t)len + 8 > sizeof t->out) return -1;
        memcpy(t->out + 8 + t->held, data, (size_t)len);
        t->held += (size_t)len;
        return len;
    }
    for (;;) {
        ssize_t n = send(t->fd, data, (size_t)len, MSG_NOSIGNAL);
        if (n > 0) return (int)n;
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno == EAGAIN) { t->wants_write = true; BIO_set_retry_write(b); }
        return -1;
    }
}

static long control(BIO *b, int what, long n, void *p) { (void)b; (void)n; (void)p; return what == BIO_CTRL_FLUSH; }

static BIO_METHOD *line;
static SSL_CTX *checked, *unchecked;
static void once(void) {
    line = BIO_meth_new(BIO_get_new_index() | BIO_TYPE_SOURCE_SINK, "snom");
    if (!line) return;
    BIO_meth_set_read(line, pull);
    BIO_meth_set_write(line, push);
    BIO_meth_set_ctrl(line, control);
    for (int i = 0; i < 2; i++) {
        SSL_CTX *c = SSL_CTX_new(TLS_client_method());
        if (!c) return;
        SSL_CTX_set_min_proto_version(c, TLS1_2_VERSION);
        SSL_CTX_set_mode(c, SSL_MODE_ENABLE_PARTIAL_WRITE | SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);
        if (i == 0) {
            // Without a list of certificates nothing would be trusted, so every check fails instead of passing.
            SSL_CTX_set_default_verify_paths(c);
            SSL_CTX_set_verify(c, SSL_VERIFY_PEER, NULL);
            checked = c;
        } else {
            // Reached only when the caller chose not to check the certificate.
            SSL_CTX_set_verify(c, SSL_VERIFY_NONE, NULL);
            unchecked = c;
        }
    }
}

// Says what went wrong in OpenSSL's words, or the certificate's.
static void note(Tls *t) {
    long bad = t->check ? SSL_get_verify_result(t->ssl) : X509_V_OK;
    unsigned long e = ERR_get_error();
    if (bad != X509_V_OK) snprintf(t->why, sizeof t->why, "The certificate is not trusted: %s", X509_verify_cert_error_string(bad));
    else if (e && ERR_reason_error_string(e)) snprintf(t->why, sizeof t->why, "%s", ERR_reason_error_string(e));
    else snprintf(t->why, sizeof t->why, "connection closed via error");
    ERR_clear_error();
}

/// `how` 1 checks the certificate, 2 wraps the handshake for SQL Server.
uint64_t snom_tls_open(int32_t fd, const uint8_t *host, size_t len, uint64_t how) {
    static pthread_once_t did = PTHREAD_ONCE_INIT;
    pthread_once(&did, once);
    char name[256];
    if (!checked || !unchecked || len == 0 || len >= sizeof name || memchr(host, 0, len)) return 0;
    memcpy(name, host, len);
    name[len] = 0;
    Tls *t = calloc(1, sizeof *t);
    if (!t) return 0;
    t->fd = fd;
    t->check = how & 1;
    t->wrap = how & 2;
    t->ssl = SSL_new(t->check ? checked : unchecked);
    BIO *b = t->ssl ? BIO_new(line) : NULL;
    if (!b) goto no;
    BIO_set_data(b, t);
    BIO_set_init(b, 1);
    SSL_set_bio(t->ssl, b, b);
    SSL_set_connect_state(t->ssl);
    // A certificate names an address in another way than a host, and an address is never sent as a name.
    uint8_t raw[16];
    bool address = inet_pton(AF_INET, name, raw) == 1 || inet_pton(AF_INET6, name, raw) == 1;
    if (!address && !SSL_set_tlsext_host_name(t->ssl, name)) goto no;
    if (t->check) {
        X509_VERIFY_PARAM *p = SSL_get0_param(t->ssl);
        X509_VERIFY_PARAM_set_hostflags(p, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
        if (!(address ? X509_VERIFY_PARAM_set1_ip_asc(p, name) : X509_VERIFY_PARAM_set1_host(p, name, 0))) goto no;
    }
    // SQL Server up to 2022 only speaks 1.2 inside its own packets.
    if (t->wrap) SSL_set_max_proto_version(t->ssl, TLS1_2_VERSION);
    return (uint64_t)t;
no:
    if (t->ssl) SSL_free(t->ssl);
    free(t);
    return 0;
}

/// 0 done, 1 waits to read, 2 waits to write, 3 failed.
uint64_t snom_tls_shake(uint64_t h) {
    Tls *t = (Tls *)h;
    ERR_clear_error();
    int n = SSL_do_handshake(t->ssl);
    if (t->wrap && !flush_wrapped(t)) { note(t); return 3; }
    if (n == 1) { t->wrap = false; return 0; }
    int e = SSL_get_error(t->ssl, n);
    if (e == SSL_ERROR_WANT_READ) return 1;
    if (e == SSL_ERROR_WANT_WRITE) return 2;
    note(t);
    return 3;
}

int64_t snom_tls_read(uint64_t h, uint8_t *into, size_t cap) {
    Tls *t = (Tls *)h;
    size_t got = 0;
    ERR_clear_error();
    if (SSL_read_ex(t->ssl, into, cap, &got)) return (int64_t)got;
    int e = SSL_get_error(t->ssl, 0);
    if (e == SSL_ERROR_WANT_READ || e == SSL_ERROR_WANT_WRITE) return -1;
    if (e == SSL_ERROR_ZERO_RETURN) return 0;
    // Many servers hang up without the goodbye TLS asks for.
    if (e == SSL_ERROR_SSL && ERR_GET_REASON(ERR_peek_error()) == SSL_R_UNEXPECTED_EOF_WHILE_READING) { ERR_clear_error(); return 0; }
    note(t);
    return -2;
}

int64_t snom_tls_write(uint64_t h, const uint8_t *from, size_t len) {
    Tls *t = (Tls *)h;
    if (len == 0) return 0;
    for (;;) {
        size_t sent = 0;
        ERR_clear_error();
        if (SSL_write_ex(t->ssl, from, len, &sent)) return (int64_t)sent;
        int e = SSL_get_error(t->ssl, 0);
        // Once OpenSSL has taken bytes, the same ones must be offered again, so a full line is waited for here.
        if (e == SSL_ERROR_WANT_WRITE && wait_for(t->fd, POLLOUT)) continue;
        if (e == SSL_ERROR_WANT_READ) return -1;
        note(t);
        return -2;
    }
}

size_t snom_tls_why(uint64_t h, uint8_t *into, size_t cap) {
    Tls *t = (Tls *)h;
    size_t n = strlen(t->why);
    if (n > cap) n = cap;
    memcpy(into, t->why, n);
    return n;
}

/// Lets go of TLS without a word to the server, which goes on in plain text.
void snom_tls_drop(uint64_t h) {
    Tls *t = (Tls *)h;
    if (!t) return;
    SSL_free(t->ssl);
    free(t);
}

void snom_tls_close(uint64_t h) {
    Tls *t = (Tls *)h;
    if (!t) return;
    ERR_clear_error();
    if (SSL_is_init_finished(t->ssl)) SSL_shutdown(t->ssl);
    ERR_clear_error();
    snom_tls_drop(h);
}

/// One urgent byte, which overtakes everything else on the line. Oracle listens for it while it works.
int32_t snom_shout(int32_t fd) { return send(fd, "!", 1, MSG_OOB | MSG_NOSIGNAL) == 1; }

// RSA with SHA-256, for the tokens Google and Snowflake take. `key` is a PKCS#1 private key in DER.
uint64_t snom_rsa_sign(const uint8_t *key, uint64_t key_len, const uint8_t *text, uint64_t text_len, uint8_t *out, uint64_t cap) {
    const uint8_t *at = key;
    EVP_PKEY *k = key_len <= INT32_MAX ? d2i_PrivateKey(EVP_PKEY_RSA, NULL, &at, (long)key_len) : NULL;
    EVP_MD_CTX *c = k ? EVP_MD_CTX_new() : NULL;
    size_t n = cap;
    bool ok = c && EVP_DigestSignInit(c, NULL, EVP_sha256(), NULL, k) == 1 && EVP_DigestSign(c, out, &n, text, text_len) == 1;
    if (c) EVP_MD_CTX_free(c);
    if (k) EVP_PKEY_free(k);
    ERR_clear_error();
    return ok ? n : 0;
}
