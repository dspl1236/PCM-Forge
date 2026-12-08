/* net.c -- HTTP GET over the unit's network, plain or HTTPS.
 *
 * HTTPS is BearSSL (www.bearssl.org, MIT licence), built from source for the SH-4 by
 * build.sh and linked in statically, as the MMI 3G+ Google Earth proxy (v6) did. TLS 1.2
 * only, which the services used here still offer. The server's chain is checked against
 * the roots in tls_anchors.h (gen_anchors.sh), and its dates against the unit's clock; a
 * clock that was never set (before 2025) is taken as NET_FALLBACK_TIME instead, and said.
 *
 * Randomness: /dev/urandom (or /dev/random) when the unit has one, mixed with clock
 * jitter; BearSSL's own system seeder is not built (BR_USE_URANDOM=0), so the handshake
 * uses only what is injected here.
 */
#include "net.h"
#include "aha_core.h"
#include "bearssl.h"
#include "tls_anchors.h"

/* libc.so.2 */
extern int  open(const char *, int, ...);
extern int  close(int);
extern int  read(int, void *, unsigned);
extern int  write(int, const void *, unsigned);
extern unsigned alarm(unsigned);
typedef void (*net_sig_t)(int);
extern net_sig_t signal(int, net_sig_t);
struct net_timespec { long sec, nsec; };
extern int  clock_gettime(int, struct net_timespec *);
extern long time(long *);
/* libsocket.so.2 */
struct net_hostent { char *h_name; char **h_aliases; int h_addrtype; int h_length; char **h_addr_list; };
extern struct net_hostent *gethostbyname(const char *);
extern int  socket(int, int, int);
extern int  connect(int, const void *, int);
extern int  setsockopt(int, int, int, const void *, int);

#define SIGALRM      14
#define SOL_SOCKET   0xffff
#define SO_RCVTIMEO  0x1006
#define CLOCK_MONO   2
#define NET_TIMEOUT  15                     /* seconds: connect, and each read */
#define NET_FALLBACK_TIME 1796688000u       /* 2026-12-08 00:00 UTC, when the clock is unset */

struct net_sockaddr_in { unsigned char len, family; unsigned short port; unsigned char addr[4]; char zero[8]; };
struct net_timeval { long sec, usec; };

static void nlog(const char *a, const char *b)
{
    char m[160];
    int n = 0;
    while (*a && n < 120) m[n++] = *a++;
    while (b && *b && n < 158) m[n++] = *b++;
    m[n] = 0;
    aha_plat_log(m);
}

static void log_num(const char *a, unsigned v)
{
    char d[12];
    int i = 11;
    d[i] = 0;
    do { d[--i] = (char)('0' + v % 10); v /= 10; } while (v && i > 0);
    nlog(a, d + i);
}

static unsigned ms_now(void)
{
    struct net_timespec t;
    if (clock_gettime(CLOCK_MONO, &t) != 0 && clock_gettime(0, &t) != 0) return 0;
    return (unsigned)t.sec * 1000u + (unsigned)t.nsec / 1000000u;
}

static void on_alarm(int sig) { (void)sig; }    /* only to interrupt a connect */

static int tcp_connect(const char *host, unsigned port)
{
    struct net_sockaddr_in sa;
    struct net_timeval tv;
    struct net_hostent *h = gethostbyname(host);
    int s, i;
    if (!h || !h->h_addr_list || !h->h_addr_list[0] || h->h_length != 4) {
        nlog("net: no DNS answer for ", host); return -1;
    }
    for (i = 0; i < (int)sizeof sa; i++) ((char *)&sa)[i] = 0;
    sa.len = 16; sa.family = 2;
    sa.port = (unsigned short)(((port & 0xff) << 8) | ((port >> 8) & 0xff));
    for (i = 0; i < 4; i++) sa.addr[i] = (unsigned char)h->h_addr_list[0][i];
    s = socket(2, 1, 0);
    if (s < 0) { aha_plat_log("net: no socket"); return -1; }
    signal(SIGALRM, on_alarm);
    alarm(NET_TIMEOUT);
    if (connect(s, &sa, (int)sizeof sa) != 0) { alarm(0); close(s); nlog("net: no connection to ", host); return -1; }
    alarm(0);
    tv.sec = NET_TIMEOUT; tv.usec = 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, (int)sizeof tv);
    return s;
}

/* -- the HTTP exchange, over either transport ------------------------------------------------ */
struct conn {
    int fd;
    br_sslio_context *io;                   /* 0: plain */
};

static int c_write(struct conn *c, const char *p, int n)
{
    if (c->io) {
        if (br_sslio_write_all(c->io, p, (size_t)n) < 0 || br_sslio_flush(c->io) < 0) return -1;
        return n;
    }
    return write(c->fd, p, (unsigned)n) == n ? n : -1;
}

static int c_read(struct conn *c, char *p, int n)
{
    if (c->io) {
        int k = br_sslio_read(c->io, p, (size_t)n);
        return k < 0 ? 0 : k;               /* an error or the server's close: the end */
    }
    return read(c->fd, p, (unsigned)n);
}

static int ieq(const char *a, const char *b, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
    }
    return 1;
}

static int exchange(struct conn *c, const char *host, const char *path, char *body, int cap)
{
    static char req[900], buf[2048];
    char hdr[160];
    int i, k, n = 0, got, line = 0, hl = 0, inhdr = 1, status = 0, len = 0;
    const char *parts[] = { "GET ", path, " HTTP/1.0\r\nHost: ", host,
                            "\r\nUser-Agent: PCM-Forge-online-services/1.2 (Porsche PCM 3.1; +https://github.com/dspl1236/PCM-Forge)\r\n"
                            "Accept: application/json\r\nConnection: close\r\n\r\n" };
    for (k = 0; k < 5; k++) for (i = 0; parts[k][i] && n < (int)sizeof req; i++) req[n++] = parts[k][i];
    if (c_write(c, req, n) != n) { aha_plat_log("net: send failed"); return -1; }
    for (;;) {
        got = c_read(c, buf, (int)sizeof buf);
        if (got < 0) { aha_plat_log("net: timeout"); return -1; }
        if (got == 0) break;
        i = 0;
        while (inhdr && i < got) {
            char ch = buf[i++];
            if (ch == '\r') continue;
            if (ch != '\n') { if (hl < (int)sizeof hdr - 1) hdr[hl++] = ch; continue; }
            hdr[hl] = 0;
            if (line == 0 && hl > 12 && ieq(hdr, "HTTP/", 5)) {
                for (k = 0; hdr[k] && hdr[k] != ' '; k++) ;
                while (hdr[k] == ' ') k++;
                for (status = 0; hdr[k] >= '0' && hdr[k] <= '9'; k++) status = status * 10 + (hdr[k] - '0');
            } else if (hl == 0) inhdr = 0;
            line++; hl = 0;
        }
        for (; i < got && len < cap; i++) body[len++] = buf[i];
    }
    if (status != 200) {
        if (status) log_num("net: HTTP status ", (unsigned)status); else aha_plat_log("net: no HTTP answer");
        return -1;
    }
    return len;
}

/* -- TLS -------------------------------------------------------------------------------------- */
static br_ssl_client_context g_sc;
static br_x509_minimal_context g_xc;
static unsigned char g_iobuf[BR_SSL_BUFSIZE_BIDI];
static br_sslio_context g_io;

static int sock_read(void *ctx, unsigned char *buf, size_t len)
{
    int n = read(*(int *)ctx, buf, (unsigned)len);
    return n <= 0 ? -1 : n;
}

static int sock_write(void *ctx, const unsigned char *buf, size_t len)
{
    int n = write(*(int *)ctx, buf, (unsigned)len);
    return n <= 0 ? -1 : n;
}

/* the unit's randomness, if it has any, and clock jitter: 64 bytes for BearSSL to mix */
static void inject_entropy(br_ssl_engine_context *eng)
{
    unsigned char seed[64];
    struct net_timespec t;
    int i, j, fd, n = 0;
    volatile unsigned spin = 0;
    for (i = 0; i < (int)sizeof seed; i++) seed[i] = 0;
    fd = open("/dev/urandom", 0);
    if (fd < 0) fd = open("/dev/random", 0);
    if (fd >= 0) { n = read(fd, seed, 32); close(fd); }
    if (n != 32) aha_plat_log("net: no /dev/urandom: clock jitter only");
    for (i = 0; i < 256; i++) {
        clock_gettime(CLOCK_MONO, &t);
        seed[32 + (i & 31)] ^= (unsigned char)(t.nsec ^ (t.nsec >> 8) ^ (t.sec << 3));
        for (j = 0; j < (int)(t.nsec & 63) + 16; j++) spin += (unsigned)j;
    }
    br_ssl_engine_inject_entropy(eng, seed, sizeof seed);
}

static int tls_get(const char *host, unsigned port, const char *path, char *body, int cap)
{
    unsigned t0 = ms_now(), now = (unsigned)time(0);
    struct conn c;
    int fd, n, err;
    if (now < 1735689600u) {                /* 2025-01-01: the clock was never set */
        aha_plat_log("net: the unit's clock is not set: dates checked against 2026-12-08");
        now = NET_FALLBACK_TIME;
    }
    fd = tcp_connect(host, port);
    if (fd < 0) return -1;
    br_ssl_client_init_full(&g_sc, &g_xc, TAs, TAs_NUM);
    br_ssl_engine_set_versions(&g_sc.eng, BR_TLS12, BR_TLS12);
    br_ssl_engine_set_buffer(&g_sc.eng, g_iobuf, sizeof g_iobuf, 1);
    br_x509_minimal_set_time(&g_xc, now / 86400u + 719528u, now % 86400u);
    inject_entropy(&g_sc.eng);
    if (!br_ssl_client_reset(&g_sc, host, 0)) { close(fd); aha_plat_log("net: TLS reset failed"); return -1; }
    br_sslio_init(&g_io, &g_sc.eng, sock_read, &fd, sock_write, &fd);
    c.fd = fd; c.io = &g_io;
    n = exchange(&c, host, path, body, cap);
    err = br_ssl_engine_last_error(&g_sc.eng);
    close(fd);
    if (n < 0 && err) log_num("net: TLS error ", (unsigned)err);   /* bearssl_ssl.h BR_ERR_* */
    if (n >= 0) log_num("net: HTTPS done in ms ", ms_now() - t0);
    return n;
}

int net_get(const char *host, unsigned port, const char *path, char *body, int cap)
{
    struct conn c;
    int n;
    if (port == 443) return tls_get(host, port, path, body, cap);
    c.fd = tcp_connect(host, port);
    if (c.fd < 0) return -1;
    c.io = 0;
    n = exchange(&c, host, path, body, cap);
    close(c.fd);
    return n;
}
