/* Link-time stand-in for the unit's libc.so.2: only the names and the SONAME matter;
 * ldqnx.so.2 binds them to the real library on the unit. */
void _init_libc(void) {}
void __set_fpscr(unsigned v) {}
int  atexit(void (*f)(void)) { return 0; }
void exit(int c) { for (;;) ; }
int  main(void);
int  open(const char *p, int f, ...) { return -1; }
int  close(int fd) { return -1; }
int  read(int fd, void *b, unsigned n) { return -1; }
int  write(int fd, const void *b, unsigned n) { return -1; }
unsigned sleep(unsigned s) { return 0; }
unsigned alarm(unsigned s) { return 0; }
int  clock_gettime(int c, void *t) { return -1; }
int  tcgetattr(int fd, void *t) { return -1; }
int  tcsetattr(int fd, int a, const void *t) { return -1; }
int  tcischars(int fd) { return -1; }
void *opendir(const char *p) { return 0; }
void *readdir(void *d) { return 0; }
int  closedir(void *d) { return -1; }
int  pathmgr_link(const char *p, unsigned nd, int pid, int chid, unsigned h, int t, unsigned f) { return -1; }
int  select(int n, void *r, void *w, void *e, void *t) { return -1; }
void *signal(int s, void *h) { return 0; }
void *memcpy(void *d, const void *s, unsigned n) { return d; }
void *memset(void *d, int c, unsigned n) { return d; }
int  memcmp(const void *a, const void *b, unsigned n) { return 0; }
void *memmove(void *d, const void *s, unsigned n) { return d; }
long time(long *t) { return 0; }
unsigned strlen(const char *s) { return 0; }
void abort(void) { for (;;) ; }
