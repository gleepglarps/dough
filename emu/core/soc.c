// Infineon PMB8877 (S-GOLD3) as the KP500 uses it. Register names from siemens-mobile-hacks/hwdb (sister chip PMB8876).
#include "soc.h"
#ifndef _WIN32
#define _fseeki64 fseeko
#define _ftelli64 ftello
#endif
static u8 *sram,*sram2,*sdram,*tcm,*ext; u8 *nand; u16 fb[240*400]; u64 now; u32 *page[65536]; Soc soc;
#define REG(a) (*reg(a))
u32 *reg(u32 a){ u32 *p=page[a>>16]; if(!p) p=page[a>>16]=calloc(16384,4); return p+((a&0xFFFF)>>2); }
u8 *phys(u32 a){ 
  if(a-0x40000000u<0x8000000u) return sdram+(a-0x40000000u);
  if(a<0x20000) return sram+a; if(a>=0xFFFF0000) return tcm+(a&0xFFFF);
  if(a-0x80000u<0x42000u) return sram2+(a-0x80000);
  return 0; }
// ---- interrupts: every source is either a request register (SRC: bit 12 enable, 13 request, 14 clear, 15 set) or a RIS/IMSC pair
typedef struct { u32 irq,a; } Src;
static const Src srcs[]={   // numbers read from LG's own handler table: each handler acknowledges its request register
 {46,0xF47000F0},{48,0xF44000B8},{49,0xF44000BC},{50,0xF44000C0},{51,0xF44000C4},{52,0xF44000C8},{53,0xF44000F4},{54,0xF44000F8},{55,0xF44000FC},{56,0xF44000CC},{57,0xF44000D0},{58,0xF44000D4},{59,0xF4400408},{60,0xF440040C},{61,0xF4400410},{62,0xF4400414},{63,0xF4400418},{64,0xF440041C},{68,0xF46000A0},{69,0xF45000CC},{74,0xF4C000F0},{75,0xF4C000F4},{76,0xF40000FC},{77,0xF40000F8},{78,0xF40000F4},{79,0xF40000F0},{80,0xF40000EC},{81,0xF40000E8},{82,0xF40000E4},{83,0xF40000E0},{84,0xF40000DC},{85,0xF40000D8},{86,0xF41000FC},{87,0xF41000F8},{88,0xF41000F4},{89,0xF41000F0},{90,0xF41000EC},{91,0xF41000E8},{92,0xF41000E4},{93,0xF41000E0},{94,0xF41000DC},{95,0xF41000D8},{96,0xF49000FC},{97,0xF49000F8},{98,0xF49000F4},{99,0xF49000F0},{100,0xF49000EC},{101,0xF49000E8},{102,0xF49000E4},{103,0xF49000E0},{104,0xF4A000FC},{105,0xF4A000F8},{106,0xF4A000F4},{107,0xF4A000F0},{108,0xF4A000EC},{109,0xF4A000E8},{110,0xF4A000E4},{111,0xF4A000E0},{112,0xF4D000F0},{113,0xF4D000F4},{114,0xF4D000F8},{115,0xF4D000FC},{117,0xF64000E4},{118,0xF64000E8},{119,0xF64000EC},{120,0xF64000F0},{121,0xF64000F4},{122,0xF64000F8},{123,0xF64000FC} };
#define NSRC (int)(sizeof srcs/sizeof*srcs)
static u32 best(int fiq,u32 *pr){ u32 b=0,bp=0; for(int k=0;k<170;k++) if(soc.pend[k]||soc.force[k]){ u32 c=REG(0xF2800030+4*k); if((c>>8&1)!=(u32)fiq) continue; u32 p=c&15; if(p>bp){bp=p;b=k;} } *pr=bp; return b; }
void irq_update(void){ u32 p; u32 m=REG(0xF280000C)>>24&15; best(0,&p); cpu.irq=p>m; if(p>0&&!cpu.irq&&!soc.inirq) cpu.irq=p>m; best(1,&p); cpu.fiq=p>(REG(0xF2800008)>>24&15); cpu.attn=1; }
static int srcidx(u32 a){ for(int i=0;i<NSRC;i++) if(srcs[i].a==a) return i; return -1; }
void src_raise(u32 a){ u32 *r=reg(a); *r|=0x2000; int i=srcidx(a); if(i>=0&&(*r&0x1000)){ soc.pend[srcs[i].irq]=1; irq_update(); } }
static void src_write(int i,u32 a,u32 v){ u32 o=REG(a),s=o&0x2000; if(v&0x4000) s=0; if(v&0x8000) s=0x2000; u32 n=(v&0x1CFF)|s; REG(a)=n;
  u8 p=(n&0x3000)==0x3000; if(p!=soc.pend[srcs[i].irq]||1){ soc.pend[srcs[i].irq]=p; irq_update(); } }
void level(int irq,int on){ on=!!on; if(soc.pend[irq]!=on){ soc.pend[irq]=on; irq_update(); } }
// ---- events
typedef struct { u64 at; void(*f)(u32); u32 arg; } Ev; static Ev ev[64]; static int nev; u64 nextev=~0ull;
static void resched(void){ nextev=~0ull; for(int i=0;i<nev;i++) if(ev[i].at<nextev) nextev=ev[i].at; }
void after(u64 ns,void(*f)(u32),u32 arg){ for(int i=0;i<nev;i++) if(ev[i].f==f&&ev[i].arg==arg){ ev[i].at=now+ns;resched();return; } if(nev<64) ev[nev++]=(Ev){now+ns,f,arg}; resched(); }
void cancel(void(*f)(u32),u32 arg){ for(int i=0;i<nev;i++) if(ev[i].f==f&&ev[i].arg==arg){ ev[i]=ev[--nev];resched();return; } }
static void events(void){ while(nextev<=now){ for(int i=0;i<nev;i++) if(ev[i].at<=now){ Ev e=ev[i]; ev[i]=ev[--nev]; resched(); e.f(e.arg); break; } } }
// ---- physical memory copies for DMA
static u32 dma_rd(u32 a,int sz){ u8*h=phys(a); if(h) return sz==4?*(u32*)h:sz==2?*(u16*)h:*h; return io_read(a,sz); }
static void dma_wr(u32 a,u32 v,int sz){ u8*h=phys(a); if(h){ if(sz==4)*(u32*)h=v;else if(sz==2)*(u16*)h=v;else *h=v;return; } io_write(a,v,sz); }
// ---- I2C: every device acknowledges and has 256 registers
#define I2 0xF7600000u
static struct { u8 tx[600],rx[600],dev[128][256],ptr[128]; int ntx,nrx,rp; u32 p,ris,rps; } ic;
static void i2c_irq(void){ u32 m=REG(I2+0x84); level(155,ic.ris&m&5); level(156,ic.ris&m&10); level(157,0); level(158,ic.p&REG(I2+0x70)?1:0); }
static void i2c_tx(u32 v){ int n=REG(I2+0x34)&0x3FFF; if(ic.ntx>590)ic.ntx=0; memcpy(ic.tx+ic.ntx,&v,4);ic.ntx+=4; if(ic.ntx<n){ ic.ris|=1;i2c_irq();return; }
  ic.ntx=0; int d=ic.tx[0]>>1; if(ic.tx[0]&1){ int k=REG(I2+0x2C)&0x1FF; for(int i=0;i<k;i++) ic.rx[i]=i2c_dev_read(d,ic.ptr[d]+i,ic.dev[d]); ic.nrx=k;ic.rp=0;ic.rps=k; soc.i2cn++; if(soc.vi2c) printf("i2c R %02x[%02x] %d = %02x %02x\n",d,ic.ptr[d],k,ic.rx[0],ic.rx[1]); ic.p|=0x60;ic.ris|=1; }
  else { if(n>1) ic.ptr[d]=ic.tx[1]; for(int i=2;i<n;i++){ ic.dev[d][(ic.tx[1]+i-2)&255]=ic.tx[i]; } soc.i2cn++; if(soc.vi2c&&n>2) printf("%8.3f i2c W %02x[%02x] %d = %02x\n",now/1e6,d,ic.tx[1],n-2,ic.tx[2]); ic.p|=0x20; } i2c_irq(); }
// ---- NAND behind the FCDP controller (see emu/models.py for how LG drives it)
#define FC 0xF7200000u
static struct { u32 st,row,col,cmd,stat,left; int want,pend; u8 rb[4200],wb[4200]; int rn,rp,wn; u32 b3[64]; } nf; static u8 pgbuf[2112],pgset[2112];
#define NSZ (2048u*64*2112)
static void nand_get(u8*d,int n){ u64 o=(u64)nf.row*2112+nf.col*2; for(int i=0;i<n;i++) d[i]=o+i<NSZ?nand[o+i]:0xFF; }
static void nand_put(u32 col,const u8*d,int n){ for(int i=0;i<n;i++) if(col*2+i<2112){ pgbuf[col*2+i]=d[i];pgset[col*2+i]=1; } }
static struct { u32 c[4]; } dl; static void dma_data(u8*d,int n,int tomem){ while(n>0){ int k=(dl.c[3]&0xFFF)*(1<<(dl.c[3]>>18&7)); if(k>n)k=n; if(!k){soc.nanderr++;break;}
    u8*h=phys(tomem?dl.c[1]:dl.c[0]); if(!h){soc.nanderr++;break;} if(tomem)memcpy(h,d,k);else memcpy(d,h,k); d+=k;n-=k; if(dl.c[2]&~3u){ u32*l=(u32*)phys(dl.c[2]&~3u); if(!l){soc.nanderr++;break;} memcpy(dl.c,l,16); } else if(n>0){ soc.nanderr++;break; } } }
static u8 ndirty[131072];   // pages changed since the image was loaded (kept in save states)
static void nand_word(u32 v,int dma){ u32 t=v>>24; u8 b[4200];
  if(v==0xC2000000){nf.st=1;return;} if(v==0xC1000000){nf.st=0;return;} nf.st=1; if(nf.want){nf.row=v;nf.want=0;return;}
  if(t==1){ u32 c=v&255; if(c==0x80) memset(pgset,0,2112); else if(c==0x10){ u64 o=(u64)nf.row*2112; if(o<NSZ) for(int i=0;i<2112;i++) if(pgset[i]) nand[o+i]&=pgbuf[i]; memset(pgset,0,2112); soc.nprog++; if(nf.row<131072) ndirty[nf.row]=1; }
      else if(c==0xD0){ u64 o=(u64)(nf.row&~63u)*2112; if(o<NSZ) memset(nand+o,0xFF,64*2112); soc.nerase++; if(nf.row<131072) memset(ndirty+(nf.row&~63u),1,64); } else if(c==0x30) soc.nread++; nf.cmd=c; }
  else if(t==2){ nf.col=v&0xFFFF; nf.want=(v>>20&7)||nf.cmd==0x60; }
  else if(t==3){ int n=(v&0x3FF)*4; if(dma){ dma_data(b,n,0);nand_put(nf.col,b,n);nf.col+=n/2;nf.left=0; } else { nf.left=n;nf.wn=0;nf.st=2; } }
  else if(t==4){ int n=(v&0x3FF)*4; if(nf.cmd==0x90){ memset(nf.rb,0,n); u32 id=0xBAEC; memcpy(nf.rb,&id,4); } else nand_get(nf.rb,n); if(dma) dma_data(nf.rb,n,1); else { nf.rn=n;nf.rp=0;nf.st=2; } if(nf.cmd!=0x90) nf.col+=n/2; }
  else if(t==5) nf.stat=0xC0; else soc.nandunk++; }
static void fc_irq(void){ u32 m=REG(FC+0x70); level(soc.fcirq,nf.st&m); }
static void nand_chain(u32 x){ if(!nf.pend) return; nf.pend=0; u32 a=REG(0xF3000160); for(int i=0;i<4;i++) dl.c[i]=REG(0xF3000120+i*4); int k=0; for(;k<2000000;k++){ u32*w=(u32*)phys(a); if(!w){soc.nanderr++;break;} a+=4; nand_word(*w,1); if(*w==0xC1000000) break; }
  REG(0xF3000160)=a; REG(FC+0x14)=0xC1000000; nf.st=0; soc.chains++; 
  for(int c=1;c<4;c+=2){ u32 f=REG(0xF3000110+c*32); REG(0xF3000110+c*32)=f&~1u; if(f&0x8000){ REG(0xF3000004)|=1u<<c; REG(0xF3000000)|=1u<<c; } REG(0xF3000014)|=1u<<c; }
  REG(0xF300001C)&=~0xAu; dma_irq(); }
void dma_irq(void){ u32 s=REG(0xF3000004)|REG(0xF300000C); REG(0xF3000000)=s; level(35,REG(0xF300000C)); for(int c=0;c<8;c++) level(36+c,REG(0xF3000004)>>c&1); }
static void fc_ack(u32 v){ if(nf.st==2&&(v&6)){ if(nf.cmd==0x80||nf.cmd==0x85){ if((s32)nf.left<=0){ nand_put(nf.col,nf.wb,nf.wn);nf.col+=nf.wn/2;nf.wn=0;nf.st=1; } } else if(nf.rp>=nf.rn) nf.st=(REG(FC+0x2C)&4)&&nf.cmd!=0x90?8:1; } else if((nf.st==1||nf.st==8)&&(v&9)) nf.st=0; fc_irq(); }
// ---- generic DMA channel
static void dma_run(u32 c){ u32 b=0xF3000100+c*32,cfg=REG(b+0x10); if(!(cfg&1)) return; if(REG(b)==0xF1008004) return; if(REG(b)>>16==0xF730||REG(b+4)>>16==0xF730) return; /* the SD card starts its own */ /* Bluetooth serial input: nothing ever arrives */ int guard=0;
  for(;;){ u32 s=REG(b),d=REG(b+4),l=REG(b+8),k=REG(b+12); int sw=1<<(k>>18&7),dw=1<<(k>>21&7); u32 n=(k&0xFFF)*sw; u8 q[32]; u32 have=0;
    for(u32 i=0;i<n;i+=sw){ u32 v=dma_rd(s,sw); if(k>>26&1) s+=sw; memcpy(q+have,&v,sw);have+=sw; while(have>=(u32)dw){ u32 w=0;memcpy(&w,q,dw);dma_wr(d,w,dw); if(k>>27&1)d+=dw; have-=dw;memmove(q,q+dw,have); } }
    REG(b)=s;REG(b+4)=d;REG(b+12)=k&~0xFFFu; if(k>>31){ REG(0xF3000014)|=1u<<c; if(cfg&0x8000) REG(0xF3000004)|=1u<<c; }
    if((l&~3u)==0||++guard>100000) break; u32*p=(u32*)phys(l&~3u); if(!p) break; for(int i=0;i<4;i++) REG(b+i*4)=p[i]; }
  REG(b+0x10)=cfg&~1u; REG(0xF300001C)&=~(1u<<c); soc.dmas[c]++; dma_irq(); }
// ---- display: HX-style panel, register index bytes with CD=1, then data; register 3 starts pixel writes
#define DI 0xF7100000u
static struct { u32 idx,hi; int first; u8 r[256]; int x0,x1,y0,y1,x,y; } lc;
static void lcd_cmd(u32 v){ lc.idx=v&255; if(lc.idx==3){ lc.x0=lc.r[0x13];lc.y0=lc.r[0x14]|lc.r[0x15]<<8;lc.x1=lc.r[0x16];lc.y1=lc.r[0x17]|lc.r[0x18]<<8;lc.x=lc.x0;lc.y=lc.y0; soc.frames++; } }
static void lcd_pix(u16 v){ if(lc.x<240&&lc.y<400) fb[lc.y*240+lc.x]=v; soc.pixels++; if(++lc.x>lc.x1){ lc.x=lc.x0; if(++lc.y>lc.y1) lc.y=lc.y0; } }
static void lcd_tx(u32 v,int size){ if(soc.vlcd&&lc.idx!=3) printf("lcd %c%x/%d cs %x\n",REG(DI+0x28)&1?'C':'D',v,size,REG(DI+0x28)); if(REG(DI+0x28)&1){ if(v) lcd_cmd(v); else lcd_cmd(0); return; } if(lc.idx==3){ if(soc.pix2&&size==4){ lcd_pix(v);lcd_pix(v>>16); } else lcd_pix(v); } else lc.r[lc.idx]=v; }
// ---- timers
static u32 stmcap; static u64 stm(void){ u64 h=soc.stmhz,v=now/1000000000ull*h+now%1000000000ull*h/1000000000ull; stmcap=v>>32; return v; }   // every read keeps the upper half for +2C
// calendar clock F4700000: T14 divides 4096 Hz to one tick per second, CNT = seconds (10 bits), minutes (6), hours (6), days (10). Each part starts again at its value in REL.
static void rtc_tick(u32 x); static u64 rtc_last;
// Sound stream: command 2D op 1 starts, 2 hands over one filled buffer (frames, rate code, 0 mono / 2 stereo), 0 stops. The signal processor asks for each next buffer with interrupt F4400414.
void (*soc_pcm)(const s16*,int,int,int); static u64 pcm_at;
static void pcm_tick(u32 x){ (void)x; pcm_at=now; src_raise(0xF4400414); }
static void pcm_cmd(void){ static const u32 hz[9]={8000,11025,12000,16000,22050,24000,32000,44100,48000}; const u16*w=(const u16*)&REG(0xF6001000)+6; if(((u16*)&REG(0xF6001000))[5]!=0x2D) return;
  if(w[0]==0){ cancel(pcm_tick,0); return; } if(w[0]==1){ cancel(pcm_tick,0); after(1000000,pcm_tick,0); return; } if(w[0]!=2||w[2]>8||!w[1]) return;
  int ch=w[3]==2?2:1,n=w[1]; if(n*ch>1400) n=1400/ch; if(soc_pcm) soc_pcm((const s16*)((u8*)&REG(0xF6001000)+0x124C),n,ch,hz[w[2]]); u64 t=pcm_at+1000000000ull*n/hz[w[2]]; cancel(pcm_tick,0); after(t>now?t-now:1000,pcm_tick,0); }
static void rtc_go(void){ int i; for(i=0;i<nev&&ev[i].f!=rtc_tick;i++); int on=REG(0xF4700014)&1; if(on&&i==nev){ rtc_last=now; after(1000000000ull,rtc_tick,0); } else if(on) rtc_last=ev[i].at-1000000000ull; else cancel(rtc_tick,0); }
static void net_tick(void);
static void rtc_tick(u32 x){ net_tick(); static const u8 sh[4]={0,10,16,22},w[4]={10,6,6,10}; u32 c=REG(0xF470001C),r=REG(0xF4700020),f=2; (void)x;
  for(int i=0;i<4;i++){ u32 m=((1u<<w[i])-1)<<sh[i],v=(c&m)>>sh[i]; if(v+1<(1u<<w[i])){ c=(c&~m)|(v+1)<<sh[i]; break; } c=(c&~m)|(r&m); f|=8u<<(2*i); }
  REG(0xF470001C)=c; if(c==REG(0xF470002C)) f|=0x800; u32*n=&REG(0xF4700024); *n|=f; if(f>>1&*n&0x555){ REG(0xF4700010)|=2; src_raise(0xF47000F0); } rtc_last=now; after(1000000000ull,rtc_tick,0); }
static void log_access(u32 a,int w,u32 v){ Seen*s=&soc.seen[w][(a>>2)*2654435761u>>17]; while(s->a&&s->a!=(a&~3u)) s=s==&soc.seen[w][32767]?&soc.seen[w][0]:s+1; if(!s->a){ s->a=a&~3u;s->first=cpu.r[15];s->v0=v;s->ord=++soc.ord; } s->n++; s->v=v; }
// general timers: T2 (32 bit, reload from RC0) and T0/T1 (32 bit chained, reload). They count up at 26 MHz and interrupt on overflow.
static struct { u64 t0; u32 v0; int run; } gt[2][3];
static u32 gt_val(int u,int t){ return gt[u][t].run?gt[u][t].v0+(u32)((now-gt[u][t].t0)*26/1000):gt[u][t].v0; }
static void gt_ovf(u32 k); static void gt_arm(int u,int t){ if(gt[u][t].run){ u64 left=0x100000000ull-gt[u][t].v0; after(left*1000/26+1,gt_ovf,u*4+t); } else cancel(gt_ovf,u*4+t); }
static void gt_set(int u,int t,u32 v){ gt[u][t].v0=v;gt[u][t].t0=now;gt_arm(u,t); }
static void gt_go(int u,int t,int r){ if(r!=gt[u][t].run){ gt[u][t].v0=gt_val(u,t);gt[u][t].t0=now;gt[u][t].run=r;gt_arm(u,t); } }
static void gt_fire(u32 b,int code){ u32 s=REG(b+0xDC); for(int i=0;i<8;i++) if((s>>(28-4*i)&15)==(u32)code) src_raise(b+0xE0+4*i); }
static void gt_ovf(u32 k){ int u=k>>2,t=k&3; u32 b=0xF4900000+u*0x100000; soc.ticks[u]++; if(t==2){ gt_set(u,t,REG(b+0x58)); gt_fire(b,6);gt_fire(b,7); } else { gt_set(u,t,REG(b+(t?0x4C:0x3C))); gt_fire(b,12+2*t);gt_fire(b,13+2*t); } }
// capture/compare timers (F4000000, F4100000): T0 +40, T1 +48, 16 bit; channels CC0-7 at +50.., requests F4 (CC0) down to D8 (CC7).
// The modem's timers use T1 as a counter of 4096 Hz (its own conversion factor says so: 18.904 counts per 4.615 ms frame) with CC4 as alarm.
#define CHZ 4096ull
static struct { u64 t0[2]; u32 v0[2]; int run[2]; } cc[2];
static u64 cc_n(u64 t){ return t/1000000000ull*CHZ+t%1000000000ull*CHZ/1000000000ull; }
static u32 cc_val(int u,int t){ return (cc[u].v0[t]+(cc[u].run[t]?(u32)(cc_n(now)-cc_n(cc[u].t0[t])):0))&0xFFFF; }
static u32 cc_mode(int u,int c){ return REG(0xF4000014+u*0x100000+(c>>2)*4)>>(4*(c&3))&15; }
static void cc_hit(u32 k); static void cc_arm(int u,int c){ u32 k=u*8+c,m=cc_mode(u,c); int t=m>>3; cancel(cc_hit,k); if((m&7)<4||!cc[u].run[t]) return;
  u32 d=(REG(0xF4000050+u*0x100000+c*4)-cc_val(u,t))&0xFFFF; if(!d) d=0x10000; u64 n=cc_n(now)+d,at=(n/CHZ)*1000000000ull+(n%CHZ*1000000000ull+CHZ-1)/CHZ; after(at-now,cc_hit,k); }
static void cc_hit(u32 k){ src_raise(0xF40000F4+(k>>3)*0x100000-4*(k&7)); cc_arm(k>>3,k&7); }
static void cc_all(int u){ for(int c=0;c<8;c++) cc_arm(u,c); }
static void cc_set(int u,int t,u32 v){ cc[u].v0[t]=v&0xFFFF; cc[u].t0[t]=now; cc_all(u); }
static void cc_con(int u,u32 v){ for(int t=0;t<2;t++){ int r=v>>(t?14:6)&1; if(r!=cc[u].run[t]){ cc[u].v0[t]=cc_val(u,t); cc[u].t0[t]=now; cc[u].run[t]=r; } } cc_all(u); }
#include "sd.h"
#include "sim.h"
#include "ctl.h"
#include "periph.h"
u32 io_read(u32 a,int size){ u32 sh=(a&3)*8,v; 
  if(a<0xF0000000){ soc.stray++; soc.straya=a; soc.straypc=cpu.r[15]; log_access(a,0,0); return 0; }
  v=rd_reg(a&~3u); log_access(a,0,v); return size==4?v:size==2?(v>>sh)&0xFFFF:(v>>sh)&0xFF; }
u32 wlo,whi;   // -w LO HI: print every write in this range that changes the register
void io_write(u32 a,u32 v,int size){ log_access(a,1,v); if(a>=wlo&&a<whi&&REG(a&~3u)!=v) printf("%8.3f w %08x %x -> %x  lr %x\n",now/1e6,a,REG(a&~3u),v,cpu.r[14]);
  if(a<0xF0000000){ soc.stray++; soc.straya=a|1; soc.straypc=cpu.r[15]; return; }
  if(size!=4&&a!=DI+0x8000){ u32 sh=(a&3)*8,m=(size==2?0xFFFFu:0xFFu)<<sh; v=(REG(a&~3u)&~m)|(v<<sh&m); a&=~3u; }
  wr_reg(a,v,size); }
// ---- running
void soc_init(void){ sram=calloc(1,0x20000);sram2=calloc(1,0x42000);sdram=calloc(1,0x8000000);tcm=calloc(1,0x10000);nand=malloc(NSZ);memset(nand,0xFF,NSZ); soc.nsper=10;soc.stmhz=26000000;soc.fcirq=148;cpu_reset(); }
int soc_load(const char*fn){ FILE*f=fopen(fn,"rb"); if(!f) return 0; struct{char t[4];u32 a,n;}h; while(fread(&h,1,12,f)==12){ u8*d=malloc(h.n+4); if(fread(d,1,h.n,f)!=h.n) return 0;
    if(!memcmp(h.t,"RAM ",4)){ u8*p=phys(h.a); if(p) memcpy(p,d,h.n); } else if(!memcmp(h.t,"REGS",4)) for(u32 i=0;i<h.n;i+=8) REG(*(u32*)(d+i))=*(u32*)(d+i+4);
    else if(!memcmp(h.t,"NAND",4)) for(u32 i=0;i<h.n;i+=532){ u32 k=*(u32*)(d+i); if(k<524288) memcpy(nand+(u64)k*528,d+i+4,528); }
    else if(!memcmp(h.t,"I2C ",4)) for(u32 i=0;i<h.n;i+=3) ic.dev[d[i]&127][d[i+1]]=d[i+2]; else if(!memcmp(h.t,"FB  ",4)) memcpy(fb,d,h.n<sizeof fb?h.n:sizeof fb);
    else if(!memcmp(h.t,"CPU ",4)){ memcpy(cpu.r,d,60); cpu.pc=*(u32*)(d+60); } free(d); } fclose(f); *(u32*)phys(0x8004)=1; /* boot stage note: switched on with the power key (2 = other reasons, 5 also counts as key) */ REG(0xF6001000)=0x902; REG(0xF6000018)=0xFFFF; return 1; }
void soc_run(u64 ns){ u64 end=now+ns; while(now<end&&!soc.stop){ u64 t=nextev<end?nextev:end; if(t<=now){ events();continue; } u64 n=(t-now)/soc.nsper+1; if(n>20000)n=20000; int k=cpu_run((int)n); now+=(u64)k*soc.nsper; if(cpu.halted&&!cpu.irq){ soc.idle+=t-now>0&&t>now?t-now:0; if(t>now) now=t; } if(nextev<=now) events(); } }
void soc_dump(const char*fn){ FILE*f=fopen(fn,"wb"); fwrite(sram,1,0x20000,f); fwrite(tcm,1,0x10000,f); fwrite(sdram,1,0x8000000,f); fclose(f); }

// ---- save states: everything except the flash image itself, of which only changed pages are stored
static int xf(FILE*f,void*p,size_t n,int save){ return (save?fwrite(p,1,n,f):fread(p,1,n,f))==n; }
static int soc_state2(const char*fn,int save);
int soc_keep;   // 1 = loading leaves the flash as it is now: a restart
int soc_state(const char*fn,int save){ int was=armed; if(save&&running) return 0; if(save&&was) disarm(); int ok=soc_state2(fn,save); if(save){ if(was) arm(0); } else { running=0; if(rqw!=rqr) arm(0); } return ok; }
static int soc_state2(const char*fn,int save){ FILE*f=fopen(fn,save?"wb":"rb"); if(!f) return 0; char tag[8]="KP5SAV2"; if(!xf(f,tag,8,save)||memcmp(tag,"KP5SAV2",8)){ fclose(f);return 0; }
  static void(*const fs[10])(u32)={nand_chain,dma_run,gt_ovf,cc_hit,rtc_tick,pcm_tick,sd_dma,sim_step,sim_req,net_do}; Cpu*c=&cpu; u8*h=c->chost; int ok=1;
  #define X(v) ok&=xf(f,&v,sizeof v,save)
  X(c->r);X(c->cpsr);X(c->pc);X(c->b13);X(c->b14);X(c->spsr);X(c->fiq8);X(c->usr8);X(c->sctlr);X(c->ttbr);X(c->dacr);X(c->dfsr);X(c->ifsr);X(c->far_);X(c->tcmd);X(c->tcmi);X(c->pid);X(c->c15);X(c->halted);X(c->count);X(c->irq);X(c->fiq); (void)h;
  ok&=xf(f,sram,0x20000,save)&xf(f,sram2,0x42000,save)&xf(f,sdram,0x8000000,save)&xf(f,tcm,0x10000,save); X(fb);X(now); { int k[4]={soc.vi2c,soc.vlcd,soc.vdsp,0}; X(soc); if(!save){ soc.vi2c=k[0];soc.vlcd=k[1];soc.vdsp=k[2]; } }X(ic);X(nf);X(pgbuf);X(pgset);X(dl);X(lc);X(gt);X(cc);
  u32 n=0; if(save){ for(u32 i=0;i<65536;i++) n+=page[i]!=0; X(n); for(u32 i=0;i<65536;i++) if(page[i]){ X(i); ok&=xf(f,page[i],65536,1); } } else { X(n); while(ok&&n--){ u32 i; X(i); reg(i<<16); ok&=xf(f,page[i&65535],65536,0); } }
  if(save){ n=0; for(int i=0;i<nev;i++) for(u32 k=0;k<10;k++) if(ev[i].f==fs[k]) n++; X(n); for(int i=0;i<nev;i++) for(u32 k=0;k<10;k++) if(ev[i].f==fs[k]){ X(ev[i].at);X(k);X(ev[i].arg); } }
  else { X(n); nev=0; while(ok&&n--){ u32 k; X(ev[nev].at);X(k);X(ev[nev].arg); ev[nev++].f=fs[k<10?k:0]; } resched(); rtc_go(); }
  if(!soc_keep||save){ X(ndirty); for(u32 i=0;i<131072;i++) if(ndirty[i]) ok&=xf(f,nand+(u64)i*2112,2112,save); }
  if(soc_keep&&!save){ spare=0; net.told=-1; net.spare[0]=0; memset(net2.c,0,sizeof net2.c); memset(sc.fb,0,sizeof sc.fb); sc.ris=sc.xris=sc.stat=0; sc.mode=sc.dir=0; sd.arm=0; }   // restart: the cards stay in
  else if(save){ X(sd);X(sc);X(simd);X(simf);X(simn);X(simtop);X(simrsp);X(simrn);X(spare);X(net);X(net2); } else if(!xf(f,&sd,sizeof sd,0)) memset(&sd,0,sizeof sd); else if(xf(f,&sc,sizeof sc,0)){ X(simd);X(simf);X(simn);X(simtop);X(simrsp);X(simrn); spare=0; xf(f,&spare,4,0); xf(f,&net,sizeof net,0); if(!xf(f,&net2,sizeof net2,0)) memset(&net2,0,sizeof net2); } else { memset(&sc,0,sizeof sc); spare=0; }   // older saves end here: no cards
  fclose(f); if(!save){ cpu_mode(cpu.cpsr); cpu_flush(); } return ok; }
