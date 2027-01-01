// kp500 core runner:  core STATE.bin MILLISECONDS [-t addr[:count]] [-ring n] [-fb file.raw] [-log file] [-i2c] [-lcd]
#include "soc.h"
#include <time.h>
static u8 hot[65536]; typedef struct { u32 a; int n,max; } Hk; static Hk hk[256]; static int nhk; static u8 cov[0x8000000/2]; static const char*covf; static u32 tht; static double thf,thu; static FILE*thl; static u8 ths[0x8000000/2]; static u32 ring[4096],rp,last; static u32 ab[3][8]; static u64 nab; int ringn=40,abn=8,abp=1;
static void str(u32 a,char*o,int n){ int i=0; for(;i<n-1;i++){ u32 w=cpu_peek((a+i)&~3u); char c=w>>((a+i)&3)*8; if(c<32||c>126) break; o[i]=c; } o[i]=0; }
void soc_dump(const char*fn); int soc_state(const char*fn,int save); static void calls(u32 at); static int ncl; static int msgs; static u32 say[8]; static int nsay; 
static void speak(u32 at){ char f[256],o[700],t[128]; int n=0; u32 arg[12]; if(at==0x46578c6c||at==0x465923c6){ str(cpu_peek(cpu.r[13]),f,256); for(int i=0;i<12;i++) arg[i]=cpu_peek(cpu.r[13]+4+4*i); } else { int q=at==0x4664ebae; str(cpu.r[q],f,256); for(int i=0;i<3-q;i++) arg[i]=cpu.r[1+q+i]; for(int i=0;i<9;i++) arg[3-q+i]=cpu_peek(cpu.r[13]+4*i); } int k=0;
  for(char*p=f;*p&&n<500;p++){ if(*p!='%'){ o[n++]=*p; continue; } char sp[16]; int m=0; sp[m++]='%'; p++; while(*p&&m<12&&!strchr("diuxXscp%",*p)) { if(*p!='l'&&*p!='h') sp[m++]=*p; p++; } if(!*p) break; char c=*p; if(c=='%'){ o[n++]='%';continue; } u32 v=k<12?arg[k++]:0; if(c=='s'){ str(v,t,128); n+=sprintf(o+n,"%s",t); } else { sp[m++]=c=='p'?'x':c; sp[m]=0; n+=sprintf(o+n,sp,v); } } o[n]=0;
  static char prev[700]; static int rep; if(!strcmp(prev,o)){ rep++; return; } if(rep) printf("           (repeated %d times)\n",rep); rep=0; strcpy(prev,o); printf("%9.3f %x| %s\n",now/1e6,cpu.r[14]&~1u,o); }
static u32 *wp,wv,wa; void trace(u32 at){ if(wp&&*wp!=wv){ printf("%8.3f WATCH %x: %x -> %x by %x (now at %x) lr %x thread %x\n",now/1e6,wa,wv,*wp,last,at,cpu.r[14],cpu_peek(0xFFFF2408)); printf("  r0-r12"); for(int i=0;i<14;i++) printf(" %x",cpu.r[i]); printf("\n  path"); for(int i=ringn;i>0;i--) if(ring[(rp-i)&4095]!=ring[(rp-i+1)&4095]) printf(" %x",ring[(rp-i)&4095]); printf("\n  stack"); for(int i=0;i<60;i++) printf(" %x",cpu_peek(cpu.r[13]+i*4)); puts(""); wv=*wp; }  if(at-last>4u){ if(covf&&at-0x40000000u<0x8000000u) cov[(at-0x40000000u)>>1]|=1|(cpu.cpsr>>4&2); ring[rp++&4095]=at; if(tht&&at-0x40000000u<0x8000000u&&!ths[(at-0x40000000u)>>1]&&now>=thf&&now<thu&&*(u32*)phys(0xFFFF2408)==tht){ ths[(at-0x40000000u)>>1]=1; fprintf(thl,"%x %x %.3f r0 %x r1 %x\n",at,last,now/1e6,cpu.r[0],cpu.r[1]); } } last=at;
  for(int i=0;i<nsay;i++) if(say[i]==at) speak(at);
  if(ncl) calls(at);
  if(msgs&&at==0x4697d5a0){ char n[9]; str(cpu_peek(0xFFFF2408)+0x10,n,9); u32 m=cpu.r[1]; printf("%9.3f msg %06x from %-8s lr %x data %x %x %x %x\n",now/1e6,cpu_peek(m+8),n,cpu.r[14],cpu_peek(m+0x14),cpu_peek(m+0x18),cpu_peek(m+0x1c),cpu_peek(m+0x20)); }
  if(hot[at>>1&65535]) for(int i=0;i<nhk;i++) if(hk[i].a==at){ if(hk[i].n++<hk[i].max){ char s[4][64]; for(int k=0;k<4;k++) str(cpu.r[k],s[k],64); printf("%8.3f @%08x r0 %x%s%s r1 %x%s%s r2 %x%s%s r3 %x%s%s lr %x sp %x [r0] %x %x %x %x %x\n",now/1e6,at,cpu.r[0],*s[0]?" \"":"",s[0],cpu.r[1],*s[1]?" \"":"",s[1],cpu.r[2],*s[2]?" \"":"",s[2],cpu.r[3],*s[3]?" \"":"",s[3],cpu.r[14],cpu.r[13],cpu_peek(cpu.r[0]&~3u),cpu_peek((cpu.r[0]&~3u)+4),cpu_peek((cpu.r[0]&~3u)+8),cpu_peek((cpu.r[0]&~3u)+12),cpu_peek((cpu.r[0]&~3u)+16)); } } }
void note_abort(int data,u32 va,u32 fsr,u32 pc){ u32*a=ab[nab++%8%3]; (void)a; static int shown; if(shown++<abn) printf("%8.3f %s abort at %08x address %08x status %x  lr %x\n",now/1e6,data?"data":"fetch",pc,va,fsr,cpu.r[14]); if(shown==abp){ printf("  path:"); for(int i=ringn;i>0;i--) printf(" %x",ring[(rp-i)&4095]); printf("\n  stack:"); for(int i=0;i<48;i++) printf(" %x",cpu_peek(cpu.r[13]+i*4)); puts(""); } }

static double pkt[16]; static u32 pk[16][2]; static int npk; static void poke(u32 i){ if(pk[i][0]>=0xF0000000) *reg(pk[i][0])=pk[i][1]; else *(u32*)phys(pk[i][0])=pk[i][1]; printf("%8.3f poke %x = %x\n",now/1e6,pk[i][0],pk[i][1]); }
static struct { u64 at; u32 a,r[4]; const char*s[4]; int st; } cl[1024]; static int incall=-1; static u32 svr[16],svpc,svps;   // -call: run one of the phone's own functions at a quiet moment
static void calls(u32 at){
  if(incall>=0){ if(at!=0x46549fd0) return; printf("%8.3f call %x %s returned %x\n",now/1e6,cl[incall].a,cl[incall].s[0]?cl[incall].s[0]:"",cpu.r[0]); incall=-1; }
  else { if(at!=0x46549fd4) return; u32 n=cpu_peek(cpu_peek(0xFFFF2408)+0x10); if((n&0xFFFFFF)==0x007366) return;   // never inside the file system's own task
    int any=0; for(int i=0;i<ncl;i++) any|=!cl[i].st&&now>=cl[i].at; if(!any) return; memcpy(svr,cpu.r,64); svpc=at; svps=cpu.cpsr; }
  memcpy(cpu.r,svr,64);
  for(int i=0;i<ncl;i++) if(!cl[i].st&&now>=cl[i].at){ cl[i].st=1; incall=i;
    for(int k=0;k<4;k++){ cpu.r[k]=cl[i].r[k]; if(cl[i].s[k]){ u32 n=strlen(cl[i].s[k])+1,t=cpu.r[13]=(cpu.r[13]-n)&~7u; for(u32 j=0;j<n;j++){ u32 pa;int f; if(cpu_translate(t+j,1,1,&pa,&f)) *(phys(pa))=cl[i].s[k][j]; } cpu.r[k]=t; } }
    cpu.r[14]=0x46549fd0; cpu.pc=cl[i].a&~1u; if(cl[i].a&1) cpu.cpsr|=32; else cpu.cpsr&=~32u; return; }
  cpu.pc=svpc; cpu.cpsr=svps; }
static int tp[256][3],ntp; static double tpt[256]; static void tap(u32 i){ if(tp[i][0]==-2){ src_raise(tp[i][1]); return; } if(tp[i][0]<0) soc_key(tp[i][1],tp[i][2]); else soc_touch(tp[i][0],tp[i][1],tp[i][2]); }   // -tap MS X Y HOLD_MS, -key MS POSITION HOLD_MS, -irq MS SERVICE_REGISTER
// -live: pictures go to standard output, touches and commands come from standard input, one per line: "d X Y", "m X Y", "u", "k POSITION DOWN", "save FILE", "restart FILE" (FILE = state at power-on), "quit". Log goes to FILE.
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <windows.h>
#else
#include <unistd.h>
#include <pthread.h>
#define WINAPI
#define MemoryBarrier() __sync_synchronize()
#define DWORD void*
#define ULONGLONG unsigned long long
#define _dup dup
#define _fdopen fdopen
#define _setmode(a,b)
#define Sleep(ms) usleep((unsigned)(size_t)(ms)*1000)
static ULONGLONG GetTickCount64(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000ull+t.tv_nsec/1000000; }
static void CreateThread(void*a,int b,void*(*f)(void*),void*c,int d,void*e){ pthread_t t; pthread_create(&t,0,f,c); }
#endif
typedef struct { char k; int x,y; char s[490]; } In; static In inq[1024]; static volatile u32 inw,inr;
static DWORD WINAPI reader(void*a){ (void)a; char l[500]; while(fgets(l,500,stdin)){ In q={0}; l[strcspn(l,"\r\n")]=0; q.k=l[0]; if(!strncmp(l,"save ",5)){ q.k='s'; strncpy(q.s,l+5,199); } else if(!strncmp(l,"restart ",8)){ q.k='r'; strncpy(q.s,l+8,199); } else if(!strncmp(l,"do ",3)){ q.k='c'; strncpy(q.s,l+3,489); } else sscanf(l+1,"%d %d",&q.x,&q.y); while(inw-inr>=1023) Sleep(5); inq[inw&1023]=q; MemoryBarrier(); inw++; } In q={'q'}; inq[inw&1023]=q; MemoryBarrier(); inw++; return 0; }
static void put(FILE*o,char k,const void*d,u32 n){ u32 h[2]={(u32)k|0x4B500000,n}; fwrite(h,1,8,o); fwrite(d,1,n,o); fflush(o); }
// Sound for the live window: everything becomes 44100 Hz stereo, gathered per time slice and sent as an 'A' packet.
static s16 snb[65536]; static u32 an; static double aph; static s16 al,ar;
static void pcm_live(const s16*p,int n,int ch,int hz){ double st=hz/44100.0; for(int i=0;i<n;i++){ s16 l=p[i*ch],r=p[i*ch+ch-1]; while(aph<1){ if(an<65534){ snb[an++]=(s16)(al+(l-al)*aph); snb[an++]=(s16)(ar+(r-ar)*aph); } aph+=st; } aph-=1; al=l; ar=r; } }
#ifdef HPROF
#include "hprof.h"
#endif
static u8 REG_bit9(u32 a){ return *reg(a)>>9&1; }
static void live(const char*log){ int fd=_dup(1); _setmode(fd,_O_BINARY); FILE*o=_fdopen(fd,"wb"); freopen(log,"w",stdout); CreateThread(0,0,reader,0,0,0); static u8 old[192000]; int x=0,y=0; u64 hold=0,base=now; ULONGLONG t0=GetTickCount64(),ts=t0; u64 ns=now; soc_pcm=pcm_live; src_raise(0xF41000D8); u8 lights[2]={255,255}; int easy=0;   // old saves were made while the headset pin read wrong: have the phone look again
  for(;;){ while(inr!=inw&&now>=hold){ In q=inq[inr&1023]; inr++; if(q.k=='q'){ fclose(o); return; } if(q.k=='r'){ extern int soc_keep; soc_keep=1; soc_state(q.s,0); soc_keep=0; now=now?now:1; hold=0; base=ns=now; t0=ts=GetTickCount64(); easy=0; continue; }   // power-cycle: fresh start, same flash
    if(q.k=='c'){ u8 r=ctl(q.s); if(strcmp(q.s,"info")) put(o,'C',&r,1); break; }
    if(q.k=='s'){ int ok=soc_state(q.s,1); put(o,'S',ok?"1":"0",1); continue; } if(q.k=='k'){ soc_key(q.x,q.y); hold=now+80000000; break; } if(q.k!='u'){ x=q.x;y=q.y; } soc_touch(x,y,q.k!='u'); if(q.k!='m') hold=now+60000000; else if(inr!=inw&&inq[inr&1023].k=='m') continue; break; }
    soc_run(20000000);
    // The phone's processor runs as fast as this PC allows (real one: 175-312 MHz). If phone time falls more than 70 ms behind, it is slowed a step per slice (the page holds 200 ms of sound in reserve); once level again, it speeds up a step every 100 ms.
    { double lag=(double)(GetTickCount64()-t0)-(now-base)/1e6; if(lag>70){ easy=0; if(soc.nsper<12) soc.nsper++; } else if(lag<15&&++easy>=5){ easy=0; if(soc.nsper>4) soc.nsper--; } }
    { u8 l[2]={REG_bit9(0xF43001BC),*(u8*)phys(0x4013a514)}; if(memcmp(l,lights,2)){ memcpy(lights,l,2); put(o,'L',l,2); } }   // key lamps (pin 9Dh) and the screen light level the firmware has set
    for(const char*t;(t=ctl_said());) put(o,'E',t,(u32)strlen(t));
    if(an){ put(o,'A',snb,an*2); an=0; } u8*f=phys(0x41ca4348); if(memcmp(old,f,sizeof old)){ memcpy(old,f,sizeof old); put(o,'F',old,sizeof old); }
    ULONGLONG t=GetTickCount64(); if(t-ts>=1000){ u32 v[3]={(u32)(now/1000000),(u32)((now-ns)/10000/(t-ts)),1000/soc.nsper}; put(o,'T',v,12); ts=t; ns=now; fflush(stdout); }
    double ahead=(now-base)/1e6-(double)(t-t0); if(now<11500000000ull){ base=now; t0=t; soc.nsper=10; } else if(ahead>2) Sleep((int)ahead); else if(ahead<-200){ base=now; t0=t; } if(ferror(o)) return; } }
// -hletest: each shortcut against LG's own code on random data: registers, flags and a 64 KB piece of memory must come out identical
static u32 rn(void){ static u32 x=2463534242u; x^=x<<13;x^=x>>17;x^=x<<5; return x; }
static void hletest(u32 M){ extern int hle; static u8 m0[65536],m1[65536]; u8*m=phys(M); int bad=0; u64 save=cpu.count; cpu_mode(0xD3);   // M = a free piece of memory; interrupts off
  for(int t=0;t<6000;t++){ int w=t%3; u32 r0[16],r1[16],f1,stop,st; for(int i=0;i<65536;i+=4) if(t<3||!(rn()&15)) *(u32*)(m+i)=rn();
    for(int i=0;i<15;i++) r0[i]=rn(); u32 sp=r0[13]=M+0xF000+(rn()&63)*8; u32*a=(u32*)(m+(sp-M)); r0[14]=0x475c7d1c; u32 go;
    if(w==0){ go=0x475cb500;stop=0x475c7d1c; r0[0]=rn()%33; r0[1]=M+0x1000+(rn()%256)*4; r0[3]=rn()%8192; a[0]=rn()%8192; for(int i=0;i<4;i++) a[1+i]=sp+0x40+i*4; a[5]=rn()&1; }
    else if(w==1){ go=0x46faec7a;stop=0x46faec7e; r0[3]=rn()%40; r0[4]=rn()%240; r0[2]=M+0x2000+(rn()%512)*2; r0[0]=M+0x4000+(rn()%512)*4; }
    else { go=0x47603604;stop=0x475c7d1c; u32 n=rn()%200; r0[0]=M+(rn()&1023);r0[1]=M+0x2000+(rn()&1023); for(u32 i=0;i<=n;i++) m[r0[0]-M+i]=m[r0[1]-M+i]=i==n?0:1+rn()%255; if(rn()&1) m[r0[1]-M+rn()%(n+1)]^=1; }
    memcpy(m0,m,65536);
    for(hle=0;hle<2;hle++){ memcpy(m,m0,65536); memcpy(cpu.r,r0,64); cpu.cpsr=0xD3|(w==1?32:0)|(rn()&0xF0000000&0)|(t<<28); cpu.pc=go; cpu.attn=0; for(st=0;st<20000&&cpu.pc!=stop;st++) cpu_run(1);
      if(!hle){ memcpy(r1,cpu.r,60); f1=cpu.cpsr; memcpy(m1,m,65536); } else if(st==20000||memcmp(r1,cpu.r,60)||f1!=cpu.cpsr||memcmp(m1,m,65536)){ if(bad++<5){ printf("shortcut %d differs (case %d, %d steps, flags %x %x)\n",w,t,st,f1,cpu.cpsr); for(int i=0;i<15;i++) if(r1[i]!=cpu.r[i]) printf("  r%d %x should be %x\n",i,cpu.r[i],r1[i]); for(int i=0;i<65536;i+=4) if(*(u32*)(m+i)!=*(u32*)(m1+i)){ printf("  memory +%x\n",i); break; } } } } hle=1; }
  printf("shortcuts: 6000 cases, %d wrong\n",bad); cpu.count=save; }
static int bya(const void*a,const void*b){ return ((Seen*)a)->ord<((Seen*)b)->ord?-1:1; }
static FILE*pcmf; static void pcm_file(const s16*p,int n,int ch,int hz){ u32 h[4]={(u32)(now/1000),n,ch,hz}; fwrite(h,4,4,pcmf); fwrite(p,2,n*ch,pcmf); }   // -pcm FILE: every sound buffer with its time; sound.py turns it into a WAV
void ctl_when(double,const char*);
int main(int c,char**v){ setvbuf(stdout,0,_IOFBF,1<<16); soc_init(); if(!soc_load(v[1])){ puts("cannot load state"); return 1; } double ms=atof(v[2]); const char*fbf=0,*lf=0,*df=0,*from=0,*save=0,*onand=0,*livef=0; const char*rest=0,*simn_=0,*dos[64]; double dot[64]; int ndo=0; int mem=0,nsf=0; u32 ht=0; u32 ma[16],mn[16];
  for(int i=3;i<c;i++){ if(!strcmp(v[i],"-hletest")) ht=strtoul(v[++i],0,16); else if(!strcmp(v[i],"-nohle")){ extern int hle; hle=0; } else if(!strcmp(v[i],"-ns")) nsf=atoi(v[++i]); else if(!strcmp(v[i],"-w")){ extern u32 wlo,whi; wlo=strtoul(v[++i],0,16); whi=strtoul(v[++i],0,16); } else if(!strcmp(v[i],"-pcm")){ pcmf=fopen(v[++i],"wb"); soc_pcm=pcm_file; } else if(!strcmp(v[i],"-t")){ char*e; u32 a=strtoul(v[++i],&e,16); hk[nhk++]=(Hk){a,0,*e==':'?atoi(e+1):20}; hot[a>>1&65535]=1; } else if(!strcmp(v[i],"-nand")){ FILE*f=fopen(v[++i],"rb"); if(f){ fread(nand,2112,2048*64,f);fclose(f); } else puts("no nand file"); } else if(!strcmp(v[i],"-poke")){ pkt[npk]=atof(v[++i]); pk[npk][0]=strtoul(v[++i],0,16); pk[npk][1]=strtoul(v[++i],0,16); npk++; } else if(!strcmp(v[i],"-tap")){ double at=atof(v[++i]); int x=atoi(v[++i]),y=atoi(v[++i]); double h=atof(v[++i]); for(int k=0;k<2;k++){ tpt[ntp]=at+k*h; tp[ntp][0]=x; tp[ntp][1]=y; tp[ntp++][2]=!k; } } else if(!strcmp(v[i],"-key")){ double at=atof(v[++i]); int y=atoi(v[++i]); double h=atof(v[++i]); for(int k=0;k<2;k++){ tpt[ntp]=at+k*h; tp[ntp][0]=-1; tp[ntp][1]=y; tp[ntp++][2]=!k; } } else if(!strcmp(v[i],"-irq")){ tpt[ntp]=atof(v[++i]); tp[ntp][0]=-2; tp[ntp++][1]=(int)strtoul(v[++i],0,16); } else if(!strcmp(v[i],"-live")) livef=v[++i]; else if(!strcmp(v[i],"-sd")) sd_insert(v[++i]); else if(!strcmp(v[i],"-sim")) simn_=v[++i]; else if(!strcmp(v[i],"-restart")) rest=v[++i]; else if(!strcmp(v[i],"-do")){ dot[ndo]=atof(v[++i]); dos[ndo++]=v[++i]; } else if(!strcmp(v[i],"-simlog")){ extern int simlog; simlog++; } else if(!strcmp(v[i],"-sdlog")){ extern int sdlog; sdlog=1; } else if(!strcmp(v[i],"-from")) from=v[++i]; else if(!strcmp(v[i],"-save")) save=v[++i]; else if(!strcmp(v[i],"-task")){ tht=strtoul(v[++i],0,16); thf=atof(v[++i])*1e6; thu=atof(v[++i])*1e6; thl=fopen(v[++i],"w"); } else if(!strcmp(v[i],"-call")){ cl[ncl].at=(u64)(atof(v[++i])*1e6); cl[ncl].a=strtoul(v[++i],0,16); for(int k=0;k<4;k++){ i++; if(v[i][0]==':'){ cl[ncl].s[k]=v[i]+1; } else cl[ncl].r[k]=strtoul(v[i],0,16); } ncl++; } else if(!strcmp(v[i],"-msgs")) msgs=1; else if(!strcmp(v[i],"-calls")){ double at=atof(v[i+1]); u32 a=strtoul(v[i+2],0,16); FILE*f=fopen(v[i+3],"r"); char l[256]; i+=3; while(f&&fgets(l,256,f)&&ncl<1024){ l[strcspn(l,"\r\n")]=0; cl[ncl].at=(u64)(at*1e6); cl[ncl].a=a; cl[ncl++].s[0]=strdup(l); } if(f) fclose(f); } else if(!strcmp(v[i],"-outnand")) onand=v[++i]; else if(!strcmp(v[i],"-cov")) covf=v[++i]; else if(!strcmp(v[i],"-say")) say[nsay++]=strtoul(v[++i],0,16); else if(!strcmp(v[i],"-ring")) ringn=atoi(v[++i]); else if(!strcmp(v[i],"-w")) wa=strtoul(v[++i],0,16); else if(!strcmp(v[i],"-abp")) abp=atoi(v[++i]); else if(!strcmp(v[i],"-ab")) abn=atoi(v[++i]); else if(!strcmp(v[i],"-fb")) fbf=v[++i]; else if(!strcmp(v[i],"-log")) lf=v[++i]; else if(!strcmp(v[i],"-dump")) df=v[++i]; else if(!strcmp(v[i],"-i2c")) soc.vi2c=1; else if(!strcmp(v[i],"-dsp")) soc.vdsp=1; else if(!strcmp(v[i],"-lcd")) soc.vlcd=1; else if(!strcmp(v[i],"-m")){ ma[mem]=strtoul(v[++i],0,16);mn[mem++]=atoi(v[++i]); } }
  if(from&&!soc_state(from,0)){ puts("cannot load save state"); return 1; } if(rest){ extern int soc_keep; soc_keep=1; if(!soc_state(rest,0)) puts("cannot restart"); soc_keep=0; } if(simn_){ char t[300]; sprintf(t,"sim %.280s",simn_); ctl(t); } for(int i=0;i<ndo;i++) ctl_when(dot[i],dos[i]); for(int i=0;i<npk;i++) after(pkt[i]*1e6>now?(u64)(pkt[i]*1e6)-now:0,poke,i); for(int i=0;i<ntp;i++) after(tpt[i]*1e6>now?(u64)(tpt[i]*1e6)-now:0,tap,i);
  if(nsf) soc.nsper=nsf; if(ht){ hletest(ht); return 0; }
  if(wa){ wp=(u32*)phys(wa);wv=*wp; } 
#ifdef HPROF
  hp_go();
#endif
  clock_t t0=clock(); if(livef) live(livef); else { u64 end=(u64)(ms*1e6); if(end>now) soc_run(end-now); } double s=(double)(clock()-t0)/CLOCKS_PER_SEC;
  printf("\n%.1f ms of phone time in %.2f s, %.0f million instructions (%.0f MIPS), idle %.0f%%\n",now/1e6,s,cpu.count/1e6,cpu.count/1e6/(s>0?s:1),100.0*soc.idle/now);
  printf("pc %08x cpsr %08x lr %08x sp %08x mmu %d | aborts %llu swi %llu irqs %llu undefined %llu (last %08x at %08x)\n",cpu.pc,cpu.cpsr,cpu.r[14],cpu.r[13],cpu.sctlr&1,cpu.aborts,cpu.swi,cpu.irqs,cpu.undefs,cpu.lastund,cpu.lastundpc);
  printf("r0-r12"); for(int i=0;i<13;i++) printf(" %x",cpu.r[i]); printf("\nrecent:"); for(int i=ringn;i>0;i--) printf(" %x",ring[(rp-i)&4095]);
  printf("\nnand reads %u writes %u erases %u chains %u errors %u unknown %u | i2c %u | lcd frames %u pixels %llu | stray %llu (%08x pc %08x)\n",soc.nread,soc.nprog,soc.nerase,soc.chains,soc.nanderr,soc.nandunk,soc.i2cn,soc.frames,soc.pixels,soc.stray,soc.straya,soc.straypc);
#ifdef HPROF
  hp_end();
#endif
#ifdef PROF
  { extern u32 prof[]; FILE*f=fopen("dump/sim/prof.bin","wb"); fwrite(prof,4,0x8000000>>5,f); fclose(f); }
#endif
  printf("dma"); for(int i=0;i<8;i++) printf(" %u",soc.dmas[i]); printf(" | irqs taken:"); for(int i=0;i<256;i++) if(soc.irqcount[i]) printf(" %d:%u",i,soc.irqcount[i]); printf(" | enabled:"); for(int i=0;i<170;i++){ u32 q=*reg(0xF2800030+i*4); if(q) printf(" %d=%x",i,q); } puts("");
  for(int i=0;i<nhk;i++) printf("hook %08x hit %d\n",hk[i].a,hk[i].n);
  for(int i=0;i<mem;i++) for(u32 k=0;k<mn[i];k+=8){ printf("%08x",ma[i]+k*4); for(u32 j=k;j<k+8&&j<mn[i];j++) printf(" %08x",cpu_peek(ma[i]+j*4)); puts(""); }
  Seen*t=soc.seen[0]; printf("most read:"); for(int k=0;k<8;k++){ Seen*b=0; for(int i=0;i<32768;i++) if(t[i].n&&(!b||t[i].n>b->n)) b=t+i; if(b){ printf(" %08x x%u=%x (pc %x)",b->a,b->n,b->v,b->first); b->n=0; } } puts("");
  if(lf){ FILE*f=fopen(lf,"w"); for(int w=0;w<2;w++){ qsort(soc.seen[w],32768,sizeof(Seen),bya); for(int i=0;i<32768;i++) if(soc.seen[w][i].a){ Seen*q=&soc.seen[w][i]; fprintf(f,"%c %08x x%u first %x last %x pc %x\n",w?'W':'R',q->a,q->n,q->v0,q->v,q->first); } } fclose(f); }
  if(fbf){ FILE*f=fopen(fbf,"wb"); fwrite(fb,1,sizeof fb,f); fclose(f); }
  if(covf){ FILE*f=fopen(covf,"w"); for(u32 i=0;i<sizeof cov;i++) if(cov[i]) fprintf(f,"%x %c\n",0x40000000+i*2,cov[i]&2?'t':'a'); fclose(f); }
  if(onand){ FILE*f=fopen(onand,"wb"); printf("flash image written: %s\n",f&&fwrite(nand,1,276824064u,f)==276824064u?"ok":"FAILED"); if(f) fclose(f); }
  if(save) printf("saved state: %s\n",soc_state(save,1)?"ok":"FAILED");
  if(df) soc_dump(df);
  return 0; }
