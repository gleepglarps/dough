#include "cpu.h"
static u8 ram[0x8000];                                 // 0x10000-0x18000
u8 *phys(u32 pa){ return pa>=0x10000&&pa<0x18000?ram+(pa-0x10000):0; }
u32 io_read(u32 a,int s){return 0;} void io_write(u32 a,u32 v,int s){} void note_abort(int d,u32 a,u32 f,u32 p){}
__declspec(dllexport) void one(u32*regs /*16 + cpsr*/,u8*mem,u32 code,u32 *info){
  static int init; if(!init){cpu_reset();init=1;} memcpy(ram,mem,sizeof ram); cpu.cpsr=regs[16]; cpu.rd=cpu.rt[1];cpu.wr=cpu.wt[1];
  memcpy(cpu.r,regs,60);cpu.pc=regs[15];cpu.cpage=1;cpu.attn=0;cpu.undefs=cpu.swi=cpu.aborts=0;
  cpu_run(1); memcpy(regs,cpu.r,60);regs[15]=cpu.pc;regs[16]=cpu.cpsr;info[0]=cpu.undefs+cpu.swi+cpu.aborts;memcpy(mem,ram,sizeof ram); }
