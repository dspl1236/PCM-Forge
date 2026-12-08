/* net.h -- one HTTP GET over the unit's network: plain HTTP, or HTTPS (TLS 1.2, BearSSL)
 * when port is 443. Logs through aha_plat_log(). */
#ifndef NET_H
#define NET_H

/* The body of a 200 answer in body (at most cap bytes; not NUL-terminated), its length;
 * -1 on any failure (logged). */
int net_get(const char *host, unsigned port, const char *path, char *body, int cap);

#endif
