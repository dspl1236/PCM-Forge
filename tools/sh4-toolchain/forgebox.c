/*
 * forgebox -- the everyday commands the PCM 3.1 lacks, in one program
 * (QNX 6.3.2, SH4). It runs from RAM like the other stick tools.
 *
 * No PCM 3.1 software version has head, wc, cut, tr, sort, uniq, cmp,
 * md5sum, date, sync, basename and the rest, and tail is on 4.76 only
 * (tests/test_stick_commands.py lists them). forgebox brings them:
 *
 *   forgebox APPLET [ARG...]     e.g.  forgebox head -n 5 /etc/hosts
 *   APPLET [ARG...]              through a link named after the applet
 *   forgebox --list              the applets and their options
 *
 * It also carries reboot, which restarts the unit the way its own software
 * asks the IOC for a restart (see ap_reboot below).
 *
 * One binary for 1.35, 2.47, 3.43 and 4.76: it calls only libc functions that
 * all four libc.so.2 builds export, and it uses the QNX 6.3.2 layouts and
 * values (O_ flags, struct stat, struct utsname, the wait status, P_NOWAIT,
 * WNOHANG), several of which differ from Linux.
 *
 * Exit status: 0 done, 1 a failure (a file that cannot be read, a difference,
 * a checksum that does not match), 2 a usage error; timeout as GNU's (124).
 *
 * Build:      ./build.sh forgebox.c
 * Host test:  gcc -DFB_HOST -O2 forgebox.c -o forgebox_host
 *             (tests/test_forgebox.py builds and runs it)
 */
#define FB_VERSION "1.2"

#ifdef FB_HOST                  /* Linux, for the tests */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#define FB_ERRNO errno
#else                           /* the PCM: QNX 6.3.2 values, from its headers */
#include <stddef.h>
#define O_RDONLY 0
#define O_WRONLY 1
#define O_APPEND 0x08
#define O_CREAT  0x100
#define O_TRUNC  0x200
#define SEEK_CUR 1
#define X_OK     1
#define WNOHANG  0x40
#define P_NOWAIT 1
#define SIGHUP   1
#define SIGINT   2
#define SIGQUIT  3
#define SIGKILL  9
#define SIGPIPE  13
#define SIGALRM  14
#define SIGTERM  15
#define FB_SIG_IGN ((void (*)(int))1)
#define WIFEXITED(s)   (((s) & 0xff) == 0)
#define WEXITSTATUS(s) (((s) >> 8) & 0xff)
#define WIFSIGNALED(s) (((s) & 0xff) != 0 && ((s) & 0xff00) == 0)
#define WTERMSIG(s)    ((s) & 0x7f)
extern int   open(const char *, int, ...);
extern int   read(int, void *, unsigned);
extern int   write(int, const void *, unsigned);
extern int   close(int);
extern long  lseek(int, long, int);     /* 32-bit offsets: QNX4 and FAT32 files are below 2 GB */
extern void *malloc(unsigned);
extern void *realloc(void *, unsigned);
extern void  free(void *);
extern long  time(long *);
extern void *localtime(const long *);
extern void *gmtime(const long *);
extern unsigned strftime(char *, unsigned, const char *, const void *);
extern void  sync(void);
extern int   uname(void *);
extern int   rmdir(const char *);
extern int   readlink(const char *, char *, unsigned);
extern int   access(const char *, int);
extern int   stat(const char *, void *);
extern int   lstat(const char *, void *);
extern char *getenv(const char *);
extern char *strerror(int);
extern int  *__get_errno_ptr(void);
extern int   spawnvp(int, const char *, char * const *);
extern int   waitpid(int, int *, int);
extern int   kill(int, int);
extern int   usleep(unsigned);
extern int   devctl(int, int, void *, unsigned, int *);
extern unsigned alarm(unsigned);
extern void (*signal(int, void (*)(int)))(int);
#define FB_ERRNO (*__get_errno_ptr())

/* QNX 6.3.2 struct stat (sys/stat.h, 32-bit offsets, little endian): 72 bytes */
struct qnx_stat {
    unsigned ino, ino_hi, size, size_hi, dev, rdev;
    int uid, gid;
    unsigned mtime, atime, ctime, mode, nlink, blocksize;
    int nblocks;
    unsigned blksize, blocks, blocks_hi;
};
#define QNX_SYSNAME_SIZE 257    /* struct utsname: five char[_SYSNAME_SIZE] */
#endif

/* ------------------------------------------------------------------ basics */

static const char *g_applet = "forgebox";
static char **g_envp;

static long fb_strlen(const char *s) { long n = 0; while (s[n]) n++; return n; }
static int fb_streq(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
static int fb_memeq(const char *a, const char *b, long n)
{
    while (n-- > 0) if (*a++ != *b++) return 0;
    return 1;
}
static void fb_memcpy(void *d, const void *s, long n)
{
    char *dd = d; const char *ss = s;
    while (n-- > 0) *dd++ = *ss++;
}
static void fb_memmove(void *d, const void *s, long n)
{
    char *dd = d; const char *ss = s;
    if (dd < ss) while (n-- > 0) *dd++ = *ss++;
    else { dd += n; ss += n; while (n-- > 0) *--dd = *--ss; }
}
static const char *fb_memchr(const char *s, int c, long n)
{
    for (; n > 0; n--, s++) if (*s == (char)c) return s;
    return 0;
}
static const char *fb_strchr(const char *s, int c)
{
    for (; *s; s++) if (*s == (char)c) return s;
    return 0;
}
static int fb_isspace(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
static int fb_isdigit(int c) { return c >= '0' && c <= '9'; }

/* --- output: stdout is buffered here, so write once per 8 KB */
static char obuf[8192];
static long olen;

static void wr_all(int fd, const char *p, long n)
{
    while (n > 0) {
        int k = write(fd, p, (unsigned)n);
        if (k <= 0) return;
        p += k; n -= k;
    }
}
static void oflush(void) { if (olen) wr_all(1, obuf, olen); olen = 0; }
static void owrite(const char *p, long n)
{
    if (n > (long)sizeof obuf - olen) {
        oflush();
        if (n >= (long)sizeof obuf) { wr_all(1, p, n); return; }
    }
    fb_memcpy(obuf + olen, p, n);
    olen += n;
}
static void oputc(char c) { if (olen == (long)sizeof obuf) oflush(); obuf[olen++] = c; }
static void oputs(const char *s) { owrite(s, fb_strlen(s)); }

static int fmt_ull(char *b, unsigned long long v)        /* decimal; b >= 21 */
{
    char t[24]; int n = 0, i;
    do { t[n++] = (char)('0' + (int)(v % 10)); v /= 10; } while (v);
    for (i = 0; i < n; i++) b[i] = t[n - 1 - i];
    return n;
}
static void oput_ll(long long v)
{
    char b[24]; int n = 0;
    if (v < 0) { b[n++] = '-'; n += fmt_ull(b + 1, 0ULL - (unsigned long long)v); }
    else n = fmt_ull(b, (unsigned long long)v);
    owrite(b, n);
}
static void oput_pad(long long v, int width)                 /* right-aligned */
{
    char b[24]; int n = 0;
    if (v < 0) { b[n++] = '-'; n += fmt_ull(b + 1, 0ULL - (unsigned long long)v); }
    else n = fmt_ull(b, (unsigned long long)v);
    while (width-- > n) oputc(' ');
    owrite(b, n);
}

/* --- errors go to stderr, after what is already on stdout */
static void eputs(const char *s) { wr_all(2, s, fb_strlen(s)); }
static void complain(const char *what, int err)        /* "applet: what: reason" */
{
    oflush();
    eputs(g_applet); eputs(": "); eputs(what);
    if (err) { eputs(": "); eputs(strerror(err)); }
    eputs("\n");
}
static void complain2(const char *what, const char *detail)
{
    oflush();
    eputs(g_applet); eputs(": "); eputs(what); eputs(": "); eputs(detail); eputs("\n");
}
static int usage(const char *u)                /* u starts with the applet's name */
{
    oflush();
    eputs("usage: "); eputs(u); eputs("\n");
    return 2;
}

/* --- numbers */
static int parse_ll(const char *s, long long *out)      /* [+-]digits, nothing else */
{
    unsigned long long v = 0;
    int neg = 0;
    if (*s == '+' || *s == '-') neg = *s++ == '-';
    if (!fb_isdigit(*s)) return -1;
    while (fb_isdigit(*s)) v = v * 10 + (unsigned long long)(*s++ - '0');
    if (*s) return -1;
    *out = neg ? -(long long)v : (long long)v;
    return 0;
}
static int is_number_opt(const char *a)                 /* "-5" style option */
{
    if (a[0] != '-' || !fb_isdigit(a[1])) return 0;
    for (a++; *a; a++) if (!fb_isdigit(*a)) return 0;
    return 1;
}

/* --- options, getopt(3)-like: "nc:" = -n, and -c with an argument */
static int g_optind, g_optpos;
static char *g_optarg;
static void opt_reset(void) { g_optind = 1; g_optpos = 0; g_optarg = 0; }
static int fb_getopt(int argc, char **argv, const char *spec)
{
    const char *a, *s;
    int c;
    if (!g_optpos) {
        if (g_optind >= argc) return 0;
        a = argv[g_optind];
        if (a[0] != '-' || !a[1]) return 0;
        if (a[1] == '-' && !a[2]) { g_optind++; return 0; }
        g_optpos = 1;
    }
    a = argv[g_optind];
    c = (unsigned char)a[g_optpos++];
    for (s = spec; *s; s++) {
        if (*s == c && c != ':') break;
        if (s[1] == ':') s++;
    }
    if (!*s) {
        char bad[2] = { (char)c, 0 };
        complain2("unknown option", bad);
        return '?';
    }
    if (s[1] == ':') {
        if (a[g_optpos]) g_optarg = (char *)a + g_optpos;
        else if (g_optind + 1 < argc) g_optarg = argv[++g_optind];
        else {
            char bad[2] = { (char)c, 0 };
            complain2("option needs a value", bad);
            return '?';
        }
        g_optind++; g_optpos = 0;
        return c;
    }
    if (!a[g_optpos]) { g_optind++; g_optpos = 0; }
    return c;
}

/* --- input: one reader per file ("-" or none = stdin) */
typedef struct {
    int fd, eof, err;
    long pos, len;
    char *line;
    long cap;
    char buf[32768];
} rd_t;

static rd_t *rd_open(const char *path)
{
    rd_t *r = malloc(sizeof *r);
    if (!r) { complain("out of memory", 0); return 0; }
    r->eof = r->err = 0; r->pos = r->len = 0; r->line = 0; r->cap = 0;
    if (!path || fb_streq(path, "-")) r->fd = 0;
    else if ((r->fd = open(path, O_RDONLY)) < 0) {
        complain(path, FB_ERRNO);
        free(r);
        return 0;
    }
    return r;
}
static int rd_close(rd_t *r, const char *name)     /* 1 if reading failed */
{
    int bad = 0;
    if (!r) return 1;
    if (r->err) { complain(name ? name : "-", r->err); bad = 1; }
    if (r->fd > 0) close(r->fd);
    free(r->line);
    free(r);
    return bad;
}
static int rd_fill(rd_t *r)
{
    long n;
    if (r->eof) return 0;
    n = read(r->fd, r->buf, sizeof r->buf);
    if (n <= 0) { r->eof = 1; if (n < 0) r->err = FB_ERRNO; return 0; }
    r->pos = 0; r->len = n;
    return 1;
}
static long rd_chunk(rd_t *r, char **p)            /* whatever is buffered next */
{
    long n;
    if (r->pos >= r->len && !rd_fill(r)) return 0;
    *p = r->buf + r->pos;
    n = r->len - r->pos;
    r->pos = r->len;
    return n;
}
/* Move a reader on by n bytes before its first read: one seek where the file
   allows it, else read past them (a pipe). Past the end leaves nothing to read. */
static void rd_skip(rd_t *r, long long n)
{
    long k;
#ifdef FB_HOST
    if (lseek(r->fd, (off_t)n, SEEK_CUR) >= 0) return;
#else
    if (n <= 0x7fffffffLL && lseek(r->fd, (long)n, SEEK_CUR) >= 0) return;
#endif
    while (n > 0) {
        if (r->pos >= r->len && !rd_fill(r)) return;
        k = r->len - r->pos;
        if (k > n) k = (long)n;
        r->pos += k;
        n -= k;
    }
}
/* The next line with its '\n' (the last line may have none): its length, 0
   at the end. *p stays good until the next call. */
static long rd_line(rd_t *r, char **p)
{
    long used = 0;
    for (;;) {
        const char *nl;
        char *s;
        long avail, take;
        if (r->pos >= r->len && !rd_fill(r)) { *p = r->line; return used; }
        s = r->buf + r->pos;
        avail = r->len - r->pos;
        nl = fb_memchr(s, '\n', avail);
        take = nl ? (long)(nl - s) + 1 : avail;
        if (!used && nl) { r->pos += take; *p = s; return take; }
        if (used + take + 1 > r->cap) {
            long nc = r->cap ? r->cap * 2 : 1024;
            char *q;
            while (nc < used + take + 1) nc *= 2;
            q = realloc(r->line, (unsigned)nc);
            if (!q) { complain("out of memory", 0); r->eof = 1; *p = r->line; return used; }
            r->line = q; r->cap = nc;
        }
        fb_memcpy(r->line + used, s, take);
        used += take; r->pos += take;
        if (nl) { *p = r->line; return used; }
    }
}

/* --- a growing buffer */
typedef struct { char *p; long n, cap; } buf_t;
static int buf_add(buf_t *b, const char *s, long n)
{
    if (b->n + n > b->cap) {
        long nc = b->cap ? b->cap : 65536;
        char *q;
        while (nc < b->n + n) nc *= 2;
        q = realloc(b->p, (unsigned)nc);
        if (!q) { complain("out of memory", 0); return -1; }
        b->p = q; b->cap = nc;
    }
    fb_memcpy(b->p + b->n, s, n);
    b->n += n;
    return 0;
}

/* the files an applet was given; none = stdin */
static char g_dash[] = "-";
static char *g_dashv[] = { g_dash, 0 };
static char **file_args(int argc, char **argv, int *nf)
{
    *nf = argc - g_optind;
    if (*nf > 0) return argv + g_optind;
    *nf = 1;
    return g_dashv;
}
static void file_header(const char *name, int first)    /* head/tail, several files */
{
    if (!first) oputc('\n');
    oputs("==> "); oputs(fb_streq(name, "-") ? "standard input" : name); oputs(" <==\n");
}

/* --- the platform: stat, uname, time, spawn */
typedef struct { unsigned long long size; unsigned mode, nlink, ino, uid, gid; long mtime; } fbst_t;

static int fb_stat(const char *p, int follow, fbst_t *o)
{
#ifdef FB_HOST
    struct stat s;
    if ((follow ? stat(p, &s) : lstat(p, &s)) < 0) return -1;
    o->size = (unsigned long long)s.st_size; o->mode = s.st_mode; o->nlink = (unsigned)s.st_nlink;
    o->ino = (unsigned)s.st_ino; o->uid = s.st_uid; o->gid = s.st_gid; o->mtime = (long)s.st_mtime;
#else
    union { struct qnx_stat s; char pad[256]; } u;
    if ((follow ? stat(p, &u) : lstat(p, &u)) < 0) return -1;
    o->size = ((unsigned long long)u.s.size_hi << 32) | u.s.size;
    o->mode = u.s.mode; o->nlink = u.s.nlink; o->ino = u.s.ino;
    o->uid = (unsigned)u.s.uid; o->gid = (unsigned)u.s.gid; o->mtime = (long)u.s.mtime;
#endif
    return 0;
}

static const char **fb_uname(void)          /* sysname nodename release version machine */
{
    static const char *f[5];
#ifdef FB_HOST
    static struct utsname u;
    uname(&u);
    f[0] = u.sysname; f[1] = u.nodename; f[2] = u.release; f[3] = u.version; f[4] = u.machine;
#else
    static char u[5 * QNX_SYSNAME_SIZE];
    int i;
    uname(u);
    for (i = 0; i < 5; i++) f[i] = u + i * QNX_SYSNAME_SIZE;
#endif
    return f;
}

static long fb_time(void) { return (long)time(0); }
static void *fb_tm(long t, int utc)
{
#ifdef FB_HOST
    time_t tt = (time_t)t;
    return utc ? (void *)gmtime(&tt) : (void *)localtime(&tt);
#else
    return utc ? gmtime(&t) : localtime(&t);
#endif
}
/* strftime for one conversion ("%Y" and the like); %s is the seconds */
static void put_time(const char *fmt, long t, int utc)
{
    void *tm = fb_tm(t, utc);
    char one[4], b[128];
    for (; *fmt; fmt++) {
        int n = 0;
        if (*fmt != '%' || !fmt[1]) { oputc(*fmt); continue; }
        fmt++;
        if (*fmt == 's') { oput_ll(t); continue; }
        if (*fmt == '%') { oputc('%'); continue; }
        one[n++] = '%';
        if ((*fmt == 'E' || *fmt == 'O') && fmt[1]) one[n++] = *fmt++;
        one[n++] = *fmt;
        one[n] = 0;
        if (tm) owrite(b, (long)strftime(b, sizeof b, one, tm));
    }
}

static int fb_spawn(char **argv)            /* start argv[0] (PATH searched); its pid */
{
#ifdef FB_HOST
    int pid = fork();
    if (pid == 0) { execvp(argv[0], argv); _exit(127); }
    return pid;
#else
    return spawnvp(P_NOWAIT, argv[0], argv);
#endif
}

/* ----------------------------------------------------------- the applets */

/* head [-n N | -N] [-c N] [FILE...] */
static void head_stream(rd_t *r, long long n, int bytes)
{
    char *p;
    long k;
    while (n > 0 && (k = rd_chunk(r, &p)) > 0) {
        long take = k;
        if (bytes) {
            if ((long long)take > n) take = (long)n;
            n -= take;
        } else {
            long j;
            for (j = 0; j < k; j++) if (p[j] == '\n' && --n == 0) { j++; break; }
            take = j;
        }
        owrite(p, take);
    }
}
static int ap_head(int argc, char **argv)
{
    long long n = 10;
    int bytes = 0, c, rc = 0, i, nf;
    char **files;
    opt_reset();
    if (argc > 1 && is_number_opt(argv[1])) { parse_ll(argv[1] + 1, &n); g_optind = 2; }
    while ((c = fb_getopt(argc, argv, "n:c:")) != 0) {
        if (c == '?') return usage("head [-n LINES | -LINES] [-c BYTES] [FILE...]");
        if (parse_ll(g_optarg, &n) < 0 || n < 0) { complain2("not a count", g_optarg); return 2; }
        bytes = c == 'c';
    }
    files = file_args(argc, argv, &nf);
    for (i = 0; i < nf; i++) {
        rd_t *r = rd_open(files[i]);
        if (!r) { rc = 1; continue; }
        if (nf > 1) file_header(files[i], i == 0);
        head_stream(r, n, bytes);
        rc |= rd_close(r, files[i]);
    }
    return rc;
}

/* tail [-n N | -N | -n +N] [-c N | -c +N] [FILE...] */
static long tail_start(const char *p, long len, long long n, int bytes)
{
    long i = len;
    if (bytes) return (long long)len > n ? len - (long)n : 0;
    if (n <= 0) return len;
    if (i > 0 && p[i - 1] == '\n') i--;           /* the last line's own newline */
    for (; i > 0; i--) if (p[i - 1] == '\n' && --n == 0) return i;
    return 0;
}
static void tail_last(rd_t *r, long long n, int bytes)
{
    buf_t b = { 0, 0, 0 };
    long limit = 1L << 20, k, s;
    char *p;
    while ((k = rd_chunk(r, &p)) > 0) {
        if (buf_add(&b, p, k) < 0) break;
        if (b.n > limit) {                          /* drop what can no longer show */
            s = tail_start(b.p, b.n, n, bytes);
            if (s > 0) { fb_memmove(b.p, b.p + s, b.n - s); b.n -= s; }
            limit = b.n * 2 > (1L << 20) ? b.n * 2 : (1L << 20);
        }
    }
    if (b.p) {
        s = tail_start(b.p, b.n, n, bytes);
        owrite(b.p + s, b.n - s);
        free(b.p);
    }
}
static void tail_from(rd_t *r, long long n, int bytes)  /* from line/byte n on */
{
    long long skip = n > 0 ? n - 1 : 0;
    char *p;
    long k, j;
    while ((k = rd_chunk(r, &p)) > 0) {
        j = 0;
        if (skip > 0) {
            if (bytes) { j = (long long)k < skip ? k : (long)skip; skip -= j; }
            else for (; j < k && skip > 0; j++) if (p[j] == '\n') skip--;
        }
        if (j < k) owrite(p + j, k - j);
    }
}
static int ap_tail(int argc, char **argv)
{
    long long n = 10;
    int bytes = 0, from = 0, c, rc = 0, i, nf;
    char **files;
    opt_reset();
    if (argc > 1 && is_number_opt(argv[1])) { parse_ll(argv[1] + 1, &n); g_optind = 2; }
    else if (argc > 1 && argv[1][0] == '+' && parse_ll(argv[1] + 1, &n) == 0) { from = 1; g_optind = 2; }
    while ((c = fb_getopt(argc, argv, "n:c:")) != 0) {
        const char *v;
        if (c == '?') return usage("tail [-n LINES | -LINES | -n +FIRST] [-c BYTES | -c +FIRST] [FILE...]");
        v = g_optarg;
        from = *v == '+';
        if (from) v++;
        if (parse_ll(v, &n) < 0 || n < 0) { complain2("not a count", g_optarg); return 2; }
        bytes = c == 'c';
    }
    files = file_args(argc, argv, &nf);
    for (i = 0; i < nf; i++) {
        rd_t *r = rd_open(files[i]);
        if (!r) { rc = 1; continue; }
        if (nf > 1) file_header(files[i], i == 0);
        if (from) tail_from(r, n, bytes); else tail_last(r, n, bytes);
        rc |= rd_close(r, files[i]);
    }
    return rc;
}

/* wc [-lwc] [FILE...]: counts with one space between them */
static void wc_row(const long long *v, const int *on, const char *name)
{
    int i, first = 1;
    for (i = 0; i < 3; i++) {
        if (!on[i]) continue;
        if (!first) oputc(' ');
        oput_ll(v[i]);
        first = 0;
    }
    if (name) { oputc(' '); oputs(name); }
    oputc('\n');
}
static int ap_wc(int argc, char **argv)
{
    int on[3] = { 0, 0, 0 }, c, rc = 0, i, nf;
    long long tot[3] = { 0, 0, 0 };
    char **files;
    opt_reset();
    while ((c = fb_getopt(argc, argv, "lwcm")) != 0) {
        if (c == '?') return usage("wc [-l] [-w] [-c] [FILE...]");
        on[c == 'l' ? 0 : c == 'w' ? 1 : 2] = 1;
    }
    if (!on[0] && !on[1] && !on[2]) on[0] = on[1] = on[2] = 1;
    files = file_args(argc, argv, &nf);
    for (i = 0; i < nf; i++) {
        long long v[3] = { 0, 0, 0 };
        int inword = 0;
        char *p;
        long k, j;
        rd_t *r = rd_open(files[i]);
        if (!r) { rc = 1; continue; }
        while ((k = rd_chunk(r, &p)) > 0) {
            for (j = 0; j < k; j++) {
                if (p[j] == '\n') v[0]++;
                if (fb_isspace((unsigned char)p[j])) inword = 0;
                else if (!inword) { inword = 1; v[1]++; }
            }
            v[2] += k;
        }
        rc |= rd_close(r, files[i]);
        wc_row(v, on, argc - g_optind > 0 ? files[i] : 0);
        tot[0] += v[0]; tot[1] += v[1]; tot[2] += v[2];
    }
    if (nf > 1) wc_row(tot, on, "total");
    return rc;
}

/* cut -f LIST [-d C] [-s] | -c LIST | -b LIST [FILE...] */
#define CUT_TOP 4096
static unsigned char cut_sel[CUT_TOP + 1];
static long cut_from;                       /* LIST "N-": every field from N on */
static int cut_list(const char *s)         /* "1,3-5,7-" and "-3"; 1-based */
{
    if (!*s) return -1;
    while (*s) {
        long a = 0, b = 0, x;
        int range = 0, hasa = 0, hasb = 0;
        while (fb_isdigit(*s)) { a = a * 10 + (*s++ - '0'); hasa = 1; if (a > 1000000) return -1; }
        if (*s == '-') {
            range = 1; s++;
            while (fb_isdigit(*s)) { b = b * 10 + (*s++ - '0'); hasb = 1; if (b > 1000000) return -1; }
        }
        if (*s == ',') s++;
        else if (*s) return -1;
        if (!range) { b = a; hasb = hasa; }
        else if (!hasa) a = 1;
        if ((!hasa && !range) || (!hasa && !hasb) || a < 1) return -1;
        if (!hasb) {                                /* "N-" */
            if (!cut_from || a < cut_from) cut_from = a;
            continue;
        }
        if (b < a) return -1;
        for (x = a; x <= b && x <= CUT_TOP; x++) cut_sel[x] = 1;
        if (b > CUT_TOP && (!cut_from || CUT_TOP + 1 < cut_from)) cut_from = CUT_TOP + 1;  /* past the table: from there on */
    }
    return 0;
}
static int cut_has(long i) { return (i <= CUT_TOP && cut_sel[i]) || (cut_from && i >= cut_from); }
static int ap_cut(int argc, char **argv)
{
    int c, rc = 0, i, nf, mode = 0, suppress = 0;
    char delim = '\t';
    const char *list = 0;
    char **files;
    opt_reset();
    while ((c = fb_getopt(argc, argv, "f:c:b:d:s")) != 0) {
        if (c == '?') goto bad;
        if (c == 'd') {
            if (fb_strlen(g_optarg) != 1) { complain2("the delimiter must be one character", g_optarg); return 2; }
            delim = g_optarg[0];
        } else if (c == 's') suppress = 1;
        else { mode = c == 'b' ? 'c' : c; list = g_optarg; }
    }
    if (!mode) goto bad;
    if (cut_list(list) < 0) { complain2("bad list", list); return 2; }
    files = file_args(argc, argv, &nf);
    for (i = 0; i < nf; i++) {
        char *p;
        long k;
        rd_t *r = rd_open(files[i]);
        if (!r) { rc = 1; continue; }
        while ((k = rd_line(r, &p)) > 0) {
            long n = p[k - 1] == '\n' ? k - 1 : k, j, f, s0;
            int out = 0;
            if (mode == 'c') {
                for (j = 0; j < n; j++) if (cut_has(j + 1)) oputc(p[j]);
                oputc('\n');
                continue;
            }
            if (!fb_memchr(p, delim, n)) {
                if (!suppress) { owrite(p, n); oputc('\n'); }
                continue;
            }
            for (j = 0, f = 1, s0 = 0; j <= n; j++) {
                if (j < n && p[j] != delim) continue;
                if (cut_has(f)) {
                    if (out) oputc(delim);
                    owrite(p + s0, j - s0);
                    out = 1;
                }
                f++; s0 = j + 1;
            }
            oputc('\n');
        }
        rc |= rd_close(r, files[i]);
    }
    return rc;
bad:
    return usage("cut -f LIST [-d CHAR] [-s] | -c LIST | -b LIST [FILE...]   (LIST: 1,3-5,7-)");
}

/* backslash escapes, shared by tr and printf: \\ \a \b \f \n \r \t \v \NNN
   (and \xHH when hex is set). Returns the byte; *ps moves past it. */
static int esc_char(const char **ps, int hex)
{
    const char *s = *ps;
    int c = (unsigned char)*s++;
    if (c == '\\' && *s) {
        c = (unsigned char)*s++;
        switch (c) {
        case 'a': c = 7; break;
        case 'b': c = 8; break;
        case 'f': c = 12; break;
        case 'n': c = 10; break;
        case 'r': c = 13; break;
        case 't': c = 9; break;
        case 'v': c = 11; break;
        default:
            if (c >= '0' && c <= '7') {
                int v = c - '0', k = 1;
                while (k < 3 && *s >= '0' && *s <= '7') { v = v * 8 + (*s++ - '0'); k++; }
                c = v & 255;
            } else if (hex && c == 'x' && fb_strchr("0123456789abcdefABCDEF", *s) && *s) {
                int v = 0, k = 0;
                while (k < 2 && *s && fb_strchr("0123456789abcdefABCDEF", *s)) {
                    int d = *s++;
                    v = v * 16 + (d <= '9' ? d - '0' : (d | 32) - 'a' + 10);
                    k++;
                }
                c = v;
            }
        }
    }
    *ps = s;
    return c;
}

/* tr [-c] [-d] [-s] SET1 [SET2]: ranges a-z, escapes, [:alpha:] and kin */
static int tr_class(const char *name, long n, int c)
{
    int up = c >= 'A' && c <= 'Z', lo = c >= 'a' && c <= 'z', dg = fb_isdigit(c);
#define TRC(s) (n == (long)sizeof(s) - 1 && fb_memeq(name, s, n))
    if (TRC("alpha")) return up || lo;
    if (TRC("digit")) return dg;
    if (TRC("alnum")) return up || lo || dg;
    if (TRC("upper")) return up;
    if (TRC("lower")) return lo;
    if (TRC("space")) return fb_isspace(c);
    if (TRC("blank")) return c == ' ' || c == '\t';
    if (TRC("punct")) return c > 32 && c < 127 && !up && !lo && !dg;
    if (TRC("print")) return c >= 32 && c < 127;
    if (TRC("graph")) return c > 32 && c < 127;
    if (TRC("cntrl")) return c < 32 || c == 127;
    if (TRC("xdigit")) return dg || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
#undef TRC
    return -1;
}
static int tr_expand(const char *s, unsigned char *out)    /* out: room for 4096 */
{
    int n = 0;
    while (*s) {
        int c, d, x;
        if (s[0] == '[' && s[1] == ':') {
            const char *e = s + 2;
            while (*e && !(e[0] == ':' && e[1] == ']')) e++;
            if (*e && tr_class(s + 2, e - s - 2, 'a') >= 0) {
                for (x = 0; x < 256; x++)
                    if (tr_class(s + 2, e - s - 2, x) == 1 && n < 4096) out[n++] = (unsigned char)x;
                s = e + 2;
                continue;
            }
        }
        c = esc_char(&s, 0);
        if (*s == '-' && s[1]) {
            s++;
            d = esc_char(&s, 0);
            if (d < c) return -1;
            for (x = c; x <= d && n < 4096; x++) out[n++] = (unsigned char)x;
        } else if (n < 4096) out[n++] = (unsigned char)c;
    }
    return n;
}
static int ap_tr(int argc, char **argv)
{
    static unsigned char s1[4096], s2[4096];
    unsigned char map[256], del[256], sq[256];
    int c, comp = 0, delete = 0, squeeze = 0, n1, n2 = 0, i, nargs, last = -1;
    char *p;
    long k, j;
    rd_t *r;
    opt_reset();
    while ((c = fb_getopt(argc, argv, "cdsC")) != 0) {
        if (c == '?') goto bad;
        if (c == 'c' || c == 'C') comp = 1;
        else if (c == 'd') delete = 1;
        else squeeze = 1;
    }
    nargs = argc - g_optind;
    if (nargs < 1 || nargs > 2) goto bad;
    if (!delete && !squeeze && nargs != 2) goto bad;
    if ((n1 = tr_expand(argv[g_optind], s1)) < 0 ||
        (nargs == 2 && (n2 = tr_expand(argv[g_optind + 1], s2)) < 0)) {
        complain2("bad range", nargs == 2 ? argv[g_optind + 1] : argv[g_optind]);
        return 2;
    }
    if (comp) {                                  /* every byte not in SET1, in order */
        unsigned char in[256];
        for (i = 0; i < 256; i++) in[i] = 0;
        for (i = 0; i < n1; i++) in[s1[i]] = 1;
        for (i = 0, n1 = 0; i < 256; i++) if (!in[i]) s1[n1++] = (unsigned char)i;
    }
    for (i = 0; i < 256; i++) { map[i] = (unsigned char)i; del[i] = 0; sq[i] = 0; }
    if (delete) for (i = 0; i < n1; i++) del[s1[i]] = 1;
    else if (nargs == 2) {
        if (!n2) { complain2("SET2 is empty", argv[g_optind + 1]); return 2; }
        for (i = 0; i < n1; i++) map[s1[i]] = s2[i < n2 ? i : n2 - 1];
    }
    if (squeeze) {
        if (nargs == 2) for (i = 0; i < n2; i++) sq[s2[i]] = 1;
        else for (i = 0; i < n1; i++) sq[s1[i]] = 1;
    }
    r = rd_open("-");
    if (!r) return 1;
    while ((k = rd_chunk(r, &p)) > 0) {
        for (j = 0; j < k; j++) {
            int ch = (unsigned char)p[j];
            if (del[ch]) continue;
            ch = map[ch];
            if (sq[ch] && ch == last) continue;
            last = ch;
            oputc((char)ch);
        }
    }
    return rd_close(r, "-");
bad:
    return usage("tr [-c] [-d] [-s] SET1 [SET2]   (stdin to stdout)");
}

/* sort [-n] [-r] [-u] [-f] [-t C] [-k F[,G]] [FILE...] */
typedef struct { const char *p; long n; } line_t;
static struct { int num, rev, uniq, fold, kf, kg; char tsep; } so;

static void sort_key(const line_t *l, const char **kp, long *kn)
{
    const char *p = l->p, *e = l->p + l->n, *ks = 0, *ke = e;
    int f;
    if (!so.kf) { *kp = p; *kn = l->n; return; }
    if (so.tsep) {
        const char *fs = p;
        for (f = 1;; f++) {
            const char *fe = fs;
            while (fe < e && *fe != so.tsep) fe++;
            if (f == so.kf) ks = fs;
            if (so.kg && f == so.kg) { ke = fe; break; }
            if (fe >= e) break;
            fs = fe + 1;
        }
    } else {                                     /* fields: runs of non-blanks */
        const char *q = p;
        for (f = 1;; f++) {
            const char *fs;
            while (q < e && (*q == ' ' || *q == '\t')) q++;
            if (q >= e) break;
            fs = q;
            while (q < e && *q != ' ' && *q != '\t') q++;
            if (f == so.kf) ks = fs;
            if (so.kg && f == so.kg) { ke = q; break; }
        }
    }
    if (!ks || ke < ks) { *kp = e; *kn = 0; return; }
    *kp = ks; *kn = ke - ks;
}
typedef struct { int neg; const char *ip; long il; const char *fp; long fl; } num_t;
static void num_parse(const char *p, long n, num_t *o)
{
    const char *e = p + n;
    while (p < e && (*p == ' ' || *p == '\t')) p++;
    o->neg = 0;
    if (p < e && (*p == '-' || *p == '+')) o->neg = *p++ == '-';
    while (p < e && *p == '0') p++;
    o->ip = p;
    while (p < e && fb_isdigit(*p)) p++;
    o->il = p - o->ip;
    o->fp = p; o->fl = 0;
    if (p < e && *p == '.') {
        o->fp = ++p;
        while (p < e && fb_isdigit(*p)) p++;
        o->fl = p - o->fp;
    }
    while (o->fl && o->fp[o->fl - 1] == '0') o->fl--;
    if (!o->il && !o->fl) o->neg = 0;           /* -0 is 0 */
}
static int num_cmp(const char *a, long an, const char *b, long bn)
{
    num_t x, y;
    long i, m;
    int r = 0;
    num_parse(a, an, &x);
    num_parse(b, bn, &y);
    if (x.neg != y.neg) return x.neg ? -1 : 1;
    if (x.il != y.il) r = x.il < y.il ? -1 : 1;
    for (i = 0; !r && i < x.il; i++) if (x.ip[i] != y.ip[i]) r = x.ip[i] < y.ip[i] ? -1 : 1;
    m = x.fl > y.fl ? x.fl : y.fl;
    for (i = 0; !r && i < m; i++) {
        char ca = i < x.fl ? x.fp[i] : '0', cb = i < y.fl ? y.fp[i] : '0';
        if (ca != cb) r = ca < cb ? -1 : 1;
    }
    return x.neg ? -r : r;
}
static int byte_cmp(const char *a, long an, const char *b, long bn, int fold)
{
    long i, m = an < bn ? an : bn;
    for (i = 0; i < m; i++) {
        int ca = (unsigned char)a[i], cb = (unsigned char)b[i];
        if (fold) {
            if (ca >= 'a' && ca <= 'z') ca -= 32;
            if (cb >= 'a' && cb <= 'z') cb -= 32;
        }
        if (ca != cb) return ca < cb ? -1 : 1;
    }
    return an < bn ? -1 : an > bn;
}
static int line_cmp(const line_t *x, const line_t *y, int last_resort)
{
    const char *ka, *kb;
    long na, nb;
    int r;
    sort_key(x, &ka, &na);
    sort_key(y, &kb, &nb);
    r = so.num ? num_cmp(ka, na, kb, nb) : byte_cmp(ka, na, kb, nb, so.fold);
    if (!r && last_resort) r = byte_cmp(x->p, x->n, y->p, y->n, 0);
    return so.rev ? -r : r;
}
static void merge_sort(line_t *a, line_t *t, long n)
{
    long h = n / 2, i = 0, j, k = 0;
    if (n < 2) return;
    merge_sort(a, t, h);
    merge_sort(a + h, t, n - h);
    j = h;
    while (i < h && j < n) t[k++] = line_cmp(&a[j], &a[i], !so.uniq) < 0 ? a[j++] : a[i++];
    while (i < h) t[k++] = a[i++];
    while (j < n) t[k++] = a[j++];
    for (i = 0; i < n; i++) a[i] = t[i];
}
static int ap_sort(int argc, char **argv)
{
    buf_t b = { 0, 0, 0 };
    line_t *lines, *tmp;
    long nl = 0, i, s, k;
    int c, rc = 0, nf, f;
    char **files, *p;
    opt_reset();
    so.num = so.rev = so.uniq = so.fold = so.kf = so.kg = 0;
    so.tsep = 0;
    while ((c = fb_getopt(argc, argv, "nrufbt:k:")) != 0) {
        if (c == '?') goto bad;
        if (c == 'n') so.num = 1;
        else if (c == 'r') so.rev = 1;
        else if (c == 'u') so.uniq = 1;
        else if (c == 'f') so.fold = 1;
        else if (c == 't') {
            if (fb_strlen(g_optarg) != 1) { complain2("the separator must be one character", g_optarg); return 2; }
            so.tsep = g_optarg[0];
        } else if (c == 'k') {
            const char *q = g_optarg;
            while (fb_isdigit(*q)) so.kf = so.kf * 10 + (*q++ - '0');
            if (*q == ',') { q++; while (fb_isdigit(*q)) so.kg = so.kg * 10 + (*q++ - '0'); if (!so.kg) goto badk; }
            if (*q || so.kf < 1 || (so.kg && so.kg < so.kf)) goto badk;
        }
    }
    files = file_args(argc, argv, &nf);
    for (f = 0; f < nf; f++) {
        rd_t *r = rd_open(files[f]);
        if (!r) { rc = 1; continue; }
        while ((k = rd_chunk(r, &p)) > 0) if (buf_add(&b, p, k) < 0) { rd_close(r, files[f]); return 1; }
        rc |= rd_close(r, files[f]);
        if (b.n && b.p[b.n - 1] != '\n' && buf_add(&b, "\n", 1) < 0) return 1;
    }
    for (i = 0; i < b.n; i++) if (b.p[i] == '\n') nl++;
    lines = malloc((unsigned)((nl + 1) * sizeof *lines));
    tmp = malloc((unsigned)((nl + 1) * sizeof *tmp));
    if (!lines || !tmp) { complain("out of memory", 0); return 1; }
    for (i = 0, s = 0, k = 0; i < b.n; i++)
        if (b.p[i] == '\n') { lines[k].p = b.p + s; lines[k].n = i - s; k++; s = i + 1; }
    merge_sort(lines, tmp, nl);
    for (i = 0; i < nl; i++) {
        if (so.uniq && i && line_cmp(&lines[i - 1], &lines[i], 0) == 0) continue;
        owrite(lines[i].p, lines[i].n);
        oputc('\n');
    }
    return rc;
badk:
    complain2("bad key (use -k FIELD or -k FIELD,FIELD)", g_optarg);
    return 2;
bad:
    return usage("sort [-n] [-r] [-u] [-f] [-t CHAR] [-k FIELD[,FIELD]] [FILE...]");
}

/* uniq [-c] [-d] [-u] [FILE] */
static int ap_uniq(int argc, char **argv)
{
    int c, cnt = 0, dups = 0, uniqs = 0;
    char *prev = 0, *p;
    long prevn = 0, prevcap = 0, k;
    long long count = 0;
    rd_t *r;
    opt_reset();
    while ((c = fb_getopt(argc, argv, "cdu")) != 0) {
        if (c == '?') goto bad;
        if (c == 'c') cnt = 1; else if (c == 'd') dups = 1; else uniqs = 1;
    }
    if (argc - g_optind > 1) goto bad;
    r = rd_open(argc - g_optind ? argv[g_optind] : "-");
    if (!r) return 1;
    for (;;) {
        long kn;
        k = rd_line(r, &p);
        kn = k && p[k - 1] == '\n' ? k - 1 : k;
        if (k && count && kn == prevn && fb_memeq(p, prev, kn)) { count++; continue; }
        if (count && !(dups && count < 2) && !(uniqs && count > 1)) {
            if (cnt) { oput_pad(count, 7); oputc(' '); }
            owrite(prev, prevn);
            oputc('\n');
        }
        if (!k) break;
        if (kn > prevcap) {
            char *q = realloc(prev, (unsigned)(kn + 1));
            if (!q) { complain("out of memory", 0); return 1; }
            prev = q; prevcap = kn;
        }
        fb_memcpy(prev, p, kn);
        prevn = kn; count = 1;
    }
    free(prev);
    return rd_close(r, argc - g_optind ? argv[g_optind] : "-");
bad:
    return usage("uniq [-c] [-d] [-u] [FILE]");
}

/* cmp [-s] FILE1 FILE2: 0 same, 1 different, 2 trouble */
static int ap_cmp(int argc, char **argv)
{
    int c, silent = 0;
    long long byte = 1, line = 1, lastline = 1;
    rd_t *a, *b;
    const char *na, *nb;
    opt_reset();
    while ((c = fb_getopt(argc, argv, "s")) != 0) {
        if (c == '?') goto bad;
        silent = 1;
    }
    if (argc - g_optind != 2) goto bad;
    na = argv[g_optind]; nb = argv[g_optind + 1];
    a = rd_open(na);
    b = a ? rd_open(nb) : 0;
    if (!a || !b) { if (a) rd_close(a, na); return 2; }
    for (;;) {
        int ea = a->pos >= a->len && !rd_fill(a);
        int eb = b->pos >= b->len && !rd_fill(b);
        if (a->err || b->err) { rd_close(a, na); rd_close(b, nb); return 2; }
        if (ea || eb) {
            int rc = ea && eb ? 0 : 1;
            if (rc && !silent) {
                oflush();
                eputs("cmp: EOF on "); eputs(ea ? na : nb);
                if (byte == 1) eputs(" which is empty\n");
                else {
                    char t[24];
                    eputs(" after byte "); t[fmt_ull(t, (unsigned long long)(byte - 1))] = 0; eputs(t);
                    eputs(", line "); t[fmt_ull(t, (unsigned long long)lastline)] = 0; eputs(t); eputs("\n");
                }
            }
            rd_close(a, na); rd_close(b, nb);
            return rc;
        }
        while (a->pos < a->len && b->pos < b->len) {
            char x = a->buf[a->pos++], y = b->buf[b->pos++];
            if (x != y) {
                if (!silent) {
                    oputs(na); oputc(' '); oputs(nb); oputs(" differ: byte "); oput_ll(byte);
                    oputs(", line "); oput_ll(line); oputc('\n');
                }
                rd_close(a, na); rd_close(b, nb);
                return 1;
            }
            lastline = line;
            byte++;
            if (x == '\n') line++;
        }
    }
bad:
    usage("cmp [-s] FILE1 FILE2");
    return 2;
}

/* md5sum / sha256sum [-c] [FILE...] */
typedef struct {
    unsigned int s[8];
    unsigned char blk[64];
    unsigned int nblk;
    unsigned long long total;
} hctx_t;
typedef struct {
    const char *name;
    int outlen;                       /* bytes */
    int big;                          /* big-endian words (SHA) */
    void (*block)(hctx_t *, const unsigned char *);
    unsigned int init[8];
} halg_t;

static unsigned int rol(unsigned int x, int c) { return (x << c) | (x >> (32 - c)); }
static unsigned int ror(unsigned int x, int c) { return (x >> c) | (x << (32 - c)); }

static const unsigned int md5_k[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
    0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
    0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
    0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
    0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
    0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
};
static const unsigned char md5_r[16] = { 7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21 };

static void md5_block(hctx_t *h, const unsigned char *p)
{
    unsigned int w[16], a = h->s[0], b = h->s[1], c = h->s[2], d = h->s[3], f, t;
    int i, g;
    for (i = 0; i < 16; i++)
        w[i] = p[4 * i] | (unsigned)p[4 * i + 1] << 8 | (unsigned)p[4 * i + 2] << 16 | (unsigned)p[4 * i + 3] << 24;
    for (i = 0; i < 64; i++) {
        if (i < 16)      { f = (b & c) | (~b & d); g = i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
        else if (i < 48) { f = b ^ c ^ d;          g = (3 * i + 5) & 15; }
        else             { f = c ^ (b | ~d);       g = (7 * i) & 15; }
        t = d; d = c; c = b;
        b = b + rol(a + f + md5_k[i] + w[g], md5_r[(i >> 4) * 4 + (i & 3)]);
        a = t;
    }
    h->s[0] += a; h->s[1] += b; h->s[2] += c; h->s[3] += d;
}

static const unsigned int sha_k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

static void sha256_block(hctx_t *h, const unsigned char *p)
{
    unsigned int w[64], v[8], t1, t2;
    int i;
    for (i = 0; i < 16; i++)
        w[i] = (unsigned)p[4 * i] << 24 | (unsigned)p[4 * i + 1] << 16 | (unsigned)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (i = 16; i < 64; i++) {
        unsigned int s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
        unsigned int s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    for (i = 0; i < 8; i++) v[i] = h->s[i];
    for (i = 0; i < 64; i++) {
        unsigned int e = v[4], a = v[0];
        t1 = v[7] + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & v[5]) ^ (~e & v[6])) + sha_k[i] + w[i];
        t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & v[1]) ^ (a & v[2]) ^ (v[1] & v[2]));
        v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + t1;
        v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = t1 + t2;
    }
    for (i = 0; i < 8; i++) h->s[i] += v[i];
}

static const halg_t alg_md5 = { "md5sum", 16, 0, md5_block,
    { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0, 0, 0, 0 } };
static const halg_t alg_sha256 = { "sha256sum", 32, 1, sha256_block,
    { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 } };

static void h_init(hctx_t *h, const halg_t *a)
{
    int i;
    for (i = 0; i < 8; i++) h->s[i] = a->init[i];
    h->nblk = 0;
    h->total = 0;
}
static void h_update(hctx_t *h, const halg_t *a, const unsigned char *p, unsigned long n)
{
    h->total += n;
    while (n > 0) {
        if (!h->nblk && n >= 64) { a->block(h, p); p += 64; n -= 64; continue; }
        h->blk[h->nblk++] = *p++;
        n--;
        if (h->nblk == 64) { a->block(h, h->blk); h->nblk = 0; }
    }
}
static void h_final(hctx_t *h, const halg_t *a, unsigned char *out)
{
    unsigned long long bits = h->total * 8;
    unsigned char pad[72];
    unsigned long n = (h->nblk < 56 ? 56 : 120) - h->nblk, i;
    pad[0] = 0x80;
    for (i = 1; i < n; i++) pad[i] = 0;
    for (i = 0; i < 8; i++)
        pad[n + i] = (unsigned char)(a->big ? bits >> (56 - 8 * i) : bits >> (8 * i));
    h_update(h, a, pad, n + 8);
    for (i = 0; i < (unsigned long)a->outlen; i++) {
        unsigned int w = h->s[i / 4];
        out[i] = (unsigned char)(a->big ? w >> (24 - 8 * (i % 4)) : w >> (8 * (i % 4)));
    }
}
/* the checksum of a file, or of len bytes of it from skip on (len < 0: to its end) */
static int h_file(const halg_t *a, const char *name, unsigned char *out, int quiet_open,
                  long long skip, long long len)
{
    hctx_t h;
    char *p;
    long k;
    rd_t *r;
    if (quiet_open) {                               /* -c reports it itself */
        int fd = fb_streq(name, "-") ? 0 : open(name, O_RDONLY);
        if (fd < 0) return -1;
        if (fd) close(fd);
    }
    r = rd_open(name);
    if (!r) return -1;
    if (skip > 0) rd_skip(r, skip);
    h_init(&h, a);
    while (len != 0 && (k = rd_chunk(r, &p)) > 0) {
        if (len > 0 && k > len) k = (long)len;
        h_update(&h, a, (unsigned char *)p, (unsigned long)k);
        if (len > 0) len -= k;
    }
    if (rd_close(r, name)) return -1;
    h_final(&h, a, out);
    return 0;
}
static void hex_out(const unsigned char *d, int n)
{
    static const char hx[] = "0123456789abcdef";
    int i;
    for (i = 0; i < n; i++) { oputc(hx[d[i] >> 4]); oputc(hx[d[i] & 15]); }
}
static int hexval(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    c |= 32;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}
static int h_check(const halg_t *a, const char *listname, int quiet, long long *bad, long long *unread, long long *good)
{
    rd_t *r = rd_open(listname);
    char *p;
    long k, malformed = 0;
    if (!r) return 1;
    while ((k = rd_line(r, &p)) > 0) {
        unsigned char want[32], got[32];
        long n = k, i;
        int ok = 1;
        char *name;
        while (n && (p[n - 1] == '\n' || p[n - 1] == '\r')) n--;
        if (n < a->outlen * 2 + 3 || p[a->outlen * 2] != ' ' ||
            (p[a->outlen * 2 + 1] != ' ' && p[a->outlen * 2 + 1] != '*')) { if (n) malformed++; continue; }
        for (i = 0; i < a->outlen && ok; i++) {
            int hi = hexval(p[2 * i]), lo = hexval(p[2 * i + 1]);
            if (hi < 0 || lo < 0) ok = 0;
            else want[i] = (unsigned char)(hi << 4 | lo);
        }
        if (!ok) { malformed++; continue; }
        name = p + a->outlen * 2 + 2;
        p[n] = 0;
        if (h_file(a, name, got, 1, 0, -1) < 0) {
            oputs(name); oputs(": FAILED open or read\n");
            (*unread)++;
            continue;
        }
        if (fb_memeq((char *)want, (char *)got, a->outlen)) {
            if (!quiet) { oputs(name); oputs(": OK\n"); }
            (*good)++;
        } else {
            oputs(name); oputs(": FAILED\n");
            (*bad)++;
        }
    }
    if (malformed) {
        char t[24];
        oflush();
        t[fmt_ull(t, (unsigned long long)malformed)] = 0;
        eputs(a->name); eputs(": WARNING: "); eputs(t); eputs(" line(s) not in the checksum format\n");
    }
    return rd_close(r, listname);
}
/* -s SKIP -n BYTES: the checksum of a part of each file, as the Map Update Check
   takes the three 100 KB pieces the PCM's map installer checks */
static int ap_sum(int argc, char **argv, const halg_t *a)
{
    int c, check = 0, quiet = 0, part = 0, rc = 0, i, nf;
    long long skip = 0, len = -1;
    char **files;
    unsigned char d[32];
    opt_reset();
    while ((c = fb_getopt(argc, argv, "cbtqs:n:")) != 0) {
        if (c == '?') goto bad;
        if (c == 'c') check = 1;
        else if (c == 'q') quiet = 1;
        else if (c == 's' || c == 'n') {
            long long v;
            if (parse_ll(g_optarg, &v) < 0 || v < 0) { complain2("not a byte count", g_optarg); goto bad; }
            if (c == 's') skip = v; else len = v;
            part = 1;
        }
    }
    if (check && part) goto bad;
    files = file_args(argc, argv, &nf);
    if (check) {
        long long bad = 0, unread = 0, good = 0;
        char t[24];
        for (i = 0; i < nf; i++) rc |= h_check(a, files[i], quiet, &bad, &unread, &good);
        oflush();
        if (bad) {
            t[fmt_ull(t, (unsigned long long)bad)] = 0;
            eputs(a->name); eputs(": WARNING: "); eputs(t); eputs(" computed checksum(s) did NOT match\n");
        }
        if (unread) {
            t[fmt_ull(t, (unsigned long long)unread)] = 0;
            eputs(a->name); eputs(": WARNING: "); eputs(t); eputs(" listed file(s) could not be read\n");
        }
        if (!bad && !unread && !good && !rc) {
            eputs(a->name); eputs(": no checksum lines found\n");
            return 1;
        }
        return rc || bad || unread ? 1 : 0;
    }
    for (i = 0; i < nf; i++) {
        if (h_file(a, files[i], d, 0, skip, len) < 0) { rc = 1; continue; }
        hex_out(d, a->outlen);
        oputs("  ");
        oputs(files[i]);
        oputc('\n');
    }
    return rc;
bad:
    return usage("md5sum|sha256sum [-c [-q]] [-s SKIP] [-n BYTES] [FILE...]");
}
static int ap_md5sum(int argc, char **argv) { return ap_sum(argc, argv, &alg_md5); }
static int ap_sha256sum(int argc, char **argv) { return ap_sum(argc, argv, &alg_sha256); }

/* strings [-n MIN | -MIN] [-t d|o|x] [-a] [FILE...] */
static int ap_strings(int argc, char **argv)
{
    long long minlen = 4;
    int c, radix = 0, rc = 0, i, nf;
    char **files;
    opt_reset();
    if (argc > 1 && is_number_opt(argv[1])) { parse_ll(argv[1] + 1, &minlen); g_optind = 2; }
    while ((c = fb_getopt(argc, argv, "n:t:a")) != 0) {
        if (c == '?') goto bad;
        if (c == 'n' && (parse_ll(g_optarg, &minlen) < 0 || minlen < 1)) { complain2("not a length", g_optarg); return 2; }
        if (c == 't') {
            radix = g_optarg[0] == 'd' ? 10 : g_optarg[0] == 'o' ? 8 : g_optarg[0] == 'x' ? 16 : -1;
            if (radix < 0 || g_optarg[1]) goto bad;
        }
    }
    files = file_args(argc, argv, &nf);
    for (i = 0; i < nf; i++) {
        buf_t run = { 0, 0, 0 };
        unsigned long long off = 0, start = 0;
        char *p;
        long k, j;
        rd_t *r = rd_open(files[i]);
        if (!r) { rc = 1; continue; }
        for (;;) {
            k = rd_chunk(r, &p);
            for (j = 0; j <= k; j++, off++) {
                int ch = j < k ? (unsigned char)p[j] : -1;
                if (ch >= 0 && ((ch >= 32 && ch < 127) || ch == '\t')) {
                    if (!run.n) start = off;
                    if (buf_add(&run, p + j, 1) < 0) break;
                    continue;
                }
                if (ch < 0 && k) break;             /* end of this chunk: the run goes on */
                if ((long long)run.n >= minlen) {
                    if (radix) {
                        static const char hx[] = "0123456789abcdef";
                        char t[24];
                        int n = 0, w;
                        unsigned long long v = start;
                        do { t[n++] = hx[v % (unsigned)radix]; v /= (unsigned)radix; } while (v);
                        for (w = n; w < 7; w++) oputc(' ');
                        while (n) oputc(t[--n]);
                        oputc(' ');
                    }
                    owrite(run.p, run.n);
                    oputc('\n');
                }
                run.n = 0;
            }
            if (!k) break;
        }
        free(run.p);
        rc |= rd_close(r, files[i]);
    }
    return rc;
bad:
    return usage("strings [-n MIN] [-t d|o|x] [FILE...]");
}

/* tee [-a] [FILE...] */
static int ap_tee(int argc, char **argv)
{
    int c, append = 0, rc = 0, i, n, *fds;
    static char b[8192];
    opt_reset();
    while ((c = fb_getopt(argc, argv, "ai")) != 0) {
        if (c == '?') return usage("tee [-a] [FILE...]");
        if (c == 'a') append = 1;
    }
    n = argc - g_optind;
    fds = malloc((unsigned)((n + 1) * sizeof *fds));
    if (!fds) { complain("out of memory", 0); return 1; }
    for (i = 0; i < n; i++) {
        fds[i] = open(argv[g_optind + i], O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC), 0666);
        if (fds[i] < 0) { complain(argv[g_optind + i], FB_ERRNO); rc = 1; }
    }
    for (;;) {
        int k = read(0, b, sizeof b);
        if (k <= 0) break;
        wr_all(1, b, k);
        for (i = 0; i < n; i++) if (fds[i] >= 0) wr_all(fds[i], b, k);
    }
    for (i = 0; i < n; i++) if (fds[i] >= 0) close(fds[i]);
    free(fds);
    return rc;
}

/* seq [-s SEP] [-w] [FIRST [STEP]] LAST */
static int ap_seq(int argc, char **argv)
{
    const char *sep = "\n";
    int eqw = 0, i = 1, n, width = 0, any = 0;
    long long v[3] = { 1, 1, 0 }, x;
    while (i < argc && argv[i][0] == '-' && argv[i][1] && !fb_isdigit(argv[i][1])) {
        if (fb_streq(argv[i], "-w")) eqw = 1;
        else if (fb_streq(argv[i], "-s") && i + 1 < argc) sep = argv[++i];
        else if (argv[i][1] == 's' && argv[i][2]) sep = argv[i] + 2;
        else if (fb_streq(argv[i], "--")) { i++; break; }
        else goto bad;
        i++;
    }
    n = argc - i;
    if (n < 1 || n > 3) goto bad;
    if (parse_ll(argv[i + n - 1], &v[2]) < 0) { complain2("not a whole number", argv[i + n - 1]); return 2; }
    if (n > 1 && parse_ll(argv[i], &v[0]) < 0) { complain2("not a whole number", argv[i]); return 2; }
    if (n == 3 && (parse_ll(argv[i + 1], &v[1]) < 0 || !v[1])) { complain2("not a step", argv[i + 1]); return 2; }
    if (eqw) {
        char t[24];
        int a = fmt_ull(t, (unsigned long long)(v[0] < 0 ? -v[0] : v[0])) + (v[0] < 0);
        int b = fmt_ull(t, (unsigned long long)(v[2] < 0 ? -v[2] : v[2])) + (v[2] < 0);
        width = a > b ? a : b;
    }
    for (x = v[0]; v[1] > 0 ? x <= v[2] : x >= v[2]; x += v[1]) {
        char t[24];
        int len = fmt_ull(t, (unsigned long long)(x < 0 ? -x : x)), w;
        if (any) oputs(sep);
        if (x < 0) oputc('-');
        for (w = len + (x < 0); w < width; w++) oputc('0');
        owrite(t, len);
        any = 1;
        if ((v[1] > 0 && x > v[2] - v[1]) || (v[1] < 0 && x < v[2] - v[1])) break;  /* no overflow */
    }
    if (any) oputc('\n');
    return 0;
bad:
    return usage("seq [-s SEP] [-w] [FIRST [STEP]] LAST   (whole numbers)");
}

/* basename NAME [SUFFIX], dirname NAME */
static int ap_basename(int argc, char **argv)
{
    const char *s, *base;
    long n, b, bl;
    if (argc < 2 || argc > 3) return usage("basename NAME [SUFFIX]");
    s = argv[1];
    n = fb_strlen(s);
    while (n > 1 && s[n - 1] == '/') n--;
    if (n == 1 && s[0] == '/') { oputs("/\n"); return 0; }
    for (b = n; b > 0 && s[b - 1] != '/'; b--) ;
    base = s + b;
    bl = n - b;
    if (argc == 3) {
        long sl = fb_strlen(argv[2]);
        if (sl < bl && fb_memeq(base + bl - sl, argv[2], sl)) bl -= sl;
    }
    owrite(base, bl);
    oputc('\n');
    return 0;
}
static int ap_dirname(int argc, char **argv)
{
    const char *s;
    long n;
    if (argc != 2) return usage("dirname NAME");
    s = argv[1];
    n = fb_strlen(s);
    while (n > 1 && s[n - 1] == '/') n--;
    while (n > 0 && s[n - 1] != '/') n--;
    if (!n) { oputs(".\n"); return 0; }
    while (n > 1 && s[n - 1] == '/') n--;
    owrite(s, n);
    oputc('\n');
    return 0;
}

/* printf FORMAT [ARG...]: %d %i %u %o %x %X %c %s %b %%, flags -+ #0,
   width and precision (* too); escapes \n \t \\ \NNN \xHH; \c stops. */
static int pf_rc;
static long long pf_num(const char *s)
{
    unsigned long long v = 0;
    int neg = 0, base = 10, any = 0;
    const char *s0 = s;
    if (*s == '\'' || *s == '"') return (unsigned char)s[1];
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '+' || *s == '-') neg = *s++ == '-';
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X') && hexval(s[2]) >= 0) { base = 16; s += 2; }
    else if (s[0] == '0' && s[1]) base = 8;
    for (;; s++) {
        int d = hexval(*s);
        if (d < 0 || d >= base) break;
        v = v * (unsigned)base + (unsigned)d;
        any = 1;
    }
    if (*s || (!any && *s0)) { complain2("not a number", s0); pf_rc = 1; }
    return neg ? -(long long)v : (long long)v;
}
static void pf_pad(int n) { while (n-- > 0) oputc(' '); }
static void pf_int(unsigned long long mag, int neg, int base, int upper, const char *fl, int width, int prec)
{
    char d[70], pre[3];
    int nd = 0, np = 0, zeros, len, left = fb_strchr(fl, '-') != 0;
    unsigned long long v = mag;
    const char *dig = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    do { d[nd++] = dig[v % (unsigned)base]; v /= (unsigned)base; } while (v);
    if (!prec && !mag) nd = 0;
    if (neg) pre[np++] = '-';
    else if (fb_strchr(fl, '+') && base == 10) pre[np++] = '+';
    else if (fb_strchr(fl, ' ') && base == 10) pre[np++] = ' ';
    if (fb_strchr(fl, '#') && mag && base == 16) { pre[np++] = '0'; pre[np++] = upper ? 'X' : 'x'; }
    if (fb_strchr(fl, '#') && base == 8 && (!nd || d[nd - 1] != '0') && prec <= nd) prec = nd + 1;
    zeros = prec > nd ? prec - nd : 0;
    len = np + zeros + nd;
    if (fb_strchr(fl, '0') && !left && prec < 0 && width > len) { zeros += width - len; len = width; }
    if (!left) pf_pad(width - len);
    owrite(pre, np);
    while (zeros-- > 0) oputc('0');
    while (nd) oputc(d[--nd]);
    if (left) pf_pad(width - len);
}
static int pf_str(const char *s, long n, const char *fl, int width, int prec)
{
    if (prec >= 0 && n > prec) n = prec;
    if (!fb_strchr(fl, '-')) pf_pad(width - (int)n);
    owrite(s, n);
    if (fb_strchr(fl, '-')) pf_pad(width - (int)n);
    return 0;
}
static int ap_printf(int argc, char **argv)
{
    const char *fmt;
    int ai = 2;
    if (argc < 2) return usage("printf FORMAT [ARG...]");
    fmt = argv[1];
    pf_rc = 0;
    for (;;) {
        const char *f = fmt;
        int took = 0;
        while (*f) {
            char fl[8];
            int nfl = 0, width = 0, prec = -1, conv;
            const char *arg;
            if (*f == '\\') {
                if (f[1] == 'c') return pf_rc;
                oputc((char)esc_char(&f, 1));
                continue;
            }
            if (*f != '%') { oputc(*f++); continue; }
            f++;
            if (*f == '%') { oputc('%'); f++; continue; }
            while (*f && fb_strchr("-+ #0", *f) && nfl < 7) fl[nfl++] = *f++;
            fl[nfl] = 0;
            if (*f == '*') { f++; width = (int)pf_num(ai < argc ? argv[ai++] : "0"); took = 1;
                             if (width < 0) { width = -width; if (nfl < 7) { fl[nfl++] = '-'; fl[nfl] = 0; } } }
            else while (fb_isdigit(*f)) width = width * 10 + (*f++ - '0');
            if (*f == '.') {
                f++;
                prec = 0;
                if (*f == '*') { f++; prec = (int)pf_num(ai < argc ? argv[ai++] : "0"); took = 1; }
                else while (fb_isdigit(*f)) prec = prec * 10 + (*f++ - '0');
            }
            while (*f == 'l' || *f == 'h' || *f == 'j' || *f == 'z' || *f == 't') f++;
            conv = *f;
            if (!conv) { complain2("format ends in %", fmt); return 1; }
            f++;
            if (!fb_strchr("diouxXcsb", conv)) {
                char bad[2] = { (char)conv, 0 };
                complain2("unknown conversion", bad);
                return 1;
            }
            arg = ai < argc ? argv[ai++] : 0;
            if (arg) took = 1;
            if (conv == 's') pf_str(arg ? arg : "", arg ? fb_strlen(arg) : 0, fl, width, prec);
            else if (conv == 'c') pf_str(arg ? arg : "", arg && *arg ? 1 : 0, fl, width, -1);
            else if (conv == 'b') {
                buf_t b = { 0, 0, 0 };
                const char *q = arg ? arg : "";
                int stop = 0;
                while (*q) {
                    char ch;
                    if (q[0] == '\\' && q[1] == 'c') { stop = 1; break; }
                    if (q[0] == '\\' && q[1] == '0') {      /* %b: \0NNN */
                        int v = 0, k = 0;
                        q += 2;
                        while (k < 3 && *q >= '0' && *q <= '7') { v = v * 8 + (*q++ - '0'); k++; }
                        ch = (char)v;
                    } else ch = (char)esc_char(&q, 1);
                    if (buf_add(&b, &ch, 1) < 0) return 1;
                }
                pf_str(b.p ? b.p : "", b.n, fl, width, prec);
                free(b.p);
                if (stop) return pf_rc;
            } else {
                long long v = pf_num(arg ? arg : "0");
                int base = conv == 'o' ? 8 : (conv == 'x' || conv == 'X') ? 16 : 10;
                int neg = (conv == 'd' || conv == 'i') && v < 0;
                unsigned long long mag = neg ? 0ULL - (unsigned long long)v : (unsigned long long)v;
                if (!(conv == 'd' || conv == 'i') && v < 0) mag = (unsigned long long)v;
                pf_int(mag, neg, base, conv == 'X', fl, width, prec);
            }
        }
        if (!took || ai >= argc) break;
    }
    return pf_rc;
}

/* env: the environment, one NAME=value a line */
static int ap_env(int argc, char **argv)
{
    char **e;
    (void)argv;
    if (argc > 1) return usage("env   (prints the environment)");
    for (e = g_envp; e && *e; e++) { oputs(*e); oputc('\n'); }
    return 0;
}

/* date [-u] [-d @SECONDS] [-r FILE] [+FORMAT] */
static int ap_date(int argc, char **argv)
{
    int c, utc = 0;
    long t = fb_time();
    const char *fmt = "%a %b %d %H:%M:%S %Z %Y";
    opt_reset();
    while ((c = fb_getopt(argc, argv, "ud:r:")) != 0) {
        if (c == '?') goto bad;
        if (c == 'u') utc = 1;
        else if (c == 'd') {
            long long v;
            if (g_optarg[0] != '@' || parse_ll(g_optarg + 1, &v) < 0) { complain2("use -d @SECONDS", g_optarg); return 2; }
            t = (long)v;
        } else {
            fbst_t s;
            if (fb_stat(g_optarg, 1, &s) < 0) { complain(g_optarg, FB_ERRNO); return 1; }
            t = s.mtime;
        }
    }
    if (g_optind < argc) {
        if (argv[g_optind][0] != '+' || g_optind + 1 < argc) goto bad;
        fmt = argv[g_optind] + 1;
    }
    if (!fb_tm(t, utc)) { complain("the time cannot be shown", 0); return 1; }
    put_time(fmt, t, utc);
    oputc('\n');
    return 0;
bad:
    return usage("date [-u] [-d @SECONDS] [-r FILE] [+FORMAT]   (does not set the clock)");
}

/* uname [-asnrvm] */
static int ap_uname(int argc, char **argv)
{
    const char **f;
    int c, on[5] = { 0, 0, 0, 0, 0 }, i, any = 0, first = 1;
    opt_reset();
    while ((c = fb_getopt(argc, argv, "asnrvm")) != 0) {
        if (c == '?' ) return usage("uname [-a] [-s] [-n] [-r] [-v] [-m]");
        if (c == 'a') for (i = 0; i < 5; i++) on[i] = 1;
        else on[c == 's' ? 0 : c == 'n' ? 1 : c == 'r' ? 2 : c == 'v' ? 3 : 4] = 1;
        any = 1;
    }
    if (g_optind < argc) return usage("uname [-a] [-s] [-n] [-r] [-v] [-m]");
    if (!any) on[0] = 1;
    f = fb_uname();
    for (i = 0; i < 5; i++) {
        if (!on[i]) continue;
        if (!first) oputc(' ');
        oputs(f[i]);
        first = 0;
    }
    oputc('\n');
    return 0;
}

/* sync: write every file system's cached data out */
static int ap_sync(int argc, char **argv)
{
    (void)argc; (void)argv;
    sync();
    return 0;
}

/* rmdir DIR... (empty folders only) */
static int ap_rmdir(int argc, char **argv)
{
    int i, rc = 0;
    if (argc < 2) return usage("rmdir DIR...");
    for (i = 1; i < argc; i++) if (rmdir(argv[i]) < 0) { complain(argv[i], FB_ERRNO); rc = 1; }
    return rc;
}

/* readlink LINK: where a symbolic link points; 1 if it is not one.
   On a real 3.43 unit readlink() counted the link's closing NUL as well
   (/bin/mkdir gave "/proc/boot/mkdir" plus a NUL): it is not part of the
   name, so it is not printed. */
static int ap_readlink(int argc, char **argv)
{
    static char b[1024];
    int n;
    if (argc != 2) return usage("readlink LINK");
    n = readlink(argv[1], b, sizeof b - 1);
    if (n < 0) return 1;
    while (n > 0 && b[n - 1] == 0) n--;
    owrite(b, n);
    oputc('\n');
    return 0;
}

/* stat [-L] [-c FORMAT] FILE...: %n %s %a %F %f %h %i %u %g %Y %y %% */
static const char *type_name(unsigned mode)
{
    switch (mode & 0xF000) {
    case 0x8000: return "regular file";
    case 0x4000: return "directory";
    case 0xA000: return "symbolic link";
    case 0x2000: return "character special file";
    case 0x6000: return "block special file";
    case 0x1000: return "fifo";
    case 0xC000: return "socket";
    case 0x5000: return "named special file";      /* QNX */
    }
    return "unknown";
}
static void put_octal(unsigned v)
{
    char t[16];
    int n = 0;
    do { t[n++] = (char)('0' + (v & 7)); v >>= 3; } while (v);
    while (n) oputc(t[--n]);
}
static int ap_stat(int argc, char **argv)
{
    int c, follow = 0, rc = 0, i;
    const char *fmt = "%n: %F, %s bytes, mode %a, modified %y";
    opt_reset();
    while ((c = fb_getopt(argc, argv, "Lc:")) != 0) {
        if (c == '?') goto bad;
        if (c == 'L') follow = 1; else fmt = g_optarg;
    }
    if (g_optind >= argc) goto bad;
    for (i = g_optind; i < argc; i++) {
        fbst_t s;
        const char *f;
        if (fb_stat(argv[i], follow, &s) < 0) { complain(argv[i], FB_ERRNO); rc = 1; continue; }
        for (f = fmt; *f; f++) {
            if (*f == '\\' && f[1] == 'n') { oputc('\n'); f++; continue; }
            if (*f == '\\' && f[1] == 't') { oputc('\t'); f++; continue; }
            if (*f != '%' || !f[1]) { oputc(*f); continue; }
            switch (*++f) {
            case 'n': oputs(argv[i]); break;
            case 's': oput_ll((long long)s.size); break;
            case 'a': put_octal(s.mode & 07777); break;
            case 'F': oputs(type_name(s.mode)); break;
            case 'f': { static const char hx[] = "0123456789abcdef"; int sh;
                        for (sh = 12; sh >= 0; sh -= 4) if ((s.mode >> sh) || !sh) oputc(hx[(s.mode >> sh) & 15]);
                        break; }
            case 'h': oput_ll(s.nlink); break;
            case 'i': oput_ll(s.ino); break;
            case 'u': oput_ll(s.uid); break;
            case 'g': oput_ll(s.gid); break;
            case 'Y': oput_ll(s.mtime); break;
            case 'y': put_time("%Y-%m-%d %H:%M:%S", s.mtime, 0); break;
            case '%': oputc('%'); break;
            default: oputc('%'); oputc(*f);
            }
        }
        oputc('\n');
    }
    return rc;
bad:
    return usage("stat [-L] [-c FORMAT] FILE...   (%n %s %a %F %f %h %i %u %g %Y %y)");
}

/* which [-a] NAME...: where PATH finds each command (-a: every copy) */
static int is_command(const char *p)
{
    fbst_t s;
    if (access(p, X_OK) != 0) return 0;
    if (fb_stat(p, 1, &s) == 0 && (s.mode & 0xF000) == 0x4000) return 0;
    return 1;
}
static int ap_which(int argc, char **argv)
{
    int c, all = 0, rc = 0, i;
    const char *path = getenv("PATH");
    static char b[1024];
    opt_reset();
    while ((c = fb_getopt(argc, argv, "a")) != 0) {
        if (c == '?') return usage("which [-a] NAME...");
        all = 1;
    }
    if (g_optind >= argc) return usage("which [-a] NAME...");
    if (!path) path = "/bin:/usr/bin";
    for (i = g_optind; i < argc; i++) {
        const char *name = argv[i], *d = path;
        long nl = fb_strlen(name);
        int found = 0;
        if (fb_strchr(name, '/')) {
            if (is_command(name)) { oputs(name); oputc('\n'); } else rc = 1;
            continue;
        }
        while (d) {
            const char *e = fb_strchr(d, ':');
            long dl = e ? e - d : fb_strlen(d);
            if (!dl) { b[0] = '.'; dl = 1; } else if (dl < 900) fb_memcpy(b, d, dl);
            if (dl < 900 && nl < 100) {
                b[dl] = '/';
                fb_memcpy(b + dl + 1, name, nl + 1);
                if (is_command(b)) {
                    oputs(b); oputc('\n');
                    found = 1;
                    if (!all) break;
                }
            }
            d = e ? e + 1 : 0;
        }
        if (!found) rc = 1;
    }
    return rc;
}

/* timeout [-k KILL_AFTER] SECONDS COMMAND [ARG...]: SIGTERM at SECONDS,
   SIGKILL KILL_AFTER later (2 s unless given); 124 if it had to stop it */
static long secs_ms(const char *s)            /* "20", "2.5": ms, -1 if bad */
{
    long ms = 0, frac = 0, scale = 100;
    if (!fb_isdigit(*s)) return -1;
    while (fb_isdigit(*s)) { ms = ms * 10 + (*s++ - '0'); if (ms > 10000000) return -1; }
    if (*s == '.') for (s++; fb_isdigit(*s); s++) { frac += (*s - '0') * scale; scale /= 10; }
    if (*s) return -1;
    return ms * 1000 + frac;
}
static int exit_of(int st)
{
    if (WIFEXITED(st)) return WEXITSTATUS(st);
    if (WIFSIGNALED(st)) return 128 + WTERMSIG(st);
    return 125;
}
static int ap_timeout(int argc, char **argv)
{
    long limit, killms = 2000, w;
    int c, pid, st = 0, r;
    opt_reset();
    while ((c = fb_getopt(argc, argv, "k:")) != 0) {
        if (c == '?' || (killms = secs_ms(g_optarg)) < 0) goto bad;
    }
    if (argc - g_optind < 2 || (limit = secs_ms(argv[g_optind])) < 0) goto bad;
    oflush();
    pid = fb_spawn(argv + g_optind + 1);
    if (pid < 0) { complain(argv[g_optind + 1], FB_ERRNO); return 127; }
    for (w = 0;; w += 50) {
        r = waitpid(pid, &st, WNOHANG);
        if (r == pid) return exit_of(st);
        if (r < 0) { complain("waitpid", FB_ERRNO); return 125; }
        if (w >= limit) break;
        usleep(50000);
    }
    kill(pid, SIGTERM);
    for (w = 0; w < killms; w += 50) {
        if (waitpid(pid, &st, WNOHANG) == pid) return 124;
        usleep(50000);
    }
    kill(pid, SIGKILL);
    waitpid(pid, &st, 0);
    return 124;
bad:
    return usage("timeout [-k KILL_AFTER] SECONDS COMMAND [ARG...]");
}

/* reboot [-t] [-n] [-u PATH] [-d SECONDS] [-w SECONDS]: restart the unit the
   way its own software asks for a restart.

   The main CPU cannot reset itself; the IOC (V850) does it. PCM3Root keeps the
   CPU's on/off status in 11 bytes that it writes to /dev/ipc/ioc/ch2 at every
   change: byte 0 0x14 (the interface version), byte 1 the CPU status (1
   running, 5 READY_FOR_RESET), bytes 2-8 the on/off state, byte 9 the reset
   type asked for (2 = system reset). At the end of an update it sends
   READY_FOR_RESET, then the same with type 2, and the IOC resets the CPU, which
   boots as after a system reset (wakeup reason 8). reboot sends those frames
   on a descriptor of its own, as they are while the unit is on and in use,
   every 100 ms (PCM3Root goes on sending its own status, about every 0.5 s).
   INFO+CAR is the IOC's own reset; nothing on the main CPU takes part in it.

   Before asking, it makes the NOR flash safe for a reset: sync(), then
   devf-generic's lockdown (devctl 0x800c0911, the call memifs makes at every
   boot while it copies IFS2 out of the flash). The lockdown returns once no
   erase or program is under way and holds off new ones. If the IOC has not
   reset the unit after -w seconds, everything is put back: the normal status
   again and the lockdown released (0x800c0912), and the unit carries on.

   Tested in the emulator on 3.43 and 4.76, where PCM3Root, dev-ipc and
   devf-generic are the real programs and only the IOC is a model. On a real
   3.43 unit (2026-12-15, over telnet) the IOC restarted the unit within the
   -w wait, and the next boot gave wake-up reason 8, system reset. Not yet
   run on a real 4.76 unit, or from a stick with -u.

   -t  test: open what it needs (ch2 write-only, the flash driver); send
       nothing, change nothing
   -n  no sync and no lockdown: only the reset request (INFO+CAR does neither)
   -u  first wait until PATH has been gone for a second: give a file on the
       stick, so the stick's script does not run again after the restart (run
       reboot from RAM then, not from the stick)
   -d  wait SECONDS first; Ctrl-C still cancels until then
   -w  give the IOC SECONDS, 1 to 15 (default 10), then put it all back

   Use it with the unit on and in use (the screen on): the frames are the ones
   for that state. Exit: none when the unit restarts; 0 for -t; 1 not restarted
   (everything put back); 2 usage. Should it ever be killed (SIGKILL) while the
   flash is held, `kill -USR2` to devf-generic's pid releases the flash. Never
   slay devf-generic: that ends the flash driver until the next boot. */
#ifndef FB_HOST
#define RB_CH2             "/dev/ipc/ioc/ch2"
#define RB_DCMD_LOCKDOWN   0x800c0911   /* devf-generic: hold the NOR flash quiet */
#define RB_DCMD_UNLOCKDOWN 0x800c0912   /* devf-generic: let it go again */
#define RB_EINTR           4
#define RB_EBUSY           16
static const unsigned char rb_ready[11] =  { 0x14, 0x05, 0x01, 0, 0, 0, 0x01, 0x01, 0x01, 0x00, 0 };
#ifndef FB_REBOOT_NOREQUEST
static const unsigned char rb_reset[11] =  { 0x14, 0x05, 0x01, 0, 0, 0, 0x01, 0x01, 0x01, 0x02, 0 };
#else   /* emulator test build only, never shipped: never asks, to try the undo */
static const unsigned char rb_reset[11] =  { 0x14, 0x05, 0x01, 0, 0, 0, 0x01, 0x01, 0x01, 0x00, 0 };
#endif
static const unsigned char rb_normal[11] = { 0x14, 0x01, 0x01, 0, 0, 0, 0x01, 0x01, 0x01, 0x00, 0 };
static const char *const rb_flash[] = { "/dev/fs0", "/HBpersistence", 0 };

static volatile int rb_alarmed;
static void rb_on_alarm(int s) { (void)s; rb_alarmed = 1; }
static void rb_alarm(unsigned s)        /* an alarm that only interrupts: the */
{                                       /* handler again each time, in case    */
    rb_alarmed = 0;                     /* signal() puts SIG_DFL back after one */
    if (s) signal(SIGALRM, rb_on_alarm);
    alarm(s);
}
static void rb_note(const char *a, const char *b)
{
    oputs("reboot: "); oputs(a); if (b) oputs(b); oputc('\n'); oflush();
}
static void rb_ms(long ms)
{
    while (ms > 0) { long n = ms > 500 ? 500 : ms; usleep((unsigned)n * 1000); ms -= n; }
}
static int rb_send(int fd, const unsigned char *f)   /* a write stuck for 2 s is */
{                                                    /* given up (PCM3Root's own */
    int n;                                           /* limit for it)            */
    rb_alarm(2);
    n = write(fd, f, 11);
    rb_alarm(0);
    return n == 11 ? 0 : -1;
}
static int rb_gone(const char *p) { fbst_t s; return fb_stat(p, 1, &s) < 0; }
#endif

static int ap_reboot(int argc, char **argv)
{
    int c, test = 0, bare = 0;
    long delay = 0, wait = 10;
    long long v;
    const char *until = 0;
    opt_reset();
    while ((c = fb_getopt(argc, argv, "tnu:d:w:")) != 0) {
        if (c == 't') test = 1;
        else if (c == 'n') bare = 1;
        else if (c == 'u') until = g_optarg;
        else if (c == 'd' && parse_ll(g_optarg, &v) == 0 && v >= 0 && v <= 3600) delay = (long)v;
        else if (c == 'w' && parse_ll(g_optarg, &v) == 0 && v >= 1 && v <= 15) wait = (long)v;
        else goto bad;
    }
    if (g_optind < argc) goto bad;
#ifdef FB_HOST
    (void)test; (void)bare; (void)delay; (void)wait; (void)until;
    complain("only on a PCM 3.1 (no /dev/ipc/ioc/ch2 here): nothing done", 0);
    return 1;
#else
    {
        int ch2, fl = -1, locked = 0, rc, i, gone;
        const char *flname = 0;

        signal(SIGALRM, rb_on_alarm);
        if (!test) { signal(SIGHUP, FB_SIG_IGN); signal(SIGPIPE, FB_SIG_IGN); }
        ch2 = open(RB_CH2, O_WRONLY);   /* write-only: reading would take PCM3Root's frames */
        if (ch2 < 0) { complain(RB_CH2 " (no dev-ipc?): nothing done", FB_ERRNO); return 1; }
        if (!bare || test)
            for (i = 0; rb_flash[i] && fl < 0; i++)
                if ((fl = open(rb_flash[i], O_RDONLY)) >= 0) flname = rb_flash[i];
        if (test) {
            rb_note("test: " RB_CH2 " opened write-only, nothing sent", 0);
            if (flname) rb_note("test: flash driver at ", flname);
            else rb_note("test: no flash driver (/dev/fs0, /HBpersistence): only -n would work", 0);
            if (until) {
                oputs("reboot: test: "); oputs(until);
                oputs(rb_gone(until) ? " is not there\n" : " is there\n"); oflush();
            }
            if (fl >= 0) close(fl);
            close(ch2);
            return 0;
        }
        if (until) {            /* Ctrl-C still cancels here: nothing done yet */
            rb_note("waiting until this is gone (pull the stick): ", until);
            for (gone = 0; gone < 2; gone = rb_gone(until) ? gone + 1 : 0) rb_ms(500);
        }
        if (delay) {
            char t[28];
            int n = fmt_ull(t, (unsigned long long)delay);
            t[n] = ' '; t[n + 1] = 's'; t[n + 2] = 0;
            rb_note("restarting in ", t);
            rb_ms(delay * 1000);
        }
        /* from here on nothing may end it half way (SIGKILL aside): while the
           flash is held, only this program lets it go again */
        signal(SIGINT, FB_SIG_IGN);
        signal(SIGQUIT, FB_SIG_IGN);
        signal(SIGTERM, FB_SIG_IGN);
        rb_note("restarting the unit (system reset through the IOC)", 0);

        if (!bare) {
            sync();             /* asynchronous: give the flushes a moment */
            rb_ms(1500);
            if (fl < 0) complain("no flash driver to hold quiet; asking anyway", 0);
            else {
                rb_alarm(15);
                rc = devctl(fl, RB_DCMD_LOCKDOWN, 0, 0, 0);
                rb_alarm(0);
                if (rc == 0) { locked = 1; rb_note("flash held quiet (devf-generic lockdown)", 0); }
                else if (rc == RB_EBUSY) rb_note("flash already held quiet by another program", 0);
                else if (rc == RB_EINTR || rb_alarmed) {
                    /* the driver stayed busy far longer than an erase takes: no
                       reset now; release the lockdown it takes once it is done */
                    devctl(fl, RB_DCMD_UNLOCKDOWN, 0, 0, 0);
                    close(fl); close(ch2);
                    complain("the flash stayed busy for 15 s: not restarted, try again", 0);
                    return 1;
                } else complain("the flash driver did not take the lockdown; asking anyway", 0);
            }
            sync();             /* once more, for the lines written since (when */
            rb_ms(500);         /* they go to a file): nothing is written after */
        }

        /* the unit's own order: READY_FOR_RESET, then the request, every 100 ms,
           so that most of the time the last status the IOC has is ours */
        for (i = 0; i < 3; i++) { rb_send(ch2, rb_ready); rb_ms(100); }
        for (i = 0; i < wait * 10; i++) { rb_send(ch2, rb_reset); rb_ms(100); }

        /* still here: the IOC did not do it. Put everything back. */
        rb_send(ch2, rb_normal);
        close(ch2);
        if (locked) devctl(fl, RB_DCMD_UNLOCKDOWN, 0, 0, 0);
        if (fl >= 0) close(fl);
        complain("the IOC did not restart the unit; the flash is released and the normal status sent again", 0);
        return 1;
    }
#endif
bad:
    return usage("reboot [-t] [-n] [-u PATH] [-d SECONDS] [-w SECONDS]   (-w 1 to 15, default 10)");
}

/* smart [-d DEVICE | -f DIR] [-o DIR]: the drive's own health record (SMART), on
   any drive. The PCM's readsmart reads only the factory hard drives it knows; this
   asks any drive, a replacement SSD too, the standard ATA questions the same way
   readsmart does: through the disk driver's SCSI pass-through (QNX
   DCMD_CAM_PASS_THRU), one ATA PASS-THROUGH (16) command each. It only reads:
   IDENTIFY DEVICE, SMART RETURN STATUS, SMART READ DATA and THRESHOLDS, and the
   error and self-test logs (SMART READ LOG 01h, 06h). It never prints the serial
   number. -o DIR keeps the raw sectors for a closer look on a computer, as
   smart_*.bin (serial number and world wide name blanked); -f DIR reads them
   instead of a drive (with -o, it keeps a blanked copy of them). */
#define SM_DCMD_CAM_PASS_THRU 0xc0340c07u   /* __DIOTF(_DCMD_CAM, 7, struct cam_pass_thru) */
#define SM_HDR 52                           /* sizeof (struct cam_pass_thru), QNX 6.3.2 */
#define SM_SENSE 22                         /* sense: 8-byte header + the ATA status descriptor */

typedef struct { void *base; unsigned len; } sm_iov_t;     /* QNX iov_t */
#ifndef FB_HOST
extern int devctlv(int, int, int, int, const sm_iov_t *, const sm_iov_t *, int *);
#endif

#ifndef FB_HOST
static void sm_put32(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}
#endif
static unsigned sm_w(const unsigned char *s, int w) { return s[2 * w] | (unsigned)s[2 * w + 1] << 8; }

/* One ATA command. With len, the drive sends len bytes (PIO data in); without,
   it sends none and the 22-byte sense gets its registers (CK_COND). The header
   is QNX's struct cam_pass_thru: cam_flags +0, cam_status +7, cam_timeout +16,
   cam_sense_len +20, cam_cdb_len +21, cam_sense_ptr +24, cam_data_ptr +28,
   cam_dxfer_len +32, cam_cdb +36; the pointers are offsets into the message. */
static int sm_ata(int fd, int cmd, int feat, int count, int lba_lo,
                  unsigned char *buf, unsigned len, unsigned char *sense)
{
#ifdef FB_HOST
    (void)fd; (void)cmd; (void)feat; (void)count; (void)lba_lo; (void)buf; (void)len; (void)sense;
    return -1;
#else
    unsigned char h[SM_HDR];
    sm_iov_t iov[2];
    int i, rc;
    for (i = 0; i < SM_HDR; i++) h[i] = 0;
    if (len) {
        h[0] = 0x40;                                /* CAM_DIR_IN */
        sm_put32(h + 28, SM_HDR);
        sm_put32(h + 32, len);
    } else {
        h[0] = 0xC0;                                /* CAM_DIR_NONE */
        sm_put32(h + 16, 3);                        /* seconds, as readsmart */
        h[20] = SM_SENSE;
        sm_put32(h + 24, SM_HDR);
    }
    h[21] = 16;                                     /* the CDB: ATA PASS-THROUGH (16) */
    h[36] = 0x85;
    h[37] = len ? 0x08 : 0x06;                      /* PIO data in / non-data */
    h[38] = len ? 0x09 : 0x20;                      /* from the drive / return the registers */
    h[40] = (unsigned char)feat;
    h[42] = (unsigned char)count;
    h[44] = (unsigned char)lba_lo;
    if (cmd == 0xB0) { h[46] = 0x4F; h[48] = 0xC2; }    /* SMART's own signature */
    h[50] = (unsigned char)cmd;
    iov[0].base = h; iov[0].len = SM_HDR;
    iov[1].base = len ? (void *)buf : (void *)sense;
    iov[1].len = len ? len : SM_SENSE;
    rc = devctlv(fd, (int)SM_DCMD_CAM_PASS_THRU, 2, 2, iov, iov, 0);
    if (rc != 0) return rc;
    if (len && (h[7] & 0x3f) != 1) return -1;       /* cam_status is not CAM_REQ_CMP */
    return 0;
#endif
}

/* the drive's registers out of the sense: mid and high LBA bytes (the health signature) */
static int sm_regs(const unsigned char *s, int *mid, int *high)
{
    int i;
    if ((s[0] & 0x7f) == 0x72) {                    /* descriptor format: find the ATA status return */
        for (i = 8; i + 14 <= SM_SENSE; i += 2 + s[i + 1])
            if (s[i] == 0x09) { *mid = s[i + 9]; *high = s[i + 11]; return 0; }
    } else if ((s[0] & 0x7f) == 0x70 || (s[0] & 0x7f) == 0x71) {   /* fixed format (SAT) */
        *mid = s[10]; *high = s[9];
        return 0;
    }
    return -1;
}

static const struct { unsigned char id; const char *name; } sm_names[] = {
    {1, "Read error rate"}, {2, "Throughput performance"}, {3, "Spin-up time"},
    {4, "Start/stop count"}, {5, "Reallocated sectors"}, {7, "Seek error rate"},
    {8, "Seek time performance"}, {9, "Power-on hours"}, {10, "Spin retries"},
    {11, "Calibration retries"}, {12, "Power cycles"}, {13, "Soft read error rate"},
    {160, "Uncorrectable sectors (SSD)"}, {161, "Valid spare blocks"}, {163, "Initial bad blocks"},
    {164, "Total erase count"}, {165, "Maximum erase count"}, {166, "Minimum erase count"},
    {167, "Average erase count"}, {168, "Rated erase count / SATA PHY errors"},
    {169, "Remaining life (%)"}, {170, "Reserved space left"}, {171, "Program fails"},
    {172, "Erase fails"}, {173, "Wear levelling count"}, {174, "Unexpected power losses"},
    {175, "Power loss protection fails"}, {176, "Erase fails (chip)"},
    {177, "Wear range / wear levelling"}, {178, "Used reserve blocks (chip)"},
    {179, "Used reserve blocks"}, {180, "Unused reserve blocks"}, {181, "Program fails (total)"},
    {182, "Erase fails (total)"}, {183, "SATA speed drops / runtime bad blocks"},
    {184, "End-to-end errors"}, {187, "Uncorrectable errors reported"},
    {188, "Command timeouts"}, {189, "High fly writes"}, {190, "Airflow temperature"},
    {191, "Shock errors"}, {192, "Power-off retracts / unsafe shutdowns"},
    {193, "Load cycles"}, {194, "Temperature"}, {195, "ECC corrections"},
    {196, "Reallocation events"}, {197, "Pending sectors"}, {198, "Offline uncorrectable"},
    {199, "Interface CRC errors"}, {200, "Write error rate"}, {201, "Soft read errors"},
    {202, "Address mark errors / life used (%)"}, {206, "Flying height"},
    {220, "Disk shift"}, {222, "Loaded hours"}, {223, "Load retries"}, {224, "Load friction"},
    {225, "Load cycles / host writes"}, {226, "Load-in time"},
    {230, "Head amplitude / life curve"}, {231, "Life left / temperature"},
    {232, "Endurance left / reserve left"}, {233, "Media wear / power-on hours"},
    {234, "Erase count / throttling"}, {235, "Good blocks / power fail backup"},
    {240, "Head flying hours / transfer errors"}, {241, "Total sectors written"},
    {242, "Total sectors read"}, {246, "Host sectors written"}, {247, "Host program pages"},
    {248, "FTL program pages"}, {249, "NAND writes (GiB)"}, {250, "Read error retries"},
    {254, "Free fall events"},
};

static const char *sm_name(int id)
{
    unsigned i;
    for (i = 0; i < sizeof sm_names / sizeof sm_names[0]; i++)
        if (sm_names[i].id == id) return sm_names[i].name;
    return "(vendor specific)";
}

static const struct { unsigned char op; const char *name; } sm_cmds[] = {
    {0x20, "READ SECTORS"}, {0x24, "READ SECTORS EXT"}, {0x25, "READ DMA EXT"},
    {0x29, "READ MULTIPLE EXT"}, {0x30, "WRITE SECTORS"}, {0x34, "WRITE SECTORS EXT"},
    {0x35, "WRITE DMA EXT"}, {0x39, "WRITE MULTIPLE EXT"}, {0x40, "READ VERIFY"},
    {0x60, "READ FPDMA QUEUED"}, {0x61, "WRITE FPDMA QUEUED"}, {0xB0, "SMART"},
    {0xC4, "READ MULTIPLE"}, {0xC5, "WRITE MULTIPLE"}, {0xC8, "READ DMA"}, {0xCA, "WRITE DMA"},
    {0xE0, "STANDBY IMMEDIATE"}, {0xE1, "IDLE IMMEDIATE"}, {0xE7, "FLUSH CACHE"},
    {0xEA, "FLUSH CACHE EXT"}, {0xEC, "IDENTIFY DEVICE"}, {0xEF, "SET FEATURES"},
};

static void sm_hex2(int v)
{
    static const char hx[] = "0123456789abcdef";
    oputc(hx[(v >> 4) & 15]); oputc(hx[v & 15]);
}

/* an ATA string (two characters a word, high byte first), trimmed */
static void sm_str(const unsigned char *id, int w0, int words)
{
    char b[96];
    int i, n = 0;
    for (i = w0; i < w0 + words; i++) { b[n++] = (char)id[2 * i + 1]; b[n++] = (char)id[2 * i]; }
    while (n > 0 && (b[n - 1] == ' ' || b[n - 1] == 0)) n--;
    for (i = 0; i < n && (b[i] == ' ' || b[i] == 0); i++)
        ;
    owrite(b + i, n - i);
}

static int sm_load(const char *dir, const char *name, unsigned char *buf, int len)
{
    char p[512];
    long n = fb_strlen(dir), k = fb_strlen(name), got = 0, r;
    int fd;
    if (n + k + 2 > (long)sizeof p) return -1;
    fb_memcpy(p, dir, n); p[n] = '/'; fb_memcpy(p + n + 1, name, k + 1);
    if ((fd = open(p, O_RDONLY)) < 0) return -1;
    while (got < len && (r = read(fd, buf + got, (unsigned)(len - got))) > 0) got += r;
    close(fd);
    return got == len ? 0 : -1;
}

static void sm_save(const char *dir, const char *name, const unsigned char *buf, int len)
{
    char p[512];
    long n = fb_strlen(dir), k = fb_strlen(name);
    int fd;
    if (n + k + 2 > (long)sizeof p) return;
    fb_memcpy(p, dir, n); p[n] = '/'; fb_memcpy(p + n + 1, name, k + 1);
    if ((fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0666)) < 0) { complain(p, FB_ERRNO); return; }
    wr_all(fd, (const char *)buf, len);
    close(fd);
}

/* the IDENTIFY sector without what names this one drive: the serial number,
   the world wide name and the media serial number; its checksum made good again */
static void sm_blank(unsigned char *id)
{
    int i, sum = 0;
    for (i = 20; i < 40; i++) id[i] = ' ';                 /* words 10-19 */
    for (i = 216; i < 224; i++) id[i] = 0;                 /* words 108-111 */
    for (i = 352; i < 412; i++) id[i] = ' ';               /* words 176-205 */
    if (id[510] == 0xA5) {
        for (i = 0; i < 511; i++) sum += id[i];
        id[511] = (unsigned char)(-sum);
    }
}

static unsigned long long sm_raw(const unsigned char *a)
{
    unsigned long long v = 0;
    int i;
    for (i = 5; i >= 0; i--) v = v << 8 | a[i];
    return v;
}

static int ap_smart(int argc, char **argv)
{
    const char *dev = "/dev/hd0", *odir = 0, *fdir = 0;
    static unsigned char id[512], sd[512], th[512], el[512], tl[512];
    unsigned char sense[SM_SENSE];
    int c, fd = -1, has_id, has_sd, has_th, has_el, has_tl, has_st, i, j;
    opt_reset();
    while ((c = fb_getopt(argc, argv, "d:o:f:")) != 0) {
        if (c == '?') goto bad;
        if (c == 'd') dev = g_optarg;
        else if (c == 'o') odir = g_optarg;
        else if (c == 'f') fdir = g_optarg;
    }
    if (g_optind != argc) goto bad;
    for (i = 0; i < SM_SENSE; i++) sense[i] = 0;

    if (fdir) {
        has_id = sm_load(fdir, "smart_identify.bin", id, 512) == 0;
        has_st = sm_load(fdir, "smart_status.bin", sense, SM_SENSE) == 0;
        has_sd = sm_load(fdir, "smart_data.bin", sd, 512) == 0;
        has_th = sm_load(fdir, "smart_thresholds.bin", th, 512) == 0;
        has_el = sm_load(fdir, "smart_log01.bin", el, 512) == 0;
        has_tl = sm_load(fdir, "smart_log06.bin", tl, 512) == 0;
        dev = fdir;
    } else {
        if ((fd = open(dev, O_RDONLY)) < 0) { complain(dev, FB_ERRNO); return 1; }
        has_id = sm_ata(fd, 0xEC, 0, 0, 0, id, 512, 0) == 0;
        has_st = sm_ata(fd, 0xB0, 0xDA, 0, 0, 0, 0, sense) == 0;
        has_sd = sm_ata(fd, 0xB0, 0xD0, 0, 0, sd, 512, 0) == 0;
        has_th = sm_ata(fd, 0xB0, 0xD1, 0, 0, th, 512, 0) == 0;
        has_el = sm_ata(fd, 0xB0, 0xD5, 1, 0x01, el, 512, 0) == 0;
        has_tl = sm_ata(fd, 0xB0, 0xD5, 1, 0x06, tl, 512, 0) == 0;
        close(fd);
    }
    oputs("smart: "); oputs(dev); oputc('\n');
    if (!has_id) {
        oputs("drive: no answer to IDENTIFY DEVICE (");
        oputs(fdir ? "no smart_identify.bin" : "this build asks drives on the PCM only, or the driver has no pass-through");
        oputs(")\n");
        return 1;
    }

    /* --- the drive */
    {
        unsigned w53 = sm_w(id, 53), w76 = sm_w(id, 76), w82 = sm_w(id, 82), w83 = sm_w(id, 83);
        unsigned w84 = sm_w(id, 84), w85 = sm_w(id, 85), w88 = sm_w(id, 88), w106 = sm_w(id, 106);
        unsigned w217 = sm_w(id, 217);
        unsigned long long sectors, ssize = 512;
        oputs("drive: "); sm_str(id, 27, 20); oputs(", firmware "); sm_str(id, 23, 4); oputc('\n');
        if (w83 & 0x0400)
            sectors = (unsigned long long)sm_w(id, 100) | (unsigned long long)sm_w(id, 101) << 16 |
                      (unsigned long long)sm_w(id, 102) << 32 | (unsigned long long)sm_w(id, 103) << 48;
        else
            sectors = sm_w(id, 60) | (unsigned long long)sm_w(id, 61) << 16;
        if ((w106 & 0xC000) == 0x4000 && (w106 & 0x1000))
            ssize = 2ULL * (sm_w(id, 117) | (unsigned long long)sm_w(id, 118) << 16);
        oputs("capacity: "); oput_ll((long long)(sectors * ssize / 1000000000ULL)); oputs(" GB (");
        oput_ll((long long)sectors); oputs(" sectors of "); oput_ll((long long)ssize); oputs(" bytes)\n");
        oputs("type: ");
        if (w217 == 1) oputs("SSD (no spinning disk)");
        else if (w217 >= 0x0401 && w217 <= 0xFFFE) { oputs("hard drive, "); oput_ll(w217); oputs(" rpm"); }
        else oputs("not reported (hard drives older than about 2008 don't say)");
        oputc('\n');
        oputs("interface: ");
        if (w76 != 0 && w76 != 0xFFFF)
            oputs("SATA (on the PCM's IDE port that means an IDE-to-SATA adapter)");
        else oputs("parallel ATA (IDE)");
        oputc('\n');
        {   /* the mode the PCM's driver set: UDMA (word 88), else multiword DMA (word 63), else PIO */
            unsigned w63 = sm_w(id, 63);
            int sel = -1, top = -1, mw = -1;
            if (w53 & 4)
                for (i = 0; i < 7; i++) {
                    if (w88 & (1u << i)) top = i;
                    if (w88 & (0x100u << i)) sel = i;
                }
            for (i = 0; i < 3; i++) if (w63 & (0x100u << i)) mw = i;
            oputs("transfer mode: ");
            if (sel >= 0) { oputs("UDMA "); oput_ll(sel); }
            else if (mw >= 0) { oputs("multiword DMA "); oput_ll(mw); }
            else oputs("PIO (no DMA)");
            oputs(" in use");
            if (top >= 0) { oputs(" (the drive can do up to UDMA "); oput_ll(top); oputc(')'); }
            oputc('\n');
        }
        oputs("SMART: ");
        if (!(w82 & 1)) oputs("not supported by this drive");
        else if (!(w85 & 1)) oputs("supported, but switched off on this drive");
        else oputs("supported and on");
        if (w84 & 1) oputs("; it keeps an error log");
        if (w84 & 2) oputs("; it can test itself");
        oputc('\n');
    }

    /* --- the drive's own verdict */
    {
        int mid, high;
        oputs("health: ");
        if (!has_st || sm_regs(sense, &mid, &high) < 0) {
            oputs("no answer");
            if (has_st) { oputs(" (sense"); for (i = 0; i < SM_SENSE; i++) { oputc(' '); sm_hex2(sense[i]); } oputc(')'); }
        } else if (mid == 0x4F && high == 0xC2) oputs("PASSED (the drive's own verdict)");
        else if (mid == 0xF4 && high == 0x2C) oputs("FAILING: the drive says an attribute is past its threshold");
        else { oputs("no verdict (registers "); sm_hex2(mid); oputc(' '); sm_hex2(high); oputc(')'); }
        oputc('\n');
    }

    /* --- the attributes: number, name, value, worst, threshold, raw */
    if (has_sd) {
        oputs("attributes (number, name, value / worst / threshold, raw):\n");
        for (i = 0; i < 30; i++) {
            const unsigned char *a = sd + 2 + 12 * i;
            int thr = -1;
            if (!a[0]) continue;
            if (has_th)
                for (j = 0; j < 30; j++)
                    if (th[2 + 12 * j] == a[0]) thr = th[3 + 12 * j];
            oput_pad(a[0], 5); oputc(' ');
            {
                const char *nm = sm_name(a[0]);
                long n = fb_strlen(nm);
                oputs(nm); oputc(' ');
                for (j = (int)n; j < 38; j++) oputc('.');
            }
            oput_pad(a[3], 4); oput_pad(a[4], 4);
            if (thr >= 0) oput_pad(thr, 4); else oputs("   -");
            oputs("  ");
            if (a[0] == 194 || a[0] == 190) {        /* three 16-bit words: now, lowest, highest */
                int now = (short)(a[5] | a[6] << 8), lo = (short)(a[7] | a[8] << 8), hi = (short)(a[9] | a[10] << 8);
                oput_ll(now); oputs(" C now");
                if ((lo || hi) && lo > -100 && lo < 150 && hi > -100 && hi < 150 && lo <= hi) {
                    oputs(", lowest "); oput_ll(lo); oputs(" C, highest "); oput_ll(hi); oputs(" C");
                }
            } else oput_ll((long long)sm_raw(a + 5));
            if (thr > 0 && a[3] <= thr) oputs("  AT OR BELOW THRESHOLD");
            oputc('\n');
        }
    } else oputs("attributes: no answer to SMART READ DATA\n");

    /* --- the error log: the last errors, the command each was on */
    if (has_el) {
        int idx = el[1], total = el[452] | el[453] << 8;
        oputs("error log: ");
        if (!idx || !total) oputs("no errors recorded\n");
        else {
            oputs("the drive counted "); oput_ll(total); oputs(" error(s) since it was made; the last ones:\n");
            for (i = 0; i < 5 && i < total; i++) {
                int e = 1 + (idx - 1 - i + 10) % 5;          /* most recent first */
                const unsigned char *s = el + 2 + 90 * (e - 1), *d = s + 60, *cmd = 0;
                unsigned long ts = 0;
                long lba = (long)(d[6] & 0x0F) << 24 | (long)d[5] << 16 | (long)d[4] << 8 | d[3];
                for (j = 0; j < 5; j++) {                     /* the command it failed on: the latest */
                    const unsigned char *k = s + 12 * j;
                    unsigned long t = k[8] | (unsigned long)k[9] << 8 | (unsigned long)k[10] << 16 | (unsigned long)k[11] << 24;
                    int empty = 1, m;
                    for (m = 0; m < 12; m++) if (k[m]) empty = 0;
                    if (!empty && (!cmd || t >= ts)) { cmd = k; ts = t; }
                }
                oputs("  at power-on hour "); oput_ll(d[28] | d[29] << 8); oputs(": ");
                if (cmd) {
                    unsigned m;
                    const char *nm = 0;
                    for (m = 0; m < sizeof sm_cmds / sizeof sm_cmds[0]; m++) if (sm_cmds[m].op == cmd[7]) nm = sm_cmds[m].name;
                    oputs(nm ? nm : "command"); oputs(" (0x"); sm_hex2(cmd[7]); oputc(')');
                }
                oputs(" at sector "); oput_ll(lba); oputs(": error 0x"); sm_hex2(d[1]);
                if (d[1] & 0x80) oputs(" interface CRC (ICRC: cable or adapter)");
                if (d[1] & 0x40) oputs(" unreadable (UNC)");
                if (d[1] & 0x10) oputs(" sector not found (IDNF)");
                if (d[1] & 0x04) oputs(" aborted (ABRT)");
                if (d[1] & 0x01) oputs(" address mark (AMNF)");
                oputs(", status 0x"); sm_hex2(d[7]);
                oputc('\n');
            }
        }
    } else oputs("error log: no answer to SMART READ LOG 01h\n");

    /* --- the self-test log */
    if (has_tl) {
        static const char *res[16] = { "completed without error", "aborted by the host", "interrupted by a reset",
            "fatal error", "unknown failure", "electrical failure", "servo failure", "read failure",
            "handling damage", "", "", "", "", "", "", "in progress" };
        int n = 0, last = tl[508];
        oputs("self-test log:");
        for (i = 0; i < 21 && last >= 1 && last <= 21; i++) {
            int e = 1 + (last - 1 - i + 42) % 21;
            const unsigned char *t = tl + 2 + 24 * (e - 1);
            int empty = 1;
            for (j = 0; j < 24; j++) if (t[j]) empty = 0;
            if (empty) break;
            if (!n++) oputc('\n');
            if (n > 3) continue;
            oputs("  at power-on hour "); oput_ll(t[2] | t[3] << 8); oputs(": ");
            oputs((t[0] & 0x7f) == 1 ? "short test" : (t[0] & 0x7f) == 2 ? "extended test" :
                  (t[0] & 0x7f) == 3 ? "conveyance test" : "test");
            oputs(", "); oputs(res[t[1] >> 4][0] ? res[t[1] >> 4] : "result code");
            oputc('\n');
        }
        if (!n) oputs(" no test run\n");
        else if (n > 3) { oputs("  ("); oput_ll(n - 3); oputs(" earlier)\n"); }
    } else oputs("self-test log: no answer to SMART READ LOG 06h\n");

    if (odir) {
        sm_blank(id);
        sm_save(odir, "smart_identify.bin", id, 512);
        if (has_st) sm_save(odir, "smart_status.bin", sense, SM_SENSE);
        if (has_sd) sm_save(odir, "smart_data.bin", sd, 512);
        if (has_th) sm_save(odir, "smart_thresholds.bin", th, 512);
        if (has_el) sm_save(odir, "smart_log01.bin", el, 512);
        if (has_tl) sm_save(odir, "smart_log06.bin", tl, 512);
    }
    return has_sd ? 0 : 1;
bad:
    return usage("smart [-d DEVICE | -f DIR] [-o DIR]   (DEVICE: /dev/hd0)");
}

/* ------------------------------------------------------------------ main */

typedef struct { const char *name; int (*fn)(int, char **); const char *help; } applet_t;
static const applet_t applets[] = {
    { "basename",  ap_basename,  "NAME [SUFFIX]" },
    { "cmp",       ap_cmp,       "[-s] FILE1 FILE2" },
    { "cut",       ap_cut,       "-f LIST [-d CHAR] [-s] | -c LIST [FILE...]" },
    { "date",      ap_date,      "[-u] [-d @SECONDS] [-r FILE] [+FORMAT]" },
    { "dirname",   ap_dirname,   "NAME" },
    { "env",       ap_env,       "" },
    { "head",      ap_head,      "[-n LINES | -LINES] [-c BYTES] [FILE...]" },
    { "md5sum",    ap_md5sum,    "[-c [-q]] [-s SKIP] [-n BYTES] [FILE...]" },
    { "printf",    ap_printf,    "FORMAT [ARG...]" },
    { "readlink",  ap_readlink,  "LINK" },
    { "reboot",    ap_reboot,    "[-t] [-n] [-u PATH] [-d SECONDS] [-w SECONDS]" },
    { "rmdir",     ap_rmdir,     "DIR..." },
    { "seq",       ap_seq,       "[-s SEP] [-w] [FIRST [STEP]] LAST" },
    { "sha256sum", ap_sha256sum, "[-c [-q]] [-s SKIP] [-n BYTES] [FILE...]" },
    { "smart",     ap_smart,     "[-d DEVICE | -f DIR] [-o DIR]" },
    { "sort",      ap_sort,      "[-n] [-r] [-u] [-f] [-t CHAR] [-k FIELD[,FIELD]] [FILE...]" },
    { "stat",      ap_stat,      "[-L] [-c FORMAT] FILE..." },
    { "strings",   ap_strings,   "[-n MIN] [-t d|o|x] [FILE...]" },
    { "sync",      ap_sync,      "" },
    { "tail",      ap_tail,      "[-n LINES | -LINES | -n +FIRST] [-c BYTES] [FILE...]" },
    { "tee",       ap_tee,       "[-a] [FILE...]" },
    { "timeout",   ap_timeout,   "[-k KILL_AFTER] SECONDS COMMAND [ARG...]" },
    { "tr",        ap_tr,        "[-c] [-d] [-s] SET1 [SET2]" },
    { "uname",     ap_uname,     "[-a] [-s] [-n] [-r] [-v] [-m]" },
    { "uniq",      ap_uniq,      "[-c] [-d] [-u] [FILE]" },
    { "wc",        ap_wc,        "[-l] [-w] [-c] [FILE...]" },
    { "which",     ap_which,     "[-a] NAME..." },
};
#define NAPPLETS ((int)(sizeof applets / sizeof applets[0]))

static int list_applets(void)
{
    int i;
    oputs("forgebox " FB_VERSION ": the commands the PCM 3.1 lacks (QNX 6.3.2, SH4)\n"
          "usage: forgebox APPLET [ARG...], or a link named after the applet\n\n");
    for (i = 0; i < NAPPLETS; i++) {
        oputs("  "); oputs(applets[i].name);
        if (applets[i].help[0]) { oputc(' '); oputs(applets[i].help); }
        oputc('\n');
    }
    return 0;
}

int main(int argc, char **argv, char **envp)
{
    const char *name = argc > 0 && argv[0] ? argv[0] : "forgebox", *s;
    int i, rc;
    g_envp = envp;
    for (s = name; *s; s++) if (*s == '/') name = s + 1;
    if (fb_memeq(name, "forgebox", 8)) {
        if (argc < 2 || fb_streq(argv[1], "--list") || fb_streq(argv[1], "--help") || fb_streq(argv[1], "-h")) {
            rc = list_applets();
            oflush();
            return argc < 2 ? 2 : rc;
        }
        if (fb_streq(argv[1], "--version")) { oputs("forgebox " FB_VERSION "\n"); oflush(); return 0; }
        argv++; argc--;
        name = argv[0];
    }
    for (i = 0; i < NAPPLETS; i++) {
        if (fb_streq(name, applets[i].name)) {
            g_applet = applets[i].name;
            rc = applets[i].fn(argc, argv);
            oflush();
            return rc;
        }
    }
    complain2("no such applet (forgebox --list shows them)", name);
    return 2;
}
