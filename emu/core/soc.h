#pragma once
#include "cpu.h"
typedef struct { u32 a,n,first,v0,v,ord; } Seen;
typedef struct Soc { u8 pend[256],force[256]; int inirq,nsper,fcirq,vi2c,vlcd,vdsp,pix2,stop; u32 stmhz; u32 nprog,nerase,nread,chains,nanderr,nandunk,i2cn,frames,dmas[8]; u64 pixels,stray,idle; u32 straya,straypc,ord; Seen seen[2][32768]; u32 irqcount[256],ticks[2]; } Soc;
extern Soc soc; extern u64 now; extern u16 fb[240*400]; extern u8*nand;
u32 *reg(u32 a); void irq_update(void); void src_raise(u32 a); void level(int irq,int on); void after(u64 ns,void(*f)(u32),u32 arg); void cancel(void(*f)(u32),u32 arg); void dma_irq(void);
u8 i2c_dev_read(int dev,int r,u8*regs); void soc_init(void); int soc_load(const char*fn); void soc_run(u64 ns);
void soc_touch(int x,int y,int down);
void soc_key(int pos,int down);
extern void (*soc_pcm)(const s16*pcm,int frames,int channels,int hz);   // called with every buffer the phone plays
int sd_insert(const char*file);
void sim_insert(const char*network,const char*number);
int ctl(const char*command);   // ctl.h: cards, battery, network
const char*ctl_said(void);     // what the phone did since the last time: a call, a message; 0 = nothing more
