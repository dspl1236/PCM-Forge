/* ============================================================================
 * forge_splash3.c -- PCM 3.1 full-screen status screen (PROTOTYPE, 2026-12-10).
 *
 * forge_splash v2.1 with a full-screen (800x480) layer and a page drawn in code:
 *   RUNNING : the stick's module list on the left ([OK] done, [>>] running,
 *             [  ] waiting), on the right the big state word, the current
 *             step, an optional detail line, the step bar and the elapsed time.
 *   end     : DONE / ACTIVE UNTIL RESTART / NOT READY / RESTART NEEDED / FAILED,
 *             decided by the worst result any module reported.
 * When the unit refuses the 800x480 layer it registers 480x240 and behaves like
 * v2.1 (run.bin / done.bin images + the progress band); the end states other
 * than DONE are then drawn in code on the small layer.
 *
 * Same command line as v2:
 *   forge_splash3 <run.bin> <done.bin> <flagfile> [maxwait=120] [hold=4] [small]
 *   "small" as the 6th argument skips the 800x480 attempt (test of the fallback).
 *
 * PROTOCOL: text files in the directory of <flagfile> (run.sh's ${TMPD}).
 *   forge_progress     module -> splash, as v2: "n/m label", "a-b/m label" or
 *                      "label" (indeterminate). The step inside the current module.
 *   forge_modules      run.sh, BEFORE it starts the splash: one module title per
 *                      line, in run order (8 lines used, 18 characters shown).
 *   forge_current      run.sh, before each module: its number, 1-based ("2").
 *                      run.sh removes forge_progress and forge_detail first.
 *   forge_detail       module, optional: one line under the step label.
 *   forge_result       module, optional, before it returns:
 *                        line 1  ok | session | notready | restart | fail | skip
 *                        line 2  headline             (28 characters shown large,
 *                                                      55 in the normal size)
 *                        line 3-5 up to three more lines (55 characters each)
 *                      session = active until the PCM restarts; notready = the
 *                      module worked and its answer is "not yet" (a check that
 *                      found something to do first: amber NOT READY, not a red
 *                      FAILED); restart = the user has to restart the PCM.
 *                      No file = ok, no text. A headline equal to the end page's
 *                      word ("NOT READY") is not repeated under it.
 *                      skip is run.sh's word, for a module it did not start
 *                      because one it requires failed: run.sh writes
 *                      forge_result.<n> itself ("skip" / "needs <title>") and
 *                      never makes that module current. The row reads
 *                      "not run: needs <title>"; a skip never decides the end page.
 *   forge_result.<n>   run.sh, after module n returned: forge_result renamed,
 *                      so the next module cannot overwrite it. The splash reads
 *                      forge_result.<n> and, for the last module only, a plain
 *                      forge_result as well.
 *   <flagfile>         run.sh, when everything ran (as v2). Content starting with
 *                      'F' marks the current module failed if it reported nothing.
 * No forge_modules (a v2 run.sh): one row "This stick", everything else as above.
 * End page = worst result: fail > restart > notready > session > ok.
 * A failed module does not end the list: the modules after it can run (run.sh
 * decides); its row shows "failed" while they do, and FAILED lists every row.
 * The splash removes the protocol files when it ends normally (not when it is
 * killed: a re-plugged stick's run.sh has already written new ones); it never removes them at
 * start (run.sh writes forge_modules before the splash runs), except
 * forge_progress when there is no forge_modules (v2 behaviour).
 *
 * HOLD of the end page:
 *   DONE                 [hold] s, 15 s at least when a module gave text
 *   ACTIVE UNTIL RESTART 15 s at least
 *   FAILED, NOT READY    until the stick is pulled, 120 s at most (30 s when the
 *                        stick cannot be watched)
 *   RESTART NEEDED       until the stick is pulled (600 s at most), then step 1
 *                        is ticked and the page stays 30 s more (60 s in all when
 *                        the stick cannot be watched)
 *   A pulled stick ends the DONE / ACTIVE / NOT READY / FAILED page at once.
 * "Stick pulled" = <run.bin> (a file on the stick) cannot be opened twice in a
 * row. The program never restarts the unit.
 *
 * THE STOCK SCREEN: at the start the layers display 0 shows are noted, in their
 * order (top first, any size), and shown again at the end. A hard key that opens
 * a stock screen with another set of layers (CAR, TUNER from the map) makes the
 * HMI show its own set: our page is then off the display. The program does not
 * fight for it: RUNNING is not shown again (the end page is, once). Before the
 * end page, every 2 s while it is up, and before the restore, the display's list
 * is read again: when ours is not on it the stock set is taken from there, the
 * end page is closed (the user closed it with the key) and nothing is put back.
 *
 * Drawing: while RUNNING only the parts that changed are redrawn, per buffer
 * (the layer is double-buffered); everything is redrawn every 64th frame. The
 * draw time and the rectangle count of the frames go to the log.
 *
 * FREESTANDING SH4/QNX (crt.S, no libgcc): no division by a variable, no 64-bit
 * arithmetic, no struct copies.
 * ==========================================================================*/
#ifdef FS3_HOST
#include "fs3_host.h"          /* host preview: renames the imports to shims */
#endif
extern int  open(const char*, int, ...);
extern int  read(int, void*, unsigned);
extern int  write(int, const void*, int);
extern int  close(int);
extern int  devctl(int, int, void*, unsigned, int*);
extern unsigned sleep(unsigned);
extern int  usleep(unsigned);
extern int  unlink(const char*);
extern long time(long*);
struct fs3_ts { long sec; long nsec; };
extern int  clock_gettime(int, struct fs3_ts*);
typedef void (*sighandler_t)(int);
extern sighandler_t signal(int, sighandler_t);
extern void _exit(int);

extern int  gf_dev_attach(void*, const char*, void*);
extern int  gf_surface_attach_by_sid(void*, void*, unsigned);
extern int  gf_surface_attach(void*, void*, unsigned, unsigned, int, int, void*, void*, unsigned);
extern int  gf_context_create(void*);
extern int  gf_context_set_surface(void*, void*);
extern int  gf_context_set_fgcolor(void*, unsigned);
extern int  gf_draw_begin(void*);
extern int  gf_draw_rect(void*, int, int, int, int);
extern int  gf_draw_blit2(void*, void*, void*, int, int, int, int, int, int);
extern int  gf_draw_finish(void*);
extern int  gf_draw_end(void*);
extern int  gf_surface_free(void*);
extern int  gf_context_free(void*);

#include "font8x16.h"
#include "font12x24.h"
#include "font8x16b.h"
#include "font12x24b.h"
#include "font24x48.h"

#define SIGHUP   1
#define SIGINT   2
#define SIGILL   4
#define SIGFPE   8
#define SIGBUS  10
#define SIGSEGV 11
#define SIGTERM 15

#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR   2
#define O_APPEND 0x008
#define O_CREAT  0x100
#define O_TRUNC  0x200

#define LMGR_CONNECT    0xc00c0506u
#define LMGR_REGISTER   0xc0140500u
#define LMGR_GETVFB     0xc0100503u
#define LMGR_UPDATE     0x80040504u
#define LMGR_SHOW       0x800c0505u
#define LMGR_UNREGISTER 0x80040501u

#define PFIM_MAGIC 0x4d494650u
#define HDR_BYTES  24
#define IMG_W      480         /* the v2 images, used on the small layer only */
#define IMG_H      240
#define MAX_BPP    4
#define MAX_OEM    12
#define MY_CID     0x6003u

#define FRAME_US   500000      /* 2 frames a second, as v2.1 */
#define REFRESH    64          /* redraw everything every 64th frame */

/* colours (0xffRRGGBB), from the approved mock-up */
#define C_BG     0xff0a0a0cu
#define C_GOLD   0xffc8a44eu
#define C_DIM    0xff4a3e22u   /* a resting dot */
#define C_ROW    0xff2a2415u   /* the current row, the bar's track */
#define C_EDGE   0xff5a4a28u
#define C_WHITE  0xfff2f2f2u
#define C_TEXT   0xffb8b8b8u
#define C_GREY   0xff8a8a8au
#define C_DARK   0xff5a5a5au
#define C_LINE   0xff2a2a2au
#define C_GREEN  0xff5cb85cu
#define C_AMBER  0xffef9f27u
#define C_RED    0xffe24b4au
/* v2 colours, for the small layer's band */
#define V2_TRACK 0xff1c1a16u
#define V2_TEXT  0xffd8d4c8u
#define V2_TEXT2 0xff8a8578u

/* results, worst last */
#define R_OK       0
#define R_SESSION  1
#define R_NOTREADY 2
#define R_RESTART  3
#define R_FAIL     4

#define MAXMOD  8
#define TXTLEN  64

static unsigned char g_run [HDR_BYTES + (IMG_W*IMG_H*MAX_BPP) + 64] __attribute__((aligned(16)));
static unsigned char g_done[HDR_BYTES + (IMG_W*IMG_H*MAX_BPP) + 64] __attribute__((aligned(16)));
static unsigned char g_lm[16384];

/* ---- logging: fd 1 + USB forge_splash.txt + <dir of flag>/forge_splash.last ---- */
static int g_log=-1, g_tlog=-1, g_out=1;
static int  slen(const char*s){ int n=0; while(s[n])n++; return n; }
static void lgn(const char*s,int n){ if(g_out>=0) write(g_out,s,n); if(g_log>=0) write(g_log,s,n); }
static void lg(const char*s){ int n=slen(s); lgn(s,n); if(g_tlog>=0) write(g_tlog,s,n); }
static void lghx(unsigned v){ char b[11]; const char*h="0123456789abcdef"; int i;
  b[0]='0';b[1]='x';for(i=0;i<8;i++)b[2+i]=h[(v>>((7-i)*4))&0xf];b[10]=0; lg(b); }
static void lgdec(unsigned v){ char b[12]; int i=11; b[11]=0;
  if(v==0){ lg("0"); return; } while(v&&i>0){ b[--i]='0'+(v%10); v/=10; } lg(b+i); }
static const char*LOGP[3]={"/fs/usb0/forge_splash.txt","/fs/usb1/forge_splash.txt","/fs/usb/forge_splash.txt"};
static int g_logi=-1;
static void openlog(void){
  int i,f; for(i=0;i<3;i++){ f=open(LOGP[i],O_WRONLY|O_CREAT|O_APPEND,0666); if(f>=0){ g_log=f; g_logi=i; return; } }
}
static unsigned rd32(const unsigned char*p){
  return (unsigned)p[0]|((unsigned)p[1]<<8)|((unsigned)p[2]<<16)|((unsigned)p[3]<<24); }
static int myatoi(const char*s){ int v=0; if(!s) return 0; while(*s>='0'&&*s<='9'){ v=v*10+(*s-'0'); s++; } return v; }
static int put_dec(char*b,int p,unsigned v){
  char t[12]; int i=0; if(v==0) t[i++]='0'; while(v){ t[i++]=(char)('0'+(v%10)); v/=10; }
  while(i) b[p++]=t[--i]; b[p]=0; return p;
}
static int put_str(char*b,int p,const char*s){ while(*s) b[p++]=*s++; b[p]=0; return p; }
static int put_time(char*b,int p,unsigned secs){
  unsigned m=secs/60, s=secs-m*60;
  p=put_dec(b,p,m); b[p++]=':'; b[p++]=(char)('0'+s/10); b[p++]=(char)('0'+s%10); b[p]=0; return p;
}
/* w*n/m by repeated subtraction (no division helper in a freestanding build) */
static int muldiv(int w,int n,int m){ int t=w*n,q=0; if(m<=0) return 0; while(t>=m){ t-=m; q++; } return q; }
static unsigned fnv(unsigned h,const char*s){ while(*s){ h^=(unsigned char)*s++; h*=16777619u; } return h; }
static unsigned fnvu(unsigned h,unsigned v){ h^=v&0xff; h*=16777619u; h^=(v>>8)&0xff; h*=16777619u;
  h^=(v>>16)&0xff; h*=16777619u; h^=(v>>24)&0xff; h*=16777619u; return h; }
/* copy at most maxc characters; a cut text ends with ".." */
static void fit(char*d,const char*s,int maxc){
  int i; if(maxc>TXTLEN-1) maxc=TXTLEN-1; if(maxc<2) maxc=2;
  for(i=0;s[i]&&i<maxc;i++) d[i]=s[i];
  if(s[i]){ d[i-1]='.'; d[i-2]='.'; }
  d[i]=0;
}

static int g_fd=-1; static unsigned g_cid=0; static int g_reg=0;

static unsigned char* load_blob(const char*path, unsigned char*buf, int bufsz,
                                unsigned*pW,unsigned*pH,unsigned*pStride,unsigned*pFmt){
  int bf,total=0,r; unsigned magic,W,H,fmt,stride,bpp,minneed;
  bf=open(path,O_RDONLY,0);
  if(bf<0){ lg("  open FAIL "); lg(path); lg("\n"); return 0; }
  for(;;){ r=read(bf,buf+total,(unsigned)(bufsz-total)); if(r<=0) break; total+=r; if(total>=bufsz) break; }
  close(bf);
  if(total<HDR_BYTES){ lg("  short read "); lg(path); lg("\n"); return 0; }
  magic=rd32(buf); W=rd32(buf+4); H=rd32(buf+8); fmt=rd32(buf+12); stride=rd32(buf+16); bpp=rd32(buf+20);
  if(magic!=PFIM_MAGIC){ lg("  bad magic "); lg(path); lg("\n"); return 0; }
  if(W==0||H==0||W>IMG_W||H>IMG_H||bpp==0||bpp>MAX_BPP){ lg("  bad dims "); lg(path); lg("\n"); return 0; }
  if(stride==0) stride=W*bpp;
  if(stride<W*bpp||stride>0x10000u){ lg("  bad stride "); lg(path); lg("\n"); return 0; }
  minneed=stride*(H-1)+W*bpp;
  if((unsigned)HDR_BYTES+minneed>(unsigned)total){ lg("  truncated "); lg(path); lg("\n"); return 0; }
  *pW=W;*pH=H;*pStride=stride;*pFmt=fmt;
  lg("  loaded "); lg(path); lg(" "); lgdec(W); lg("x"); lgdec(H); lg(" fmt="); lghx(fmt); lg("\n");
  return buf+HDR_BYTES;
}

/* ---- OEM visible-set discovery via read("/dev/layermanager") (unchanged from v2) ---- */
static unsigned g_oem[MAX_OEM]; static int g_noem=0;
static int str_at(const unsigned char*h,int hlen,int pos,const char*n){
  int i; for(i=0;n[i];i++){ if(pos+i>=hlen || h[pos+i]!=(unsigned char)n[i]) return 0; } return 1;
}
static int read_and_log_lmgr(const char*tag){
  int f,r,total=0,it,L;
  f=open("/dev/layermanager",O_RDONLY,0);
  lg("read /dev/layermanager ["); lg(tag); lg("] fd="); lghx((unsigned)f); lg("\n");
  if(f<0) return 0;
  for(it=0;it<8;it++){
    r=read(f,g_lm+total,(unsigned)((int)sizeof(g_lm)-1-total));
    if(r<=0) break; total+=r; if(total>=(int)sizeof(g_lm)-1) break;
  }
  close(f); g_lm[total]=0; L=total;
  lg("--- lmgr state ["); lg(tag); lg("] ("); lgdec((unsigned)L); lg(" bytes) ---\n");
  if(L>0) lgn((const char*)g_lm,L);
  lg("\n--- end ---\n");
  return L;
}
static unsigned blk_uint(int s,int e,const char*label){
  int j,ll=slen(label);
  for(j=s;j<e;j++){ if(str_at(g_lm,e,j,label)){ int p=j+ll; unsigned v=0;
    if(p<e && g_lm[p]>='0'&&g_lm[p]<='9'){ while(p<e&&g_lm[p]>='0'&&g_lm[p]<='9'){v=v*10+(unsigned)(g_lm[p]-'0');p++;} return v; } } }
  return 0xffffffffu;
}
/* display 0's list in the dump, in its order: "Displayable N is on display." Ours is not put in v[]
   but reported in *ours. Returns how many others, -1 when the dump has no such section. */
static int parse_display0(int L,unsigned*v,int*ours){
  int i,n=0;
  *ours=0;
  for(i=0;i+22<L;i++){
    int e;
    if(!str_at(g_lm,L,i,"Display 0 is attached")) continue;
    e=i; while(e<L && !str_at(g_lm,L,e,"--- Display End") && !str_at(g_lm,L,e,"--- Layer Start")) e++;
    for(;i<e;i++){
      int p; unsigned c=0;
      if(!str_at(g_lm,e,i,"Displayable ")) continue;
      p=i+12; if(p>=e || g_lm[p]<'0' || g_lm[p]>'9') continue;
      while(p<e && g_lm[p]>='0' && g_lm[p]<='9'){ c=c*10+(unsigned)(g_lm[p]-'0'); p++; }
      if(str_at(g_lm,e,p," is on display")){ if(c==MY_CID) *ours=1; else if(n<MAX_OEM) v[n++]=c; }
      i=p;
    }
    return n;
  }
  return -1;
}
/* the OEM main HMI: the 800x480 displayable VISIBLE on display 0 (by SIZE) */
static void discover_oem_cids(void){
  int L=read_and_log_lmgr("startup"), i;
  g_noem=0;
  for(i=0;i+21<L;i++){
    int e,visD0=0,j; unsigned cid,w,h;
    if(!str_at(g_lm,L,i,"--- Displayable Start")) continue;
    e=i+21; while(e<L && !str_at(g_lm,L,e,"--- Displayable End")) e++;
    cid=blk_uint(i+21,e,"Displayable ");
    w  =blk_uint(i+21,e,"Width ");
    h  =blk_uint(i+21,e,"Height ");
    for(j=i;j<e;j++){ if(str_at(g_lm,L,j,"Is visible on layer")){ int p=j;
      while(p<e && !str_at(g_lm,e,p,"at display ")) p++;
      if(p+11<e){ p+=11; if(g_lm[p]=='0') visD0=1; } break; } }
    if(cid!=0xffffffffu && visD0 && w==800 && h==480 && g_noem<MAX_OEM){
      int dup=0,k; for(k=0;k<g_noem;k++) if(g_oem[k]==cid) dup=1; if(!dup) g_oem[g_noem++]=cid;
    }
    i=e;
  }
  lg("OEM main HMI cid(s) [800x480 @display0]: "); { int j; for(j=0;j<g_noem;j++){ lgdec(g_oem[j]); lg(" "); } } lg("\n");
  /* Better: what display 0 shows, in its own order (top first), whatever the sizes. With the map on
     screen the unit shows three (HMI over the map's strip over the map); putting back only the
     800x480 ones, in dump order, left the map on top of the HMI. This list replaces the one above. */
  { unsigned v[MAX_OEM]; int ours=0, n=parse_display0(L,v,&ours);
    if(n>0){ int k; g_noem=n; for(k=0;k<n;k++) g_oem[k]=v[k];
      lg("display 0 shows, in order: "); for(k=0;k<n;k++){ lgdec(g_oem[k]); lg(" "); } lg("\n"); } }
}
/* Is our page still what display 0 shows? The stock HMI takes the display back when a hard key opens
   a screen with another set of layers (CAR, TUNER from the map...). Then its set is what has to be
   there at the end, not the one noted at the start. Returns 1 = ours is on display (or not readable),
   0 = the stock screen is; the set to put back is updated in that case. */
static int still_ours(const char*when){
  unsigned v[MAX_OEM]; int f,r,total=0,it,ours=0,n,k;
  f=open("/dev/layermanager",O_RDONLY,0); if(f<0) return 1;
  for(it=0;it<8;it++){
    r=read(f,g_lm+total,(unsigned)((int)sizeof(g_lm)-1-total));
    if(r<=0) break; total+=r; if(total>=(int)sizeof(g_lm)-1) break;
  }
  close(f); g_lm[total]=0;
  n=parse_display0(total,v,&ours);
  if(n<0 || ours) return 1;
  lg(">>> the stock screen is on display ("); lg(when); lg("): its layers now: ");
  for(k=0;k<n;k++){ lgdec(v[k]); lg(" "); } lg("\n");
  if(n>0){ g_noem=n; for(k=0;k<n;k++) g_oem[k]=v[k]; }
  return 0;
}

static void *G_dev, *G_ctx;
static int  G_W, G_H, G_fd, G_full=0;
static unsigned G_cid, g_surf=0;

/* ============================ state ===================================== */
static char g_dir[160];                 /* directory of the flag file, with the '/' */
static const char *g_flagp, *g_probe_path;
static int  g_probe=0;                  /* a file on the stick can be watched */
static int  g_nmod=0, g_cur=0;          /* modules; current one, 1-based (0: none yet) */
static int  g_pseudo=0;                 /* no forge_modules: one row "This stick" */
static char m_title[MAXMOD][28];
static int  m_state[MAXMOD];            /* 0 waiting, 1 running, 2 finished, 3 not run (skip) */
static int  m_res[MAXMOD];
static int  m_ntxt[MAXMOD];
static char m_txt[MAXMOD][4][TXTLEN];   /* headline + 3 lines */
static unsigned m_secs[MAXMOD];
static char m_last[MAXMOD][TXTLEN];     /* the last step label (shown for a v2 run.sh) */
static int  m_n[MAXMOD], m_m[MAXMOD];   /* the step the module ended on (for FAILED) */
static unsigned g_mod_start=0;

static char g_label[TXTLEN], g_detail[TXTLEN];
static int  g_n=-1, g_m=0, g_b=-1;
static unsigned g_elapsed=0;
static long g_last_now=-1;
static int  g_fill_fp=0;                /* bar fill in pixels << 8 */
static int  g_inner=298;                /* the bar's inner width */
static int  g_dot=0, g_sweep=0, g_sweep_dir=1;
static int  g_sweep_w=60, g_sweep_step=24;
#define CREEP_SHIFT 7

static void tick_clock(int frame){
  long now=time(0);
  if(now<0){ if(frame&1) g_elapsed++; return; }
  if(g_last_now>=0){ long d=now-g_last_now; if(d>0 && d<=30) g_elapsed+=(unsigned)d; }
  g_last_now=now;
}
/* milliseconds since the first call, for the frame cost in the log; -1: no clock */
static long g_ms0s=-1;
static long ms_now(void){
  struct fs3_ts t; t.sec=0; t.nsec=0;
  if(clock_gettime(0,&t)!=0) return -1;
  if(g_ms0s<0) g_ms0s=t.sec;
  return (t.sec-g_ms0s)*1000 + t.nsec/1000000;
}

static void mkpath(char*out,const char*name,int idx){
  int p=put_str(out,0,g_dir); p=put_str(out,p,name);
  if(idx>0){ out[p++]='.'; p=put_dec(out,p,(unsigned)idx); }
}
static int slurp(const char*name,int idx,char*b,int max){
  char path[224]; int f,r;
  mkpath(path,name,idx);
  f=open(path,O_RDONLY,0); if(f<0) return -1;
  r=read(f,b,(unsigned)(max-1)); close(f); if(r<0) r=0; b[r]=0; return r;
}
static void rmfile(const char*name,int idx){ char path[224]; mkpath(path,name,idx); unlink(path); }
/* next line of p into d (printable ASCII only); returns the rest, 0 at the end */
static const char* next_line(const char*p,char*d,int max){
  int k=0;
  if(!p||!*p){ d[0]=0; return 0; }
  while(*p&&*p!='\n'){ char c=*p++; if(c=='\r') continue; if(c=='\t') c=' ';
    if(k<max-1) d[k++]=(c>=32&&c<=126)?c:'?'; }
  while(k>0&&d[k-1]==' ') k--;
  d[k]=0; if(*p=='\n') p++;
  return p;
}

static void read_modules(void){
  char b[512], line[TXTLEN]; const char*p; int n=0;
  if(slurp("forge_modules",0,b,sizeof b)<=0) return;
  p=b;
  while(p && n<MAXMOD){ p=next_line(p,line,TXTLEN); if(line[0]){ fit(m_title[n],line,18); n++; } }
  if(n>0){ int i; g_nmod=n; g_pseudo=0; g_cur=0;
    for(i=0;i<n;i++){ m_state[i]=0; m_res[i]=R_OK; m_ntxt[i]=0; m_secs[i]=0; m_n[i]=-1; m_m[i]=0; } }
}
static void pseudo_module(void){
  g_nmod=1; g_pseudo=1; g_cur=1; fit(m_title[0],"This stick",18);
  m_state[0]=1; m_res[0]=R_OK; m_ntxt[0]=0; m_secs[0]=0; m_n[0]=-1; m_m[0]=0;
}
/* returns 1 when a result file was there */
static int read_result(int i,int plain_too){     /* i: 0-based */
  char b[400], line[TXTLEN]; const char*p; int r,k,skip;
  r=slurp("forge_result",i+1,b,sizeof b);
  if(r<=0 && plain_too) r=slurp("forge_result",0,b,sizeof b);
  if(r<=0) return 0;
  p=next_line(b,line,TXTLEN);
  skip=((line[0]=='s'||line[0]=='S')&&(line[1]=='k'||line[1]=='K'));
  if(skip){ m_state[i]=3; m_res[i]=R_OK; }
  else switch(line[0]){ case 's': case 'S': m_res[i]=R_SESSION; break;
                   case 'n': case 'N': m_res[i]=R_NOTREADY; break;
                   case 'r': case 'R': m_res[i]=R_RESTART; break;
                   case 'f': case 'F': m_res[i]=R_FAIL; break;
                   default: m_res[i]=R_OK; }
  for(k=0;k<4&&p;k++){ p=next_line(p,line,TXTLEN); fit(m_txt[i][k],line,55); m_ntxt[i]=k+1; }
  while(m_ntxt[i]>0 && !m_txt[i][m_ntxt[i]-1][0]) m_ntxt[i]--;
  lg("  result of module "); lgdec((unsigned)(i+1)); lg(" ("); lg(m_title[i]); lg("): ");
  lg(skip?"skip":m_res[i]==R_FAIL?"fail":m_res[i]==R_RESTART?"restart":m_res[i]==R_NOTREADY?"notready":m_res[i]==R_SESSION?"session":"ok");
  if(m_ntxt[i]>0){ lg(" | "); lg(m_txt[i][0]); } lg("\n");
  return 1;
}
/* the modules that are not running and not finished: has run.sh marked one "skip" (or given a
   result for one it ran without our seeing it)? */
static void read_marks(int upto){
  int i; for(i=0;i<upto&&i<g_nmod;i++) if(m_state[i]==0 && i!=g_cur-1){ if(read_result(i,0) && m_state[i]==0) m_state[i]=2; }
}
static void finish_module(int i,int plain_too){
  if(i<0||i>=g_nmod||m_state[i]>=2) return;
  m_state[i]=2; m_secs[i]=g_elapsed-g_mod_start; m_n[i]=g_n; m_m[i]=g_m;
  { int k; for(k=0;k<TXTLEN-1&&g_label[k];k++) m_last[i][k]=g_label[k]; m_last[i][k]=0; }
  read_result(i,plain_too);
}
static void read_current(void){
  char b[16]; int c;
  if(g_pseudo||g_nmod==0) return;
  if(slurp("forge_current",0,b,sizeof b)<=0) return;
  c=myatoi(b); if(c<1||c>g_nmod||c==g_cur) return;
  if(g_cur>0) finish_module(g_cur-1,0);
  { int i; for(i=0;i<c-1;i++) if(m_state[i]<2){ m_state[i]=2; read_result(i,0); } }
  g_cur=c; m_state[c-1]=1; g_mod_start=g_elapsed;
  g_n=-1; g_m=0; g_b=-1; g_label[0]=0; g_detail[0]=0; g_fill_fp=0; g_sweep=0; g_sweep_dir=1;
  lg("  module ["); lgdec(g_elapsed); lg("s] "); lgdec((unsigned)c); lg("/"); lgdec((unsigned)g_nmod);
  lg(" "); lg(m_title[c-1]); lg("\n");
}
static void read_detail(void){
  char b[96], line[TXTLEN];
  if(slurp("forge_detail",0,b,sizeof b)<=0){ g_detail[0]=0; return; }
  next_line(b,line,TXTLEN); fit(g_detail,line,55);
}
/* forge_progress, as v2: "n/m label", "a-b/m label" or "label" */
static void read_progress(void){
  char b[96]; int r,i,p=0,n=0,e=-1,m=0,ok=0,k;
  r=slurp("forge_progress",0,b,sizeof b); if(r<=0) return;
  if(b[0]>='0'&&b[0]<='9'){
    i=0; while(b[i]>='0'&&b[i]<='9'&&n<100000){ n=n*10+(b[i]-'0'); i++; }
    if(b[i]=='-'&&b[i+1]>='0'&&b[i+1]<='9'){ i++; e=0; while(b[i]>='0'&&b[i]<='9'&&e<100000){ e=e*10+(b[i]-'0'); i++; } }
    if(b[i]=='/'&&b[i+1]>='0'&&b[i+1]<='9'){ i++; while(b[i]>='0'&&b[i]<='9'&&m<100000){ m=m*10+(b[i]-'0'); i++; }
      if(m>0){ ok=1; p=i; while(b[p]==' ') p++; } }
  }
  if(ok){ if(n>m) n=m; if(e>m) e=m; if(e>=0 && e<n) e=-1; } else { n=-1; e=-1; m=0; p=0; }
  { char nl[TXTLEN]; for(k=0;k<TXTLEN-1&&b[p+k]&&b[p+k]!='\n'&&b[p+k]!='\r';k++){ char c=b[p+k]; nl[k]=(c>=32&&c<=126)?c:'?'; } nl[k]=0;
    if(n!=g_n||m!=g_m||e!=g_b||!str_at((const unsigned char*)g_label,TXTLEN,0,nl)||slen(g_label)!=k){
      lg("  progress ["); lgdec(g_elapsed); lg("s] ");
      if(ok){ lgdec((unsigned)n); if(e>=0){ lg("-"); lgdec((unsigned)e); } lg("/"); lgdec((unsigned)m); lg(" "); }
      lg(nl); lg("\n");
    }
    for(i=0;i<=k;i++) g_label[i]=nl[i];
  }
  g_n=n; g_m=m; g_b=e;
  if(g_n>=0){ int base=muldiv(g_inner,g_n,g_m)<<8; if(base>g_fill_fp) g_fill_fp=base; }
}
static void read_state(void){
  if(g_nmod==0||g_pseudo) read_modules();
  read_current();
  read_progress();
  read_detail();
}
static void advance_animation(void){
  if(++g_dot>=3) g_dot=0;
  if(g_n>=0 && g_b>=0){
    int target=muldiv(g_inner,g_b,g_m)<<8;
    if(target>g_fill_fp) g_fill_fp+=(target-g_fill_fp)>>CREEP_SHIFT;
  }
  { int span=g_inner-g_sweep_w;
    g_sweep+=g_sweep_dir*g_sweep_step;
    if(g_sweep>=span){ g_sweep=span; g_sweep_dir=-1; } else if(g_sweep<=0){ g_sweep=0; g_sweep_dir=1; } }
}

/* ============================ drawing =================================== */
static unsigned g_rects=0;              /* rectangles drawn in this frame */
static void rct(unsigned c,int x1,int y1,int x2,int y2){
  if(x1<0)x1=0; if(y1<0)y1=0; if(x2>G_W-1)x2=G_W-1; if(y2>G_H-1)y2=G_H-1;
  if(x1>x2||y1>y2) return;
  gf_context_set_fgcolor(G_ctx,c); gf_draw_rect(G_ctx,x1,y1,x2,y2); g_rects++;
}
/* one row of a glyph, leftmost pixel in bit 31 */
static unsigned frow(int f,int g,int row){
  return f==2? (FONT24X48[g][row]<<8)
       : f==4? ((unsigned)FONT12X24B[g][row]<<16) : f==1? ((unsigned)FONT12X24[g][row]<<16)
       : f==3? ((unsigned)FONT8X16B[g][row]<<24) : ((unsigned)FONT8X16[g][row]<<24);
}
/* one glyph of font f (0: 8x16, 1: 12x24, 2: 24x48 bold, 3: 8x16 bold, 4: 12x24 bold) at scale s, in the colour
   already set. Each horizontal run of pixels is one rectangle; equal rows below
   are merged. */
static void glyph(int f,int s,int gx,int gy,int code){
  int big=f==1||f==4, W=f==2?FONT24_W:big?FONT12_W:FONT_W, H=f==2?FONT24_H:big?FONT12_H:FONT_H, row,cx,start,rep;
  if(code<FONT_FIRST||code>FONT_LAST) code='?';
  code-=FONT_FIRST;
  for(row=0;row<H;row+=rep){
    unsigned bits=frow(f,code,row);
    rep=1;
    while(row+rep<H && frow(f,code,row+rep)==bits) rep++;
    if(!bits) continue;
    cx=0;
    while(cx<W){
      if(bits&(0x80000000u>>cx)){ int x1,x2,y1,y2; start=cx; while(cx<W && (bits&(0x80000000u>>cx))) cx++;
        x1=gx+start*s; x2=gx+cx*s-1; y1=gy+row*s; y2=gy+(row+rep)*s-1;
        if(x2>G_W-1) x2=G_W-1; if(y2>G_H-1) y2=G_H-1;
        if(x1>=0&&y1>=0&&x1<=x2&&y1<=y2){ gf_draw_rect(G_ctx,x1,y1,x2,y2); g_rects++; } }
      else cx++;
    }
  }
}
#define FS 0                   /* 8x16  */
#define FM 1                   /* 12x24 */
#define FB 2                   /* 24x48 bold: the state word, a short headline */
static int adv(int f,int s){ return (f==2?25:f?13:9)*s; }
/* text; bold = the font's bold form (8x16 and 12x24; the 24x48 font is bold already and is drawn
   twice, one pixel apart), with one pixel (times scale) more advance; sp = extra letter spacing */
static int text_sp(int f,int s,int x,int y,unsigned col,const char*t,int bold,int sp){
  int fb= bold&&f==FS? 3 : bold&&f==FM? 4 : f;
  gf_context_set_fgcolor(G_ctx,col);
  while(*t){ if(*t!=' '){ glyph(fb,s,x,y,(unsigned char)*t); if(bold&&f==FB) glyph(f,s,x+s,y,(unsigned char)*t); }
    x+=adv(f,s)+(bold?s:0)+sp; t++; }
  return x;
}
static int text(int f,int s,int x,int y,unsigned col,const char*t,int bold){ return text_sp(f,s,x,y,col,t,bold,0); }
static int text_w(int f,int s,const char*t,int bold){ return slen(t)*(adv(f,s)+(bold?s:0)); }
static void text_r(int f,int s,int xr,int y,unsigned col,const char*t,int bold){
  text(f,s,xr-text_w(f,s,t,bold),y,col,t,bold); }
/* a rounded 12x12 dot */
static void dot(unsigned c,int x,int y){ rct(c,x+2,y,x+9,y+11); rct(c,x,y+2,x+11,y+9); rct(c,x+1,y+1,x+10,y+10); }

/* ---- the full-screen pages (800x480) ---- */
#define X0   40
#define X1   759
#define COLX 460               /* the right column */
static void fs_chrome(void){
  rct(C_BG,0,0,G_W-1,G_H-1);
  text_sp(FM,1,X0,26,C_WHITE,"PCM-FORGE",1,7);
  text_r(FM,1,X1+1,26,C_GREY,"By hausofdub",0);
  rct(C_GOLD,X0,66,X1,67);
  rct(C_LINE,X0,412,X1,412);
}
static void tag(int x,int y,int st,int res,int ran){
  /* st: 0 waiting, 1 running, 2 finished; ran=0 at the end: not run */
  if(st==1)             text(FM,1,x,y,C_GOLD,"[>>]",1);
  else if(st==2&&res==R_FAIL) text(FM,1,x,y,C_RED,"[!!]",1);
  else if(st==2&&res==R_NOTREADY) text(FM,1,x,y,C_AMBER,"[!!]",1);
  else if(st==2)        text(FM,1,x,y,C_GREEN,"[OK]",0);
  else if(st==3||!ran)  text(FM,1,x,y,C_DARK,"[--]",0);
  else { text(FM,1,x,y,C_DARK,"[",0); text(FM,1,x+3*13,y,C_DARK,"]",0); }
}
/* the module rows: the RUNNING list (page 0), or an end page's list (page 1:
   waiting modules are "not run", and each row carries its module's headline) */
static void fs_rows(int x1,int y0,int ymax,int x2,int endpage){
  int i,rh,ty,n=g_nmod; char t[TXTLEN];
  if(n<1) return;
  rh=48; while(rh>26 && y0+n*rh>ymax) rh-=2;
  for(i=0;i<n;i++){
    int ry=y0+i*rh, st=m_state[i]; unsigned tc;
    if(ry+rh>ymax+2) break;
    ty=ry+(rh-24)/2;
    if(st==1&&!endpage) rct(C_ROW,x1-10,ry+1,x2+6,ry+rh-2);
    tag(x1,ty,st,m_res[i],!endpage);
    tc= st==1? C_WHITE : (st==2? (m_res[i]==R_FAIL? C_WHITE : C_TEXT) : (st==3? C_DARK : C_GREY));
    text(FM,1,x1+66,ty,tc,m_title[i],(st==1&&!endpage)||(st==2&&m_res[i]==R_FAIL));
    t[0]=0;
    if(!endpage){
      /* right of the title: the larger font when it fits beside this title */
      int room=x2-(x1+66+slen(m_title[i])*13)-10, f;
      if(st==2 && m_res[i]==R_FAIL) put_str(t,0,"failed");
      else if(st==2 && m_res[i]==R_NOTREADY) put_str(t,0,"not ready");
      else if(st==2) put_time(t,0,m_secs[i]);
      else if(st==3) put_str(t,0,"not run");
      else if(st==1 && g_n>=0 && g_m!=100){ int p=put_dec(t,0,(unsigned)g_n); t[p++]='/'; put_dec(t,p,(unsigned)g_m); }
      f= slen(t)*13<=room? FM : FS;
      if(t[0]) text_r(f,1,x2,f==FM?ty:ty+5,st==1?C_GOLD:(st==2&&m_res[i]==R_FAIL)?C_RED:(st==2&&m_res[i]==R_NOTREADY)?C_AMBER:st==3?C_DARK:C_GREY,t,0);
    } else {
      int tx=x1+66+19*13, maxc=(x2-tx)/13;
      if(st==3){ char a[96]; int q=put_str(a,0,"not run"); if(m_ntxt[i]>0&&m_txt[i][0][0]){ q=put_str(a,q,": "); q=put_str(a,q,m_txt[i][0]); } a[q]=0; fit(t,a,maxc); }
      else if(st==0) fit(t,"not run",maxc);
      else if(m_res[i]==R_FAIL) fit(t,"failed",maxc);
      else if(m_ntxt[i]>0 && m_txt[i][0][0]) fit(t,m_txt[i][0],maxc);
      else if(g_pseudo && m_last[i][0]) fit(t,m_last[i],maxc);
      else put_time(t,0,m_secs[i]);
      text(FM,1,tx,ty,(st==0||st==3)?C_DARK:C_GREY,t,0);
    }
  }
}
static void wrap2(const char*s,int maxc,char*l1,char*l2){
  int n=slen(s),i,cut=-1;
  if(n<=maxc){ fit(l1,s,maxc); l2[0]=0; return; }
  for(i=0;i<=maxc&&i<n;i++) if(s[i]==' ') cut=i;
  if(cut<=0){ for(i=0;i<maxc;i++) l1[i]=s[i]; l1[i]=0; fit(l2,s+maxc,maxc); return; }
  for(i=0;i<cut;i++) l1[i]=s[i]; l1[i]=0;
  fit(l2,s+cut+1,maxc);
}
static void bar(int x1,int y1,int x2,int y2,unsigned fillc,int full){
  int fill=g_fill_fp>>8;
  rct(C_EDGE,x1,y1,x2,y2);
  rct(C_ROW,x1+1,y1+1,x2-1,y2-1);
  if(full) rct(fillc,x1+1,y1+1,x2-1,y2-1);
  else if(g_n>=0){ if(fill>g_inner) fill=g_inner; if(fill>0) rct(fillc,x1+1,y1+1,x1+fill,y2-1); }
  else rct(fillc,x1+1+g_sweep,y1+1,x1+g_sweep+g_sweep_w,y2-1);
}

/* the RUNNING page, by region; b_sig[buffer][region] = what that buffer shows */
#define NREG 7
#define RG_CHROME 0
#define RG_LIST   1
#define RG_DOTS   2
#define RG_STEP   3
#define RG_BAR    4
#define RG_TIME   5
#define RG_FOOT   6
static unsigned b_sid[4], b_sig[4][NREG]; static int b_n=0;
static void buf_forget(void){ int i,j; for(i=0;i<4;i++) for(j=0;j<NREG;j++) b_sig[i][j]=0; }
static int buf_slot(unsigned sid){
  int i,j; for(i=0;i<b_n;i++) if(b_sid[i]==sid) return i;
  if(b_n>=4) b_n=0;
  b_sid[b_n]=sid; for(j=0;j<NREG;j++) b_sig[b_n][j]=0;
  return b_n++;
}
/* returns 1 when the whole page was drawn */
static int fs_running(int slot){
  unsigned sg[NREG], h; int i,full=0; unsigned*have=b_sig[slot];
  sg[RG_CHROME]=1; sg[RG_FOOT]=1;
  h=fnvu(2166136261u,(unsigned)g_nmod); h=fnvu(h,(unsigned)g_cur);
  for(i=0;i<g_nmod;i++){ h=fnv(h,m_title[i]); h=fnvu(h,(unsigned)(m_state[i]*8+m_res[i])); h=fnvu(h,m_secs[i]); }
  if(g_m!=100){ h=fnvu(h,(unsigned)g_n); h=fnvu(h,(unsigned)g_m); }
  sg[RG_LIST]=h|1;
  sg[RG_DOTS]=(unsigned)g_dot+1;
  sg[RG_STEP]=fnv(fnv(2166136261u,g_label)*31u,g_detail)|1;
  sg[RG_BAR]= g_n>=0? (fnvu(7u,(unsigned)(g_fill_fp>>8))|1) : (fnvu(9u,(unsigned)g_sweep)|1);
  h=fnvu(11u,g_elapsed); if(g_n>=0&&g_m==100) h=fnvu(h,(unsigned)(g_fill_fp>>8));
  sg[RG_TIME]=h|1;

  if(have[RG_CHROME]!=sg[RG_CHROME]){
    fs_chrome();
    rct(C_LINE,430,96,430,396);
    text(FB,1,COLX,112,C_GOLD,"RUNNING",0);
    for(i=0;i<NREG;i++) have[i]=0;
    have[RG_CHROME]=sg[RG_CHROME]; full=1;
  }
  if(have[RG_LIST]!=sg[RG_LIST]){
    if(!full) rct(C_BG,X0-12,90,424,406);
    text_sp(FS,1,X0,98,C_GREY,"ON THIS STICK",0,3);
    fs_rows(X0,126,402,406,0);
    have[RG_LIST]=sg[RG_LIST];
  }
  if(have[RG_DOTS]!=sg[RG_DOTS]){
    for(i=0;i<3;i++) dot(i==g_dot?C_GOLD:C_DIM,672+i*30,138);
    have[RG_DOTS]=sg[RG_DOTS];
  }
  if(have[RG_STEP]!=sg[RG_STEP]){
    char l1[TXTLEN], l2[TXTLEN]; int y=186;
    if(!full) rct(C_BG,COLX,180,X1,268);
    wrap2(g_label[0]?g_label:"working",23,l1,l2);
    text(FM,1,COLX,y,C_WHITE,l1,0); y+=28;
    if(l2[0]){ text(FM,1,COLX,y,C_WHITE,l2,0); y+=28; }
    if(g_detail[0]){ fit(l1,g_detail,23); text(FM,1,COLX,y,C_GREY,l1,0); }
    have[RG_STEP]=sg[RG_STEP];
  }
  if(have[RG_BAR]!=sg[RG_BAR]){
    bar(COLX,278,X1,291,C_GOLD,0);
    have[RG_BAR]=sg[RG_BAR];
  }
  if(have[RG_TIME]!=sg[RG_TIME]){
    char t[24];
    if(!full) rct(C_BG,COLX,302,X1,330);
    put_time(t,0,g_elapsed); text(FM,1,COLX,304,C_GREY,t,0);
    if(g_n>=0&&g_m==100){ int p=put_dec(t,0,(unsigned)muldiv(g_fill_fp>>8,100,g_inner)); t[p++]='%'; t[p]=0;
      text_r(FM,1,X1+1,304,C_GREY,t,0); }
    have[RG_TIME]=sg[RG_TIME];
  }
  if(have[RG_FOOT]!=sg[RG_FOOT]){
    text(FM,1,X0,432,C_WHITE,"Do not remove the USB stick or switch off",0);
    have[RG_FOOT]=sg[RG_FOOT];
  }
  return full;
}

/* ---- end pages ---- */
static int g_kind=R_OK, g_worst=0;      /* the end page and the module it is about */
static unsigned g_total=0;              /* run time shown on the end page */
static const char* kind_word(int k){
  return k==R_FAIL? "FAILED" : k==R_RESTART? "RESTART NEEDED" : k==R_NOTREADY? "NOT READY" : k==R_SESSION? "ACTIVE UNTIL RESTART" : "DONE"; }
static unsigned kind_col(int k){ return k==R_FAIL? C_RED : (k==R_RESTART||k==R_NOTREADY)? C_AMBER : k==R_SESSION? C_GOLD : C_GREEN; }
/* the module's text from line i0 on: line 0 is left out when it only repeats the end page's word */
static int first_line(int w,const char*word){
  const char*a; const char*b;
  if(m_ntxt[w]<1) return 0;
  for(a=m_txt[w][0],b=word; *a && *a==*b; a++,b++) ;
  return (*a==0 && *b==0)? 1 : 0;
}
static int count_ran(void){ int i,c=0; for(i=0;i<g_nmod;i++) if(m_state[i]==2) c++; return c; }
/* the small text right of the big word: what ran and how long */
static void end_info(char*t,int maxc){
  char a[96]; int p=0, w=g_worst;
  if(g_kind==R_FAIL){
    p=put_str(a,p,m_title[w]);
    if(m_n[w]>=0&&m_m[w]>0&&m_m[w]!=100){ p=put_str(a,p,"  step "); p=put_dec(a,p,(unsigned)m_n[w]); p=put_str(a,p," of "); p=put_dec(a,p,(unsigned)m_m[w]); }
  } else if(g_nmod==1&&!g_pseudo){ p=put_str(a,p,m_title[0]); p=put_str(a,p,"  "); p=put_time(a,p,g_total); }
  else if(g_nmod>1){ p=put_dec(a,p,(unsigned)count_ran()); p=put_str(a,p," of "); p=put_dec(a,p,(unsigned)g_nmod);
    p=put_str(a,p," modules  "); p=put_time(a,p,g_total); }
  else p=put_time(a,p,g_total);
  if(p>maxc){ p=put_time(a,0,g_total); if(p>maxc) a[0]=0; }
  for(p=0;a[p];p++) t[p]=a[p]; t[p]=0;
}
static void fs_end(int removed){
  int w=g_worst, k=g_kind, y, i, wend; char t[96];
  const char*word=kind_word(k);
  fs_chrome();
  wend=text(FB,1,X0,92,kind_col(k),word,0);
  end_info(t,(X1-wend-16)/13);
  if(t[0]) text_r(FM,1,X1+1,106,C_GREY,t,0);

  if(k==R_RESTART){
    const char*a= m_ntxt[w]>0? m_txt[w][0] : "The change takes effect when the PCM";
    const char*b= m_ntxt[w]>0? (m_ntxt[w]>1? m_txt[w][1] : "") : "next starts.";
    unsigned c1= removed? C_DARK : C_WHITE;
    text(FM,1,X0,156,C_TEXT,a,0); text(FM,1,X0,186,C_TEXT,b,0);
    rct(C_AMBER,X0,224,X1,225); rct(C_AMBER,X0,376,X1,377); rct(C_AMBER,X0,224,X0+1,377); rct(C_AMBER,X1-1,224,X1,377);
    if(removed) rct(C_ROW,X0+8,284,X1-8,358);
    text(FM,1,64,244,removed?C_DARK:C_AMBER,"1",1);
    text(FM,1,104,244,c1,"Remove the USB stick",!removed);
    if(removed) text(FM,1,104+22*13,244,C_GREEN,"done",0);
    text(FM,1,64,294,C_AMBER,"2",1);
    text(FM,1,104,294,C_WHITE,"Hold INFO + CAR together",1);
    text(FM,1,104,326,C_TEXT,"until the screen goes black",0);
    i=put_dec(t,0,(unsigned)count_ran()); i=put_str(t,i," of "); i=put_dec(t,i,(unsigned)g_nmod);
    i=put_str(t,i,g_nmod==1?" module finished  ":" modules finished  "); put_time(t,i,g_total);
    text(FM,1,X0,432,C_GREY,t,0);
    return;
  }
  if(k==R_OK && g_nmod==1 && m_ntxt[0]>0){
    /* one module with a verdict: the headline large when it fits */
    int big= slen(m_txt[0][0])<=28;
    if(big){ text(FB,1,X0,172,C_WHITE,m_txt[0][0],0); y=244; }
    else   { text(FM,1,X0,176,C_WHITE,m_txt[0][0],1); y=214; }
    for(i=1;i<m_ntxt[0];i++){ if(i==3) y+=10; text(FM,1,X0,y,i==3?C_GREY:C_TEXT,m_txt[0][i],0); y+=32; }
  } else if(k==R_OK){
    fs_rows(X0,166,400,X1,1);
  } else {
    /* FAILED / NOT READY / ACTIVE UNTIL RESTART: the module's own words, then the rows */
    int i0=first_line(w,word);
    const char*h= m_ntxt[w]>i0? m_txt[w][i0] : (k==R_FAIL? "A module reported a failure" : m_title[w]);
    text(FM,1,X0,160,C_WHITE,h,1); y=194;
    for(i=i0+1;i<m_ntxt[w]&&i<3;i++){ text(FM,1,X0,y,C_TEXT,m_txt[w][i],0); y+=30; }
    if(k==R_SESSION){ text(FM,1,X0,y,C_GREY,"A restart of the PCM switches it off again.",0); y+=30; }
    if(g_nmod>1) fs_rows(X0,y+12,372,X1,1);
    else if(m_ntxt[w]>3){ text(FM,1,X0,y+12,C_GREY,m_txt[w][3],0); }
    if(g_nmod>1 && m_ntxt[w]>3) text(FM,1,X0,378,C_GREY,m_txt[w][3],0);
  }
  text(FM,1,X0,432,k==R_OK?C_GREEN:C_WHITE,"You can remove the USB stick now",0);
}

/* ---- the small layer (480x240): v2's band under the image ---- */
#define S_TXT_Y  198
#define S_BAR_X1 24
#define S_BAR_X2 455
#define S_BAR_Y1 220
#define S_BAR_Y2 229
static const int S_DOT_X[3]={301,367,433};
#define S_DOT_Y  168
static const unsigned char DOT_RUN[11][2]={{4,6},{2,8},{1,9},{1,9},{0,10},{0,10},{0,10},{1,9},{1,9},{2,8},{4,6}};
static void small_band(int done){
  char right[24], lab[TXTLEN]; int rp=0, rw, maxc, fill=g_fill_fp>>8; const char*src;
  rct(C_BG,0,184,G_W-1,G_H-1);
  if(!done && g_n>=0){
    if(g_m==100){ rp=put_dec(right,rp,(unsigned)muldiv(fill,100,g_inner)); right[rp++]='%'; }
    else { rp=put_dec(right,rp,(unsigned)g_n); right[rp++]='/'; rp=put_dec(right,rp,(unsigned)g_m); }
    right[rp++]=' '; right[rp++]=' '; }
  rp=put_time(right,rp,done?g_total:g_elapsed);
  rw=rp*9;
  text(FS,1,S_BAR_X2+1-rw,S_TXT_Y,V2_TEXT2,right,0);
  src= done? ((m_ntxt[g_worst]>0)? m_txt[g_worst][0] : "done") : (g_label[0]? g_label : "working");
  maxc=(S_BAR_X2-rw-12-S_BAR_X1)/9; if(maxc<4) maxc=4;
  fit(lab,src,maxc); text(FS,1,S_BAR_X1,S_TXT_Y,V2_TEXT,lab,0);
  rct(C_EDGE,S_BAR_X1,S_BAR_Y1,S_BAR_X2,S_BAR_Y2);
  rct(V2_TRACK,S_BAR_X1+1,S_BAR_Y1+1,S_BAR_X2-1,S_BAR_Y2-1);
  if(done) rct(C_GOLD,S_BAR_X1+1,S_BAR_Y1+1,S_BAR_X2-1,S_BAR_Y2-1);
  else if(g_n>=0){ if(fill>g_inner) fill=g_inner; if(fill>0) rct(C_GOLD,S_BAR_X1+1,S_BAR_Y1+1,S_BAR_X1+fill,S_BAR_Y2-1); }
  else rct(C_GOLD,S_BAR_X1+1+g_sweep,S_BAR_Y1+1,S_BAR_X1+g_sweep+g_sweep_w,S_BAR_Y2-1);
}
static void small_dots(void){
  int d,r;
  for(d=0;d<3;d++){ if(d==g_dot) continue;
    rct(C_BG,S_DOT_X[d]-1,S_DOT_Y-1,S_DOT_X[d]+11,S_DOT_Y+11);
    gf_context_set_fgcolor(G_ctx,C_DIM);
    for(r=0;r<11;r++){ gf_draw_rect(G_ctx,S_DOT_X[d]+DOT_RUN[r][0],S_DOT_Y+r,S_DOT_X[d]+DOT_RUN[r][1],S_DOT_Y+r); g_rects++; }
  }
}
/* image + band; mode 0 running, 1 done */
static void small_image(unsigned char*px, unsigned iw, unsigned ih, unsigned stride, unsigned fmt, int mode){
  unsigned imgsurf=0;
  int dx=((int)G_W-(int)iw)/2, dy=((int)G_H-(int)ih)/2; if(dx<0) dx=0; if(dy<0) dy=0;
  gf_surface_attach(&imgsurf,G_dev,iw,ih,(int)stride,(int)fmt,0,(void*)px,0);
  gf_draw_begin(G_ctx);
  rct(0xff000000u,0,0,G_W-1,G_H-1);
  gf_draw_blit2(G_ctx,(void*)imgsurf,0, 0,0,(int)iw-1,(int)ih-1, dx,dy);
  if(G_W==480 && G_H==240){ if(mode==0) small_dots(); small_band(mode==1); }
  gf_draw_finish(G_ctx);
  gf_draw_end(G_ctx);
  gf_surface_free((void*)imgsurf);
}
/* an end state other than DONE on the small layer, drawn in code */
static void small_end(int removed){
  int w=g_worst, k=g_kind, y=96, i, i0, maxc=(G_W-48)/9; char t[TXTLEN];
  const char*word=kind_word(k);
  rct(C_BG,0,0,G_W-1,G_H-1);
  text_sp(FS,1,24,14,C_WHITE,"PCM-FORGE",1,5);
  text_r(FS,1,G_W-24,14,C_GREY,"By hausofdub",0);
  rct(C_GOLD,24,36,G_W-25,37);
  if(slen(word)<=16) text(FM,1,24,50,kind_col(k),word,1);
  else               text(FS,1,24,54,kind_col(k),word,1);
  if(k==R_RESTART){
    for(i=0;i<2&&i<m_ntxt[w];i++){ fit(t,m_txt[w][i],maxc); text(FS,1,24,y,C_TEXT,t,0); y+=20; }
    y=142;
    text(FS,1,24,y,removed?C_DARK:C_AMBER,"1",1); text(FS,1,48,y,removed?C_DARK:C_WHITE,"Remove the USB stick",0); y+=24;
    text(FS,1,24,y,C_AMBER,"2",1); text(FS,1,48,y,C_WHITE,"Hold INFO + CAR together",0); y+=20;
    text(FS,1,48,y,C_TEXT,"until the screen goes black",0);
    return;
  }
  if(g_nmod>1){ fit(t,m_title[w],maxc); text(FS,1,24,y-14,C_GREY,t,0); y+=8; }
  i0=first_line(w,word);
  for(i=i0;i<i0+3&&i<m_ntxt[w];i++){ fit(t,m_txt[w][i],maxc); text(FS,1,24,y,i==i0?C_WHITE:C_TEXT,t,i==i0); y+=22; }
  if(m_ntxt[w]<=i0){ text(FS,1,24,y,C_WHITE,k==R_FAIL?"A module reported a failure":m_title[w],1); y+=22; }
  if(k==R_SESSION) text(FS,1,24,y,C_GREY,"A restart of the PCM switches it off again.",0);
  text(FS,1,24,210,C_WHITE,"You can remove the USB stick now",0);
}

/* ============================ presenting ================================ */
static void show_ours(void){
  unsigned buf[3]; int rc;
  buf[0]=0; buf[1]=1; buf[2]=G_cid;
  rc=devctl(G_fd,LMGR_SHOW,buf,12,0);
  lg("  show ours rc="); lghx((unsigned)rc); lg("\n");
}
static unsigned char *g_rpx,*g_dpx; static unsigned g_rW,g_rH,g_rS,g_rF,g_dW,g_dH,g_dS,g_dF;
/* frame statistics for the log */
static unsigned st_n=0, st_ms=0, st_max=0, st_rects=0, st_noclock=0;
static unsigned st_tn=0, st_tms=0, st_tmax=0, st_trects=0, st_full=0, st_fullms=0, st_fullrects=0;
static void stats_line(void){
  if(!st_n) return;
  lg("  frames +"); lgdec(st_n); lg(": avg "); lgdec((unsigned)muldiv(1,(int)st_ms,(int)st_n)); lg(" ms, max "); lgdec(st_max);
  lg(" ms, avg "); lgdec((unsigned)muldiv(1,(int)st_rects,(int)st_n)); lg(" rects"); if(st_noclock) lg(" (no ms clock)"); lg("\n");
  st_tn+=st_n; st_tms+=st_ms; st_trects+=st_rects; if(st_max>st_tmax) st_tmax=st_max;
  st_n=0; st_ms=0; st_max=0; st_rects=0;
}
/* one frame: mode 0 = RUNNING, 1 = the end page, 2 = the end page after the stick
   was pulled. tag!=0: logged, and SHOW is sent after the update. */
static void present(const char*tag,int mode){
  unsigned gmsg[4], umsg[1], sid; int rc, full=1; long t0=ms_now(), t1;
  gmsg[0]=G_cid; gmsg[1]=gmsg[2]=gmsg[3]=0;
  rc=devctl(G_fd,LMGR_GETVFB,gmsg,sizeof gmsg,0); sid=gmsg[1];
  if(tag){ lg("  "); lg(tag); lg(" getvfb sid="); lghx(sid); lg("\n"); }
  if(!(rc==0&&sid)){ if(tag) lg("  >>> getvfb failed\n"); return; }
  if(g_surf){ gf_surface_free((void*)g_surf); g_surf=0; }
  gf_surface_attach_by_sid(&g_surf,G_dev,sid);
  gf_context_set_surface(G_ctx,(void*)g_surf);
  g_rects=0;
  if(G_full){
    int slot=buf_slot(sid);
    gf_draw_begin(G_ctx);
    if(mode==0) full=fs_running(slot);
    else { int j; fs_end(mode==2); for(j=0;j<NREG;j++) b_sig[slot][j]=0; }
    gf_draw_finish(G_ctx);
    gf_draw_end(G_ctx);
  } else if(mode==0){
    small_image(g_rpx,g_rW,g_rH,g_rS,g_rF,0);
  } else if(g_kind==R_OK && g_dpx){
    small_image(g_dpx,g_dW,g_dH,g_dS,g_dF,1);
  } else {
    gf_draw_begin(G_ctx);
    if(g_kind==R_OK){ rct(C_BG,0,0,G_W-1,G_H-1); text(FB,1,24,60,C_GREEN,"DONE",0); }
    else small_end(mode==2);
    gf_draw_finish(G_ctx);
    gf_draw_end(G_ctx);
  }
  umsg[0]=G_cid; devctl(G_fd,LMGR_UPDATE,umsg,sizeof umsg,0);
  t1=ms_now();
  { unsigned ms= (t0>=0&&t1>=t0)? (unsigned)(t1-t0) : 0; if(t0<0||t1<0) st_noclock=1;
    if(full){ st_full++; st_fullms+=ms; st_fullrects+=g_rects;
      if(st_full<=6||tag){ lg("  full draw: "); lgdec(g_rects); lg(" rects, "); lgdec(ms); lg(" ms\n"); } }
    else { st_n++; st_ms+=ms; st_rects+=g_rects; if(ms>st_max) st_max=ms; if(st_n>=40) stats_line(); } }
  if(tag) show_ours();
}

static void restore_oem(void){
  unsigned buf[2+MAX_OEM]; int i,rc;
  if(g_noem<=0){ lg(">>> no OEM cids parsed -> cannot restore (screen will be black until NAV/CAR)\n"); return; }
  buf[0]=0; buf[1]=(unsigned)g_noem;
  for(i=0;i<g_noem;i++) buf[2+i]=g_oem[i];
  rc=devctl(G_fd,LMGR_SHOW,buf,(unsigned)(8+4*g_noem),0);
  lg(">>> restore OEM show count="); lgdec((unsigned)g_noem); lg(" rc="); lghx((unsigned)rc); lg("\n");
}
static void cleanup_files(void){
  int i;
  rmfile("forge_modules",0); rmfile("forge_current",0); rmfile("forge_detail",0);
  rmfile("forge_progress",0); rmfile("forge_result",0);
  for(i=1;i<=MAXMOD;i++) rmfile("forge_result",i);
}
/* a crash: only free the layer. A kill (a second stick start, SIGHUP): put the
   OEM screen back first, as a normal end does. */
static void onfault(int sig){ (void)sig;
  if(g_reg && g_fd>=0){ unsigned u=g_cid; devctl(g_fd,LMGR_UNREGISTER,&u,4,0); } _exit(0); }
static void onterm(int sig){ (void)sig;
  if(g_reg && g_fd>=0){ unsigned u=g_cid; lg(">>> signal: restore + unregister\n"); if(still_ours("signal")) restore_oem(); devctl(g_fd,LMGR_UNREGISTER,&u,4,0); }
  _exit(0); }

/* is the stick still there? */
static int stick_here(void){ int f=open(g_probe_path,O_RDONLY,0); if(f<0) return 0; close(f); return 1; }
/* wait up to secs. Returns 1 as soon as the stick is gone (watch, two misses), 2 when the stock
   screen has taken the display back (a hard key: the user closed the page), 0 at the end of secs. */
static int hold_page(unsigned secs,int watch){
  unsigned start=g_elapsed; int miss=0, frame=0;
  for(;;){
    if(g_elapsed-start>=secs) return 0;
    usleep(FRAME_US); tick_clock(++frame);
    if(watch && g_probe){ if(stick_here()) miss=0; else if(++miss>=2) return 1; }
    if((frame&3)==0 && !still_ours("end page")) return 2;
  }
}

int main(int argc,char**argv){
  unsigned cmsg[3],rmsg[5],ureg;
  unsigned dev=0,ctx=0;
  unsigned char devinfo[256];
  int fd,rc,i,cid=(int)MY_CID,W=0,H=0,maxwait,hold,seen,small,frame,flagfail=0;
  const char *runp,*donep,*flagp;
  static const int SZ[][2]={{800,480},{480,240},{400,240},{320,240}};

  if(argc<4){ lg(">>> usage: forge_splash3 run.bin done.bin flagfile [maxwait] [hold] [small]\n"); return 1; }
  runp=argv[1]; donep=argv[2]; flagp=argv[3];
  maxwait=(argc>4)?myatoi(argv[4]):120; if(maxwait<1) maxwait=1; if(maxwait>86400) maxwait=86400;
  hold   =(argc>5)?myatoi(argv[5]):4;   if(hold<1) hold=1;
  small  =(argc>6)&&argv[6][0]=='s';
  g_flagp=flagp; g_probe_path=runp;
  { int cut=-1,n=slen(flagp); for(i=0;i<n;i++) if(flagp[i]=='/') cut=i;
    if(cut>=0&&cut<(int)sizeof(g_dir)-40){ for(i=0;i<=cut;i++) g_dir[i]=flagp[i]; g_dir[cut+1]=0; } else g_dir[0]=0; }

  openlog();
  { char p[224]; mkpath(p,"forge_splash.last",0); g_tlog=open(p,O_WRONLY|O_CREAT|O_TRUNC,0666); }
  lg("== forge_splash3 (full-screen status page; falls back to the 480x240 splash) ==\n");
  lg("files in: "); lg(g_dir); lg("\n");
  read_modules();
  if(g_nmod==0){ rmfile("forge_progress",0); pseudo_module(); lg("protocol: v2 (no forge_modules): one row\n"); }
  else { lg("protocol: "); lgdec((unsigned)g_nmod); lg(" module(s) listed\n"); }
  g_probe=stick_here();
  lg(g_probe?"stick watch: ":"stick watch: OFF, cannot open "); lg(runp); lg("\n");

  for(i=0;i<256;i++) devinfo[i]=0;
  rc=gf_dev_attach(&dev,0,devinfo); lg("gf_dev_attach rc="); lghx((unsigned)rc); lg("\n");
  fd=open("/dev/layermanager",O_RDWR); lg("open lmgr fd="); lghx((unsigned)fd); lg("\n");
  if(fd<0){ lg(">>> OPEN FAILED\n"); return 1; }
  cmsg[0]=cmsg[1]=cmsg[2]=0; devctl(fd,LMGR_CONNECT,cmsg,sizeof cmsg,0);
  lg("connect reply=["); lghx(cmsg[0]); lg(" "); lghx(cmsg[1]); lg("]\n");

  discover_oem_cids();

  if(small) lg("  'small' given: not asking for 800x480\n");
  for(i=small?1:0;i<4;i++){
    rmsg[0]=cid; rmsg[1]=SZ[i][0]; rmsg[2]=SZ[i][1]; rmsg[3]=0; rmsg[4]=0;
    rc=devctl(fd,LMGR_REGISTER,rmsg,sizeof rmsg,0);
    lg("  reg "); lgdec((unsigned)SZ[i][0]); lg("x"); lgdec((unsigned)SZ[i][1]); lg(" -> "); lghx(rmsg[4]);
    if(rc==0&&rmsg[4]){ W=SZ[i][0]; H=SZ[i][1]; lg(" GRANTED\n"); break; }
    { unsigned u=(unsigned)cid; devctl(fd,LMGR_UNREGISTER,&u,4,0); } lg("\n");
  }
  if(!W){ lg(">>> no size granted\n"); close(fd); return 2; }
  g_fd=fd; g_cid=(unsigned)cid; g_reg=1;
  G_full=(W==800&&H==480);
  if(G_full){ g_inner=(X1-1)-(COLX+1)+1; g_sweep_w=60; g_sweep_step=24; lg("layout: full screen\n"); }
  else {
    g_inner=(S_BAR_X2-1)-(S_BAR_X1+1)+1; g_sweep_w=80; g_sweep_step=36; lg("layout: small (v2 images + band)\n");
    g_rpx=load_blob(runp, g_run, (int)sizeof(g_run), &g_rW,&g_rH,&g_rS,&g_rF);
    g_dpx=load_blob(donep,g_done,(int)sizeof(g_done),&g_dW,&g_dH,&g_dS,&g_dF);
    if(!g_rpx){ unsigned u=(unsigned)cid; lg(">>> RUNNING blob failed\n"); devctl(fd,LMGR_UNREGISTER,&u,4,0); close(fd); return 1; }
  }
  signal(SIGSEGV,onfault); signal(SIGBUS,onfault); signal(SIGFPE,onfault); signal(SIGILL,onfault);
  signal(SIGTERM,onterm); signal(SIGINT,onterm); signal(SIGHUP,onterm);

  gf_context_create(&ctx);
  G_dev=(void*)dev; G_ctx=(void*)ctx; G_W=W; G_H=H; G_fd=fd; G_cid=(unsigned)cid;

  read_state();
  present("RUNNING",0);
  read_and_log_lmgr("after-RUNNING-show");

  seen=0; frame=0; tick_clock(frame);
  for(;;){
    int ff=open(flagp,O_RDONLY,0);
    if(ff>=0){ char c=0; read(ff,&c,1); close(ff); seen=1; flagfail=(c=='F'); break; }
    if(g_elapsed>=(unsigned)maxwait) break;
    usleep(FRAME_US); tick_clock(++frame);
    read_state();
    advance_animation();
    if((frame&(REFRESH-1))==0) buf_forget();
    present(0,0);
  }
  stats_line();
  lg(seen?">>> done-flag seen -> end page after ":">>> timeout, no done-flag -> teardown after ");
  lgdec(g_elapsed); lg("s ("); lgdec((unsigned)frame); lg(" frames)\n");
  lg("  frame cost: partial "); lgdec(st_tn); lg(" frames, avg "); lgdec((unsigned)muldiv(1,(int)st_tms,(int)st_tn));
  lg(" ms, max "); lgdec(st_tmax); lg(" ms, avg "); lgdec((unsigned)muldiv(1,(int)st_trects,(int)st_tn));
  lg(" rects; full "); lgdec(st_full); lg(" frames, avg "); lgdec((unsigned)muldiv(1,(int)st_fullms,(int)st_full));
  lg(" ms, avg "); lgdec((unsigned)muldiv(1,(int)st_fullrects,(int)st_full)); lg(" rects\n");

  if(seen){
    int removed=0;
    read_state();
    if(g_cur>0) finish_module(g_cur-1,1);
    read_marks(g_nmod);
    if(flagfail && g_cur>0 && m_res[g_cur-1]!=R_FAIL){ m_res[g_cur-1]=R_FAIL; lg("  the flag says FAIL\n"); }
    g_total=g_elapsed; g_kind=R_OK; g_worst=0;
    for(i=0;i<g_nmod;i++) if(m_state[i]==2 && m_res[i]>g_kind) g_kind=m_res[i];
    for(i=0;i<g_nmod;i++) if(m_state[i]==2 && m_res[i]==g_kind){ g_worst=i; break; }
    lg(">>> end page: "); lg(kind_word(g_kind)); lg("\n");
    still_ours("before the end page");
    present(kind_word(g_kind),1);
    /* the page may invite the user to pull the stick: no file stays open on it
       while the page is up (forge_splash.txt is opened again for the last lines) */
    if(g_log>=0){ lg("  (log files closed while the end page is up)\n"); close(g_log); g_log=-1; close(1); g_out=-1; }
    if(g_kind==R_OK){
      unsigned h=(unsigned)hold; for(i=0;i<g_nmod;i++) if(m_ntxt[i]>0 && h<15) h=15;
      removed=hold_page(h,1);
    } else if(g_kind==R_SESSION){
      removed=hold_page(hold>15?(unsigned)hold:15,1);
    } else if(g_kind==R_FAIL || g_kind==R_NOTREADY){
      removed=hold_page(g_probe?120:30,1);
    } else {
      removed=hold_page(g_probe?600:60,1);
      if(removed==1){ lg(">>> stick pulled after "); lgdec(g_elapsed-g_total); lg("s: step 1 ticked, 30 s more\n");
        present(0,2); if(hold_page(30,0)==2) removed=2; }
    }
    lg(removed==2?">>> end page closed: a key brought the stock screen back, ":removed?">>> end page closed: stick pulled, ":">>> end page closed: time, "); lgdec(g_elapsed-g_total); lg("s shown\n");
  }

  if(g_out<0 && g_logi>=0 && (!g_probe || stick_here())) g_log=open(LOGP[g_logi],O_WRONLY|O_CREAT|O_APPEND,0666);
  if(still_ours("before the restore")) restore_oem();
  else lg(">>> the stock screen is already back: nothing to restore\n");
  read_and_log_lmgr("after-restore");
  lg(">>> teardown: unregister...\n");
  ureg=(unsigned)cid; rc=devctl(fd,LMGR_UNREGISTER,&ureg,4,0); g_reg=0;
  lg("unregister rc="); lghx((unsigned)rc); lg("\n");
  sleep(1); close(fd);
  if(g_surf) gf_surface_free((void*)g_surf);
  gf_context_free((void*)ctx);
  cleanup_files();
  lg("== forge_splash3 done ==\n");
  if(g_log>=0) close(g_log);
  if(g_tlog>=0) close(g_tlog);
  return 0;
}
