/* tlstest -- one HTTP(S) GET from the unit, to try net.c's HTTPS before aha_online uses it.
 * Run it from a USB stick or /dev/shmem; it changes nothing on the unit.
 *
 *   tlstest [host [path [port]]]
 *       default: an OpenStreetMap (Nominatim) search for "cafe" in Stuttgart, port 443
 *
 * Prints the steps (DNS, TLS, timing, errors) and the first 1500 bytes of the answer.
 */
#include "aha_core.h"
#include "net.h"

extern int write(int, const void *, unsigned);

static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void out(const char *s) { write(1, s, (unsigned)slen(s)); }

void aha_plat_log(const char *line) { out("tlstest: "); out(line); out("\n"); }

static char body[16384];

int main(int argc, char **argv)
{
    const char *host = argc > 1 ? argv[1] : "nominatim.openstreetmap.org";
    const char *path = argc > 2 ? argv[2]
        : "/search?q=cafe&format=jsonv2&limit=3&viewbox=9.08,48.85,9.28,48.70&bounded=1";
    unsigned port = 443;
    int n, i;
    if (argc > 3) for (port = 0, i = 0; argv[3][i] >= '0' && argv[3][i] <= '9'; i++) port = port * 10 + (unsigned)(argv[3][i] - '0');
    out("tlstest: GET "); out(port == 443 ? "https://" : "http://"); out(host); out(path); out("\n");
    n = net_get(host, port, path, body, (int)sizeof body);
    if (n < 0) { out("tlstest: FAILED\n"); return 1; }
    out("tlstest: OK, answer follows\n");
    write(1, body, (unsigned)(n < 1500 ? n : 1500));
    out("\n");
    return 0;
}
