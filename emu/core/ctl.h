// What the outside world does to the phone. One command per line: "sd FILE", "sd -", "sim NAME|NUMBER", "sim -".

// Running the phone's own functions. When something is waiting, the first instruction of its memory-request function becomes an undefined one. The next task that gets there
// is borrowed: its registers are put aside, the function runs on a stack of its own (memory asked from the phone the first time), and when it returns everything goes on as before.
#define GATE 0x46549fd4u
#define GATEOP 0xE92D40F8u          // push {r3-r7,lr}
static u32 spare;
typedef struct { u32 a,r[4]; u8 buf[768]; int n,arg,msg; } Run; static Run rq[32]; static u32 rqw,rqr; static int running,armed,runlog; static u32 rs[16],rpsr,rthread;
static void arm(u32 x){ (void)x; *(u32*)phys(GATE)=0xE7F0DEF0; armed=1; }
static void disarm(void){ *(u32*)phys(GATE)=GATEOP; armed=0; }
static void enter(void){ Run*q=&rq[rqr&31]; cpu.attn=1; cpu.r[14]=GATE; if(!spare){ running=2; cpu.r[0]=0x20000; cpu.pc=0x4653102a; cpu.cpsr|=32; return; }
  running=1; memcpy(cpu.r,q->r,16); if(q->arg>=0){ for(int i=0;i<768;i+=4){ u32 pa; int f; if(cpu_translate(spare+i,1,1,&pa,&f)) *(u32*)phys(pa)=*(u32*)(q->buf+i); } cpu.r[q->arg]=spare; } cpu.r[13]=spare+0x1F000; cpu.pc=q->a&~1u; cpu.cpsr=(cpu.cpsr&~32u)|(q->a&1?32:0); }
static int calls_trap(u32 at);
int ctl_trap(u32 at){ if(at!=GATE) return calls_trap(at); if(!armed) return 0; u32 th=cpu_peek(0xFFFF2408),name=th?cpu_peek(th+0x10):0;
  if(running==2&&th==rthread&&cpu.r[13]==rs[13]){ spare=(cpu.r[0]+7)&~7u; if(!spare){ rqr=rqw; running=0; memcpy(cpu.r,rs,64); cpu.cpsr=rpsr; cpu.pc=GATE; disarm(); cpu.attn=1; return 1; } enter(); return 1; }
  if(running==1&&th==rthread&&cpu.r[13]==spare+0x1F000){ if(runlog) printf("%8.3f ran %x -> %x\n",now/1e6,rq[rqr&31].a,cpu.r[0]); Run*q=&rq[rqr&31]; if(q->msg){ u32 m=cpu.r[0]; if(m){ for(int i=0;i<q->msg;i+=4){ u32 pa; int f; if(cpu_translate(m+i,1,1,&pa,&f)) *(u32*)phys(pa)=*(u32*)(q->buf+i); } q->msg=0; q->arg=-1; q->a=0x4655583d; q->r[0]=m; enter(); return 1; } } rqr++; running=0; if(rqr!=rqw){ enter(); return 1; } memcpy(cpu.r,rs,64); cpu.cpsr=rpsr; cpu.pc=GATE; disarm(); cpu.attn=1; return 1; }
  if(!running&&rqr!=rqw&&(cpu.cpsr&31)==0x13&&th&&(name&0xFFFFFF)!=0x007366){ memcpy(rs,cpu.r,64); rpsr=cpu.cpsr; rthread=th; enter(); return 1; }
  u32 v[6]={cpu.r[3],cpu.r[4],cpu.r[5],cpu.r[6],cpu.r[7],cpu.r[14]}; cpu.r[13]-=24; for(int i=0;i<6;i++){ u32 pa; int f; if(cpu_translate(cpu.r[13]+i*4,1,1,&pa,&f)) *(u32*)phys(pa)=v[i]; } cpu.pc=GATE+4; return 1; }   // not ours: do what the instruction did
static void run_fn(u32 a,const u32*r,int arg,const void*buf,int n){ Run*q=&rq[rqw&31]; memset(q,0,sizeof*q); q->a=a; q->arg=buf?arg:-1; if(r) memcpy(q->r,r,16); if(buf) memcpy(q->buf,buf,n); rqw++; if(!armed) arm(0); }
// a message to the phone's own programs: asked for with its number, filled in, sent
static void run_msg(u32 id,const void*b,int n){ u32 r[4]={id}; run_fn(0x46555833,r,-1,0,0); Run*q=&rq[(rqw-1)&31]; memcpy(q->buf,b,n); *(u16*)q->buf=id; q->msg=n; }
// Network: what the modem would report. 465a8e23 = registration, 465a9007 = cell, 465a8e01 = signal (0-63).
static struct { int on,bars,mcc,mnc,told,wait,battery,spare[9]; char name[17],num[20]; } net={1,5,1,1,-1,0,-1,{0},"Dough","+15551234"};
static void net_signal(void){ static const u8 rx[6]={0,5,7,10,13,35}; u8 v[4]={rx[net.bars<0?0:net.bars>5?5:net.bars]}; run_fn(0x465a8e01,0,0,v,4); }   // levels from the phone's own table of bars
static void net_report(int on){ u8 b[32]={0}; u16*h=(u16*)b; b[0]=b[3]=on?0:2; b[2]=0xFF; b[6]=1; h[4]=net.mcc;h[5]=net.mnc; run_fn(0x465a8e23,0,0,b,32); net.told=on;
  if(on){ memset(b,0,32); h[0]=net.mcc;h[1]=net.mnc; *(u32*)(b+4)=0x1234; h[4]=0x0101; b[10]=1; b[15]=1; run_fn(0x465a9007,0,0,b,32); net_signal(); net.wait=6; } }
#include "calls.h"
static void net_battery(void){ u32 v[5]={0,1,2,0,4}; v[3]=net.battery<0?3:net.battery; run_msg(0x2F44,v,20); }   // 0-5; 2 and less = empty
// once a second of phone time: after the start, a phone with a SIM finds the network; the phone lowers its bars one step per report, so each change is told six times
static void net_tick(void){ if(now<16000000000ull) return; calls_hook(); if(rqw!=rqr) return; if(net.battery>=0&&!net.spare[0]&&now>20000000000ull){ net.spare[0]=1; net_battery(); return; } int want=sc.in&&net.on; if(net.told!=want&&(want||net.told==1)) net_report(want); else if(net.told==1&&net.wait>0){ net.wait--; net_signal(); } }
static char cmds[64][500]; static int ncmd;
static void ctl_info(void);
int ctl(const char*c){ char b[500],*a; strncpy(b,c,499); b[499]=0; a=strchr(b,' '); if(a) *a++=0; else a=b+strlen(b);
  if(!strcmp(b,"sd")){ int ok=sd_insert(*a=='-'?0:a); src_raise(0xF44000B8); return ok; }
  if(!strcmp(b,"sim")){ if(*a=='-'){ sc.in=0; sim_raise(0,2); return 1; } char*n=strchr(a,'|'); if(n) *n++=0; memset(net.name,0,17); strncpy(net.name,a,16); if(n){ memset(net.num,0,20); strncpy(net.num,n,19); } sim_insert(net.name,net.num); return 1; }
  if(!strcmp(b,"net")){ net.on=atoi(a); return 1; }
  if(!strcmp(b,"battery")){ net.battery=atoi(a); net_battery(); return 1; }
  if(!strcmp(b,"signal")){ net.bars=atoi(a); net.wait=6; return 1; }
  if(!strcmp(b,"call")) return call_in(a);
  if(!strcmp(b,"info")){ ctl_info(); return 1; }
  if(!strcmp(b,"hangup")){ call_remote(); return 1; }
  if(!strcmp(b,"answer")){ net2.noanswer=!atoi(a); return 1; }
  if(!strcmp(b,"sms")) return sms_in(a);
  if(!strcmp(b,"run")){ u32 r[4]={0}; u8 h[256]; int n=0; char*t=strtok(a," "); u32 f=t?strtoul(t,0,16):0; int k=0,arg=-1; while((t=strtok(0," "))&&k<4){ if(*t==':'){ arg=k; for(t++;t[0]&&t[1]&&n<256;t+=2){ unsigned x; sscanf(t,"%2x",&x); h[n++]=x; } } else r[k]=strtoul(t,0,16); k++; } run_fn(f,r,arg,arg>=0?h:0,n); return 1; }
  return 0; }
static void ctl_at(u32 i){ printf("%.0f ms: %s -> %d\n",now/1e6,cmds[i],ctl(cmds[i])); }
void ctl_when(double ms,const char*c){ if(ncmd<64){ strncpy(cmds[ncmd],c,499); u64 t=(u64)(ms*1e6); after(t>now?t-now:0,ctl_at,ncmd++); } }
// how things stand, for the window: "info", then SIM, name, number, bars, battery, picks up, card, calls with tabs between
static void ctl_info(void){ int n=0; for(int i=1;i<8;i++) n+=net2.c[i].on; snprintf(said[saidw++&15],440,"info\t%d\t%s\t%s\t%d\t%d\t%d\t%d\t%d",(int)sc.in,net.name,net.num,net.bars,net.battery<0?3:net.battery,!net2.noanswer,sdf!=0,n); }
const char*ctl_said(void){ return saidr==saidw?0:said[saidr++&15]; }
