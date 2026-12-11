/* aha_core -- the Aha app's side of the PCM 3.1 online services, freestanding C.
 *
 * The HMI's online weather and online POI search are requests of Harman's Aha protocol to
 * the Aha app (stock: on the driver's phone, over Bluetooth). aha_online gives the HMI an
 * /dev/spp1 of its own and this core answers it, fetching the data itself. No libc and no
 * libgcc: no division by a variable, no floating point, no 64-bit shifts by a variable
 * (the unit's toolchain method, tools/sh4-toolchain). Layouts as the HMI accepted them in
 * the PCM 3.1 emulator and in a car.
 *
 * A frame, little-endian:
 *   0 u16 0xB6B6   2 u16 frame length   4 u16 seq (bit 15: an answer to seq)
 *   6 u16 opcode (a request) or error code (an answer)
 *   8 u16 checksum: the frame's words (this one 0, an odd length padded) sum to 0
 *  10 the payload. Strings: str16 = u16 length + bytes, str8 = u8 length + bytes.
 */
#ifndef AHA_CORE_H
#define AHA_CORE_H

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/* -- what the platform gives the core ---------------------------------------------------- */
/* GET http://host:port/path; the body (headers stripped) in body[0..cap); its length, or -1
   (no DNS, no connection, timeout, status not 200) */
extern int aha_plat_http_get(const char *host, unsigned port, const char *path, char *body, int cap);
/* seconds since some fixed time (monotonic) */
extern unsigned aha_plat_now(void);
/* wait s seconds (between two requests to one server) */
extern void aha_plat_sleep(unsigned s);
/* one line for the log (no newline in it) */
extern void aha_plat_log(const char *line);

/* -- the core ------------------------------------------------------------------------------ */
struct aha_config {
    const char *weather_host;       /* "api.open-meteo.com" */
    unsigned weather_port;          /* 80 */
    int demo;                       /* 1: made-up weather and places, no network (tests, the emulator) */
    const char *search_host;        /* 0: nominatim.openstreetmap.org, HTTPS */
    unsigned search_port;           /* with search_host: 443 = HTTPS */
};

void aha_init(const struct aha_config *cfg);
/* a new link: forget the session and any half-read frame */
void aha_reset(void);
/* bytes from the HMI in; the frames to send it are written to out (at most cap), their
   length returned (frames that do not fit are dropped and logged) */
int aha_feed(const u8 *in, int n, u8 *out, int cap);
/* whether a session is up, and how many frames came since aha_reset */
int aha_session(void);
unsigned aha_frames(void);

/* -- exposed for the host tests ------------------------------------------------------------ */
u16 aha_checksum(const u8 *frame, int n);
int aha_frame(u8 *out, int cap, u16 seq, u16 word6, const u8 *payload, int plen);
/* an IEEE 754 double (8 bytes, little-endian) in 1/10000 degrees, rounded (|v| < 2048) */
int aha_dbl_e4(const u8 *p);
/* Open-Meteo's forecast JSON -> the QUERY_WEATHER answer's payload (lat/lon: the request's
   8 raw bytes each; c_to_f: the JSON is in Celsius and the answer wants Fahrenheit, as the
   demo's); its length, or -1 when the JSON lacks what the answer needs */
int aha_weather_payload(const char *json, int jn, const u8 *lat8, const u8 *lon8, int c_to_f,
                        u8 *out, int cap);
/* the request path for Open-Meteo */
int aha_weather_path(char *out, int cap, int lat_e4, int lon_e4, int fahrenheit);

/* 1/10^7 degrees -> an IEEE 754 double, 8 bytes little-endian, correctly rounded (no FPU) */
void aha_e7_dbl(int e7, u8 *out);
/* the request path for OpenStreetMap's Nominatim: query in a box of +-box_km around
   (lat, lon) (1/10000 degrees); lang: accept-language, or 0 */
int aha_search_path(char *out, int cap, const char *query, int lat_e4, int lon_e4, int box_km, const char *lang);
/* Nominatim's answer (format=jsonv2, addressdetails, extratags) -> the search's places, the
   nearest `keep` (at most 10) first; how many, or -1 if it is not a list */
int aha_search_apostrophe(const char *q, char *out, int cap);
int aha_search_results(const char *json, int n, int lat_e7, int lon_e7, int miles, int keep);

#endif
