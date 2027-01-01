#include "cpu.h"
Cpu cpu;
#define R cpu.r
INL u32 ror(u32 x,u32 n){ n&=31; return n?(x>>n|x<<(32-n)):x; }
static int bank(u32 m){ switch(m&31){case FIQ:return 1;case IRQ:return 2;case SVC:return 3;case ABT:return 4;case UND:return 5;} return 0; }
static void setmode(u32 m){ u32 o=cpu.cpsr&31; int a=bank(o),b=bank(m);
  if(a!=b){ cpu.b13[a]=R[13];cpu.b14[a]=R[14];R[13]=cpu.b13[b];R[14]=cpu.b14[b];
    if(a==1){memcpy(cpu.fiq8,R+8,20);memcpy(R+8,cpu.usr8,20);} else if(b==1){memcpy(cpu.usr8,R+8,20);memcpy(R+8,cpu.fiq8,20);} }
  cpu.cpsr=(cpu.cpsr&~31u)|(m&31); int p=(m&31)!=USR; cpu.rd=cpu.rt[p];cpu.wr=cpu.wt[p];cpu.cpage=1; }
void cpu_mode(u32 v){ setmode(v&31); cpu.cpsr=v; cpu.attn=1; }
void cpu_flush(void){ memset(cpu.rt,0xFF,sizeof cpu.rt);memset(cpu.wt,0xFF,sizeof cpu.wt);memset(cpu.ct,0xFF,sizeof cpu.ct);cpu.cpage=1; }
void cpu_reset(void){ memset(&cpu,0,sizeof cpu);cpu.cpsr=SVC|0xC0;cpu.sctlr=0x00050078;cpu.rd=cpu.rt[1];cpu.wr=cpu.wt[1];cpu_flush(); }
INL u32 pr32(u32 pa){ u8 *h=phys(pa); return h?*(u32*)h:0; }
int cpu_translate(u32 va,int write,int priv,u32 *pa,int *fsr){
  if(!(cpu.sctlr&1)){ *pa=va; return 1; }
  if(va<0x2000000) va+=cpu.pid;
  u32 d=pr32((cpu.ttbr&~0x3FFFu)|(va>>20)<<2),dom=d>>5&15,ap,sec=0; *fsr=dom<<4;
  if(!(d&3)){ *fsr=5;return 0; }
  if((d&3)==2){ *pa=(d&0xFFF00000)|(va&0xFFFFF);ap=d>>10&3;sec=1; }
  else { u32 e=(d&3)==1?pr32((d&~0x3FFu)|(va>>12&255)<<2):pr32((d&~0xFFFu)|(va>>10&1023)<<2);
    switch(e&3){ case 0:*fsr|=7;return 0;
      case 1:*pa=(e&0xFFFF0000)|(va&0xFFFF);ap=e>>(4+2*(va>>14&3))&3;break;
      case 2:*pa=(e&0xFFFFF000)|(va&0xFFF);ap=e>>(4+2*(va>>10&3))&3;break;
      default:*pa=(e&0xFFFFFC00)|(va&0x3FF);ap=e>>4&3; } }
  u32 dc=cpu.dacr>>(dom*2)&3;
  if(!(dc&1)){ *fsr|=sec?9:11;return 0; }
  if(dc==3) return 1;
  int ok; if(ap==0) ok=!write&&((cpu.sctlr&0x200)||((cpu.sctlr&0x100)&&priv)); else if(ap==1) ok=priv; else if(ap==2) ok=priv||!write; else ok=1;
  if(!ok){ *fsr|=sec?13:15;return 0; }
  return 1; }
u32 cpu_peek(u32 va){ u32 pa;int f; if(!cpu_translate(va,0,1,&pa,&f)) return 0xDEADDEAD; u8*h=phys(pa); return h?*(u32*)h:0xDEAD1010; }
static COLD PM u32 slow_rd(u32 va,int size){ u32 pa;int f=0;int pv=(cpu.cpsr&31)!=USR;
  if(!cpu_translate(va,0,pv,&pa,&f)){ cpu.fault=1;cpu.dfsr=f;cpu.far_=va;return 0; }
  u8*h=phys(pa&~0x3FFu); if(h){ Tlb*t=&cpu.rd[va>>10&(TLBN-1)];t->tag=va>>10;t->host=h-(va&~0x3FFu);h+=pa&0x3FF; return size==4?*(u32*)h:size==2?*(u16*)h:*h; }
  return io_read(pa,size); }
static COLD PM void slow_wr(u32 va,u32 v,int size){ u32 pa;int f=0;int pv=(cpu.cpsr&31)!=USR;
  if(!cpu_translate(va,1,pv,&pa,&f)){ cpu.fault=1;cpu.dfsr=f;cpu.far_=va;return; }
  u8*h=phys(pa&~0x3FFu); if(h){ Tlb*t=&cpu.wr[va>>10&(TLBN-1)];t->tag=va>>10;t->host=h-(va&~0x3FFu);h+=pa&0x3FF; if(size==4)*(u32*)h=v;else if(size==2)*(u16*)h=v;else *h=v; return; }
  io_write(pa,v,size); }
#define ACC(n,ty,sz) INL u32 rd##n(u32 a){ Tlb*t=&cpu.rd[a>>10&(TLBN-1)]; if(t->tag==a>>10) return *(ty*)(t->host+a); return slow_rd(a,sz); } \
  INL void wr##n(u32 a,u32 v){ Tlb*t=&cpu.wr[a>>10&(TLBN-1)]; if(t->tag==a>>10){ *(ty*)(t->host+a)=v;return; } slow_wr(a,v,sz); }
ACC(32,u32,4) ACC(16,u16,2) ACC(8,u8,1)
static COLD PM void except(u32 mode,u32 vec,u32 lr){ u32 s=cpu.cpsr; setmode(mode); cpu.spsr[bank(mode)]=s; R[14]=lr;
  cpu.cpsr=(cpu.cpsr&~T_)|0x80|(mode==FIQ?0x40:0); cpu.pc=(cpu.sctlr&0x2000?0xFFFF0000:0)+vec; cpu.cpage=1;cpu.attn=1; }
static COLD PM void undef(u32 i,u32 at){ if((i==0xE7F0DEF0||i==0xDEF0)&&ctl_trap(at)) return; cpu.undefs++;cpu.lastund=i;cpu.lastundpc=at; if(cpu.undefs<3) note_abort(1,at,0xEE,i); except(UND,4,at+(cpu.cpsr&T_?2:4)); }
static COLD PM void dabort(u32 at){ cpu.fault=0;cpu.aborts++;note_abort(1,cpu.far_,cpu.dfsr,at);except(ABT,0x10,at+8); }
static COLD int codeslow(void){ u32 pa;int f=0;int pv=(cpu.cpsr&31)!=USR;
  if(!cpu_translate(cpu.pc,0,pv,&pa,&f)||!phys(pa&~0x3FFu)){ cpu.ifsr=f;cpu.aborts++;note_abort(0,cpu.pc,f,cpu.pc);except(ABT,0xC,cpu.pc+4);return 0; }
  cpu.cpage=cpu.pc&~0x3FFu;cpu.chost=phys(pa&~0x3FFu)-cpu.cpage; Tlb*t=&cpu.ct[pv][cpu.pc>>10&(TLBN-1)];t->tag=cpu.pc>>10;t->host=cpu.chost;return 1; }
INL int codepage(void){ u32 a=cpu.pc; Tlb*t=&cpu.ct[(cpu.cpsr&31)!=USR][a>>10&(TLBN-1)]; if(t->tag==a>>10){ cpu.cpage=a&~0x3FFu;cpu.chost=t->host;return 1; } return codeslow(); }
INL void nz(u32 x){ cpu.cpsr=(cpu.cpsr&~(N_|Z_))|(x&N_)|(x?0:Z_); }
INL void nzc(u32 x,u32 c){ cpu.cpsr=(cpu.cpsr&~(N_|Z_|C_))|(x&N_)|(x?0:Z_)|(c?C_:0); }
INL u32 addf(u32 a,u32 b,u32 c){ u64 t=(u64)a+b+c;u32 x=t; cpu.cpsr=(cpu.cpsr&0x0FFFFFFF)|(x&N_)|(x?0:Z_)|((t>>32)?C_:0)|(((~(a^b)&(a^x))>>31)?V_:0); return x; }
#define CF (cpu.cpsr>>29&1)
static const u16 condt[16]={0xF0F0,0x0F0F,0xCCCC,0x3333,0xFF00,0x00FF,0xAAAA,0x5555,0x0C0C,0xF3F3,0xAA55,0x55AA,0x0A05,0xF5FA,0xFFFF,0};
INL int cond(u32 c){ return condt[c]>>(cpu.cpsr>>28)&1; }
// shifted register operand; *c = shifter carry out
INL u32 shimm(u32 i,u32 *c){ u32 m=R[i&15],n=i>>7&31; switch(i>>5&3){
  case 0: if(!n) return m; *c=m>>(32-n)&1;return m<<n;
  case 1: if(!n){*c=m>>31;return 0;} *c=m>>(n-1)&1;return m>>n;
  case 2: if(!n){*c=m>>31;return (s32)m>>31;} *c=m>>(n-1)&1;return (s32)m>>n;
  default: if(!n){u32 o=*c;*c=m&1;return o<<31|m>>1;} *c=m>>(n-1)&1;return ror(m,n);} }
INL u32 shreg(u32 i,u32 *c){ u32 m=R[i&15]+((i&15)==15?4:0),n=R[i>>8&15]&255; if(!n) return m; switch(i>>5&3){
  case 0: if(n>32){*c=0;return 0;} if(n==32){*c=m&1;return 0;} *c=m>>(32-n)&1;return m<<n;
  case 1: if(n>32){*c=0;return 0;} if(n==32){*c=m>>31;return 0;} *c=m>>(n-1)&1;return m>>n;
  case 2: if(n>=32){*c=m>>31;return (s32)m>>31;} *c=m>>(n-1)&1;return (s32)m>>n;
  default: n&=31; if(!n){*c=m>>31;return m;} *c=m>>(n-1)&1;return ror(m,n);} }
INL void bx(u32 a){ if(a&1){cpu.cpsr|=T_;cpu.pc=a&~1u;} else {cpu.cpsr&=~T_;cpu.pc=a&~3u;} }
INL void dp(u32 i,u32 b,u32 c){ u32 a=R[i>>16&15],d=i>>12&15,s=i>>20&1,x; if((i&0x02000010)==0x10&&(i>>16&15)==15) a+=4;
  u32 op=i>>21&15;
  if(!s){ switch(op){case 0:x=a&b;break;case 1:x=a^b;break;case 2:x=a-b;break;case 3:x=b-a;break;case 4:x=a+b;break;case 5:x=a+b+CF;break;case 6:x=a-b-!CF;break;case 7:x=b-a-!CF;break;
    case 12:x=a|b;break;case 13:x=b;break;case 14:x=a&~b;break;default:x=~b;}
    if(d==15) cpu.pc=x&~3u; else R[d]=x; return; }
  switch(op){ case 0:case 8:x=a&b;nzc(x,c);break;case 1:case 9:x=a^b;nzc(x,c);break;case 2:case 10:x=addf(a,~b,1);break;case 3:x=addf(b,~a,1);break;case 4:case 11:x=addf(a,b,0);break;
    case 5:x=addf(a,b,CF);break;case 6:x=addf(a,~b,CF);break;case 7:x=addf(b,~a,CF);break;case 12:x=a|b;nzc(x,c);break;case 13:x=b;nzc(x,c);break;case 14:x=a&~b;nzc(x,c);break;default:x=~b;nzc(x,c);}
  if(op>=8&&op<12) return;
  if(d==15){ int k=bank(cpu.cpsr); if(k){ u32 sp=cpu.spsr[k];cpu_mode(sp); } cpu.pc=x&(cpu.cpsr&T_?~1u:~3u); } else R[d]=x; }
static COLD PM void cp15(u32 i,u32 at){ u32 n=i>>16&15,m=i&15,o2=i>>5&7,d=i>>12&15;
  if((i>>8&15)!=15){ if((i>>8&15)==14){ if(i&0x100000&&d!=15) R[d]=0; return; } undef(i,at);return; }
  if(i&0x100000){ u32 v=0; switch(n){ case 0:v=o2==1?0x1D152152:o2==2?0x00010001:0x41069265;break; case 1:v=cpu.sctlr;break;case 2:v=cpu.ttbr;break;case 3:v=cpu.dacr;break;
      case 5:v=o2?cpu.ifsr:cpu.dfsr;break;case 6:v=cpu.far_;break;case 9:v=m==1?(o2?cpu.tcmi:cpu.tcmd):0;break;case 13:v=cpu.pid;break;case 15:v=cpu.c15;break;
      case 7: v=Z_; break; }
    if(d==15) cpu.cpsr=(cpu.cpsr&0x0FFFFFFF)|(v&0xF0000000); else R[d]=v; return; }
  u32 v=R[d]; switch(n){ case 1:cpu.sctlr=v;cpu_flush();break;case 2:cpu.ttbr=v;cpu_flush();break;case 3:cpu.dacr=v;cpu_flush();break;
    case 5:if(o2)cpu.ifsr=v;else cpu.dfsr=v;break;case 6:cpu.far_=v;break; case 7:if(m==0&&o2==4){cpu.halted=1;cpu.attn=1;} break;
    case 8:cpu_flush();break;case 9:if(m==1){if(o2)cpu.tcmi=v;else cpu.tcmd=v;} break;case 13:cpu.pid=v;cpu_flush();break;case 15:cpu.c15=v;break; } }
static void psr_write(u32 i,u32 v){ u32 mask=0; if(i&0x10000)mask|=0xFF;if(i&0x20000)mask|=0xFF00;if(i&0x40000)mask|=0xFF0000;if(i&0x80000)mask|=0xFF000000;
  if(i&0x400000){ int k=bank(cpu.cpsr); if(k) cpu.spsr[k]=(cpu.spsr[k]&~mask)|(v&mask); return; }
  mask&=0xF80000DF; if((cpu.cpsr&31)==USR) mask&=0xFF000000; u32 nv=(cpu.cpsr&~mask)|(v&mask); if((nv^cpu.cpsr)&0xFF) cpu_mode(nv); else cpu.cpsr=nv; }
INL s32 sat(s64 v){ if(v>0x7FFFFFFF){cpu.cpsr|=Q_;return 0x7FFFFFFF;} if(v<-0x80000000LL){cpu.cpsr|=Q_;return 0x80000000;} return v; }
static void misc(u32 i,u32 at){ u32 d=i>>12&15,n=i>>16&15,s=i>>8&15,m=i&15,op=i>>21&3;
  if(i&0x80){ s32 x=(i&0x20)?(s32)R[m]>>16:(s16)R[m],y=(i&0x40)?(s32)R[s]>>16:(s16)R[s]; switch(op){
      case 0:{ s64 t=(s64)(s32)(x*y)+(s32)R[d]; if(t!=(s32)t)cpu.cpsr|=Q_; R[n]=t; return; }
      case 1:{ s32 t=((s64)(s32)R[m]*y)>>16; if(!(i&0x20)){ s64 q=(s64)t+(s32)R[d]; if(q!=(s32)q)cpu.cpsr|=Q_; R[n]=q; } else R[n]=t; return; }
      case 2:{ u64 t=((u64)R[n]<<32|R[d])+(s64)(s32)(x*y); R[d]=t;R[n]=t>>32;return; }
      default: R[n]=x*y;return; } }
  switch(i>>4&7){ case 0: if(op&1) psr_write(i,R[m]); else R[d]=(op&2)?cpu.spsr[bank(cpu.cpsr)]:cpu.cpsr; return;
    case 1: if(op==1){ bx(R[m]);return; } if(op==3){ R[d]=R[m]?__builtin_clz(R[m]):32;return; } break;
    case 2: if(op==1){ bx(R[m]);return; } break;                     // BXJ with Jazelle switched off behaves as BX
    case 3: if(op==1){ u32 t=R[m];R[14]=at+4;bx(t);return; } break;
    case 5:{ s64 a=(s32)R[m],b=(s32)R[n]; if(op&2) b=sat(b*2); R[d]=sat(op&1?a-b:a+b); return; }
    case 7: cpu.ifsr=2;except(ABT,0xC,at+4);return; }
  undef(i,at); }
INL void halfx(u32 i,u32 at){ u32 n=i>>16&15,d=i>>12&15,o=(i&0x400000)?((i>>4&0xF0)|(i&15)):R[i&15],b=R[n]; if(!(i&0x800000)) o=-o;
  u32 a=(i&0x1000000)?b+o:b; int wb=!(i&0x1000000)||(i&0x200000),k=i>>5&3; u32 v,w=0;
  if(i&0x100000){ v=k==1?rd16(a&~1u):k==2?(u32)(s8)rd8(a):(u32)(s16)rd16(a&~1u); if(cpu.fault){dabort(at);return;} if(wb)R[n]=b+o; if(d==15)cpu.pc=v&~3u;else R[d]=v; }
  else if(k==1){ wr16(a&~1u,d==15?R[15]+4:R[d]); if(cpu.fault){dabort(at);return;} if(wb)R[n]=b+o; }
  else if(k==2){ v=rd32(a&~3u); if(!cpu.fault)w=rd32((a&~3u)+4); if(cpu.fault){dabort(at);return;} if(wb)R[n]=b+o; R[d&14]=v;R[d|1]=w; }
  else { wr32(a&~3u,R[d]); if(!cpu.fault)wr32((a&~3u)+4,R[(d+1)&15]); if(cpu.fault){dabort(at);return;} if(wb)R[n]=b+o; } }
INL void ldstm(u32 i,u32 at){ u32 n=i>>16&15,l=i&0xFFFF,c=__builtin_popcount(l),b=R[n],a,e; u32 t[16]; int k=0;
  if(!l){ undef(i,at);return; }
  if(i&0x800000){ a=b+((i&0x1000000)?4:0);e=b+c*4; } else { a=b-c*4+((i&0x1000000)?0:4);e=b-c*4; } a&=~3u;
  int ub=(i&0x400000)&&!((i&0x100000)&&(l&0x8000)); u32 sm=cpu.cpsr;
  if(i&0x100000){ for(u32 q=l;q;q&=q-1){ t[k++]=rd32(a);a+=4; if(cpu.fault){dabort(at);return;} }
    if(i&0x200000) R[n]=e;
    if(ub) setmode(SYS);
    k=0; for(u32 q=l&0x7FFF;q;q&=q-1) R[__builtin_ctz(q)]=t[k++];
    if(ub) setmode(sm);
    if(l&0x8000){ u32 v=t[k]; if(i&0x400000){ int z=bank(cpu.cpsr); if(z){u32 sp=cpu.spsr[z];cpu_mode(sp);} cpu.pc=v&(cpu.cpsr&T_?~1u:~3u); } else bx(v); } }
  else { if(ub) setmode(SYS); u32 first=__builtin_ctz(l); for(u32 q=l;q;q&=q-1){ u32 r=__builtin_ctz(q),v=r==15?R[15]+4:R[r]; if(r==n&&!ub&&(i&0x200000)&&r!=first) v=e; wr32(a,v);a+=4; if(cpu.fault) break; }
    if(ub) setmode(sm); if(cpu.fault){dabort(at);return;} if(i&0x200000) R[n]=e; } }
INL void mull(u32 i){ u32 d=i>>16&15,n=i>>12&15,s=i>>8&15,m=i&15; u64 t;
  if(!(i&0x800000)){ u32 x=R[m]*R[s]; if(i&0x200000)x+=R[n]; R[d]=x; if(i&0x100000)nz(x); return; }
  t=(i&0x400000)?(u64)((s64)(s32)R[m]*(s32)R[s]):(u64)R[m]*R[s]; if(i&0x200000)t+=(u64)R[d]<<32|R[n]; R[n]=t;R[d]=t>>32; if(i&0x100000)cpu.cpsr=(cpu.cpsr&~(N_|Z_))|((t>>63)?N_:0)|(t?0:Z_); }
INL void sdt(u32 i,u32 o,u32 at){ u32 n=i>>16&15,d=i>>12&15,b=R[n]; if(!(i&0x800000)) o=-o; u32 a=(i&0x1000000)?b+o:b; int wb=!(i&0x1000000)||(i&0x200000);
  if(i&0x100000){ u32 v=(i&0x400000)?rd8(a):ror(rd32(a&~3u),(a&3)*8); if(cpu.fault){dabort(at);return;} if(wb)R[n]=b+o; if(d==15) bx(v); else R[d]=v; }
  else { u32 v=d==15?R[15]+4:R[d]; if(i&0x400000)wr8(a,v);else wr32(a&~3u,v); if(cpu.fault){dabort(at);return;} if(wb)R[n]=b+o; } }
// ---- shortcuts: three busy loops of LG's firmware done natively, leaving the same registers, flags and memory behind (checked by main.c -hletest). They cost no phone time.
int hle=1;
static COLD int hle_blend(void){ u32 s=R[13],st=R[0]&0xFFFF,x=R[3],y=rd32(s),pa=rd32(s+4),pr=rd32(s+8),pg=rd32(s+12),pb=rd32(s+16),al=rd32(s+20);   // 475cb500: blend of four neighbouring pixels
  for(int k=0;k<10;k++) wr32(s-40+4*k,R[k]);
  u32 fx=x&255,fy=y&255,p=R[1]+((u32)((s32)y>>8)<<2)*st+((u32)((s32)x>>8)<<2),q=p+4+st*4-4,w[4]={(255-fy)*(255-fx),fx*(255-fy),fy*(255-fx),fx*fy},v[4]={rd32(p&~3u),rd32((p+4)&~3u),rd32(q&~3u),rd32((q+4)&~3u)},o[4]={0,0,0,0};
  if(cpu.fault||p&3){ cpu.fault=0; return 0; }
  for(int k=0;k<4;k++) for(int c=0;c<4;c++) o[c]+=(v[k]>>(8*c)&255)*w[k];
  if(!al) o[3]=0xFF0000; for(int c=0;c<4;c++) o[c]=(u32)((s32)o[c]>>16);
  wr32(pa,o[3]);wr32(pr,o[2]);wr32(pg,o[1]);wr32(pb,o[0]); if(cpu.fault){ cpu.fault=0; return 0; }
  R[0]=o[0];R[1]=pr;R[2]=pg;R[3]=o[3];R[12]=w[3]; addf(al,~0u,1); bx(R[14]); return 1; }
static COLD void hle_565(void){ s32 a=(s32)R[3],e=(s32)R[4]; u32 d=R[0],s=R[2],c=0,t=0; int n=0;   // 46faec4c: 16-bit colours to 32-bit, one row
  while(a+1<=e&&e<0x7FFF){ u32 v=rd16(s); if(!cpu.fault){ c=0xFF000000|(v>>11)<<19|(v>>3&0xFC)<<8|(v&31)<<3; wr32(d,c); } if(cpu.fault){ cpu.fault=0; break; } t=v; s+=2;d+=4;a++;n++; }
  if(n){ R[0]=d;R[1]=c;R[2]=s;R[3]=(u32)a;R[6]=0xFF000000;R[7]=(t&31)<<3; wr32(R[13]+12,t>>11<<3); } }   // the last pixel is left to the real code
static COLD void hle_same(void){ for(int n=0;n<4096;n++){ u32 a=rd8(R[0]),b=rd8(R[1]); if(cpu.fault){ cpu.fault=0; return; } if(a!=b||!b) return; R[0]++;R[1]++; } }   // 47603604: are two texts the same
static COLD PM void arm_uncond(u32 i,u32 at){ if((i&0xFE000000)==0xFA000000){ R[14]=at+4; bx((at+8+((s32)(i<<8)>>6)+((i>>23)&2))|1);return; } if((i&0xFD70F000)==0xF550F000) return; undef(i,at);return; }
INL void arm_body(u32 i,u32 at){
  u32 c=CF,b;
  switch(i>>25&7){
    case 0: if((i&0x90)==0x90){ if((i&0x60)==0){ if(i&0x1000000){ u32 a=R[i>>16&15],v; if(i&0x400000){v=rd8(a);if(!cpu.fault)wr8(a,R[i&15]);}else{v=ror(rd32(a&~3u),(a&3)*8);if(!cpu.fault)wr32(a&~3u,R[i&15]);} if(cpu.fault){dabort(at);return;} R[i>>12&15]=v; } else mull(i); } else halfx(i,at); return; }
      if((i&0x1900000)==0x1000000){ misc(i,at);return; }
      b=(i&0x10)?shreg(i,&c):shimm(i,&c); dp(i,b,c);return;
    case 1: if((i&0x1900000)==0x1000000){ if(i&0x200000) psr_write(i,ror(i&255,(i>>8&15)*2)); else undef(i,at); return; }
      b=ror(i&255,(i>>8&15)*2); if(i&0xF00) c=b>>31; dp(i,b,c);return;
    case 2: if((i&0x0FF00000)==0x04D00000&&at==0x47603604&&i==0xE4D03001&&hle){ hle_same(); } sdt(i,i&0xFFF,at);return;
    case 3: if(i&0x10){ undef(i,at);return; } sdt(i,shimm(i,&c),at);return;
    case 4: if((i&0x0FF00000)==0x09200000&&at==0x475cb500&&i==0xE92D03FF&&hle&&hle_blend()) return; ldstm(i,at);return;
    case 5: if(i&0x1000000) R[14]=at+4; cpu.pc=at+8+((s32)(i<<8)>>6);return;
    case 6: undef(i,at);return;
    default: if(i&0x1000000){ cpu.swi++;except(SVC,8,at+4);return; } if(i&0x10) cp15(i,at); else undef(i,at); return; } }
INL void thumb_body(u32 i,u32 at){ u32 d=i&7,n=i>>3&7,m=i>>6&7,o=i>>6&31,x,c; 
  #define DA if(cpu.fault){dabort(at);return;}
  switch(i>>11){
    case 0: x=R[n]; if(o){c=x>>(32-o)&1;x<<=o;nzc(x,c);}else nz(x); R[d]=x;return;
    case 1: x=R[n]; if(o){c=x>>(o-1)&1;x>>=o;}else{c=x>>31;x=0;} nzc(x,c);R[d]=x;return;
    case 2: x=R[n]; if(o){c=x>>(o-1)&1;x=(s32)x>>o;}else{c=x>>31;x=(s32)x>>31;} nzc(x,c);R[d]=x;return;
    case 3: x=(i&0x400)?m:R[m]; R[d]=(i&0x200)?addf(R[n],~x,1):addf(R[n],x,0);return;
    case 4: x=i&255;nz(x);R[i>>8&7]=x;return;
    case 5: addf(R[i>>8&7],~(i&255),1);return;
    case 6: R[i>>8&7]=addf(R[i>>8&7],i&255,0);return;
    case 7: R[i>>8&7]=addf(R[i>>8&7],~(i&255),1);return;
    case 8: if(i&0x400){ u32 D=d|(i>>4&8),M=i>>3&15,v=R[M]; switch(i>>8&3){case 0: if(D==15)cpu.pc=(R[15]+v)&~1u;else R[D]+=v;return;case 1:addf(R[D],~v,1);return;case 2:if(D==15)cpu.pc=v&~1u;else R[D]=v;return;default: if(i&0x80) R[14]=(at+2)|1; bx(v);return;} }
      { u32 a=R[d],b=R[n]; c=CF; switch(i>>6&15){ case 0:a&=b;nz(a);break;case 1:a^=b;nz(a);break;
        case 2:b&=255;if(b){ if(b>32){c=0;a=0;}else if(b==32){c=a&1;a=0;}else{c=a>>(32-b)&1;a<<=b;} } nzc(a,c);break;
        case 3:b&=255;if(b){ if(b>32){c=0;a=0;}else if(b==32){c=a>>31;a=0;}else{c=a>>(b-1)&1;a>>=b;} } nzc(a,c);break;
        case 4:b&=255;if(b){ if(b>=32){c=a>>31;a=(s32)a>>31;}else{c=a>>(b-1)&1;a=(s32)a>>b;} } nzc(a,c);break;
        case 5:a=addf(a,b,c);break;case 6:a=addf(a,~b,c);break;
        case 7:b&=255;if(b){ b&=31; if(!b)c=a>>31;else{c=a>>(b-1)&1;a=ror(a,b);} } nzc(a,c);break;
        case 8:nz(a&b);return;case 9:a=addf(0,~b,1);break;case 10:addf(a,~b,1);return;case 11:addf(a,b,0);return;case 12:a|=b;nz(a);break;case 13:a*=b;nz(a);break;case 14:a&=~b;nz(a);break;default:a=~b;nz(a);} R[d]=a;return; }
    case 9: x=rd32((R[15]&~3u)+(i&255)*4);DA R[i>>8&7]=x;return;
    case 10: x=R[n]+R[m]; switch(i>>9&3){case 0:wr32(x&~3u,R[d]);break;case 1:wr16(x&~1u,R[d]);break;case 2:wr8(x,R[d]);break;default:x=(u32)(s8)rd8(x);DA R[d]=x;return;} DA return;
    case 11: x=R[n]+R[m]; switch(i>>9&3){case 0:x=ror(rd32(x&~3u),(x&3)*8);break;case 1:x=rd16(x&~1u);break;case 2:x=rd8(x);break;default:x=(u32)(s16)rd16(x&~1u);} DA R[d]=x;return;
    case 12: wr32((R[n]+o*4)&~3u,R[d]);DA return;
    case 13: x=R[n]+o*4;x=ror(rd32(x&~3u),(x&3)*8);DA R[d]=x;return;
    case 14: wr8(R[n]+o,R[d]);DA return;
    case 15: x=rd8(R[n]+o);DA R[d]=x;return;
    case 16: wr16((R[n]+o*2)&~1u,R[d]);DA return;
    case 17: x=rd16((R[n]+o*2)&~1u);DA R[d]=x;return;
    case 18: wr32((R[13]+(i&255)*4)&~3u,R[i>>8&7]);DA return;
    case 19: x=rd32((R[13]+(i&255)*4)&~3u);DA R[i>>8&7]=x;return;
    case 20: R[i>>8&7]=(R[15]&~3u)+(i&255)*4;return;
    case 21: R[i>>8&7]=R[13]+(i&255)*4;return;
    case 22: if((i&0xF00)==0){ R[13]+=(i&0x80)?-(i&127)*4:(i&127)*4;return; }
      if((i&0xE00)==0x400){ u32 l=i&255,k=__builtin_popcount(l)+(i>>8&1),a=R[13]-k*4,s=a; a&=~3u; for(;l;l&=l-1){wr32(a,R[__builtin_ctz(l)]);a+=4;DA} if(i&0x100){wr32(a,R[14]);DA} R[13]=s;return; }
      undef(i,at);return;
    case 23: if((i&0x600)==0x400){ u32 l=i&255,a=R[13]&~3u,t[9],k=0; int cnt=__builtin_popcount(l)+(i>>8&1); for(int q=0;q<cnt;q++){t[q]=rd32(a);a+=4;DA} R[13]+=cnt*4; for(;l;l&=l-1)R[__builtin_ctz(l)]=t[k++]; if(i&0x100)bx(t[k]);return; }
      if((i&0xF00)==0xE00){ cpu.ifsr=2;except(ABT,0xC,at+4);return; } undef(i,at);return;
    case 24:{ u32 N=i>>8&7,l=i&255,a=R[N]&~3u,e=R[N]+__builtin_popcount(l)*4,f=l?__builtin_ctz(l):0; for(;l;l&=l-1){u32 r=__builtin_ctz(l);wr32(a,r==N&&r!=f?e:R[r]);a+=4;DA} R[N]=e;return; }
    case 25:{ u32 N=i>>8&7,l=i&255,a=R[N]&~3u,e=R[N]+__builtin_popcount(l)*4,t[8],k=0; for(u32 q=l;q;q&=q-1){t[k++]=rd32(a);a+=4;DA} k=0; for(u32 q=l;q;q&=q-1)R[__builtin_ctz(q)]=t[k++]; if(!(l>>N&1))R[N]=e;return; }
    case 26: case 27: x=i>>8&15; if(x==15){cpu.swi++;except(SVC,8,at+2);return;} if(x==14){undef(i,at);return;} if(cond(x)){ cpu.pc=at+4+((s32)(s8)i)*2; if((i&0xFFC0)==0xDDC0&&at==0x46faec7c&&i==0xDDE6&&hle) hle_565(); } return;
    case 28: cpu.pc=at+4+((s32)(i<<21)>>20);return;
    case 29: x=R[14]+(i&2047)*2;R[14]=(at+2)|1;cpu.cpsr&=~T_;cpu.pc=x&~3u;return;
    case 30: R[14]=at+4+((s32)(i<<21)>>9);return;
    default: x=R[14]+(i&2047)*2;R[14]=(at+2)|1;cpu.pc=x&~1u;return; } }
// Each instruction ends by starting the next one itself (tail call), which the PC predicts far better than one central loop. k = instructions left.
// It falls back to cpu_run when the time slice is over, an interrupt or mode change is waiting, or the next page is not in the code cache.
#if defined(TRACE)||defined(PROF)
#define NEXT cpu.left=k-1;
#else
#define NEXT for(;;){ if(--k<=0||cpu.attn) break; u32 p=cpu.pc; if((p&~0x3FFu)!=cpu.cpage){ Tlb*t=&cpu.ct[(cpu.cpsr&31)!=USR][p>>10&(TLBN-1)]; if(t->tag!=p>>10) break; cpu.cpage=p&~0x3FFu;cpu.chost=t->host; } \
  if(cpu.cpsr&T_){ R[15]=p+4;cpu.pc=p+2; u32 q=*(u16*)(cpu.chost+p); __attribute__((musttail)) return thumbt[q>>6](q,p,k); } \
  R[15]=p+8;cpu.pc=p+4; u32 q=*(u32*)(cpu.chost+p),cc=q>>28; if(cc>=14){ if(cc==15){ arm_uncond(q,p);continue; } } else if(!cond(cc)) continue; \
  __attribute__((musttail)) return armt[(q>>16&0xFF0)|(q>>4&15)](q,p,k); } cpu.left=k;
#endif
#include "ops.h"
#ifdef TRACE
void trace(u32 at);
#endif
#ifdef PROF
u32 prof[0x8000000>>5];   // where the time goes: every 64th instruction, by 32-byte block
#endif
int cpu_run(int n){ int k=0;
  while(k<n){
    if(cpu.attn){ cpu.attn=0; if(cpu.fiq&&!(cpu.cpsr&0x40)){cpu.halted=0;except(FIQ,0x1C,cpu.pc+4);} else if(cpu.irq&&!(cpu.cpsr&0x80)){cpu.halted=0;cpu.irqs++;except(IRQ,0x18,cpu.pc+4);} 
      if(cpu.halted){ if(cpu.irq||cpu.fiq) cpu.halted=0; else { cpu.attn=1; break; } } }
    u32 at=cpu.pc; if((at&~0x3FFu)!=cpu.cpage&&!codepage()) { k++; continue; }
#ifdef TRACE
    trace(at); if(cpu.pc!=at){ k++; continue; }
#endif
#ifdef PROF
    if(!(k&63)&&at-0x40000000u<0x8000000u) prof[(at-0x40000000u)>>5]++;
#endif
    if(cpu.cpsr&T_){ R[15]=at+4;cpu.pc=at+2; u32 i=*(u16*)(cpu.chost+at); thumbt[i>>6](i,at,n-k); k=n-cpu.left; }
    else { R[15]=at+8;cpu.pc=at+4; u32 i=*(u32*)(cpu.chost+at),cc=i>>28; if(cc>=14){ if(cc==15){ arm_uncond(i,at);k++;continue; } } else if(!cond(cc)){ k++;continue; } armt[(i>>16&0xFF0)|(i>>4&15)](i,at,n-k); k=n-cpu.left; }
  }
  cpu.count+=k; return k; }
