// LG's own flashing program in the C emulator, this file playing LG's PC tool (fast version of emu/flash.py).  ebl EBL.state PACKETS.bin OUT.nand
// PACKETS.bin: records {u32 command, u32 length, u32 check (0xFFFFFFFF = none), data}
#include "soc.h"
#include <time.h>
static u8*pk; static u32 pn,po; static u8 q[8192]; static u32 qn; static u32 expect,want; static int started; static u32 sent; static char stop[200];
static u32 w(u32 a){ return *(u32*)phys(a); }
static void queue(void){ if(po>=pn){ strcpy(stop,"DONE");soc.stop=1;return; } u32*h=(u32*)(pk+po); u32 c=h[0],l=h[1],s=c+l; u8*d=pk+po+12; *(u16*)q=2;*(u16*)(q+2)=c;*(u16*)(q+4)=l; memcpy(q+6,d,l); for(u32 i=0;i<l;i++) s+=d[i]; *(u16*)(q+6+l)=s;*(u16*)(q+8+l)=3; qn=l+10; expect=c;want=h[2]; po+=12+l; if(++sent%8192==0){ printf("%u packets, %u MB, %.0f s\n",sent,po>>20,(double)clock()/CLOCKS_PER_SEC);fflush(stdout); } }
void trace(u32 at){
  if(at==0x88d3c){ u8*m=phys(cpu.r[0]); *(u16*)phys(cpu.r[2])=0; u32 c=*(u16*)(m+2),l=*(u16*)(m+4); cpu.r[15]=cpu.pc=cpu.r[14];
    if(!started) started=1; else if(c==1){ sprintf(stop,"LG program reports a bad packet");soc.stop=1;return; } else if(c!=expect) return; else if(want!=0xFFFFFFFF&&*(u16*)(m+6)!=want){ sprintf(stop,"checksum reply %x, wanted %x",*(u16*)(m+6),want);soc.stop=1;return; } else if(c!=0x804&&c!=0x802){ printf("command %x reply",c); for(u32 i=0;i<l&&i<8;i++) printf(" %02x",m[6+i]); puts(""); }
    queue(); }
  else if(at==0x832b0&&qn){ u32 b=w(0x9c510),s=w(b+0x1078); u8*p=phys(s); for(int i=0;i<8;i++) if(p[0x80c+i]) return; if(p[0]||p[1]) return; memcpy(p+2,q,qn); *(u32*)(p+0x810)=qn; qn=0; }
  else if(at==0x82050){ sprintf(stop,"LG ERROR \"%.60s\" from %x r4 %x r5 %x",(char*)phys(cpu.r[0]),cpu.r[14],cpu.r[4],cpu.r[5]); soc.stop=1; } }
void note_abort(int d,u32 va,u32 f,u32 pc){ sprintf(stop,"abort %x at %x",va,pc);soc.stop=1; }
int main(int c,char**v){ soc_init(); if(!soc_load(v[1])) return 1; FILE*f=fopen(v[2],"rb"); fseek(f,0,2);pn=ftell(f);rewind(f);pk=malloc(pn);fread(pk,1,pn,f);fclose(f); cpu.r[15]=cpu.pc;
  double lim=c>4?atof(v[4]):1e9; while(!soc.stop&&(double)clock()/CLOCKS_PER_SEC<lim) soc_run(10000000);
  printf("%s after %.0f s (%.0f s simulated), pc %x, %u packets, nand %u/%u/%u errors %u %u\n",stop[0]?stop:"time limit",(double)clock()/CLOCKS_PER_SEC,now/1e9,cpu.pc,sent,soc.nread,soc.nprog,soc.nerase,soc.nanderr,soc.nandunk);
  Seen*t=soc.seen[0]; for(int k=0;k<6;k++){ Seen*b=0; for(int i=0;i<32768;i++) if(t[i].n&&(!b||t[i].n>b->n)) b=t+i; if(b){ printf(" %08x x%u=%x (pc %x)",b->a,b->n,b->v,b->first); b->n=0; } } puts("");
  if(strcmp(stop,"DONE")) return 2; f=fopen(v[3],"wb"); if(!f) return 3; fwrite(nand,2112,2048*64,f); fclose(f); return 0; }
