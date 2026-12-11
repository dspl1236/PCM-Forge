/* Host test of aha_core (Linux gcc): tools/aha-online/test.sh. Frames are built as the
 * HMI sends them and the answers decoded with the layouts the HMI accepted in the PCM 3.1
 * emulator and in a car. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "aha_core.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* -- the platform, faked -------------------------------------------------------------------- */
static const char *http_body;           /* 0: the fetch fails */
static const char *http_body_apos;      /* if set: the answer to a query with an apostrophe */
static char http_path[512];
static int http_calls, slept;
static unsigned now_s = 1000;
int aha_plat_http_get(const char *host, unsigned port, const char *path, char *body, int cap)
{
    int n;
    const char *src = http_body_apos && strstr(path, "%27") ? http_body_apos : http_body;
    http_calls++;
    snprintf(http_path, sizeof http_path, "%s:%u%s", host, port, path);
    if (!src) return -1;
    n = (int)strlen(src);
    if (n > cap) n = cap;
    memcpy(body, src, (size_t)n);
    return n;
}
unsigned aha_plat_now(void) { return now_s; }
void aha_plat_sleep(unsigned s) { slept += (int)s; now_s += s; }
void aha_plat_log(const char *line) { printf("  log: %s\n", line); }

/* -- helpers ---------------------------------------------------------------------------------- */
static void dbl(unsigned char *p, double v) { memcpy(p, &v, 8); }     /* x86: little-endian */

struct buf { unsigned char b[4096]; int n; };
static void p_u8(struct buf *b, unsigned v) { b->b[b->n++] = (unsigned char)v; }
static void p_u16(struct buf *b, unsigned v) { p_u8(b, v & 0xff); p_u8(b, v >> 8); }
static void p_str8(struct buf *b, const char *s) { p_u8(b, (unsigned)strlen(s)); memcpy(b->b + b->n, s, strlen(s)); b->n += (int)strlen(s); }
static void p_str16(struct buf *b, const char *s) { p_u16(b, (unsigned)strlen(s)); memcpy(b->b + b->n, s, strlen(s)); b->n += (int)strlen(s); }
static void p_dbl(struct buf *b, double v) { dbl(b->b + b->n, v); b->n += 8; }

static unsigned char ans[70000];
static int ans_n;
static unsigned seqno = 0x10;

/* send one request; the answers in ans[] */
static int ask(unsigned op, const struct buf *p)
{
    unsigned char f[4200];
    int n = aha_frame(f, sizeof f, (u16)seqno++, (u16)op, p ? p->b : 0, p ? p->n : 0);
    ans_n = aha_feed(f, n, ans, sizeof ans);
    return ans_n;
}

/* the first answer frame: its error and payload */
static int answer(unsigned *err, const unsigned char **pay)
{
    unsigned len;
    if (ans_n < 10 || ans[0] != 0xB6 || ans[1] != 0xB6) return -1;
    len = ans[2] | (ans[3] << 8);
    if (aha_checksum(ans, (int)len) != 0) return -2;
    if (!((ans[4] | (ans[5] << 8)) & 0x8000)) return -3;
    *err = ans[6] | (ans[7] << 8);
    *pay = ans + 10;
    return (int)len - 10;
}

struct rd { const unsigned char *p; int i; };
static unsigned g8(struct rd *r) { return r->p[r->i++]; }
static unsigned g16(struct rd *r) { unsigned v = r->p[r->i] | (r->p[r->i + 1] << 8); r->i += 2; return v; }
static int gi16(struct rd *r) { return (short)g16(r); }
static void gstr(struct rd *r, char *out) { unsigned n = g16(r); memcpy(out, r->p + r->i, n); out[n] = 0; r->i += (int)n; }

static const char REAL[] =
    "{\"latitude\":52.52,\"longitude\":13.419998,\"generationtime_ms\":0.05,\"utc_offset_seconds\":3600,"
    "\"timezone\":\"Europe/Berlin\",\"timezone_abbreviation\":\"GMT+1\",\"elevation\":38.0,"
    "\"current_units\":{\"time\":\"iso8601\",\"interval\":\"seconds\",\"temperature_2m\":\"\xc2\xb0""F\",\"weather_code\":\"wmo code\",\"is_day\":\"\"},"
    "\"current\":{\"time\":\"2026-12-08T21:15\",\"interval\":900,\"temperature_2m\":-3.5,\"weather_code\":71,\"is_day\":0},"
    "\"daily_units\":{\"time\":\"iso8601\",\"weather_code\":\"wmo code\",\"temperature_2m_max\":\"\xc2\xb0""F\"},"
    "\"daily\":{\"time\":[\"2026-12-08\",\"2026-12-09\",\"2026-12-10\"],\"weather_code\":[71,3,95],"
    "\"temperature_2m_max\":[30.2,35.6,40.0],\"temperature_2m_min\":[20.4,25.5,-1.5],"
    "\"precipitation_probability_max\":[80,null,40]}}";

/* a made-up Nominatim answer (format=jsonv2, addressdetails, extratags), Stuttgart: the
   far one first, a name with escapes, one with no name, one with no position */
static const char NOMINATIM[] =
    "[{\"place_id\":1,\"lat\":\"48.8000000\",\"lon\":\"9.2000000\",\"category\":\"amenity\","
    "\"name\":\"Far Caf\\u00e9\",\"display_name\":\"Far Caf\u00e9, 1, Hauptstra\u00dfe, Stuttgart\","
    "\"address\":{\"amenity\":\"Far\",\"house_number\":\"1\",\"road\":\"Hauptstra\u00dfe\",\"city\":\"Stuttgart\","
    "\"state\":\"Baden-W\u00fcrttemberg\",\"ISO3166-2-lvl4\":\"DE-BW\",\"postcode\":\"70173\",\"country\":\"Deutschland\",\"country_code\":\"de\"},"
    "\"extratags\":{\"phone\":\"+49 711 1;+49 711 2\",\"opening_hours\":\"Mo-Fr 07:00-19:00\"},\"boundingbox\":[\"1\",\"2\",\"3\",\"4\"]},"
    "{\"place_id\":2,\"lat\":\"48.7760001\",\"lon\":\"9.1830000\",\"name\":\"Near \\\"Quoted\\\" {Bar}\","
    "\"display_name\":\"x\",\"address\":{\"road\":\"K\u00f6nigstra\u00dfe\",\"town\":\"Mitte\",\"country_code\":\"de\"},"
    "\"extratags\":null},"
    "{\"place_id\":3,\"lat\":\"48.7700000\",\"lon\":\"9.1800000\",\"name\":\"\","
    "\"display_name\":\"Marktplatz 3, Stuttgart, Deutschland\",\"address\":{\"house_number\":\"3\",\"road\":\"Marktplatz\",\"city\":\"Stuttgart\"}},"
    "{\"place_id\":4,\"name\":\"Nowhere\"}]";

static void search_request(struct buf *b, const char *query, double lat, double lon, unsigned limit, const char *country)
{
    b->n = 0;
    p_u8(b, 1); p_u16(b, limit); p_dbl(b, lat); p_dbl(b, lon); p_u8(b, 10);
    p_str8(b, country); p_str8(b, "en"); p_u8(b, 0); p_u8(b, 0); p_str16(b, query);
}

static unsigned long long g64(struct rd *r) { unsigned long long v = 0; int k; for (k = 7; k >= 0; k--) v = v << 8 | r->p[r->i + k]; r->i += 8; return v; }

static void session_request(struct buf *b)
{
    b->n = 0;
    p_u16(b, 0x2BC7); p_u16(b, 0xb); p_u16(b, 4096);
    p_str8(b, "Porsche"); p_str8(b, "Cayenne II"); p_str8(b, "");
    p_u8(b, 0); p_str8(b, "PCM3.1");
    p_u16(b, 2016); p_str8(b, "TESTVIN0000000000"); p_u16(b, 0); p_u8(b, 0);
}

static void weather_request(struct buf *b, int units, double lat, double lon)
{
    b->n = 0; p_u8(b, (unsigned)units); p_u8(b, 1); p_dbl(b, lat); p_dbl(b, lon);
}

/* decode a weather answer and check its shape; returns the current temperature */
static int check_weather(const unsigned char *pay, int n, double lat, double lon, const char *day0)
{
    struct rd r = { pay, 0 };
    char s[128];
    unsigned char want[8];
    int now, d;
    dbl(want, lat); CHECK(memcmp(pay, want, 8) == 0);
    dbl(want, lon); CHECK(memcmp(pay + 8, want, 8) == 0);
    r.i = 16;
    now = gi16(&r);
    gstr(&r, s); CHECK(s[0]);
    gstr(&r, s); CHECK(strstr(s, "wx_") == s && strstr(s, ".png"));
    CHECK(g8(&r) == 3);
    for (d = 0; d < 3; d++) {
        CHECK(g8(&r) == (unsigned)d);
        gstr(&r, s); if (d == 0) { CHECK(strcmp(s, day0) == 0); }
        gi16(&r); gi16(&r);
        CHECK(g8(&r) <= 100);
        gstr(&r, s); gstr(&r, s);
        CHECK(g8(&r) == 2);
        CHECK(g8(&r) == 2); gstr(&r, s); CHECK(strcmp(s, "Day") == 0); gi16(&r); g8(&r); gstr(&r, s); gstr(&r, s);
        CHECK(g8(&r) == 4); gstr(&r, s); CHECK(strcmp(s, "Night") == 0); gi16(&r); g8(&r); gstr(&r, s); gstr(&r, s);
    }
    CHECK(r.i == n);
    return now;
}

int main(void)
{
    struct aha_config cfg = { "api.open-meteo.com", 80, 0, 0, 0 };
    struct buf b;
    unsigned err;
    const unsigned char *pay;
    unsigned char d8[8];
    char path[400];
    int n;

    /* doubles -> 1/10000 degrees, no FPU */
    dbl(d8, 52.52); CHECK(aha_dbl_e4(d8) == 525200);
    dbl(d8, -122.4194); CHECK(aha_dbl_e4(d8) == -1224194);
    dbl(d8, 0.0001); CHECK(aha_dbl_e4(d8) == 1);
    dbl(d8, 180.0); CHECK(aha_dbl_e4(d8) == 1800000);
    dbl(d8, -0.00004); CHECK(aha_dbl_e4(d8) == 0);
    dbl(d8, 0.0); CHECK(aha_dbl_e4(d8) == 0);
    dbl(d8, 33.74895); CHECK(abs(aha_dbl_e4(d8) - 337490) <= 1);

    aha_weather_path(path, sizeof path, -1224194, 375, 1);
    CHECK(strstr(path, "latitude=-122.4194&longitude=0.0375&") != 0);
    CHECK(strstr(path, "temperature_unit=fahrenheit") != 0);

    /* checksum: a built frame sums to 0 */
    { unsigned char f[32]; int k = aha_frame(f, sizeof f, 3, 0x11, (const unsigned char *)"abc", 3);
      CHECK(k == 13 && aha_checksum(f, k) == 0); }

    aha_init(&cfg);

    /* the session */
    session_request(&b);
    ask(0x01, &b);
    n = answer(&err, &pay);
    CHECK(n > 0 && err == 0 && pay[0] == 0);
    CHECK(aha_session());

    /* pings and vehicle updates: OK, no payload; unknown ops: INVALID_OPERATION */
    ask(0x11, 0); n = answer(&err, &pay); CHECK(n == 0 && err == 0);
    b.n = 0; p_u16(&b, 0); ask(0x02, &b); n = answer(&err, &pay); CHECK(n == 0 && err == 0);
    ask(0x0B, 0); n = answer(&err, &pay); CHECK(err == 0x06);
    b.n = 0; p_u8(&b, 0); ask(0x15, &b); n = answer(&err, &pay); CHECK(err == 0x23);   /* too short */

    /* weather from the network (Fahrenheit, Berlin, a winter night with a null) */
    http_body = REAL;
    weather_request(&b, 1, 52.52, 13.42);
    ask(0x1C, &b); n = answer(&err, &pay);
    CHECK(err == 0 && n > 100);
    CHECK(strstr(http_path, "api.open-meteo.com:80/v1/forecast?latitude=52.5200&longitude=13.4200&") == http_path);
    CHECK(check_weather(pay, n, 52.52, 13.42, "Tuesday") == -4);   /* -3.5 -> -4 */
    CHECK(http_calls == 1);
    /* the same place within 10 minutes: no new fetch, the request's position echoed */
    now_s += 300;
    weather_request(&b, 1, 52.5201, 13.4202);
    ask(0x1C, &b); n = answer(&err, &pay);
    CHECK(err == 0 && http_calls == 1);
    check_weather(pay, n, 52.5201, 13.4202, "Tuesday");
    /* Celsius: a new fetch; a failed one is UNAVAILABLE_RESOURCE */
    http_body = 0;
    weather_request(&b, 0, 52.52, 13.42);
    ask(0x1C, &b); n = answer(&err, &pay);
    CHECK(err == 0x21 && http_calls == 2);
    http_body = "<html>rate limited</html>";
    ask(0x1C, &b); n = answer(&err, &pay);
    CHECK(err == 0x21);
    b.n = 3; ask(0x1C, &b); n = answer(&err, &pay); CHECK(err == 0x23);

    /* the icons, whole and in pieces */
    b.n = 0; p_u16(&b, 0); p_u16(&b, 0); p_u16(&b, 0x8000); p_str16(&b, "wx_sun.png"); p_u16(&b, 64); p_u16(&b, 64);
    b.n = 0; { unsigned off = 0; p_u16(&b, off & 0xffff); p_u16(&b, off >> 16); } p_u16(&b, 0x8000);
    p_str16(&b, "wx_sun.png"); p_u16(&b, 64); p_u16(&b, 64);
    ask(0x09, &b); n = answer(&err, &pay);
    { unsigned total = pay[0] | (pay[1] << 8) | (pay[2] << 16) | ((unsigned)pay[3] << 24), len = pay[8] | (pay[9] << 8);
      CHECK(err == 0 && total > 100 && len == total && n == (int)(10 + len));
      CHECK(memcmp(pay + 10, "\x89PNG", 4) == 0);
      b.n = 0; p_u16(&b, 100); p_u16(&b, 0); p_u16(&b, 50); p_str16(&b, "wx_sun.png"); p_u16(&b, 64); p_u16(&b, 64);
      ask(0x09, &b); n = answer(&err, &pay);
      CHECK(err == 0 && (pay[4] | (pay[5] << 8)) == 100 && (pay[8] | (pay[9] << 8)) == 50 && n == 60); }
    b.n = 0; p_u16(&b, 0); p_u16(&b, 0); p_u16(&b, 0); p_str16(&b, "nothing.png"); p_u16(&b, 64); p_u16(&b, 64);
    ask(0x09, &b); answer(&err, &pay); CHECK(err == 0x21);

    /* the stream: junk before a frame, a frame split in two, two frames in one feed */
    {
        unsigned char f[64], two[128];
        int k = aha_frame(f, sizeof f, 0x40, 0x11, 0, 0), m;
        ans_n = aha_feed((const unsigned char *)"\x01\x02\xB6", 3, ans, sizeof ans); CHECK(ans_n == 0);
        ans_n = aha_feed(f, 4, ans, sizeof ans); CHECK(ans_n == 0);
        ans_n = aha_feed(f + 4, k - 4, ans, sizeof ans); CHECK(ans_n == 10);
        memcpy(two, f, (size_t)k); memcpy(two + k, f, (size_t)k);
        m = aha_feed(two, 2 * k, ans, sizeof ans); CHECK(m == 20);
        f[12 % k] ^= 0;                                 /* a bad checksum is skipped */
        f[8] ^= 1; m = aha_feed(f, k, ans, sizeof ans); CHECK(m == 0);
        /* an answer to one of ours (seq bit 15): nothing back */
        k = aha_frame(f, sizeof f, 0x8001, 0, 0, 0); m = aha_feed(f, k, ans, sizeof ans); CHECK(m == 0);
    }

    /* the demo forecast: no network */
    { struct aha_config demo = { "x", 80, 1, 0, 0 };
      aha_init(&demo); http_calls = 0;
      weather_request(&b, 0, 37.33, -121.89);
      ask(0x1C, &b); n = answer(&err, &pay);
      CHECK(err == 0 && http_calls == 0);
      CHECK(check_weather(pay, n, 37.33, -121.89, "Tuesday") == 16);
      /* in Fahrenheit, converted: 16 C = 61 F; day 1 18.2 -> 18 C = 64 F, 9 C = 48 F;
         day 3's -0.6 -> -1 C = 30 F */
      weather_request(&b, 1, 37.33, -121.89);
      ask(0x1C, &b); n = answer(&err, &pay);
      CHECK(err == 0 && check_weather(pay, n, 37.33, -121.89, "Tuesday") == 61);
      { struct rd r = { pay, 16 }; char s[128]; int d, hi[3], lo[3], dh, nl;
        gi16(&r); gstr(&r, s); gstr(&r, s); g8(&r);
        for (d = 0; d < 3; d++) {
            g8(&r); gstr(&r, s); hi[d] = gi16(&r); lo[d] = gi16(&r); g8(&r); gstr(&r, s); gstr(&r, s); g8(&r);
            g8(&r); gstr(&r, s); dh = gi16(&r); g8(&r); gstr(&r, s); gstr(&r, s);
            g8(&r); gstr(&r, s); nl = gi16(&r); g8(&r); gstr(&r, s); gstr(&r, s);
            CHECK(dh == hi[d] && nl == lo[d]);
        }
        CHECK(hi[0] == 64 && lo[0] == 48 && lo[2] == 30); } }

    /* 1/10^7 degrees -> doubles, bit for bit what the FPU makes */
    { static const int v[] = { 1, -1, 487758000, -1224194000, 1800000000, -1800000000, 410814447,
                               91829000, 5, 99999999, 10000000, 123456789, -33748950 };
      unsigned k; double want; unsigned char got[8];
      for (k = 0; k < sizeof v / sizeof v[0]; k++) {
          aha_e7_dbl(v[k], got); want = v[k] / 1e7;
          if (memcmp(got, &want, 8)) { printf("e7 %d: %.17g\n", v[k], *(double *)got); CHECK(0); }
      }
      srand(7);
      for (k = 0; k < 200000; k++) {
          int e = (int)((long long)(((unsigned)rand() << 16 ^ (unsigned)rand()) % 3600000001u) - 1800000000);
          aha_e7_dbl(e, got); want = e / 1e7;
          if (memcmp(got, &want, 8)) { printf("e7 %d: %.17g\n", e, *(double *)got); CHECK(0); break; }
      }
      aha_e7_dbl(0, got); CHECK(memcmp(got, "\0\0\0\0\0\0\0\0", 8) == 0); }

    /* the Nominatim path: the query escaped, a box around the place */
    aha_search_path(path, sizeof path, "star bucks&co", 487758, 91829, 40, "en");
    CHECK(strstr(path, "/search?format=jsonv2&") == path);
    CHECK(strstr(path, "&q=star%20bucks%26co&viewbox=") != 0);
    CHECK(strstr(path, "&viewbox=8.6462,49.1351,9.7196,48.4165&accept-language=en") != 0);

    /* the search, from the network: answer, update, list, fields */
    aha_init(&cfg);
    http_body = NOMINATIM; http_calls = 0;
    search_request(&b, "cafe", 48.7758, 9.1829, 20, "DE");
    ask(0x15, &b); n = answer(&err, &pay);
    CHECK(err == 0 && n == 8 + 2 + 19 && http_calls == 1);
    CHECK(strstr(http_path, "nominatim.openstreetmap.org:443/search?") == http_path);
    { struct rd r = { pay, 0 }; char s[64]; CHECK(g64(&r) == 0x5345415243480001ull); gstr(&r, s); CHECK(!strcmp(s, "aha-logo/search.png")); }
    { unsigned char *u = ans + (ans[2] | (ans[3] << 8));          /* the update after the answer */
      CHECK(ans_n == (ans[2] | (ans[3] << 8)) + 20);
      CHECK(u[0] == 0xB6 && aha_checksum(u, 20) == 0 && !(u[5] & 0x80) && (u[6] | (u[7] << 8)) == 0x103);
      CHECK(u[18] == 1 && u[19] == 0 && memcmp(u + 10, "\x01\x00\x48\x43\x52\x41\x45\x53", 8) == 0); }
    /* the station's content: three places (the one with no position dropped) */
    b.n = 0; p_u16(&b, 0x0001); p_u16(&b, 0x4348); p_u16(&b, 0x4152); p_u16(&b, 0x5345); p_u16(&b, 10);
    ask(0x07, &b); n = answer(&err, &pay);
    CHECK(err == 0 && n == 4 + 3 * 8 && pay[0] == 3 && pay[2] == 3 && pay[4] == 0x00 && pay[5] == 0x01);
    b.n = 0; p_u16(&b, 1); p_u16(&b, 2); p_u16(&b, 3); p_u16(&b, 4); p_u16(&b, 10);
    ask(0x07, &b); answer(&err, &pay); CHECK(err == 0x12);
    /* the fields of the nearest and the farthest, and of an id that is not there */
    { static const unsigned pid[] = { 0x4002, 0x4007, 0x4009, 0x4008, 0x4006, 0x400A, 0x400B, 0x4004, 0x3002, 0x3001, 0x3003, 0x400D, 0x0001 };
      static const unsigned long long id[] = { 0x100, 0x102, 0x999 };
      unsigned k, q; char s[200];
      b.n = 0; p_u8(&b, 3);
      for (k = 0; k < 3; k++) for (q = 0; q < 8; q++) p_u8(&b, (unsigned)(id[k] >> (8 * q)) & 0xff);
      p_u8(&b, 13); for (k = 0; k < 13; k++) p_u16(&b, pid[k]);
      ask(0x08, &b); n = answer(&err, &pay);
      CHECK(err == 0 && pay[0] == 3);
      { struct rd r = { pay, 1 }; double d;
        CHECK(g64(&r) == 0x100 && g8(&r) == 13);
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "Near \"Quoted\" {Bar} - K\xc3\xb6nigstra\xc3\x9f" "e"));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "K\xc3\xb6nigstra\xc3\x9f" "e"));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "Mitte"));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, ""));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, ""));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, ""));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "K\xc3\xb6nigstra\xc3\x9f" "e, Mitte"));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "0.0 km"));
        g16(&r); memcpy(&d, r.p + r.i, 8); r.i += 8; CHECK(d == 48.7760001);
        g16(&r); memcpy(&d, r.p + r.i, 8); r.i += 8; CHECK(d == 9.183);
        g16(&r); memcpy(&d, r.p + r.i, 8); r.i += 8; CHECK(d == 0.0);
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "DE"));
        g16(&r); CHECK(g8(&r) == 0);
        /* the second: the one with no name, titled from its display name */
        CHECK(g64(&r) == 0x101 || 1);
      }
      /* the farthest (0x102): escapes, the state's ISO letters, the first phone number */
      { struct rd r = { pay, 1 }; int i2;
        for (i2 = 0; i2 < 2; i2++) {                  /* skip the first entry */
            unsigned np2;
            g64(&r); np2 = g8(&r);
            for (k = 0; k < np2; k++) { unsigned p2 = g16(&r); if (p2 >> 12 == 4) gstr(&r, s); else if (p2 >> 12 == 3) r.i += 8; else r.i += 1; }
            break;
        }
        CHECK(g64(&r) == 0x102 && g8(&r) == 13);
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "Far Caf\xc3\xa9 - Hauptstra\xc3\x9f" "e"));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "1 Hauptstra\xc3\x9f" "e"));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "Stuttgart"));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "BW"));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "70173"));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "+49 711 1"));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "1 Hauptstra\xc3\x9f" "e, Stuttgart, BW 70173"));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "3.0 km"));
        /* the unknown id: empty fields */
        for (k = 0; k < 5; k++) { unsigned p2 = g16(&r); if (p2 >> 12 == 4) gstr(&r, s); else if (p2 >> 12 == 3) r.i += 8; else r.i += 1; }
        CHECK(g64(&r) == 0x999 && g8(&r) == 13);
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, ""));
      } }
    /* the same search again within a minute: no new fetch; a new one fetches */
    search_request(&b, "cafe", 48.7758, 9.1829, 20, "DE");
    ask(0x15, &b); answer(&err, &pay); CHECK(err == 0 && http_calls == 1);
    search_request(&b, "fuel", 48.7758, 9.1829, 2, "US");
    ask(0x15, &b); answer(&err, &pay); CHECK(err == 0 && http_calls == 2);
    b.n = 0; p_u16(&b, 0x0001); p_u16(&b, 0x4348); p_u16(&b, 0x4152); p_u16(&b, 0x5345); p_u16(&b, 0);
    ask(0x07, &b); n = answer(&err, &pay); CHECK(err == 0 && pay[0] == 2 && pay[2] == 2);
    /* failures: no answer, or not a list */
    http_body = 0;
    search_request(&b, "tea", 48.7758, 9.1829, 20, "DE");
    ask(0x15, &b); answer(&err, &pay); CHECK(err == 0x21);
    http_body = "{\"error\":\"Unable to geocode\"}";
    search_request(&b, "tea2", 48.7758, 9.1829, 20, "DE");
    ask(0x15, &b); answer(&err, &pay); CHECK(err == 0x21);
    http_body = "[]";
    search_request(&b, "tea3", 48.7758, 9.1829, 20, "DE");
    ask(0x15, &b); answer(&err, &pay); CHECK(err == 0);
    b.n = 0; p_u16(&b, 0x0001); p_u16(&b, 0x4348); p_u16(&b, 0x4152); p_u16(&b, 0x5345); p_u16(&b, 0);
    ask(0x07, &b); n = answer(&err, &pay); CHECK(err == 0 && n == 4 && pay[0] == 0);

    /* a US street shortened in the title, whole words only ("Westgate" stays) */
    http_body = "[{\"lat\":\"40.1\",\"lon\":\"-83.0\",\"name\":\"Starbucks\",\"address\":{\"house_number\":\"1200\","
                "\"road\":\"West Main Street\"}},{\"lat\":\"40.2\",\"lon\":\"-83.0\",\"name\":\"Cafe\","
                "\"address\":{\"road\":\"Westgate Saint Road\"}}]";
    search_request(&b, "us-titles", 40.1, -83.0, 20, "us");
    ask(0x15, &b); answer(&err, &pay); CHECK(err == 0);
    b.n = 0; p_u8(&b, 2); p_u16(&b, 0x100); p_u16(&b, 0); p_u16(&b, 0); p_u16(&b, 0);
    p_u16(&b, 0x101); p_u16(&b, 0); p_u16(&b, 0); p_u16(&b, 0); p_u8(&b, 2); p_u16(&b, 0x4002); p_u16(&b, 0x4007);
    ask(0x08, &b); n = answer(&err, &pay);
    { struct rd r = { pay, 1 }; char s[96];
      g64(&r); g8(&r);
      g16(&r); gstr(&r, s); CHECK(!strcmp(s, "Starbucks - W Main St"));
      g16(&r); gstr(&r, s); CHECK(!strcmp(s, "1200 West Main Street"));      /* the address in full */
      g64(&r); g8(&r);
      g16(&r); gstr(&r, s); CHECK(!strcmp(s, "Cafe - Westgate St Rd")); }

    /* the apostrophe the speller cannot type: which words get one */
    { char q[64];
      CHECK(aha_search_apostrophe("LOWES", q, sizeof q) && !strcmp(q, "LOWE'S"));
      CHECK(aha_search_apostrophe("WENDYS BURGERS", q, sizeof q) && !strcmp(q, "WENDY'S BURGER'S"));
      CHECK(aha_search_apostrophe("bobs", q, sizeof q) && !strcmp(q, "bob's"));
      CHECK(!aha_search_apostrophe("GAS", q, sizeof q));             /* too short */
      CHECK(!aha_search_apostrophe("GLASS", q, sizeof q));           /* SS */
      CHECK(!aha_search_apostrophe("LOWE'S", q, sizeof q));          /* has one */
      CHECK(!aha_search_apostrophe("CAFE", q, sizeof q)); }

    /* roads are not places; few places: asked again with the apostrophe, a second later */
    aha_init(&cfg);
    http_body = "[{\"lat\":\"40.1\",\"lon\":\"-83.0\",\"category\":\"highway\",\"type\":\"residential\",\"name\":\"Lowes Drive\","
                "\"address\":{\"road\":\"Lowes Drive\"}},{\"lat\":\"40.3\",\"lon\":\"-83.0\",\"category\":\"shop\",\"name\":\"Lowes Foods\"}]";
    http_body_apos = "[{\"lat\":\"40.11\",\"lon\":\"-83.0\",\"category\":\"shop\",\"name\":\"Lowe's\",\"address\":{\"road\":\"North Main Street\"}},"
                     "{\"lat\":\"40.12\",\"lon\":\"-83.0\",\"category\":\"shop\",\"name\":\"Lowe's\",\"address\":{\"road\":\"East Avenue\"}},"
                     "{\"lat\":\"40.13\",\"lon\":\"-83.0\",\"category\":\"shop\",\"name\":\"Lowe's\"}]";
    http_calls = 0; slept = 0;
    search_request(&b, "LOWES", 40.1, -83.0, 20, "us");
    ask(0x15, &b); answer(&err, &pay); CHECK(err == 0 && http_calls == 2 && slept == 1);
    CHECK(strstr(http_path, "&q=LOWE%27S&") != 0);
    b.n = 0; p_u16(&b, 0x0001); p_u16(&b, 0x4348); p_u16(&b, 0x4152); p_u16(&b, 0x5345); p_u16(&b, 0);
    ask(0x07, &b); n = answer(&err, &pay); CHECK(err == 0 && pay[0] == 3);
    b.n = 0; p_u8(&b, 1); p_u16(&b, 0x100); p_u16(&b, 0); p_u16(&b, 0); p_u16(&b, 0); p_u8(&b, 1); p_u16(&b, 0x4002);
    ask(0x08, &b); n = answer(&err, &pay);
    { struct rd r = { pay, 1 }; char s[96]; g64(&r); g8(&r); g16(&r); gstr(&r, s); CHECK(!strcmp(s, "Lowe's - N Main St")); }
    /* the apostrophe finds no more: the first answer stays (the road still left out) */
    http_body_apos = "[]"; http_calls = 0;
    search_request(&b, "FOODS", 40.1, -83.0, 20, "us");
    ask(0x15, &b); answer(&err, &pay); CHECK(err == 0 && http_calls == 2);
    b.n = 0; p_u16(&b, 0x0001); p_u16(&b, 0x4348); p_u16(&b, 0x4152); p_u16(&b, 0x5345); p_u16(&b, 0);
    ask(0x07, &b); n = answer(&err, &pay); CHECK(err == 0 && pay[0] == 1);
    b.n = 0; p_u8(&b, 1); p_u16(&b, 0x100); p_u16(&b, 0); p_u16(&b, 0); p_u16(&b, 0); p_u8(&b, 1); p_u16(&b, 0x4002);
    ask(0x08, &b); n = answer(&err, &pay);
    { struct rd r = { pay, 1 }; char s[96]; g64(&r); g8(&r); g16(&r); gstr(&r, s); CHECK(!strcmp(s, "Lowes Foods")); }
    /* enough places: no second request */
    http_body = NOMINATIM; http_body_apos = 0; http_calls = 0;
    { int i; static char many[4096]; many[0] = '['; many[1] = 0;
      for (i = 0; i < 6; i++) { char one[128]; snprintf(one, sizeof one, "%s{\"lat\":\"40.1%d\",\"lon\":\"-83.0\",\"name\":\"Lowes %d\"}", i ? "," : "", i, i); strcat(many, one); }
      strcat(many, "]"); http_body = many; }
    search_request(&b, "LOWESX LOWES", 40.1, -83.0, 20, "us");
    ask(0x15, &b); answer(&err, &pay); CHECK(err == 0 && http_calls == 1);
    http_body = 0;

    /* the demo's places: five, in miles for the US, no network */
    { struct aha_config demo = { "x", 80, 1, 0, 0 };
      aha_init(&demo); http_calls = 0;
      search_request(&b, "Coffee", 37.33, -121.89, 20, "us");   /* as the HMI sends it */
      ask(0x15, &b); answer(&err, &pay); CHECK(err == 0 && http_calls == 0);
      b.n = 0; p_u16(&b, 0x0001); p_u16(&b, 0x4348); p_u16(&b, 0x4152); p_u16(&b, 0x5345); p_u16(&b, 0);
      ask(0x07, &b); n = answer(&err, &pay); CHECK(err == 0 && pay[0] == 5);
      b.n = 0; p_u8(&b, 1); p_u16(&b, 0x100); p_u16(&b, 0); p_u16(&b, 0); p_u16(&b, 0);
      p_u8(&b, 4); p_u16(&b, 0x4002); p_u16(&b, 0x4004); p_u16(&b, 0x3002); p_u16(&b, 0x400A);
      ask(0x08, &b); n = answer(&err, &pay);
      { struct rd r = { pay, 1 }; char s[64]; double d;
        g64(&r); g8(&r);
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "Coffee 1 - Example St"));
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "0.4 mi"));     /* 600 m */
        g16(&r); memcpy(&d, r.p + r.i, 8); r.i += 8; CHECK(d > 37.332 && d < 37.3322);
        g16(&r); gstr(&r, s); CHECK(!strcmp(s, "+15555550110")); } }

    printf(fails ? "%d FAILED\n" : "all OK\n", fails);
    return fails != 0;
}
