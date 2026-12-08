/* Link-time stand-in for the unit's libsocket.so.2: only the names and the SONAME
 * matter; ldqnx.so.2 binds them to the real library on the unit. */
void *gethostbyname(const char *n) { return 0; }
int socket(int d, int t, int p) { return -1; }
int connect(int s, const void *a, int l) { return -1; }
int setsockopt(int s, int l, int o, const void *v, int n) { return -1; }
