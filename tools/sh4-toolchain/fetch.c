/* fetch -- plain HTTP GET for the PCM, which ships no wget/curl.
 *
 *   fetch <url> [file]          url: [http://]host[:port][/path]
 *
 * Prints the status line (and Location on a redirect), then the size, time and
 * speed. With a file it saves the body there ("-" writes it to the screen).
 * Without one it reads and discards the body: a download speed test.
 * HTTP only (no HTTPS: no TLS on the unit). HTTP/1.0, so no chunked replies.
 * Timeouts: 10 s to connect, 15 s of silence while reading.
 * Exit code: 0 status 2xx, 1 usage, 2 name lookup failed, 3 timeout,
 * 4 connect failed, 5 no socket, 7 status not 2xx, 8 cannot write the file,
 * 9 no HTTP reply.
 *
 * Build: ./build.sh fetch.c   (freestanding: no stdio, no division by a variable)
 * Host test (Linux): gcc -DHOST_TEST -O2 -fno-builtin fetch.c -o fetch_host
 */
extern long write(int, const void *, unsigned long);
extern long read(int, void *, unsigned long);
extern int  open(const char *, int, ...);
extern int  close(int);
extern void _exit(int);
typedef void (*sighandler_t)(int);
extern sighandler_t signal(int, sighandler_t);
extern unsigned alarm(unsigned);
struct timespec { long sec; long nsec; };
extern int clock_gettime(int, struct timespec *);
struct timeval { long sec; long usec; };

/* libsocket.so.2 */
struct hostent { char *h_name; char **h_aliases; int h_addrtype; int h_length; char **h_addr_list; };
extern struct hostent *gethostbyname(const char *);
extern int socket(int, int, int);
extern int connect(int, const void *, int);
extern int setsockopt(int, int, int, const void *, int);

#ifdef HOST_TEST            /* Linux layout and constants, for testing on a PC */
struct sockaddr_in { unsigned short family; unsigned short port; unsigned char addr[4]; char zero[8]; };
#define SA_FAMILY(sa) ((sa).family = 2)
#define SOL_SOCKET_  1
#define SO_RCVTIMEO_ 20
#define CLOCK_MONO   1
#define O_WRONLY_ 1
#define O_CREAT_  0x40
#define O_TRUNC_  0x200
#else                       /* QNX 6.3 (BSD 4.4): sin_len, sin_family */
struct sockaddr_in { unsigned char len, family; unsigned short port; unsigned char addr[4]; char zero[8]; };
#define SA_FAMILY(sa) ((sa).len = 16, (sa).family = 2)
#define SOL_SOCKET_  0xffff
#define SO_RCVTIMEO_ 0x1006
#define CLOCK_MONO   2
#define O_WRONLY_ 1
#define O_CREAT_  0x100
#define O_TRUNC_  0x200
#endif

static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void outb(const char *s, int n) { write(1, s, (unsigned long)n); }
static void out(const char *s) { outb(s, slen(s)); }
static void outn(unsigned v) { char b[12]; int i = 11; b[i] = 0; do { b[--i] = '0' + v % 10; v /= 10; } while (v); out(b + i); }

static unsigned udiv(unsigned n, unsigned d)   /* no division instruction (no libgcc) */
{
    unsigned q = 0, bit = 1;
    if (!d) return 0;
    while (d < n && !(d & 0x80000000u)) { d <<= 1; bit <<= 1; }
    while (bit) { if (n >= d) { n -= d; q |= bit; } d >>= 1; bit >>= 1; }
    return q;
}

static int g_clock = CLOCK_MONO;
static unsigned now_ms(void)
{
    struct timespec t;
    if (clock_gettime(g_clock, &t) != 0) { g_clock = 0; clock_gettime(0, &t); }
    return (unsigned)t.sec * 1000u + (unsigned)t.nsec / 1000000u;
}

static int ieq(const char *a, const char *b, int n)   /* case-insensitive prefix match */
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

static unsigned g_t0, g_bytes;
static int g_phase;                 /* 0 connecting, 1 reading */
static void report(void)
{
    unsigned ms = now_ms() - g_t0;
    outn(g_bytes); out(" bytes in "); outn(ms); out(" ms");
    if (ms) {
        /* kbit/s = bytes * 8 / ms; keep it in 32 bits for big downloads */
        unsigned kbps = g_bytes < 0x10000000u ? udiv(g_bytes * 8u, ms) : udiv(g_bytes, ms) * 8u;
        out(" = "); outn(kbps); out(" kbit/s");
    }
    out("\n");
}
static void on_alarm(int sig)
{
    (void)sig;
    out(g_phase ? "TIMEOUT: no data\n" : "TIMEOUT (10 s): no answer -- no route out, or a firewall\n");
    if (g_phase) report();
    _exit(3);
}

int main(int argc, char **argv)
{
    static char host[256], path[1024], req[1400], buf[4096];
    const char *u, *file;
    unsigned port = 80, status = 0;
    struct sockaddr_in sa;
    struct timeval tv;
    struct hostent *h;
    int s, fd = -1, i, n, hl = 0, inhdr = 1, line = 0, k, rc = 0;
    char hdr[512];

    if (argc < 2) { out("usage: fetch <url> [file]     url: [http://]host[:port][/path]\n"); return 1; }
    u = argv[1];
    file = argc > 2 ? argv[2] : 0;
    if (ieq(u, "https://", 8)) { out("fetch: https is not supported (no TLS on the unit): use http://\n"); return 1; }
    if (ieq(u, "http://", 7)) u += 7;
    for (i = 0; *u && *u != '/' && *u != ':' && i < (int)sizeof(host) - 1; u++) host[i++] = *u;
    host[i] = 0;
    if (*u == ':') { for (port = 0, u++; *u >= '0' && *u <= '9'; u++) port = port * 10 + (unsigned)(*u - '0'); }
    if (*u != '/') { path[0] = '/'; i = 1; } else i = 0;
    for (; *u && i < (int)sizeof(path) - 1; u++) path[i++] = *u;
    path[i] = 0;
    if (!host[0] || port == 0 || port > 65535) { out("fetch: bad url\n"); return 1; }

    h = gethostbyname(host);
    if (!h || !h->h_addr_list || !h->h_addr_list[0] || h->h_length != 4) {
        out("fetch: "); out(host); out(": no DNS answer\n"); return 2;
    }
    for (i = 0; i < (int)sizeof(sa); i++) ((char *)&sa)[i] = 0;
    SA_FAMILY(sa);
    sa.port = (unsigned short)(((port & 0xff) << 8) | ((port >> 8) & 0xff));
    for (i = 0; i < 4; i++) sa.addr[i] = (unsigned char)h->h_addr_list[0][i];
    out("GET http://"); out(host); if (port != 80) { out(":"); outn(port); } out(path); out(" (");
    for (i = 0; i < 4; i++) { outn(sa.addr[i]); if (i < 3) out("."); } out(")\n");

    s = socket(2, 1, 0);                        /* AF_INET, SOCK_STREAM */
    if (s < 0) { out("fetch: no socket\n"); return 5; }
    signal(14, on_alarm);                       /* SIGALRM */
    g_t0 = now_ms();
    alarm(10);
    if (connect(s, &sa, (int)sizeof(sa)) != 0) { alarm(0); out("fetch: connect FAILED (refused or no route)\n"); close(s); return 4; }
    alarm(0);
    tv.sec = 15; tv.usec = 0;
    setsockopt(s, SOL_SOCKET_, SO_RCVTIMEO_, &tv, (int)sizeof(tv));

    n = 0;
    { const char *parts[] = { "GET ", path, " HTTP/1.0\r\nHost: ", host, "\r\nUser-Agent: pcm-fetch\r\nAccept: */*\r\nConnection: close\r\n\r\n" };
      for (k = 0; k < 5; k++) for (i = 0; parts[k][i] && n < (int)sizeof(req); i++) req[n++] = parts[k][i]; }
    if (write(s, req, (unsigned long)n) != n) { out("fetch: send failed\n"); close(s); return 4; }

    if (file && !(file[0] == '-' && file[1] == 0)) {
        fd = open(file, O_WRONLY_ | O_CREAT_ | O_TRUNC_, 0644);
        if (fd < 0) { out("fetch: cannot write "); out(file); out("\n"); close(s); return 8; }
    }
    g_phase = 1;
    g_t0 = now_ms();                            /* speed counts the transfer, not the connect */
    alarm(60);                                  /* watchdog: re-armed on every read */
    for (;;) {
        int got = (int)read(s, buf, sizeof(buf));
        if (got < 0) { out("TIMEOUT: no data for 15 s\n"); rc = 3; break; }   /* SO_RCVTIMEO */
        if (got == 0) break;                    /* the server closed: done */
        alarm(60);
        i = 0;
        while (inhdr && i < got) {              /* headers: line by line */
            char c = buf[i++];
            if (c == '\r') continue;
            if (c != '\n') { if (hl < (int)sizeof(hdr) - 1) hdr[hl++] = c; continue; }
            hdr[hl] = 0;
            if (line == 0) {
                outb(hdr, hl); out("\n");
                if (hl > 12 && ieq(hdr, "HTTP/", 5)) {
                    for (k = 0; hdr[k] && hdr[k] != ' '; k++) ;
                    while (hdr[k] == ' ') k++;
                    for (status = 0; hdr[k] >= '0' && hdr[k] <= '9'; k++) status = status * 10 + (unsigned)(hdr[k] - '0');
                }
            } else if (hl == 0) {
                inhdr = 0;
            } else if (ieq(hdr, "Location:", 9) || ieq(hdr, "Content-Length:", 15)) {
                out("  "); outb(hdr, hl); out("\n");
            }
            line++; hl = 0;
        }
        if (inhdr || i >= got) continue;
        g_bytes += (unsigned)(got - i);
        if (fd >= 0) { if (write(fd, buf + i, (unsigned long)(got - i)) != got - i) { out("fetch: write failed (disk full?)\n"); close(fd); close(s); return 8; } }
        else if (file) outb(buf + i, got - i);
    }
    alarm(0);
    close(s);
    if (fd >= 0) close(fd);
    if (!status) { out("fetch: no HTTP reply\n"); return rc ? rc : 9; }
    if (file && fd < 0) out("\n");
    report();
    if (fd >= 0) { out(rc ? "partly saved to " : "saved to "); out(file); out("\n"); }
    if (rc) return rc;
    return (status >= 200 && status < 300) ? 0 : 7;
}
