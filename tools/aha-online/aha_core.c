/* aha_core -- see aha_core.h. */
#include "aha_core.h"
#include "icons.h"

#define MAGIC   0xB6B6
#define HEADER  10
#define REPLY   0x8000

/* requests (the HMI's) */
#define START_PEER_SESSION        0x01
#define VEHICLE_INFO              0x02
#define QUERY_STATION_CONTENT     0x07
#define QUERY_CONTENT_PARAMETERS  0x08
#define QUERY_BINARY_DATA         0x09
#define PERFORM_ACTION            0x11
#define QUERY_LOCAL_SEARCH        0x15
#define QUERY_WEATHER             0x1C

/* error codes (the HMI passes 0-8, 0x11-0x17, 0x21-0x23, 0x31) */
#define NO_ERR                0x00
#define INVALID_OPERATION     0x06
#define INCONSISTENT_LENGTH   0x23
#define UNAVAILABLE_RESOURCE  0x21

#define CHUNK        0x8000             /* QUERY_BINARY_DATA's largest segment */
#define SEGMENT_DAY   2                 /* a forecast day's segments, as the HMI picks them */
#define SEGMENT_NIGHT 4
#define WX_DAYS       3                 /* the details page wants exactly three */
#define MAX_REQUEST   2048              /* the longest frame taken from the HMI */
#define WX_CACHE_S    600               /* an answer is reused this long for the same place */

static struct aha_config g_cfg;
static u8 g_rx[4096];
static int g_rxn;
static int g_session;
static unsigned g_frames;

/* -- small helpers (no libc) ------------------------------------------------------------- */
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void mcopy(u8 *d, const void *s, int n) { const u8 *p = s; while (n-- > 0) *d++ = *p++; }
static int meq(const char *a, const char *b, int n) { while (n-- > 0) if (*a++ != *b++) return 0; return 1; }

/* a line for the log, built from pieces */
static char g_line[160];
static int g_ll;
static void l_s(const char *s) { while (*s && g_ll < (int)sizeof g_line - 1) g_line[g_ll++] = *s++; }
static void l_i(int v)
{
    char b[12]; int i = 11; unsigned u = v < 0 ? (unsigned)-v : (unsigned)v;
    b[i] = 0;
    do { b[--i] = (char)('0' + u % 10); u /= 10; } while (u);
    if (v < 0) b[--i] = '-';
    l_s(b + i);
}
static void l_e4(int v)                 /* 1/10000 degrees as d.dddd */
{
    unsigned u = v < 0 ? (unsigned)-v : (unsigned)v, f = u % 10000;
    if (v < 0) l_s("-");
    l_i((int)(u / 10000)); l_s(".");
    { char c[5] = { (char)('0' + f / 1000), (char)('0' + f / 100 % 10), (char)('0' + f / 10 % 10),
                    (char)('0' + f % 10), 0 }; l_s(c); }
}
static void l_start(void) { g_ll = 0; }
static void l_end(void) { g_line[g_ll] = 0; aha_plat_log(g_line); }

/* -- frames ---------------------------------------------------------------------------------- */
u16 aha_checksum(const u8 *f, int n)
{
    u32 total = 0;
    int i;
    for (i = 0; i + 1 < n; i += 2) total += (u32)f[i] | ((u32)f[i + 1] << 8);
    if (n & 1) total += f[n - 1];
    return (u16)(0u - total);
}

int aha_frame(u8 *out, int cap, u16 seq, u16 word6, const u8 *payload, int plen)
{
    int n = HEADER + plen;
    u16 c;
    if (n > cap || n > 0xFFFF) return -1;
    out[0] = 0xB6; out[1] = 0xB6;
    out[2] = (u8)n; out[3] = (u8)(n >> 8);
    out[4] = (u8)seq; out[5] = (u8)(seq >> 8);
    out[6] = (u8)word6; out[7] = (u8)(word6 >> 8);
    out[8] = 0; out[9] = 0;
    mcopy(out + HEADER, payload, plen);
    c = aha_checksum(out, n);
    out[8] = (u8)c; out[9] = (u8)(c >> 8);
    return n;
}

/* -- a payload writer ------------------------------------------------------------------------ */
struct w { u8 *p; int n, cap, bad; };
static void w_u8(struct w *w, unsigned v) { if (w->n < w->cap) w->p[w->n++] = (u8)v; else w->bad = 1; }
static void w_u16(struct w *w, unsigned v) { w_u8(w, v & 0xff); w_u8(w, (v >> 8) & 0xff); }
static void w_u32(struct w *w, u32 v) { w_u16(w, v & 0xffff); w_u16(w, v >> 16); }
static void w_raw(struct w *w, const u8 *p, int n) { while (n-- > 0) w_u8(w, *p++); }
static void w_str16(struct w *w, const char *s) { int n = slen(s); w_u16(w, (unsigned)n); w_raw(w, (const u8 *)s, n); }

/* -- a payload reader ------------------------------------------------------------------------ */
struct r { const u8 *p; int n, i, bad; };
static unsigned r_u8(struct r *r) { if (r->i < r->n) return r->p[r->i++]; r->bad = 1; return 0; }
static unsigned r_u16(struct r *r) { unsigned a = r_u8(r); return a | (r_u8(r) << 8); }
static u32 r_u32(struct r *r) { u32 a = r_u16(r); return a | ((u32)r_u16(r) << 16); }
static const u8 *r_take(struct r *r, int n) { const u8 *p = r->p + r->i; if (r->i + n > r->n) { r->bad = 1; return 0; } r->i += n; return p; }
/* a str8 or str16 copied (cut to cap-1, NUL-ended) */
static void r_str(struct r *r, int wide, char *out, int cap)
{
    int n = wide ? (int)r_u16(r) : (int)r_u8(r), i;
    const u8 *p = r_take(r, n);
    for (i = 0; p && i < n && i < cap - 1; i++) out[i] = (char)p[i];
    out[cap > 0 ? (i < cap ? i : cap - 1) : 0] = 0;
}

/* -- doubles without the FPU ------------------------------------------------------------------ */
int aha_dbl_e4(const u8 *p)
{
    u32 lo = (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
    u32 hi = (u32)p[4] | ((u32)p[5] << 8) | ((u32)p[6] << 16) | ((u32)p[7] << 24);
    int exp = (int)((hi >> 20) & 0x7ff), s;
    u32 m, v;
    if (exp == 0 || exp >= 1034) return 0;          /* zero, tiny, or >= 2048: not a position */
    hi = (hi & 0xfffff) | 0x100000;                 /* the 53-bit mantissa is hi:lo */
    /* value = mantissa * 2^(exp-1075); keep mantissa >> (1061-exp) (< 2^22), so that
       value * 10000 = kept * 10000 / 2^14 = kept * 625 / 2^10 stays in 32 bits */
    s = 1061 - exp;                                 /* >= 28 here */
    if (s >= 64) return 0;
    if (s >= 32) m = hi >> (s - 32);
    else m = (lo >> s) | (hi << (32 - s));
    v = (m * 625u + 512u) >> 10;
    return (p[7] & 0x80) ? -(int)v : (int)v;
}

/* -- Open-Meteo ------------------------------------------------------------------------------ */
static void s_add(char *out, int cap, int *n, const char *s) { while (*s && *n < cap - 1) out[(*n)++] = *s++; out[*n] = 0; }
static void s_e4(char *out, int cap, int *n, int v)
{
    char b[24]; int i = 0;
    unsigned u = v < 0 ? (unsigned)-v : (unsigned)v, ip = u / 10000, f = u % 10000;
    char d[12]; int j = 0;
    if (v < 0) b[i++] = '-';
    do { d[j++] = (char)('0' + ip % 10); ip /= 10; } while (ip);
    while (j) b[i++] = d[--j];
    b[i++] = '.';
    b[i++] = (char)('0' + f / 1000); b[i++] = (char)('0' + f / 100 % 10);
    b[i++] = (char)('0' + f / 10 % 10); b[i++] = (char)('0' + f % 10);
    b[i] = 0;
    s_add(out, cap, n, b);
}

int aha_weather_path(char *out, int cap, int lat_e4, int lon_e4, int fahrenheit)
{
    int n = 0;
    out[0] = 0;
    s_add(out, cap, &n, "/v1/forecast?latitude=");
    s_e4(out, cap, &n, lat_e4);
    s_add(out, cap, &n, "&longitude=");
    s_e4(out, cap, &n, lon_e4);
    s_add(out, cap, &n, "&current=temperature_2m,weather_code,is_day"
                        "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
                        "&timezone=auto&forecast_days=3&temperature_unit=");
    s_add(out, cap, &n, fahrenheit ? "fahrenheit" : "celsius");
    return n;
}

/* where `key` (with its quotes and colon, e.g. "\"current\":{") starts in j[from..n), or -1 */
static int j_find(const char *j, int n, int from, const char *key)
{
    int k = slen(key), i;
    for (i = from; i + k <= n; i++) if (meq(j + i, key, k)) return i + k;
    return -1;
}

/* a JSON number at j[*i] -> rounded to a whole number; 0 and *ok = 0 for null or no number */
static int j_num(const char *j, int n, int *i, int *ok)
{
    int neg = 0, v = 0, tenth = 0, digits = 0;
    while (*i < n && (j[*i] == ' ')) (*i)++;
    if (*i < n && j[*i] == '-') { neg = 1; (*i)++; }
    while (*i < n && j[*i] >= '0' && j[*i] <= '9') { if (v < 100000) v = v * 10 + (j[*i] - '0'); (*i)++; digits++; }
    if (*i < n && j[*i] == '.') {
        (*i)++;
        if (*i < n && j[*i] >= '0' && j[*i] <= '9') tenth = j[*i] - '0';
        while (*i < n && j[*i] >= '0' && j[*i] <= '9') (*i)++;
    }
    *ok = digits > 0;
    if (!digits) {                                   /* null (or junk): skip the word */
        while (*i < n && j[*i] != ',' && j[*i] != ']' && j[*i] != '}') (*i)++;
        return 0;
    }
    if (tenth >= 5) v++;                             /* half away from zero */
    return neg ? -v : v;
}

/* the k-th number of the array that follows `key` (searched from `from`) */
static int j_arr_num(const char *j, int n, int from, const char *key, int k, int *ok)
{
    int i = j_find(j, n, from, key), v = 0;
    *ok = 0;
    if (i < 0) return 0;
    for (;;) {
        v = j_num(j, n, &i, ok);
        if (k-- == 0) return v;
        while (i < n && j[i] == ' ') i++;
        if (i >= n || j[i] != ',') { *ok = 0; return 0; }
        i++;
    }
}

/* the k-th "YYYY-MM-DD" of the array after `key` -> year, month, day; 0 if not there */
static int j_arr_date(const char *j, int n, int from, const char *key, int k, int *y, int *m, int *d)
{
    int i = j_find(j, n, from, key), q;
    if (i < 0) return 0;
    for (q = 0; i < n; i++) {
        if (j[i] == ']') return 0;
        if (j[i] != '"') continue;
        if (q++ / 2 == k && (q & 1)) {               /* the opening quote of the k-th string */
            const char *s = j + i + 1;
            if (i + 11 > n || s[4] != '-' || s[7] != '-') return 0;
            *y = (s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + (s[3] - '0');
            *m = (s[5] - '0') * 10 + (s[6] - '0');
            *d = (s[8] - '0') * 10 + (s[9] - '0');
            return *m >= 1 && *m <= 12 && *d >= 1 && *d <= 31;
        }
    }
    return 0;
}

static const char *const DAYS[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static int weekday(int y, int m, int d)              /* Sakamoto: 0 = Sunday */
{
    static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (m < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

static const char *wmo_desc(int c)
{
    switch (c) {
    case 0: return "Clear";
    case 1: return "Mostly clear";
    case 2: return "Partly cloudy";
    case 3: return "Overcast";
    case 45: case 48: return "Fog";
    case 51: case 53: case 55: return "Drizzle";
    case 56: case 57: return "Freezing drizzle";
    case 61: return "Light rain";
    case 63: return "Rain";
    case 65: return "Heavy rain";
    case 66: case 67: return "Freezing rain";
    case 71: return "Light snow";
    case 73: return "Snow";
    case 75: return "Heavy snow";
    case 77: return "Snow grains";
    case 80: case 81: return "Rain showers";
    case 82: return "Heavy showers";
    case 85: case 86: return "Snow showers";
    case 95: return "Thunderstorm";
    case 96: case 99: return "Thunderstorm, hail";
    default: return "Cloudy";
    }
}

static const char *wmo_icon(int c, int day)
{
    if (c == 0 || c == 1) return day ? "wx_sun.png" : "wx_moon.png";
    if (c == 2) return day ? "wx_partly.png" : "wx_moon.png";
    if (c == 45 || c == 48) return "wx_fog.png";
    if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return "wx_rain.png";
    if ((c >= 71 && c <= 77) || c == 85 || c == 86) return "wx_snow.png";
    if (c >= 95) return "wx_storm.png";
    return "wx_cloud.png";
}

static int c2f(int c) { int t = c * 9; return (t >= 0 ? t + 2 : t - 2) / 5 + 32; }  /* rounded */

int aha_weather_payload(const char *j, int n, const u8 *lat8, const u8 *lon8, int c_to_f,
                        u8 *out, int cap)
{
    struct w w = { out, 0, cap, 0 };
    int cur = j_find(j, n, 0, "\"current\":{"), daily = j_find(j, n, 0, "\"daily\":{");
    int i, ok, ok2, temp, code, isday, d;
    if (cur < 0 || daily < 0) return -1;
    i = j_find(j, n, cur, "\"temperature_2m\":");
    if (i < 0) return -1;
    temp = j_num(j, n, &i, &ok);
    if (!ok) return -1;
    i = j_find(j, n, cur, "\"weather_code\":");
    code = i < 0 ? 3 : j_num(j, n, &i, &ok);
    i = j_find(j, n, cur, "\"is_day\":");
    isday = i < 0 ? 1 : j_num(j, n, &i, &ok);
    if (c_to_f) temp = c2f(temp);

    w_raw(&w, lat8, 8);
    w_raw(&w, lon8, 8);
    w_u16(&w, (unsigned)(temp & 0xffff));
    w_str16(&w, wmo_desc(code));
    w_str16(&w, wmo_icon(code, isday != 0));
    w_u8(&w, WX_DAYS);
    for (d = 0; d < WX_DAYS; d++) {
        int y, m, dd, dc, hi, lo, pop;
        if (!j_arr_date(j, n, daily, "\"time\":[", d, &y, &m, &dd)) return -1;
        dc = j_arr_num(j, n, daily, "\"weather_code\":[", d, &ok);
        if (!ok) dc = 3;
        hi = j_arr_num(j, n, daily, "\"temperature_2m_max\":[", d, &ok);
        lo = j_arr_num(j, n, daily, "\"temperature_2m_min\":[", d, &ok2);
        if (!ok || !ok2) return -1;
        if (c_to_f) { hi = c2f(hi); lo = c2f(lo); }
        pop = j_arr_num(j, n, daily, "\"precipitation_probability_max\":[", d, &ok);
        if (!ok || pop < 0) pop = 0;
        if (pop > 100) pop = 100;
        w_u8(&w, (unsigned)d);
        w_str16(&w, DAYS[weekday(y, m, dd)]);
        w_u16(&w, (unsigned)(hi & 0xffff));
        w_u16(&w, (unsigned)(lo & 0xffff));
        w_u8(&w, (unsigned)pop);
        w_str16(&w, wmo_desc(dc));
        w_str16(&w, wmo_icon(dc, 1));
        w_u8(&w, 2);                                 /* two segments: day and night */
        w_u8(&w, SEGMENT_DAY);
        w_str16(&w, "Day");
        w_u16(&w, (unsigned)(hi & 0xffff));
        w_u8(&w, (unsigned)pop);
        w_str16(&w, wmo_desc(dc));
        w_str16(&w, wmo_icon(dc, 1));
        w_u8(&w, SEGMENT_NIGHT);
        w_str16(&w, "Night");
        w_u16(&w, (unsigned)(lo & 0xffff));
        w_u8(&w, (unsigned)pop);
        w_str16(&w, wmo_desc(dc));
        w_str16(&w, wmo_icon(dc, 0));
    }
    return w.bad ? -1 : w.n;
}

/* the demo forecast (no network): a canned Open-Meteo answer, through the same parser */
static const char DEMO_JSON[] =
    "{\"latitude\":0,\"longitude\":0,\"current_units\":{\"temperature_2m\":\"C\"},"
    "\"current\":{\"time\":\"2026-12-08T12:00\",\"temperature_2m\":16.4,\"weather_code\":2,\"is_day\":1},"
    "\"daily_units\":{\"time\":\"iso8601\"},"
    "\"daily\":{\"time\":[\"2026-12-08\",\"2026-12-09\",\"2026-12-10\"],\"weather_code\":[2,0,61],"
    "\"temperature_2m_max\":[18.2,21.0,15.4],\"temperature_2m_min\":[9.0,10.1,-0.6],"
    "\"precipitation_probability_max\":[10,0,70]}}";

/* -- handlers --------------------------------------------------------------------------------- */
static u8 g_pay[CHUNK + 64];
static struct { int valid, fahrenheit, lat_e2, lon_e2; unsigned at; int n; u8 p[1536]; } g_wx;

static int answer(u8 *out, int cap, u16 seq, u16 err, const u8 *p, int n)
{
    int k = aha_frame(out, cap, (u16)(seq | REPLY), err, p, n);
    if (k < 0) { l_start(); l_s("answer too big for the send buffer: dropped"); l_end(); return 0; }
    return k;
}

static int on_session(u8 *out, int cap, u16 seq, struct r *r)
{
    char make[32], model[32], serial[8], unit[32];
    struct w w = { g_pay, 0, sizeof g_pay, 0 };
    unsigned version = r_u16(r), flags = r_u16(r);
    r_u16(r);                                        /* the most data per frame */
    r_str(r, 0, make, sizeof make);
    r_str(r, 0, model, sizeof model);
    r_str(r, 0, serial, sizeof serial);
    r_u8(r);
    r_str(r, 0, unit, sizeof unit);
    /* then the model year, the VIN, the mileage and flags: not read, never logged */
    l_start(); l_s("session from "); l_s(make); l_s(" "); l_s(model); l_s(" ("); l_s(unit);
    l_s("), protocol "); l_i((int)version); l_s(", flags "); l_i((int)flags); l_end();
    g_session = 1;
    w_u8(&w, 0);
    w_str16(&w, "aha_online 1.0");
    w_str16(&w, "PCM online");
    w_str16(&w, "1.0");
    w_u8(&w, 0);                                     /* session flags: bit 0 = traffic, not offered */
    return answer(out, cap, seq, NO_ERR, g_pay, w.n);
}

static int on_weather(u8 *out, int cap, u16 seq, struct r *r)
{
    unsigned units = r_u8(r);
    const u8 *lat8, *lon8;
    int lat, lon, f, n, jn;
    static char json[8192];
    static char path[400];
    r_u8(r);
    lat8 = r_take(r, 8); lon8 = r_take(r, 8);
    if (r->bad) return answer(out, cap, seq, INCONSISTENT_LENGTH, 0, 0);
    lat = aha_dbl_e4(lat8); lon = aha_dbl_e4(lon8); f = units != 0;
    l_start(); l_s("weather at "); l_e4(lat); l_s(", "); l_e4(lon); l_s(f ? " in F" : " in C"); l_end();

    if (g_wx.valid && g_wx.fahrenheit == f && g_wx.lat_e2 == lat / 100 && g_wx.lon_e2 == lon / 100
        && aha_plat_now() - g_wx.at < WX_CACHE_S) {
        mcopy(g_wx.p, lat8, 8); mcopy(g_wx.p + 8, lon8, 8);
        return answer(out, cap, seq, NO_ERR, g_wx.p, g_wx.n);
    }
    if (g_cfg.demo) {
        jn = slen(DEMO_JSON);
        mcopy((u8 *)json, DEMO_JSON, jn + 1);
    } else {
        aha_weather_path(path, sizeof path, lat, lon, f);
        jn = aha_plat_http_get(g_cfg.weather_host, g_cfg.weather_port, path, json, sizeof json - 1);
        if (jn < 0) {
            l_start(); l_s("weather: no answer from "); l_s(g_cfg.weather_host); l_end();
            return answer(out, cap, seq, UNAVAILABLE_RESOURCE, 0, 0);
        }
        json[jn] = 0;
    }
    /* the demo's JSON is in Celsius; Open-Meteo answers in the unit the path asked for */
    n = aha_weather_payload(json, jn, lat8, lon8, g_cfg.demo && f, g_wx.p, sizeof g_wx.p);
    if (n < 0) {
        l_start(); l_s("weather: the answer was not a forecast ("); l_i(jn); l_s(" bytes)"); l_end();
        g_wx.valid = 0;
        return answer(out, cap, seq, UNAVAILABLE_RESOURCE, 0, 0);
    }
    g_wx.valid = 1; g_wx.fahrenheit = f; g_wx.lat_e2 = lat / 100; g_wx.lon_e2 = lon / 100;
    g_wx.at = aha_plat_now(); g_wx.n = n;
    return answer(out, cap, seq, NO_ERR, g_wx.p, n);
}

static int on_binary(u8 *out, int cap, u16 seq, struct r *r)
{
    char key[64];
    u32 offset = r_u32(r), size;
    unsigned max = r_u16(r), w, h;
    const struct aha_icon *ic;
    struct w wr = { g_pay, 0, sizeof g_pay, 0 };
    r_str(r, 1, key, sizeof key);
    w = r_u16(r); h = r_u16(r);
    if (r->bad) return answer(out, cap, seq, INCONSISTENT_LENGTH, 0, 0);
    for (ic = aha_icons; ic->key; ic++) if (meq(ic->key, key, slen(ic->key) + 1)) break;
    l_start(); l_s("binary data "); l_s(key); l_s(" "); l_i((int)w); l_s("x"); l_i((int)h);
    l_s(ic->key ? "" : ": none"); l_end();
    if (!ic->key) return answer(out, cap, seq, UNAVAILABLE_RESOURCE, 0, 0);
    size = max && max < CHUNK ? max : CHUNK;
    if (offset > ic->len) offset = ic->len;
    if (size > ic->len - offset) size = ic->len - offset;
    w_u32(&wr, ic->len);
    w_u32(&wr, offset);
    w_u16(&wr, size);
    w_raw(&wr, ic->data + offset, (int)size);
    return answer(out, cap, seq, NO_ERR, g_pay, wr.n);
}

/* -- the POI search ---------------------------------------------------------------------------- */
/* The HMI's online search (NAVI, "Online search"): QUERY_LOCAL_SEARCH names the station the
   results hang on, an update NOTIFY_NEW_CONTENT_AVAILABLE says they are there, then the HMI
   lists them (QUERY_STATION_CONTENT) and asks for their fields (QUERY_CONTENT_PARAMETERS).
   The places come from OpenStreetMap's Nominatim, over HTTPS, in a box around the car, the
   nearest kept. Nominatim's terms: at most one request a second and a User-Agent that says
   who asks (net.c); a search is one request. */
#define INVALID_STATIONID   0x12
#define NOTIFY_NEW_CONTENT  0x103
#define SEARCH_LO 0x43480001u           /* the search's station, 0x5345415243480001 */
#define SEARCH_HI 0x53454152u
#define POI_FETCH  20                   /* asked of Nominatim; the nearest POI_KEEP kept */
#define POI_KEEP   10
#define POI_BOX_KM 40                   /* half the side of the box searched */
#define POI_REUSE_S 60                  /* the same search at the same place: no new fetch */
#define POI_FEW    5                    /* fewer: try the query with an apostrophe too */

#define P_LONGITUDE 0x3001
#define P_LATITUDE  0x3002
#define P_STARS     0x3003
#define P_TITLE     0x4002
#define P_THUMBNAIL 0x4003
#define P_DESCRIPTION 0x4004
#define P_ZIP       0x4006
#define P_ADDRESS   0x4007
#define P_STATE     0x4008
#define P_CITY      0x4009
#define P_PHONE     0x400A
#define P_FORMATTED 0x400B
#define P_ADDRESS2  0x400C
#define P_COUNTRY   0x400D
#define P_LANGUAGE  0x400E
#define P_STARS_IMAGE 0x400F
#define P_PROVIDER  0x4010

struct poi {
    int lat_e7, lon_e7;
    unsigned dist_m;
    char title[80], street[80], city[48], state[32], zip[16], country[8], phone[32];
    char formatted[176], desc[16];
};
static struct poi g_poi[POI_FETCH], g_poi_first[POI_FETCH];
static int g_npoi;
static char g_lang[8];
static u16 g_useq;                      /* the sequence of our own updates */
static struct { int valid, lat_e2, lon_e2; unsigned at; char query[128]; } g_last;

/* cos and 1/cos of whole degrees, x10000 and x1000 (no FPU, no division by a variable) */
static const u16 COS_E4[91] = {
    10000,9998,9994,9986,9976,9962,9945,9925,9903,9877,9848,9816,9781,9744,9703,9659,9613,9563,
    9511,9455,9397,9336,9272,9205,9135,9063,8988,8910,8829,8746,8660,8572,8480,8387,8290,8192,
    8090,7986,7880,7771,7660,7547,7431,7314,7193,7071,6947,6820,6691,6561,6428,6293,6157,6018,
    5878,5736,5592,5446,5299,5150,5000,4848,4695,4540,4384,4226,4067,3907,3746,3584,3420,3256,
    3090,2924,2756,2588,2419,2250,2079,1908,1736,1564,1392,1219,1045,872,698,523,349,175,0 };
static const u16 SEC_E3[91] = {
    1000,1000,1001,1001,1002,1004,1006,1008,1010,1012,1015,1019,1022,1026,1031,1035,1040,1046,
    1051,1058,1064,1071,1079,1086,1095,1103,1113,1122,1133,1143,1155,1167,1179,1192,1206,1221,
    1236,1252,1269,1287,1305,1325,1346,1367,1390,1414,1440,1466,1494,1524,1556,1589,1624,1662,
    1701,1743,1788,1836,1887,1942,2000,2063,2130,2203,2281,2366,2459,2559,2669,2790,2924,3072,
    3236,3420,3628,3864,4134,4445,4810,5241,5759,6392,7185,8206,9567,11474,14336,19107,20000,
    20000,20000 };
static int deg_of_e7(int e7) { unsigned d = (unsigned)(e7 < 0 ? -e7 : e7) / 10000000u; return d > 90 ? 90 : (int)d; }

static u32 isqrt(u32 x)
{
    u32 r = 0, b = 1u << 30;
    while (b > x) b >>= 2;
    while (b) {
        if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1;
        b >>= 2;
    }
    return r;
}

/* 1/10^7 degrees -> an IEEE 754 double (8 bytes, little-endian), correctly rounded: the
   integer part's bits, then the fraction's by doubling the remainder, 54 in all */
void aha_e7_dbl(int e7, u8 *out)
{
    u32 u = e7 < 0 ? 0u - (u32)e7 : (u32)e7, ip = u / 10000000u, rem = u % 10000000u;
    u32 hi = 0, lo = 0, top;
    int e = 0, bits = 0, k;
    for (k = 0; k < 8; k++) out[k] = 0;
    if (!u) return;
#define PUSH(b) do { hi = (hi << 1) | (lo >> 31); lo = (lo << 1) | (b); bits++; } while (0)
    if (ip) {
        for (k = 31; !((ip >> k) & 1); k--) ;
        e = k;
        for (; k >= 0; k--) PUSH((ip >> k) & 1);
    }
    while (bits < 54) {
        u32 b;
        rem <<= 1;
        b = rem >= 10000000u;
        if (b) rem -= 10000000u;
        if (!bits) { e--; if (!b) continue; }
        PUSH(b);
    }
#undef PUSH
    k = (int)(lo & 1);                               /* the rounding bit */
    lo = (lo >> 1) | (hi << 31); hi >>= 1;           /* the 53-bit mantissa */
    if (k && (rem || (lo & 1))) { lo++; if (!lo) hi++; }
    if (hi >> 21) { lo = (lo >> 1) | (hi << 31); hi >>= 1; e++; }
    top = (e7 < 0 ? 0x80000000u : 0) | ((u32)(e + 1023) << 20) | (hi & 0xfffff);
    for (k = 0; k < 4; k++) { out[k] = (u8)(lo >> (8 * k)); out[4 + k] = (u8)(top >> (8 * k)); }
}

/* the index just past the object or array that starts at j[i] */
static int j_close(const char *j, int n, int i)
{
    int depth = 0, str = 0;
    for (; i < n; i++) {
        char c = j[i];
        if (str) { if (c == '\\') i++; else if (c == '"') str = 0; }
        else if (c == '"') str = 1;
        else if (c == '{' || c == '[') depth++;
        else if ((c == '}' || c == ']') && --depth == 0) return i + 1;
    }
    return n;
}

/* the string after `key` (with its opening quote, e.g. "\"name\":\"") in j[from..n),
   unescaped, as UTF-8, cut at a whole character; its length, 0 if not there */
static int j_str(const char *j, int n, int from, const char *key, char *out, int cap)
{
    int i = j_find(j, n, from, key), k = 0, cut = 0;
    out[0] = 0;
    if (i < 0) return 0;
    while (i < n && j[i] != '"') {
        unsigned c = (u8)j[i++];
        if (c == '\\' && i < n) {
            c = (u8)j[i++];
            if (c == 'n' || c == 't' || c == 'r' || c == 'b' || c == 'f') c = ' ';
            else if (c == 'u') {
                int h;
                for (c = 0, h = 0; h < 4 && i < n; h++, i++) {
                    char x = j[i];
                    c = c * 16 + (unsigned)(x >= 'a' ? x - 'a' + 10 : x >= 'A' ? x - 'A' + 10 : x - '0');
                }
                if (c >= 0xD800 && c < 0xE000) c = '?';  /* a surrogate pair: not kept */
                if (c >= 0x800) {
                    if (k + 3 < cap) { out[k++] = (char)(0xE0 | (c >> 12)); out[k++] = (char)(0x80 | ((c >> 6) & 0x3f)); out[k++] = (char)(0x80 | (c & 0x3f)); }
                    else cut = 1;
                    continue;
                }
                if (c >= 0x80) {
                    if (k + 2 < cap) { out[k++] = (char)(0xC0 | (c >> 6)); out[k++] = (char)(0x80 | (c & 0x3f)); }
                    else cut = 1;
                    continue;
                }
            }
        }
        if (k < cap - 1) out[k++] = (char)c; else cut = 1;
    }
    if (cut) {                                       /* no half a character at the end */
        int e = k;
        while (e > 0 && ((u8)out[e - 1] & 0xC0) == 0x80) e--;
        if (e > 0 && (u8)out[e - 1] >= 0xC0) {
            unsigned lead = (u8)out[e - 1];
            int want = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
            if (k - (e - 1) < want) k = e - 1;
        }
    }
    out[k] = 0;
    return k;
}

/* "48.7758459" (the string after `key`) -> 1/10^7 degrees; *ok = 0 if not there */
static int j_e7(const char *j, int n, int from, const char *key, int *ok)
{
    int i = j_find(j, n, from, key), neg = 0;
    u32 v = 0, scale = 1000000;
    *ok = 0;
    if (i < 0) return 0;
    if (i < n && j[i] == '-') { neg = 1; i++; }
    while (i < n && j[i] >= '0' && j[i] <= '9') {
        v = v * 10 + (u32)(j[i++] - '0');
        if (v > 180) return 0;
        *ok = 1;
    }
    v *= 10000000u;
    if (i < n && j[i] == '.')
        for (i++; i < n && j[i] >= '0' && j[i] <= '9'; i++) {
            if (scale) { v += (u32)(j[i] - '0') * scale; scale /= 10; }
            else { if (j[i] >= '5') v++; break; }
        }
    return neg ? -(int)v : (int)v;
}

static void s_e7(char *out, int cap, int *n, int v)      /* 1/10^7 degrees as d.ddddddd */
{
    char b[24], d[12];
    int i = 0, j = 0, k;
    u32 u = v < 0 ? 0u - (u32)v : (u32)v, ip = u / 10000000u, f = u % 10000000u;
    if (v < 0) b[i++] = '-';
    do { d[j++] = (char)('0' + ip % 10); ip /= 10; } while (ip);
    while (j) b[i++] = d[--j];
    b[i++] = '.';
    for (k = 6; k >= 0; k--) { b[i + k] = (char)('0' + f % 10); f /= 10; }
    b[i + 7] = 0;
    s_add(out, cap, n, b);
}

static void s_cat(char *d, int cap, const char *s) { int n = slen(d); s_add(d, cap, &n, s); }

/* a road's name shortened as US signs write it ("West Main Street" -> "W Main St"),
   whole words only; other names unchanged */
static void short_road(const char *r, char *out, int cap)
{
    static const char *const W[] = {
        "West", "W", "East", "E", "North", "N", "South", "S", "Northwest", "NW", "Northeast", "NE",
        "Southwest", "SW", "Southeast", "SE", "Street", "St", "Road", "Rd", "Avenue", "Ave",
        "Boulevard", "Blvd", "Drive", "Dr", "Lane", "Ln", "Court", "Ct", "Parkway", "Pkwy",
        "Highway", "Hwy", "Place", "Pl", "Circle", "Cir", "Terrace", "Ter", "Trail", "Trl",
        "Square", "Sq", "Turnpike", "Tpke", "Expressway", "Expy", "Freeway", "Fwy", "Mount", "Mt",
        "Saint", "St", 0 };
    int n = 0;
    out[0] = 0;
    while (*r) {
        char w[48];
        int k = 0, i;
        const char *put = w;
        while (*r == ' ') r++;
        while (*r && *r != ' ' && k < (int)sizeof w - 1) w[k++] = *r++;
        while (*r && *r != ' ') r++;
        w[k] = 0;
        if (!k) break;
        for (i = 0; W[i]; i += 2) if (meq(W[i], w, k + 1)) { put = W[i + 1]; break; }
        if (n) s_add(out, cap, &n, " ");
        s_add(out, cap, &n, put);
    }
}

/* one Nominatim (format=jsonv2, addressdetails, extratags) result, j[a..b) -> p; 0 if no position */
static int poi_of(const char *j, int b, int a, struct poi *p, int lat_e7, int lon_e7, int miles)
{
    static const char *const CITY[] = { "\"city\":\"", "\"town\":\"", "\"village\":\"", "\"hamlet\":\"",
                                        "\"suburb\":\"", "\"county\":\"", 0 };
    char num[24], road[64], iso[16], sr[64];
    int ok1, ok2, ad, ae, k, named;
    int dy, dx;
    u32 d_e4, m;
    p->lat_e7 = j_e7(j, b, a, "\"lat\":\"", &ok1);
    p->lon_e7 = j_e7(j, b, a, "\"lon\":\"", &ok2);
    if (!ok1 || !ok2) return 0;
    ad = j_find(j, b, a, "\"address\":{");
    if (ad < 0) ad = ae = a; else ae = j_close(j, b, ad - 1);
    named = j_str(j, b, a, "\"name\":\"", p->title, sizeof p->title) > 0;
    if (!named) {
        j_str(j, b, a, "\"display_name\":\"", p->title, sizeof p->title);
        for (k = 0; p->title[k]; k++) if (p->title[k] == ',') { p->title[k] = 0; break; }
    }
    j_str(j, ae, ad, "\"house_number\":\"", num, sizeof num);
    j_str(j, ae, ad, "\"road\":\"", road, sizeof road);
    p->street[0] = 0;
    if (num[0]) { s_cat(p->street, sizeof p->street, num); if (road[0]) s_cat(p->street, sizeof p->street, " "); }
    s_cat(p->street, sizeof p->street, road);
    /* the list shows only the title: a chain's branches told apart by their street
       ("Starbucks - W Main St"); a place titled from its address has it already */
    if (named && road[0]) {
        short_road(road, sr, sizeof sr);
        s_cat(p->title, sizeof p->title, " - ");
        s_cat(p->title, sizeof p->title, sr);
    }
    p->city[0] = 0;
    for (k = 0; CITY[k] && !j_str(j, ae, ad, CITY[k], p->city, sizeof p->city); k++) ;
    /* a US state as its two letters (ISO 3166-2 "US-OH"), as addresses are written there */
    if (j_str(j, ae, ad, "\"ISO3166-2-lvl4\":\"", iso, sizeof iso) && iso[2] == '-' && slen(iso) <= 6) {
        p->state[0] = 0; s_cat(p->state, sizeof p->state, iso + 3);
    } else j_str(j, ae, ad, "\"state\":\"", p->state, sizeof p->state);
    j_str(j, ae, ad, "\"postcode\":\"", p->zip, sizeof p->zip);
    j_str(j, ae, ad, "\"country_code\":\"", p->country, sizeof p->country);
    for (k = 0; p->country[k]; k++) if (p->country[k] >= 'a' && p->country[k] <= 'z') p->country[k] -= 32;
    if (!j_str(j, b, a, "\"phone\":\"", p->phone, sizeof p->phone))
        j_str(j, b, a, "\"contact:phone\":\"", p->phone, sizeof p->phone);
    for (k = 0; p->phone[k]; k++) if (p->phone[k] == ';') { p->phone[k] = 0; break; }   /* the first of several */
    /* "123 Main St, Springfield, IL 62701" */
    p->formatted[0] = 0;
    s_cat(p->formatted, sizeof p->formatted, p->street);
    if (p->city[0]) { if (p->formatted[0]) s_cat(p->formatted, sizeof p->formatted, ", "); s_cat(p->formatted, sizeof p->formatted, p->city); }
    if (p->state[0]) { if (p->formatted[0]) s_cat(p->formatted, sizeof p->formatted, ", "); s_cat(p->formatted, sizeof p->formatted, p->state); }
    if (p->zip[0]) { if (p->formatted[0]) s_cat(p->formatted, sizeof p->formatted, " "); s_cat(p->formatted, sizeof p->formatted, p->zip); }
    /* how far, on a flat map: plenty for "the nearest" within the box */
    dy = (p->lat_e7 - lat_e7) / 1000;
    dx = (p->lon_e7 - lon_e7) / 1000;
    if (dx > 80000) dx = 80000;
    if (dx < -80000) dx = -80000;
    dx = dx * (int)COS_E4[deg_of_e7(lat_e7)] / 10000;
    if (dy > 40000) dy = 40000;
    if (dy < -40000) dy = -40000;
    if (dx > 40000) dx = 40000;
    d_e4 = isqrt((u32)(dx * dx) + (u32)(dy * dy));
    p->dist_m = d_e4 * 11132u / 1000u;
    m = miles ? (p->dist_m * 10u + 804u) / 1609u : (p->dist_m + 50u) / 100u;   /* tenths, rounded */
    p->desc[0] = 0;
    { int n = 0; char t[4] = { '.', (char)('0' + m % 10), ' ', 0 };
      unsigned whole = m / 10; char dg[12]; int q = 0;
      do { dg[q++] = (char)('0' + whole % 10); whole /= 10; } while (whole);
      while (q) { char c[2] = { dg[--q], 0 }; s_add(p->desc, sizeof p->desc, &n, c); }
      s_add(p->desc, sizeof p->desc, &n, t);
      s_add(p->desc, sizeof p->desc, &n, miles ? "mi" : "km"); }
    return 1;
}

/* Nominatim's JSON array -> g_poi, the nearest `keep` first; how many, or -1 if not an array */
int aha_search_results(const char *j, int n, int lat_e7, int lon_e7, int miles, int keep)
{
    static struct poi t;
    int i = 0, cnt = 0, a, b, x, y;
    while (i < n && (j[i] == ' ' || j[i] == '\n' || j[i] == '\r' || j[i] == '\t')) i++;
    if (i >= n || j[i] != '[') return -1;
    i++;
    while (cnt < POI_FETCH) {
        while (i < n && j[i] != '{' && j[i] != ']') i++;
        if (i >= n || j[i] == ']') break;
        a = i; b = j_close(j, n, i); i = b;
        /* a road is no point of interest: "LOWES" finds Lowes Drive before the shops */
        { char cat[16]; if (j_str(j, b, a, "\"category\":\"", cat, sizeof cat) && meq(cat, "highway", 8)) continue; }
        if (poi_of(j, b, a, &g_poi[cnt], lat_e7, lon_e7, miles)) cnt++;
    }
    for (x = 1; x < cnt; x++)                        /* nearest first (insertion sort) */
        for (y = x; y > 0 && g_poi[y].dist_m < g_poi[y - 1].dist_m; y--) {
            t = g_poi[y]; g_poi[y] = g_poi[y - 1]; g_poi[y - 1] = t;
        }
    if (keep > POI_KEEP || keep <= 0) keep = POI_KEEP;
    return cnt < keep ? cnt : keep;
}

/* The speller has no apostrophe, and OpenStreetMap writes "Lowe's", "McDonald's": a search
   for "LOWES" misses them. The query with an apostrophe before the final S of each word of four
   letters or more ending in S ("LOWES" -> "LOWE'S"); 0 if there is none to add (or the query
   has one already). */
int aha_search_apostrophe(const char *q, char *out, int cap)
{
    int i = 0, k = 0, changed = 0;
    for (; q[i]; i++) if (q[i] == '\'') return 0;
    for (i = 0; q[i] && k < cap - 2; i++) {
        int s = (q[i] == 'S' || q[i] == 's'), end = !q[i + 1] || q[i + 1] == ' ', w = 0;
        if (s && end) {
            while (w < i && q[i - 1 - w] != ' ') w++;              /* letters before the S */
            if (w >= 3 && ((q[i - 1] >= 'A' && q[i - 1] <= 'Z') || (q[i - 1] >= 'a' && q[i - 1] <= 'z'))
                && q[i - 1] != 'S' && q[i - 1] != 's') { out[k++] = '\''; changed = 1; }
        }
        out[k++] = q[i];
    }
    out[k] = 0;
    return changed && !q[i];
}

/* the request path for Nominatim: query near (lat, lon), inside a box of +-box_km */
int aha_search_path(char *out, int cap, const char *query, int lat_e4, int lon_e4, int box_km, const char *lang)
{
    static const char HEX[] = "0123456789ABCDEF";
    int n = 0, dlat = box_km * 8983 / 100;           /* 1/10000 degrees: 1 km = 0.008983 deg */
    int dlon = dlat * (int)SEC_E3[deg_of_e7(lat_e4 * 1000)] / 1000;
    out[0] = 0;
    s_add(out, cap, &n, "/search?format=jsonv2&addressdetails=1&extratags=1&bounded=1&limit=20&q=");
    for (; *query && n < cap - 4; query++) {
        unsigned c = (u8)*query;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
            out[n++] = (char)c;
        else { out[n++] = '%'; out[n++] = HEX[c >> 4]; out[n++] = HEX[c & 15]; }
    }
    out[n] = 0;
    s_add(out, cap, &n, "&viewbox=");
    s_e4(out, cap, &n, lon_e4 - dlon); s_add(out, cap, &n, ",");
    s_e4(out, cap, &n, lat_e4 + dlat); s_add(out, cap, &n, ",");
    s_e4(out, cap, &n, lon_e4 + dlon); s_add(out, cap, &n, ",");
    s_e4(out, cap, &n, lat_e4 - dlat);
    if (lang && lang[0]) { s_add(out, cap, &n, "&accept-language="); s_add(out, cap, &n, lang); }
    return n;
}

/* the demo's places (no network): metres east and north of the car */
static const short DEMO_EN[5][2] = { { 553, 234 }, { -111, 1295 }, { -1948, 453 }, { -1394, -2312 }, { 2227, -2569 } };
static const char *const DEMO_STREET[5] = { "Example Street", "Sample Road", "Placeholder Avenue", "Test Lane", "Demo Boulevard" };

static int demo_places(const char *query, int lat_e7, int lon_e7, int miles)
{
    int i;
    for (i = 0; i < 5; i++) {
        struct poi *p = &g_poi[i];
        char json[512];
        int n = 0, e = DEMO_EN[i][0], no = DEMO_EN[i][1];
        int dlat = no * 8983 / 100, dlon = e * 8983 / 100 * (int)SEC_E3[deg_of_e7(lat_e7)] / 1000;
        int plat = lat_e7 + dlat, plon = lon_e7 + dlon;
        /* through the same parser as a real answer */
        json[0] = 0;
        s_add(json, sizeof json, &n, "{\"lat\":\"");
        s_e7(json, sizeof json, &n, plat);
        s_add(json, sizeof json, &n, "\",\"lon\":\"");
        s_e7(json, sizeof json, &n, plon);
        s_add(json, sizeof json, &n, "\",\"name\":\"");
        s_add(json, sizeof json, &n, query[0] ? query : "Place");
        { char c[3] = { ' ', (char)('1' + i), 0 }; s_add(json, sizeof json, &n, c); }
        s_add(json, sizeof json, &n, "\",\"address\":{\"house_number\":\"");
        { char c[3] = { (char)('0' + (10 + 12 * i) / 10), (char)('0' + (10 + 12 * i) % 10), 0 }; s_add(json, sizeof json, &n, c); }
        s_add(json, sizeof json, &n, "\",\"road\":\"");
        s_add(json, sizeof json, &n, DEMO_STREET[i]);
        s_add(json, sizeof json, &n, "\",\"city\":\"Sample City\",\"postcode\":\"00000\",\"country_code\":\"us\"},"
                                     "\"extratags\":{\"phone\":\"+1555555011");
        { char c[2] = { (char)('0' + i), 0 }; s_add(json, sizeof json, &n, c); }
        s_add(json, sizeof json, &n, "\"}}");
        poi_of(json, n, 0, p, lat_e7, lon_e7, miles);
    }
    return 5;
}

static int on_search(u8 *out, int cap, u16 seq, struct r *r)
{
    char country[8], query[128];
    static char json[24576], path[700];
    unsigned provider, limit, radius;
    const u8 *lat8, *lon8;
    int lat, lon, miles, n, k, m;
    struct w w = { g_pay, 0, sizeof g_pay, 0 };
    u8 upd[10];
    provider = r_u8(r);
    limit = r_u16(r);
    lat8 = r_take(r, 8);
    lon8 = r_take(r, 8);
    radius = r_u8(r);
    r_str(r, 0, country, sizeof country);
    r_str(r, 0, g_lang, sizeof g_lang);
    r_take(r, 2);
    r_str(r, 1, query, sizeof query);
    if (r->bad) return answer(out, cap, seq, INCONSISTENT_LENGTH, 0, 0);
    lat = aha_dbl_e4(lat8); lon = aha_dbl_e4(lon8);
    for (k = 0; country[k]; k++) if (country[k] >= 'a' && country[k] <= 'z') country[k] -= 32;   /* the HMI: "us" */
    miles = meq(country, "US", 3) || meq(country, "USA", 4) || meq(country, "GB", 3) || meq(country, "UK", 3);
    l_start(); l_s("search \""); l_s(query); l_s("\" at "); l_e4(lat); l_s(", "); l_e4(lon);
    l_s(", provider "); l_i((int)provider); l_s(", "); l_i((int)limit); l_s(" at most, radius ");
    l_i((int)radius); l_s(", "); l_s(country); l_s("/"); l_s(g_lang); l_end();

    if (g_last.valid && g_last.lat_e2 == lat / 100 && g_last.lon_e2 == lon / 100
        && meq(g_last.query, query, slen(query) + 1) && aha_plat_now() - g_last.at < POI_REUSE_S) {
        /* the same again (the HMI asks twice, or the driver goes back): the last results */
    } else if (g_cfg.demo) {
        g_npoi = demo_places(query, lat * 1000, lon * 1000, miles);
        if ((int)limit && g_npoi > (int)limit) g_npoi = (int)limit;
    } else {
        const char *host = g_cfg.search_host ? g_cfg.search_host : "nominatim.openstreetmap.org";
        aha_search_path(path, sizeof path, query, lat, lon, POI_BOX_KM, g_lang);
        n = aha_plat_http_get(host, g_cfg.search_host ? g_cfg.search_port : 443, path, json, sizeof json - 1);
        if (n < 0) {
            l_start(); l_s("search: no answer from "); l_s(host); l_end();
            g_last.valid = 0;
            return answer(out, cap, seq, UNAVAILABLE_RESOURCE, 0, 0);
        }
        json[n] = 0;
        k = aha_search_results(json, n, lat * 1000, lon * 1000, miles, (int)limit);
        if (k < 0) {
            l_start(); l_s("search: the answer was not a list of places ("); l_i(n); l_s(" bytes)"); l_end();
            g_last.valid = 0;
            return answer(out, cap, seq, UNAVAILABLE_RESOURCE, 0, 0);
        }
        g_npoi = k;
        /* few places: perhaps an apostrophe the speller cannot type ("LOWES" for "Lowe's").
           Asked too, a second later (Nominatim: one request a second); the one with more wins */
        if (k < POI_FEW) {
            static char alt[136];
            int k2;
            if (aha_search_apostrophe(query, alt, sizeof alt)) {
                mcopy((u8 *)g_poi_first, g_poi, sizeof g_poi);
                aha_plat_sleep(1);
                aha_search_path(path, sizeof path, alt, lat, lon, POI_BOX_KM, g_lang);
                n = aha_plat_http_get(host, g_cfg.search_host ? g_cfg.search_port : 443, path, json, sizeof json - 1);
                k2 = -1;
                if (n >= 0) { json[n] = 0; k2 = aha_search_results(json, n, lat * 1000, lon * 1000, miles, (int)limit); }
                l_start(); l_s("search: also as \""); l_s(alt); l_s("\": "); l_i(k2 < 0 ? 0 : k2);
                l_s(k2 > k ? " places, taken" : " places, not better"); l_end();
                if (k2 > k) g_npoi = k2;
                else mcopy((u8 *)g_poi, g_poi_first, sizeof g_poi);
            }
        }
    }
    g_last.valid = 1; g_last.lat_e2 = lat / 100; g_last.lon_e2 = lon / 100; g_last.at = aha_plat_now();
    mcopy((u8 *)g_last.query, query, slen(query) + 1);
    l_start(); l_i(g_npoi); l_s(g_npoi == 1 ? " place" : " places");
    if (g_npoi) { l_s(", the nearest "); l_s(g_poi[0].title); l_s(" "); l_s(g_poi[0].desc); }
    l_end();

    w_u32(&w, SEARCH_LO); w_u32(&w, SEARCH_HI);
    w_str16(&w, "aha-logo/search.png");
    k = answer(out, cap, seq, NO_ERR, g_pay, w.n);
    /* then: "search results are now available" (the HMI waits for it before it asks) */
    w.n = 0; w.p = upd; w.cap = sizeof upd;
    w_u32(&w, SEARCH_LO); w_u32(&w, SEARCH_HI); w_u8(&w, 1); w_u8(&w, 0);
    g_useq = (u16)((g_useq + 1) & 0x7fff); if (!g_useq) g_useq = 1;
    m = aha_frame(out + k, cap - k, g_useq, NOTIFY_NEW_CONTENT, upd, w.n);
    return m < 0 ? k : k + m;
}

static int on_station_content(u8 *out, int cap, u16 seq, struct r *r)
{
    struct w w = { g_pay, 0, sizeof g_pay, 0 };
    u32 lo = r_u32(r), hi = r_u32(r);
    unsigned limit = r_u16(r);
    int i, cnt = g_npoi;
    if (r->bad) return answer(out, cap, seq, INCONSISTENT_LENGTH, 0, 0);
    if (lo != SEARCH_LO || hi != SEARCH_HI) return answer(out, cap, seq, INVALID_STATIONID, 0, 0);
    if (limit && (int)limit < cnt) cnt = (int)limit;
    w_u16(&w, (unsigned)g_npoi);
    w_u16(&w, (unsigned)cnt);
    for (i = 0; i < cnt; i++) { w_u32(&w, 0x100u + (u32)i); w_u32(&w, 0); }
    return answer(out, cap, seq, NO_ERR, g_pay, w.n);
}

static void w_param(struct w *w, unsigned pid, const struct poi *p)
{
    u8 d[8];
    const char *s = "";
    switch (pid >> 12) {
    case 0: w_u8(w, 0); return;
    case 1: case 2: w_u32(w, 0); w_u32(w, 0); return;
    case 3:
        aha_e7_dbl(!p ? 0 : pid == P_LATITUDE ? p->lat_e7 : pid == P_LONGITUDE ? p->lon_e7 : 0, d);
        w_raw(w, d, 8);
        return;
    case 4:
        if (p) switch (pid) {
        case P_TITLE: s = p->title; break;
        case P_DESCRIPTION: s = p->desc; break;
        case P_ZIP: s = p->zip; break;
        case P_ADDRESS: s = p->street; break;
        case P_STATE: s = p->state; break;
        case P_CITY: s = p->city; break;
        case P_PHONE: s = p->phone; break;
        case P_FORMATTED: s = p->formatted; break;
        case P_COUNTRY: s = p->country; break;
        case P_LANGUAGE: s = g_lang[0] ? g_lang : "en"; break;
        case P_PROVIDER: s = "OpenStreetMap"; break;
        default: break;                              /* thumbnail, star image, address 2: none */
        }
        w_str16(w, s);
        return;
    default: return;                                 /* no such type: nothing, as aha.py */
    }
}

static int on_content_params(u8 *out, int cap, u16 seq, struct r *r)
{
    struct w w = { g_pay, 0, sizeof g_pay, 0 };
    u32 ids[2 * 32];
    u16 pids[64];
    unsigned nid = r_u8(r), np, i, k;
    for (i = 0; i < nid; i++) { u32 lo = r_u32(r), hi = r_u32(r); if (i < 32) { ids[2 * i] = lo; ids[2 * i + 1] = hi; } }
    np = r_u8(r);
    for (k = 0; k < np; k++) { unsigned pid = r_u16(r); if (k < 64) pids[k] = (u16)pid; }
    if (r->bad || nid > 32 || np > 64) return answer(out, cap, seq, INCONSISTENT_LENGTH, 0, 0);
    w_u8(&w, nid);
    for (i = 0; i < nid; i++) {
        u32 lo = ids[2 * i], hi = ids[2 * i + 1];
        const struct poi *p = !hi && lo >= 0x100 && lo < 0x100u + (u32)g_npoi ? &g_poi[lo - 0x100] : 0;
        w_u32(&w, lo); w_u32(&w, hi); w_u8(&w, np);
        for (k = 0; k < np; k++) { w_u16(&w, pids[k]); w_param(&w, pids[k], p); }
    }
    if (w.bad) { l_start(); l_s("content parameters: the answer is too big"); l_end(); return answer(out, cap, seq, UNAVAILABLE_RESOURCE, 0, 0); }
    return answer(out, cap, seq, NO_ERR, g_pay, w.n);
}

static const char *op_name(unsigned op)
{
    switch (op) {
    case START_PEER_SESSION: return "START_PEER_SESSION";
    case VEHICLE_INFO: return "VEHICLE_INFORMATION_UPDATE";
    case QUERY_STATION_CONTENT: return "QUERY_STATION_CONTENT";
    case QUERY_CONTENT_PARAMETERS: return "QUERY_CONTENT_PARAMETERS";
    case QUERY_BINARY_DATA: return "QUERY_BINARY_DATA";
    case QUERY_LOCAL_SEARCH: return "QUERY_LOCAL_SEARCH";
    case QUERY_WEATHER: return "QUERY_WEATHER";
    default: return 0;
    }
}

static int request(u8 *out, int cap, u16 seq, unsigned op, const u8 *p, int n)
{
    struct r r = { p, n, 0, 0 };
    const char *name = op_name(op);
    if (op != PERFORM_ACTION && op != VEHICLE_INFO) {
        l_start();
        if (name) l_s(name); else { l_s("op "); l_i((int)op); }
        l_s(" ("); l_i(n); l_s(" bytes)"); l_end();
    }
    switch (op) {
    case START_PEER_SESSION: return on_session(out, cap, seq, &r);
    case VEHICLE_INFO:
    case PERFORM_ACTION: return answer(out, cap, seq, NO_ERR, 0, 0);
    case QUERY_WEATHER: return on_weather(out, cap, seq, &r);
    case QUERY_BINARY_DATA: return on_binary(out, cap, seq, &r);
    case QUERY_LOCAL_SEARCH: return on_search(out, cap, seq, &r);
    case QUERY_STATION_CONTENT: return on_station_content(out, cap, seq, &r);
    case QUERY_CONTENT_PARAMETERS: return on_content_params(out, cap, seq, &r);
    default: return answer(out, cap, seq, INVALID_OPERATION, 0, 0);
    }
}

/* -- the stream --------------------------------------------------------------------------------- */
void aha_init(const struct aha_config *cfg) { g_cfg = *cfg; aha_reset(); }
void aha_reset(void) { g_rxn = 0; g_session = 0; g_frames = 0; }
int aha_session(void) { return g_session; }
unsigned aha_frames(void) { return g_frames; }

static void drop(int k) { int i; for (i = k; i < g_rxn; i++) g_rx[i - k] = g_rx[i]; g_rxn -= k; }

int aha_feed(const u8 *in, int n, u8 *out, int cap)
{
    int done = 0;
    while (n > 0) {
        int k = n < (int)sizeof g_rx - g_rxn ? n : (int)sizeof g_rx - g_rxn;
        mcopy(g_rx + g_rxn, in, k);
        g_rxn += k; in += k; n -= k;
        while (g_rxn >= HEADER) {
            unsigned len, seq, op;
            if (g_rx[0] != 0xB6 || g_rx[1] != 0xB6) {        /* resync on the magic */
                int i = 1;
                while (i + 1 < g_rxn && !(g_rx[i] == 0xB6 && g_rx[i + 1] == 0xB6)) i++;
                drop(i + 1 < g_rxn ? i : g_rxn - 1);
                continue;
            }
            len = (unsigned)g_rx[2] | ((unsigned)g_rx[3] << 8);
            /* the HMI's requests are small: a longer length is a false magic (a B6 B6 that
               starts inside junk), so look one byte on */
            if (len < HEADER || len > MAX_REQUEST) { drop(1); continue; }
            if ((int)len > g_rxn) break;
            if (aha_checksum(g_rx, (int)len)) { drop(1); continue; }   /* not a frame */
            seq = (unsigned)g_rx[4] | ((unsigned)g_rx[5] << 8);
            op = (unsigned)g_rx[6] | ((unsigned)g_rx[7] << 8);
            g_frames++;
            if (!(seq & REPLY))                               /* answers to updates: nothing to do */
                done += request(out + done, cap - done, (u16)seq, op, g_rx + HEADER, (int)len - HEADER);
            drop((int)len);
        }
    }
    return done;
}
