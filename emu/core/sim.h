// SIM card: reader at F6100000 (interrupts 128 error/end, 129 card in/out, 130 character done, 131 word buffer: write at +1000, read at +1400) and a GSM 11.11 card with PIN off.
#define SM 0xF6100000u
int simlog; typedef struct { u16 id,df; u8 type,reclen; u16 len; u32 off; } SimF;   // type 0 = transparent, 1 = linear fixed, 3 = cyclic
static struct { u32 in,ris,stat; u16 df,ef; int rec,an,ap,mode,got,tn,need; u8 atr[8],hd[5],rx[260],out[260]; int on,sent,rn,rp; u8 sw1,sw2; u32 xris; int tps,txn,rxn,rxtot,dir; u8 fb[300]; } sc;
static u8 simd[32768]; static SimF simf[64]; static int simn; static u32 simtop;
static void sim_irq(void){ u32 m=sc.ris&REG(SM+0x70); level(128,m&1); level(129,m&2); level(130,m&4); level(131,sc.xris&REG(SM+0x118)); }
static void sim_raise(u32 st,u32 r){ sc.stat|=st; sc.ris|=r; sim_irq(); }
static u8*sim_file(u16 df,u16 id,int type,int len,int rl){ SimF*f=&simf[simn++]; *f=(SimF){id,df,type,rl,len,simtop}; u8*d=simd+simtop; memset(d,0xFF,len); simtop+=len; return d; }
static SimF*sim_find(u16 df,u16 id){ for(int i=0;i<simn;i++) if(simf[i].id==id&&simf[i].df==df) return simf+i; return 0; }
static void bcd(u8*o,const char*s,int n){ memset(o,0xFF,n); for(int i=0;s[i]&&i/2<n;i++){ u8 d=s[i]-'0'; o[i/2]=i&1?(o[i/2]&0x0F)|d<<4:(o[i/2]&0xF0)|d; } }
void sim_make(const char*spn,const char*num){ simn=0;simtop=0; memset(simd,0xFF,sizeof simd); u8*d; const char*imsi="001010123456789";
  bcd(sim_file(0x3F00,0x2FE2,0,10,0),"8900101234567890123",10); d=sim_file(0x3F00,0x2F05,0,4,0); d[0]='e';d[1]='n';
  d=sim_file(0x7F20,0x6F05,0,4,0); d[0]=1; d=sim_file(0x7F20,0x6F07,0,9,0); d[0]=8; { char t[20]; sprintf(t,"9%s",imsi); bcd(d+1,t,8); }
  d=sim_file(0x7F20,0x6F20,0,9,0); d[8]=7; sim_file(0x7F20,0x6F30,0,24,0); d=sim_file(0x7F20,0x6F31,0,1,0); d[0]=5;
  d=sim_file(0x7F20,0x6F37,0,3,0); memset(d,0,3); d=sim_file(0x7F20,0x6F38,0,10,0); { static const u8 s[10]={0xFF,0x3F,0xFF,0x0F,0x0F,0,0,0,0,0}; memcpy(d,s,10); }   // services: PIN off allowed, contacts, messages, own number, name of the network
  d=sim_file(0x7F20,0x6F39,3,9,3); memset(d,0,9); sim_file(0x7F20,0x6F3E,0,2,0); sim_file(0x7F20,0x6F3F,0,2,0); d=sim_file(0x7F20,0x6F41,0,5,0); memset(d,0,5); sim_file(0x7F20,0x6F45,0,12,0);
  d=sim_file(0x7F20,0x6F46,0,17,0); d[0]=0; for(int i=0;i<16&&spn[i];i++) d[1+i]=spn[i];
  d=sim_file(0x7F20,0x6F74,0,16,0); memset(d,0,16); d=sim_file(0x7F20,0x6F78,0,2,0); d[0]=2;d[1]=0; sim_file(0x7F20,0x6F7B,0,12,0);
  d=sim_file(0x7F20,0x6F7E,0,11,0); d[10]=1; d=sim_file(0x7F20,0x6FAD,0,4,0); d[0]=0;d[1]=0;d[2]=0;d[3]=2; d=sim_file(0x7F20,0x6FAE,0,1,0); d[0]=3;
  sim_file(0x7F10,0x6F3A,1,100*32,32); sim_file(0x7F10,0x6F3B,1,10*32,32); d=sim_file(0x7F10,0x6F3C,1,20*176,176); for(int i=0;i<20;i++) d[i*176]=0; sim_file(0x7F10,0x6F3D,1,5*14,14);
  d=sim_file(0x7F10,0x6F40,1,2*32,32); { int n=strlen(num); memcpy(d,"My number",9); int p=*num=='+'; d[18]=1+(n-p+1)/2; d[19]=p?0x91:0x81; bcd(d+20,num+p,10); }
  d=sim_file(0x7F10,0x6F42,1,2*44,44); d[16]=0xE1; d[29]=7; d[30]=0x91; bcd(d+31,"00101000000",6); d[43]=0xA7; sim_file(0x7F10,0x6F43,0,2,0); sim_file(0x7F10,0x6F44,3,10*32,32); sim_file(0x7F10,0x6F4A,1,5*13,13); sim_file(0x7F10,0x6F4B,1,5*13,13); }
static int sim_info(u8*o){ memset(o,0,40); if(sc.ef){ SimF*f=sim_find(sc.df,sc.ef); o[2]=f->len>>8;o[3]=f->len;o[4]=f->id>>8;o[5]=f->id;o[6]=4; o[7]=f->type==3?0x40:0; o[8]=0;o[9]=0;o[10]=0;o[11]=1;o[12]=2;o[13]=f->type;o[14]=f->reclen; return 15; }
  o[2]=0x40; o[4]=sc.df>>8;o[5]=sc.df;o[6]=sc.df==0x3F00?1:2; o[12]=10; o[13]=0x93; o[14]=sc.df==0x3F00?2:0; o[15]=0; for(int i=0;i<simn;i++) o[15]+=simf[i].df==sc.df; o[16]=8; o[18]=0x83;o[19]=0x8A;o[20]=0x83;o[21]=0x8A; return 22; }
static void sim_sw(int a,int b){ sc.sw1=a;sc.sw2=b; }
// what kind of command: 1 = the card sends P3 bytes, 0 = it receives them
static int sim_sends(u8 i){ return i==0xC0||i==0xB0||i==0xB2||i==0xF2||i==0x12; }
static u8 simrsp[260]; static int simrn;
static void sim_do(const u8*h,const u8*in,u8*out){ int p1=h[2],p2=h[3],n=h[4]?h[4]:256; SimF*f=sc.ef?sim_find(sc.df,sc.ef):0; if(!sim_sends(h[1])) n=h[4]; sim_sw(0x90,0); memset(out,0xFF,256);
  if(h[0]!=0xA0){ sim_sw(0x6E,0); return; }
  switch(h[1]){
    case 0xA4:{ u16 id=in[0]<<8|in[1]; if(id==0x3F00||id==0x7F20||id==0x7F10){ sc.df=id;sc.ef=0; } else { SimF*g=sim_find(sc.df,id); if(!g){ sim_sw(0x94,4); return; } sc.ef=id; sc.rec=0; } simrn=sim_info(simrsp); sim_sw(0x9F,simrn); return; }
    case 0xC0: memcpy(out,simrsp,n<260?n:260); return; case 0xF2:{ u8 t[40]; u16 e=sc.ef; sc.ef=0; sim_info(t); sc.ef=e; memset(out,0,256); memcpy(out,t,40); return; }
    case 0xB0: case 0xD6:{ int o=p1<<8|p2; if(!f||f->type){ sim_sw(0x94,f?8:0); return; } if(o+n>f->len){ sim_sw(0x94,2); return; } if(h[1]==0xB0) memcpy(out,simd+f->off+o,n); else memcpy(simd+f->off+o,in,n); return; }
    case 0xB2: case 0xDC:{ if(!f||!f->type){ sim_sw(0x94,f?8:0); return; } int c=f->len/f->reclen,r=p2==4?p1:p2==2?sc.rec%c+1:sc.rec<=1?c:sc.rec-1; if(p2==4&&!r) r=sc.rec?sc.rec:1; if(r<1||r>c){ sim_sw(0x94,2); return; } if(n!=f->reclen){ sim_sw(0x67,f->reclen); return; } if(p2!=4) sc.rec=r; u8*d=simd+f->off+(r-1)*f->reclen;
      if(h[1]==0xB2) memcpy(out,d,n); else { if(f->type==3){ memmove(simd+f->off+n,simd+f->off,f->len-n); d=simd+f->off; } memcpy(d,in,n); } return; }
    case 0xA2:{ if(!f||!f->type){ sim_sw(0x94,8); return; } int c=f->len/f->reclen; for(int r=1;r<=c;r++) if(!memcmp(simd+f->off+(r-1)*f->reclen,in,n)){ sc.rec=r; simrsp[0]=r; simrn=1; if(p2>>4) sim_sw(0x9F,1); return; } sim_sw(0x94,4); return; }
    case 0x88: memset(simrsp,0x5A,12); simrn=12; sim_sw(0x9F,12); return;
    case 0x32: memcpy(simrsp,in,3); memset(simrsp+3,0,3); simrn=6; sim_sw(0x9F,6); return;
    case 0x20: case 0x24: case 0x26: case 0x28: case 0x2C: case 0x04: case 0x44: case 0x10: case 0x14: case 0xC2: case 0xFA: return;
    default: sim_sw(0x6D,0); } }
static void sim_step(u32 x);
static void sim_log(const char*w,const u8*h,int n,const u8*d){ if(!simlog) return; printf("%8.3f sim %s",now/1e6,w); for(int i=0;i<5;i++) printf(" %02x",h[i]); printf(" |"); for(int i=0;i<n&&i<40;i++) printf(" %02x",d[i]); printf(" | %02x%02x\n",sc.sw1,sc.sw2); }
static void sim_end(void){ REG(SM+0x60)=sc.sw1; REG(SM+0x64)=sc.sw2; sc.mode=0; sc.tn=0; sim_raise(8,1); }
// one byte finished on the line; next one when the driver has taken it
static void sim_step(u32 x){ (void)x; if(!sc.in) return;
  if(sc.mode==1){ if(sc.ap<sc.an){ REG(SM+0x54)=sc.atr[sc.ap++]; sim_raise(1,4); if(sc.ap==sc.an) sc.mode=0; } return; }
  if(sc.mode==4){ sim_end(); return; }
  sim_raise(1,4); }                                                                                                     // our byte went out
// requests for the word buffer: bits 1 3 5 7 = last word, word, last four, four to write; bits 0 2 4 6 the same to read
static int sim_ask(int left){ int w=(left+3)/4; return w<=0?0:w==1?0:w<4?2:w==4?4:6; }
static void sim_req(u32 x){ (void)x; if(!sc.in||!sc.dir) return; if(sc.dir==1){ int l=sc.tps-sc.txn; if(l>0) sc.xris|=2u<<sim_ask(l); } else { int l=sc.rxtot-sc.rxn; if(l>0) sc.xris|=1u<<sim_ask(l); else { sc.dir=0; after(100000,sim_step,0); } } sim_irq(); }
static void sim_run(void){ u8*h=sc.fb; sc.dir=0; sim_do(h,h+5,sc.out); int rd=sc.mode==5; int n=rd&&sc.sw1==0x90?(h[4]?h[4]:256):0; sim_log(rd?"read ":"write",h,rd?n:sc.tps-5,rd?sc.out:h+5); sc.mode=4; sc.rxtot=n; sc.rxn=0;
  if(n){ sc.dir=2; after(400000,sim_req,0); } else after(400000,sim_step,0); }
static void sim_start(void){ sc.mode=REG(SM+0x58)&0x100?5:6; if(sc.txn>=sc.tps) sim_run(); }
static void sim_put(u32 v){ for(int i=0;i<4;i++) if(sc.txn<sc.tps&&sc.txn<300) sc.fb[sc.txn++]=v>>i*8; if(sc.txn>=sc.tps&&(sc.mode==5||sc.mode==6)) sim_run(); }
static u32 sim_get(void){ u32 v=0; for(int i=0;i<4;i++) if(sc.rxn<sc.rxtot) v|=(u32)sc.out[sc.rxn++]<<i*8; return v; }
static void sim_tx(u8 b){ if(simlog>1) printf("%8.3f sim tx %02x mode %d\n",now/1e6,b,sc.mode);
  after(80000,sim_step,0); }
static u32 sim_rd(u32 a){ if(a>=SM+0x1400) return sim_get(); switch(a-SM){ case 0x120: return sc.xris&REG(SM+0x118); case 0x11C: return sc.xris; case 0x124: return 0; case 0x28: return sc.stat|(sc.in?0x10:0); case 0x74: return sc.ris; case 0x78: return sc.ris&REG(SM+0x70); case 0x7C: case 0x80: return 0;
    case 0x54:{ u32 v=REG(a); sc.stat&=~1u; if(sc.mode==1&&sc.ap<sc.an) after(200000,sim_step,0); return v; } } return REG(a); }
static void sim_wr(u32 a,u32 v){ u32 o=REG(a); if(simlog>1&&a-SM!=0x7C) printf("%8.3f sim reg %02x = %x lr %x\n",now/1e6,a-SM,v,cpu.r[14]);
  if(a>=SM+0x1000){ sim_put(v); return; }
  switch(a-SM){ case 0x124: sc.xris&=~v; sim_irq(); if(sc.dir) after(50000,sim_req,0); return; case 0x10: REG(a)=v; if(!(v&1)){ sc.xris=0; sc.dir=0; sim_irq(); } return;
    case 0x104: REG(a)=v; sc.tps=v&0xFFFF; sc.txn=0; sc.mode=0; sc.dir=1; if(sc.in) after(50000,sim_req,0); return; case 0x28: sc.stat&=v; return; case 0x7C: sc.ris&=~v; sim_irq(); return; case 0x80: sc.ris|=v; sim_irq(); return; case 0x70: REG(a)=v; sim_irq(); return; case 0x74: case 0x78: return;
    case 0x20: REG(a)=v; if((v&0x20)&&!(o&0x20)&&sc.in){ static const u8 atr[]={0x3B,0x00}; memcpy(sc.atr,atr,sizeof atr); sc.an=sizeof atr; sc.ap=0; sc.mode=1; sc.tn=0; sc.df=0x3F00; sc.ef=0; sc.stat=0; after(2000000,sim_step,0); } if(!(v&0x20)){ sc.mode=0; sc.dir=0; cancel(sim_step,0); } return;
    case 0x50: sim_tx(v); return; case 0x58: REG(a)=v; if(sc.in) sim_start(); return; }
  REG(a)=v; }
void sim_insert(const char*spn,const char*num){ sim_make(spn,num); int was=sc.in; memset(&sc,0,sizeof sc); sc.in=1; if(!was) sim_raise(0,2); }
