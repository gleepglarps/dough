// The other side of calls and messages. The phone asks its modem for something by calling one of these functions; each begins with an undefined instruction here,
// so the request ends up in calls_trap, which says "fine" and later answers through the phone's own callback functions, as a network would.
typedef struct { u32 at,first; } Hook; enum { H_DIAL,H_ANSWER,H_HANGUP,H_HOLD,H_SWAP,H_BACK,H_JOIN,H_SPLIT,H_TRANSFER,H_TONE,H_TONEOFF,H_SMS,H_SMSACK,NHOOK };
static const Hook hooks[NHOOK]={{0x465d5638,0x0004b530},{0x465d5764,0x25ffb53e},{0x46603320,0x0004b57f},{0x466033c4,0x24ffb51c},{0x465d57ec,0x24ffb51c},{0x465d57a8,0x25ffb53e},{0x465d586e,0x24ffb51c},
  {0x465d582a,0x25ffb53e},{0x465d58ac,0x24ffb51c},{0x465d58ec,0x0004b57f},{0x465d5974,0x4d10b53e},{0x466b5d94,0xe51ff004},{0x466b5dac,0xe51ff004}};
static void calls_hook(void){ for(int i=0;i<NHOOK;i++){ u32 a=hooks[i].at; if(cpu_peek(a&~3u)==0xDEADDEAD) continue; u16*p=(u16*)phys(a); u32 v=p[0]|(u32)p[1]<<16; if(v==hooks[i].first){ if(i>=H_SMS) *(u32*)p=0xE7F0DEF0; else *p=0xDEF0; } } }
// what happened, told to the window: "call in N", "call out N", "answered", "ended", "sms HEX"
static char said[16][440]; static u32 saidw,saidr;
static void tell(const char*a,const char*b){ snprintf(said[saidw&15],440,"%s%s%s",a,*b?" ":"",b); printf("%8.3f phone: %s\n",now/1e6,said[saidw&15]); saidw++; if(saidw-saidr>16) saidr=saidw-16; }
typedef struct { u8 on,in,held,up; char num[28]; } Call; static struct { Call c[8]; struct { u32 fn; u8 b[12]; } rep[32]; u32 nrep; u8 mr,noanswer,x[2]; } net2;   // c[id], id 1-7; rep: answers on their way
static void net_do(u32 i){ u32 fn=net2.rep[i].fn; u8*b=net2.rep[i].b; if(fn==0x4673e763){ u32 r[4]={b[0]}; if(net2.c[b[0]&7].on) run_fn(fn,r,-1,0,0); return; }
  if(fn==0x4673e773){ Call*c=&net2.c[b[0]&7]; if(!c->on||c->up) return; c->up=1; tell("answered",c->num); } if((fn==0x4673e6ed||fn==0x4673e72b)&&!net2.c[b[0]&7].on) return; run_fn(fn,0,0,b,12); }
static void reply(int ms,u32 fn,u8 a,u8 b,u16 c){ u32 i=net2.nrep++&31; net2.rep[i].fn=fn|1; memset(net2.rep[i].b,0,12); net2.rep[i].b[0]=a; net2.rep[i].b[1]=b; net2.rep[i].b[2]=c; net2.rep[i].b[3]=c>>8; after(ms*1000000ull,net_do,i); }
static void call_end(int id,int ms,int why){ Call*c=&net2.c[id&7]; if(!c->on) return; c->on=0; tell("ended",c->num); reply(ms,0x4673e7c0,id,0,why); }
static int call_new(const char*n,int in){ for(int i=1;i<8;i++) if(!net2.c[i].on){ Call*c=&net2.c[i]; memset(c,0,sizeof*c); c->on=1; c->in=in; snprintf(c->num,28,"%s",n); return i; } return 0; }
static int call_in(const char*n){ int id=call_new(n,1); if(!id||net.told!=1) return 0; u8 b[88]={0}; b[0]=id; snprintf((char*)b+2,40,"%s",n); run_fn(0x4673e7c9,0,0,b,88); tell("call in",n); return 1; }
static void call_remote(void){ for(int i=1;i<8;i++) if(net2.c[i].on){ reply(10,0x4673e790,i,0,0); call_end(i,300,16); } }   // the other side hangs up
static void getmem(u32 va,u8*d,int n){ for(int i=0;i<n;i++) d[i]=cpu_peek((va+i)&~3u)>>((va+i)&3)*8; }
static int calls_trap(u32 at){ int h=0; while(h<NHOOK&&hooks[h].at!=at) h++; if(h==NHOOK) return 0; u32 a=cpu.r[0]; u8 b[192]; Call*c=net2.c; int ret=0;
  switch(h){
    case H_DIAL: { getmem(a,b,64); b[40]=0; int id=net.told==1?call_new((char*)b+1,0):0; if(!id){ ret=-5; break; } tell("call out",(char*)b+1); reply(300,0x4673e6ec,id,0,0); reply(700,0x4673e72a,id,0,0); reply(900,0x4673e762,id,0,0); if(!net2.noanswer) reply(4000,0x4673e772,id,0,0); break; }
    case H_ANSWER: reply(50,0x4673e7ca,a,0,0); reply(200,0x4673e772,a,0,0); break;
    case H_HANGUP: getmem(a,b,4); reply(20,0x4673e788,b[0],b[1],0); for(int i=1;i<8;i++) if(c[i].on&&(b[0]==0?i==b[1]:b[0]==1?1:b[0]==2?c[i].up&&!c[i].held:b[0]==5?c[i].held:c[i].up)) call_end(i,300,16); break;
    case H_HOLD: for(int i=1;i<8;i++) if(c[i].up) c[i].held=1; reply(100,0x4673e7da,0,0,0); break;
    case H_SWAP: for(int i=1;i<8;i++) if(c[i].up) c[i].held^=1; reply(100,0x4673e7d2,0,0,0); break;
    case H_BACK: for(int i=1;i<8;i++) c[i].held=0; reply(100,0x4673e7ec,a,0,0); break;
    case H_JOIN: for(int i=1;i<8;i++) c[i].held=0; reply(100,0x4673e7e4,0,0,0); break;
    case H_SPLIT: for(int i=1;i<8;i++) c[i].held=i!=(int)a; reply(100,0x4673e7dc,a,0,0); break;
    case H_TRANSFER: ret=-5; break;
    case H_TONE: reply(20,0x4673e880,0,0,0); break;
    case H_TONEOFF: reply(20,0x4673e898,0,0,0); break;
    case H_SMS: { getmem(a,b,192); char t[440]; int n=b[1],k=0; if(n>184) n=184; for(int i=0;i<n;i++) k+=sprintf(t+k,"%02x",b[2+i]); t[k]=0; tell("sms",t); if(net.told!=1){ ret=-5; break; } net2.mr++; reply(900,0x46595545,0,0,net2.mr); break; }
    case H_SMSACK: break; }
  cpu.r[0]=ret; cpu.pc=cpu.r[14]&~1u; cpu.cpsr=(cpu.cpsr&~32u)|(cpu.r[14]&1?32:0); cpu.attn=1; return 1; }
static int sms_in(const char*hex){ u8 b[200]={1}; int n=0; unsigned x; while(n<190&&sscanf(hex+2*n,"%2x",&x)==1) b[6+n++]=x; if(!n||net.told!=1) return 0; b[5]=n; run_fn(0x46595959,0,0,b,200); return 1; }   // hex: service centre and SMS-DELIVER as on the air (sms.py)
