/* ping -- ICMP echo for the PCM, which ships no ping.
 *
 *   ping [-c count] <host or a.b.c.d>        (count defaults to 4, at most 100)
 *
 * Sends one echo request a second and waits up to 2 s for each reply. Prints
 * one line per reply (or timeout), then sent/received/loss and min/avg/max in
 * milliseconds. The PCM's clock ticks once a millisecond, so a reply under 1 ms
 * shows as "<1 ms". Needs a raw socket: run it as root (the PCM shell is root).
 * Exit code: 0 at least one reply, 1 usage, 2 name lookup failed, 5 no socket,
 * 6 no replies.
 *
 * A failed ping does not mean no internet (some networks drop ICMP): nettest,
 * which opens a TCP connection, is the internet check; ping is for "is the
 * gateway there, and how fast".
 *
 * Build: ./build.sh ping.c   (freestanding: no stdio, no division by a variable)
 * Host test (Linux, as root): gcc -DHOST_TEST -O2 -fno-builtin ping.c -o ping_host
 */
extern long write(int, const void *, unsigned long);
extern int  close(int);
extern void _exit(int);
extern unsigned sleep(unsigned);
extern int  getpid(void);
typedef void (*sighandler_t)(int);
extern sighandler_t signal(int, sighandler_t);
extern unsigned alarm(unsigned);
struct timespec { long sec; long nsec; };
extern int clock_gettime(int, struct timespec *);
struct timeval { long sec; long usec; };

/* libsocket.so.2 */
struct hostent { char *h_name; char **h_aliases; int h_addrtype; int h_length; char **h_addr_list; };
extern struct hostent *gethostbyname(const char *);
extern int  socket(int, int, int);
extern int  setsockopt(int, int, int, const void *, int);
extern long sendto(int, const void *, unsigned long, int, const void *, int);
extern long recvfrom(int, void *, unsigned long, int, void *, int *);

#ifdef HOST_TEST            /* Linux layout and constants, for testing on a PC */
struct sockaddr_in { unsigned short family; unsigned short port; unsigned char addr[4]; char zero[8]; };
#define SA_FAMILY(sa) ((sa).family = 2)
#define SOL_SOCKET_  1
#define SO_RCVTIMEO_ 20
#define CLOCK_MONO   1
#else                       /* QNX 6.3 (BSD 4.4): sin_len, sin_family */
struct sockaddr_in { unsigned char len, family; unsigned short port; unsigned char addr[4]; char zero[8]; };
#define SA_FAMILY(sa) ((sa).len = 16, (sa).family = 2)
#define SOL_SOCKET_  0xffff
#define SO_RCVTIMEO_ 0x1006
#define CLOCK_MONO   2
#endif

#define MAXCOUNT 100
#define PAYLOAD  56

static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void out(const char *s) { write(1, s, slen(s)); }
static void outn(unsigned v) { char b[12]; int i = 11; b[i] = 0; do { b[--i] = '0' + v % 10; v /= 10; } while (v); out(b + i); }
static void outip(const unsigned char *a) { int i; for (i = 0; i < 4; i++) { outn(a[i]); if (i < 3) out("."); } }

/* n / d without a division instruction (no libgcc in this build) */
static unsigned udiv(unsigned n, unsigned d)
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
    if (clock_gettime(g_clock, &t) != 0) { g_clock = 0; clock_gettime(0, &t); }  /* realtime fallback */
    return (unsigned)t.sec * 1000u + (unsigned)t.nsec / 1000000u;
}

static unsigned short cksum(const unsigned char *p, int n)
{
    unsigned sum = 0; int i;
    for (i = 0; i + 1 < n; i += 2) sum += (unsigned)(p[i] << 8 | p[i + 1]);
    if (n & 1) sum += (unsigned)p[n - 1] << 8;
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    return (unsigned short)~sum;
}

static int parse_ip(const char *s, unsigned char *a)
{
    int i, v;
    for (i = 0; i < 4; i++) {
        if (*s < '0' || *s > '9') return 0;
        for (v = 0; *s >= '0' && *s <= '9'; s++) { v = v * 10 + (*s - '0'); if (v > 255) return 0; }
        a[i] = (unsigned char)v;
        if (i < 3) { if (*s != '.') return 0; s++; }
    }
    return *s == 0;
}

static unsigned g_sent, g_recv, g_min = 0xffffffffu, g_max, g_sum;

static void summary(void)
{
    out("--- "); outn(g_sent); out(" sent, "); outn(g_recv); out(" received, ");
    outn(g_sent ? udiv((g_sent - g_recv) * 100u, g_sent) : 0); out("% loss");
    if (g_recv) {
        out(", min/avg/max "); outn(g_min); out("/"); outn(udiv(g_sum, g_recv)); out("/"); outn(g_max); out(" ms");
    }
    out("\n");
}

static void on_alarm(int sig) { (void)sig; out("stopped: overall time limit\n"); summary(); _exit(g_recv ? 0 : 6); }

int main(int argc, char **argv)
{
    unsigned count = 4, seq, t0, rtt;
    const char *host = 0, *p;
    unsigned char dst[4], pkt[8 + PAYLOAD], buf[1500];
    struct sockaddr_in sa, from;
    struct timeval tv;
    struct hostent *h;
    int s, i, ai, fromlen;
    unsigned short id = (unsigned short)(getpid() & 0xffff);

    for (ai = 1; ai < argc; ai++) {
        if (argv[ai][0] == '-' && argv[ai][1] == 'c' && argv[ai][2] == 0 && ai + 1 < argc) {
            for (count = 0, p = argv[++ai]; *p >= '0' && *p <= '9'; p++) count = count * 10 + (unsigned)(*p - '0');
        } else host = argv[ai];
    }
    if (!host || count == 0) { out("usage: ping [-c count] <host or a.b.c.d>\n"); return 1; }
    if (count > MAXCOUNT) count = MAXCOUNT;

    if (!parse_ip(host, dst)) {
        h = gethostbyname(host);
        if (!h || !h->h_addr_list || !h->h_addr_list[0] || h->h_length != 4) {
            out("ping: "); out(host); out(": no DNS answer\n"); return 2;
        }
        for (i = 0; i < 4; i++) dst[i] = (unsigned char)h->h_addr_list[0][i];
    }

    s = socket(2, 3, 1);                    /* AF_INET, SOCK_RAW, IPPROTO_ICMP */
    if (s < 0) { out("ping: no raw socket (not root?)\n"); return 5; }
    tv.sec = 2; tv.usec = 0;
    setsockopt(s, SOL_SOCKET_, SO_RCVTIMEO_, &tv, (int)sizeof(tv));
    signal(14, on_alarm);                   /* SIGALRM: a hard stop if a receive never times out */
    alarm(count * 3 + 5);

    for (i = 0; i < (int)sizeof(sa); i++) ((char *)&sa)[i] = 0;
    SA_FAMILY(sa);
    for (i = 0; i < 4; i++) sa.addr[i] = dst[i];

    out("PING "); outip(dst); if (!parse_ip(host, buf)) { out(" ("); out(host); out(")"); } out("\n");
    for (seq = 1; seq <= count; seq++) {
        for (i = 0; i < (int)sizeof(pkt); i++) pkt[i] = (unsigned char)(i < 8 ? 0 : i);
        pkt[0] = 8;                         /* echo request */
        pkt[4] = (unsigned char)(id >> 8); pkt[5] = (unsigned char)id;
        pkt[6] = (unsigned char)(seq >> 8); pkt[7] = (unsigned char)seq;
        { unsigned short c = cksum(pkt, (int)sizeof(pkt)); pkt[2] = (unsigned char)(c >> 8); pkt[3] = (unsigned char)c; }
        t0 = now_ms();
        if (sendto(s, pkt, sizeof(pkt), 0, &sa, (int)sizeof(sa)) < 0) {
            out("seq="); outn(seq); out(" send failed (no route?)\n");
            g_sent++;
            if (seq < count) sleep(1);
            continue;
        }
        g_sent++;
        for (;;) {                          /* skip ICMP that isn't our reply */
            long n;
            int ihl;
            fromlen = (int)sizeof(from);
            n = recvfrom(s, buf, sizeof(buf), 0, &from, &fromlen);
            if (n < 0) { out("seq="); outn(seq); out(" timeout\n"); break; }
            if (n < 20) continue;
            ihl = (buf[0] & 0x0f) * 4;      /* raw ICMP arrives with its IP header */
            if (n < ihl + 8) continue;
            if (buf[ihl] != 0) continue;    /* not an echo reply */
            if (buf[ihl + 4] != (unsigned char)(id >> 8) || buf[ihl + 5] != (unsigned char)id) continue;
            if ((unsigned)(buf[ihl + 6] << 8 | buf[ihl + 7]) != seq) continue;
            rtt = now_ms() - t0;
            g_recv++; g_sum += rtt;
            if (rtt < g_min) g_min = rtt;
            if (rtt > g_max) g_max = rtt;
            out("reply from "); outip(buf + 12); out(": seq="); outn(seq);
            out(" ttl="); outn(buf[8]); out(" time=");
            if (rtt) { outn(rtt); out(" ms\n"); } else out("<1 ms\n");
            break;
        }
        if (seq < count) sleep(1);
    }
    alarm(0);
    close(s);
    summary();
    return g_recv ? 0 : 6;
}
