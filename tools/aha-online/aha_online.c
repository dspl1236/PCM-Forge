/* aha_online -- the PCM 3.1's online services (weather, POI search) with no phone.
 *
 *   aha_online [-d] [-w host[:port]] [-s host[:port]] [-n name]
 *       -d   demo: a made-up forecast and made-up places, no network (tests, the emulator)
 *       -w   the forecast's server (Open-Meteo's API, plain HTTP: api.open-meteo.com:80)
 *       -s   the POI search's (Nominatim; 443 = HTTPS: nominatim.openstreetmap.org:443)
 *       -n   the name to register (default /dev/spp1)
 *
 * Stock, online weather and the online POI search are requests of Harman's Aha protocol
 * to the Aha app on an Android phone: PSSBSSProcess dials its Bluetooth serial port and
 * registers the link as /dev/spp1; mcd sees the name come ([/dev/spp1] MediumInserted)
 * and MediaDetector starts the HMI's Aha client on it. The app and its servers are gone.
 * This program is the app, on the unit itself:
 *
 *   1. it takes a free pseudo-terminal of devc-pty, sets its slave raw, finds the slave's
 *      server in /proc/mount/dev/ttyXN and registers /dev/spp1 for that same server and
 *      handle (pathmgr_link): the HMI opens it as it opens PSS's link;
 *   2. it answers the HMI's frames itself (aha_core.c), fetching the forecast over the
 *      unit's own network (the USB Ethernet adapter: a router, or a Wi-Fi bridge);
 *   3. it writes to the HMI paced: devc-pty keeps 256 bytes for the slave, and a master
 *      write that does not fit stalls (the HMI got 200 of 256 bytes and nothing more),
 *      so at most PTY_ROOM bytes wait, and the HMI's own frames are read meanwhile;
 *   4. when no frame came for LINK_QUIET seconds, it takes the name away and registers it
 *      again on a new pseudo-terminal: mcd sees the medium go and come, and the HMI
 *      starts a new session (the HMI sends VEHICLE_INFORMATION_UPDATE every few seconds
 *      while a session is up).
 *
 * Needs devc-pty (start-net.sh starts it), a network with a route and a resolver, and
 * the OnlineServices activation (SWID 0x0111). Do not run it while a phone's Aha link has
 * /dev/spp1.
 * Build: tools/aha-online/build.sh (WSL, gcc-sh4-linux-gnu, BearSSL from source, no QNX SDK).
 */
#include "aha_core.h"
#include "net.h"

/* libc.so.2 */
extern int  open(const char *, int, ...);
extern int  close(int);
extern int  read(int, void *, unsigned);
extern int  write(int, const void *, unsigned);
extern unsigned sleep(unsigned);
extern unsigned alarm(unsigned);
extern int  tcgetattr(int, void *);
extern int  tcsetattr(int, int, const void *);
extern int  tcischars(int);
extern void *opendir(const char *);
extern void *readdir(void *);
extern int  closedir(void *);
extern int  pathmgr_link(const char *, u32, int, int, unsigned, int, unsigned);
extern int  select(int, void *, void *, void *, void *);
typedef void (*sighandler_t)(int);
extern sighandler_t signal(int, sighandler_t);
struct timespec { long sec, nsec; };
extern int  clock_gettime(int, struct timespec *);

#define O_RDWR       2
#define TCSANOW      0x0001         /* QNX's: Linux's is 0 (which QNX refuses) */
#define SIGPIPE      13
#define SIG_IGN      ((sighandler_t)1)
#define CLOCK_MONO   2
#define PTY_ROOM     128            /* see 3. above */
#define LINK_QUIET   120            /* see 4. above (seconds) */

struct timeval { long sec, usec; };

static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void out(const char *s) { write(1, s, (unsigned)slen(s)); }

/* -- what aha_core needs ------------------------------------------------------------------- */
void aha_plat_log(const char *line) { out("aha_online: "); out(line); out("\n"); }

unsigned aha_plat_now(void)
{
    static int clk = CLOCK_MONO;
    struct timespec t;
    if (clock_gettime(clk, &t) != 0) { clk = 0; clock_gettime(0, &t); }
    return (unsigned)t.sec;
}

void aha_plat_sleep(unsigned s) { sleep(s); }

/* plain HTTP or, on port 443, HTTPS (BearSSL): net.c */
int aha_plat_http_get(const char *host, unsigned port, const char *path, char *body, int cap)
{
    return net_get(host, port, path, body, cap);
}

/* -- the pseudo-terminal and the name -------------------------------------------------------- */
static int mount_entry(const char *s, unsigned f[5])
{
    int i;
    for (i = 0; i < 5; i++) {
        unsigned n = 0; int any = 0;
        for (; *s >= '0' && *s <= '9'; s++) { n = n * 10 + (unsigned)(*s - '0'); any = 1; }
        if (!any) return 0;
        f[i] = n;
        if (i < 4) { if (*s != ',') return 0; s++; }
    }
    return *s == 0;
}

static int server_of(const char *dev, unsigned f[5])
{
    char path[64] = "/proc/mount";
    int i = 11, found = 0;
    void *d;
    char *e;
    while (*dev && i < 62) path[i++] = *dev++;
    path[i] = 0;
    d = opendir(path);
    if (!d) return 0;
    /* struct dirent: d_ino, d_ino_hi, d_offset, d_offset_hi (u32 each), d_reclen,
       d_namelen (i16), d_name at 20 */
    while (!found && (e = (char *)readdir(d)) != 0)
        found = mount_entry(e + 20, f);
    closedir(d);
    return found;
}

static int free_pty(char *tty)
{
    static const char banks[] = "rqp", nums[] = "fedcba9876543210";
    char pty[12] = "/dev/ptyXN";
    int b, n, fd, i;
    for (b = 0; banks[b]; b++)
        for (n = 0; nums[n]; n++) {
            pty[8] = banks[b]; pty[9] = nums[n];
            fd = open(pty, O_RDWR);
            if (fd >= 0) {
                for (i = 0; pty[i]; i++) tty[i] = pty[i];
                tty[i] = 0;
                tty[5] = 't';
                return fd;
            }
        }
    return -1;
}

static int make_raw(int fd)
{
    u32 t[32];
    if (tcgetattr(fd, t) != 0) return -1;
    t[0] = 0; t[1] = 0; t[3] = 0;
    if (tcsetattr(fd, TCSANOW, t) != 0 || tcgetattr(fd, t) != 0) return -1;
    return t[0] | t[1] | t[3] ? -1 : 0;
}

/* -- the loop -------------------------------------------------------------------------------- */
static u8 g_out[64 * 1024];             /* frames waiting for the HMI */
static int g_head, g_tail;

static void queue(int n) { g_tail += n; }

/* write what fits next to what the HMI has not read yet; -1 when the master fails */
static int drain(int master, int slave)
{
    while (g_head < g_tail) {
        int waiting = tcischars(slave), k = (waiting < 0 ? 32 : PTY_ROOM - waiting);
        if (k <= 0) return 0;
        if (k > g_tail - g_head) k = g_tail - g_head;
        k = write(master, g_out + g_head, (unsigned)k);
        if (k <= 0) return -1;
        g_head += k;
    }
    g_head = g_tail = 0;
    return 0;
}

#define IS_SET(set, fd) ((set)[(fd) >> 5] & (1u << ((fd) & 31)))

static void serve(int master, int slave)
{
    static u8 buf[2048];
    unsigned last = aha_plat_now();
    for (;;) {
        u32 set[8];
        struct timeval tv;
        int i, n;
        for (i = 0; i < 8; i++) set[i] = 0;
        set[master >> 5] |= 1u << (master & 31);
        tv.sec = g_head < g_tail ? 0 : 1;
        tv.usec = g_head < g_tail ? 20000 : 0;
        n = select(master + 1, set, 0, 0, &tv);
        if (n < 0) return;
        if (n > 0 && IS_SET(set, master)) {
            n = read(master, buf, sizeof buf);
            if (n <= 0) { aha_plat_log("the pseudo-terminal ended"); return; }
            last = aha_plat_now();
            if (g_head == g_tail) g_head = g_tail = 0;
            queue(aha_feed(buf, n, g_out + g_tail, (int)sizeof g_out - g_tail));
        }
        if (drain(master, slave) < 0) { aha_plat_log("writing to the HMI failed"); return; }
        if (aha_plat_now() - last >= LINK_QUIET) {
            aha_plat_log(aha_frames() ? "no frame for 120 s: registering the name again"
                                      : "the HMI did not open the link in 120 s: registering it again "
                                        "(OnlineServices activation? mcd?)");
            return;
        }
    }
}

int main(int argc, char **argv)
{
    static struct aha_config cfg;
    static char host[128], shost[128];
    const char *name = "/dev/spp1";
    int i;
    cfg.weather_host = "api.open-meteo.com";
    cfg.weather_port = 80;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (a[0] == '-' && a[1] == 'd' && !a[2]) cfg.demo = 1;
        else if (a[0] == '-' && a[1] == 'n' && !a[2] && i + 1 < argc) name = argv[++i];
        else if (a[0] == '-' && a[1] == 'w' && !a[2] && i + 1 < argc) {
            const char *u = argv[++i];
            int k = 0;
            while (*u && *u != ':' && k < (int)sizeof host - 1) host[k++] = *u++;
            host[k] = 0;
            cfg.weather_host = host;
            if (*u == ':') { unsigned p = 0; for (u++; *u >= '0' && *u <= '9'; u++) p = p * 10 + (unsigned)(*u - '0'); cfg.weather_port = p; }
        } else if (a[0] == '-' && a[1] == 's' && !a[2] && i + 1 < argc) {
            const char *u = argv[++i];
            int k = 0;
            while (*u && *u != ':' && k < (int)sizeof shost - 1) shost[k++] = *u++;
            shost[k] = 0;
            cfg.search_host = shost;
            cfg.search_port = 443;
            if (*u == ':') { unsigned p = 0; for (u++; *u >= '0' && *u <= '9'; u++) p = p * 10 + (unsigned)(*u - '0'); cfg.search_port = p; }
        } else { out("usage: aha_online [-d] [-w host[:port]] [-s host[:port]] [-n name]\n"); return 1; }
    }
    signal(SIGPIPE, SIG_IGN);
    aha_init(&cfg);
    out("aha_online: the Aha app on the unit; forecast from ");
    out(cfg.demo ? "made-up data (demo)" : cfg.weather_host);
    out(", places from ");
    out(cfg.demo ? "made-up data (demo)" : cfg.search_host ? cfg.search_host : "nominatim.openstreetmap.org");
    out("\n");

    for (;;) {
        char tty[12];
        unsigned f[5];
        int master, slave, link;
        master = free_pty(tty);
        if (master < 0) { aha_plat_log("no free pseudo-terminal (is devc-pty running?)"); sleep(10); continue; }
        slave = open(tty, O_RDWR);
        if (slave < 0) { aha_plat_log("could not open the pseudo-terminal's slave"); close(master); sleep(10); continue; }
        if (make_raw(slave) != 0) aha_plat_log("could not set the pseudo-terminal raw: the frames will break");
        link = server_of(tty, f) ? pathmgr_link(name, f[0], (int)f[1], (int)f[2], f[3], (int)f[4], 0) : -1;
        if (link < 0) {
            aha_plat_log("could not register the name (pathmgr_link)");
        } else {
            out("aha_online: "); out(name); out(" is "); out(tty); out(": waiting for the HMI\n");
            aha_reset();
            g_head = g_tail = 0;
            serve(master, slave);
            close(link);                        /* the name goes: mcd sees the medium go */
        }
        close(slave);
        close(master);
        sleep(5);
    }
}
