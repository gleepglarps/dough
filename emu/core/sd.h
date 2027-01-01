// microSD card in the phone's slot. Controller: ARM PL180 at F7301000. The card is an image file (-sd FILE, or "sd FILE" / "sd -" while live).
#define MC 0xF7301000u
static FILE*sdf; static u32 sdblk; static struct { u32 rca,st,app,hc,pos,left,dir,blk,multi,arm,pre; u8 b[512]; } sd; static u8 sdb[65536*2]; int sdlog;
#define sdv sdlog
static int sd_fifo(u32 a){ return (a>=MC+0x80&&a<MC+0x100)||(a>=MC+0x1000&&a<MC+0x7000); }   // LG uses the window at F7302000
static void sd_dma(u32 x);
static void mc_irq(void){ level(152,(REG(MC+0x34)&REG(MC+0x3C))!=0); }
static void mc_st(u32 v){ REG(MC+0x34)|=v; mc_irq(); }
static u64 sd_size(void){ return (u64)sdblk*512; }
int sd_insert(const char*fn){ if(sdf) fclose(sdf); sdf=0; memset(&sd,0,sizeof sd); if(fn&&*fn&&*fn!='-'){ sdf=fopen(fn,"r+b"); if(sdf){ _fseeki64(sdf,0,SEEK_END); sdblk=(u32)(_ftelli64(sdf)/512)&~1023u; } } return !fn||*fn=='-'||sdf; }
static void sd_io(u8*d,int n,int w){ if(!sdf) return; if(sd.pre){ if(!w) for(int i=0;i<n;i++) d[i]=sd.pos+i<512?sd.b[sd.pos+i]:0; sd.pos+=n; return; }   // register contents are sent like a data block
  u64 o=(u64)sd.blk*512+sd.pos; if(o+n>sd_size()){ if(!w) memset(d,0,n); } else { _fseeki64(sdf,o,SEEK_SET); if(w){ fwrite(d,1,n,sdf); } else if(fread(d,1,n,sdf)!=(size_t)n) memset(d,0,n); } sd.pos+=n; }
static void sd_regs(u32*r,int csd){ if(!csd){ r[0]=0x03534453;r[1]=0x55303247;r[2]=0x80123456;r[3]=0x78009100; return; }   // CID: "SU02G"
  if(sd.hc){ u32 c=sdblk/1024-1; r[0]=0x400E0032;r[1]=0x5B590000|c>>16;r[2]=c<<16|0x7F80;r[3]=0x0A400000; }
  else { u32 c=sdblk/1024-1; r[0]=0x002E0032;r[1]=0x5B5A8000|c>>2; r[2]=(c&3)<<30|0x36DBFF80;r[3]=0x0A800000; } }          // 1024-byte blocks, multiplier 512: up to 2 GB
static void sd_cmd(u32 v){ u32 c=v&63,a=REG(MC+8),r[4]={0},app=sd.app; int ok=sdf!=0; sd.app=0; u32 cs=sd.st<<9|0x100|(app?0x20:0);
  if(app) switch(c){ case 41: r[0]=(a&0x3FFFFF)?0x80FF8000|(sd.hc?a&0x40000000:0):0x00FF8000; if(a&0x3FFFFF){ sd.hc=sd.hc&&(a>>30&1); if(sd.hc) r[0]|=0x40000000; sd.st=1; } goto done; case 6: case 42: case 23: r[0]=cs; goto done;
    case 13: memset(sd.b,0,512); sd.b[0]=0x80; sd.b[8]=2; sd.b[10]=0x90; sd.pre=64;sd.pos=0; r[0]=cs; goto done;
    case 51: memset(sd.b,0,512); sd.b[0]=2; sd.b[1]=0x35; sd.pre=8;sd.pos=0; r[0]=cs; goto done; }
  switch(c){ case 0: { memset(&sd,0,sizeof sd); ok=sdf!=0; } break;
    case 8: if((a>>8&15)==1){ r[0]=a&0xFFF; sd.hc=sdblk>4194304; } else ok=0; break;
    case 55: sd.app=1; r[0]=cs|0x20; if(a>>16!=sd.rca) ok=0; break;
    case 2: sd_regs(r,0); sd.st=2; break; case 10: sd_regs(r,0); break; case 9: sd_regs(r,1); break;
    case 3: sd.rca=0xB368; r[0]=sd.rca<<16|(cs&0x1FFF); sd.st=3; break;
    case 7: if(a>>16==sd.rca){ r[0]=cs; sd.st=4; } else { sd.st=3; if(a>>16) ok=0; } break;
    case 12: r[0]=cs; sd.st=4; sd.left=0; sd.multi=sd.arm=0; break; case 13: r[0]=cs; break; case 16: r[0]=cs; break;
    case 6: memset(sd.b,0,512); sd.b[1]=50; sd.b[13]=3; sd.b[3]=0x80; sd.b[5]=sd.b[7]=sd.b[9]=sd.b[11]=0x80; sd.b[12]=1; sd.b[13]=0x80|3; sd.b[16]=(a&15)==1?0:0; sd.pre=64;sd.pos=0; r[0]=cs; break;
    case 17: case 18: case 24: case 25: sd.blk=sd.hc?a:a/512; sd.pos=0; sd.pre=0; sd.multi=c==18||c==25; r[0]=cs; if(sd.blk>=sdblk) r[0]|=0x80000000; break;
    case 32: case 33: case 38: r[0]=cs; break; default: ok=0; }
  done: if(sdv) printf("%8.3f sd %sCMD%u %x -> %s %08x\n",now/1e6,app?"A":"",c,a,ok?"ok":"-",r[0]);
  if(!(v&0x40)){ mc_st(0x80); return; } if(!ok){ sd.app=0; mc_st(4); return; }
  REG(MC+0x10)=c; for(int i=0;i<4;i++) REG(MC+0x14+4*i)=r[i]; mc_st(0x40); int d=app?c==13||c==51:c==6||c==17||c==18||c==24||c==25; if(d) sd.arm=1; if(sd.arm&&sd.left) after(20000,sd_dma,0); }
static void sd_end(void){ sd.left=0; sd.arm=sd.multi; if(sdf) fflush(sdf); REG(MC+0x2C)&=~1u; REG(MC+0x30)=0; mc_st(0x500); }
static void sd_data(u32 v){ if(!(v&1)){ sd.left=0; return; } sd.left=REG(MC+0x28)&0xFFFF; sd.dir=v>>1&1; if(sdv) printf("%8.3f sd data %s %u ctrl %x dma %x/%x\n",now/1e6,sd.dir?"read":"write",sd.left,v,REG(0xF3000110+32*0),REG(0xF300001C)); if(sd.arm&&sd.left) after(60000,sd_dma,0); }
// the DMA channel that points at the card's FIFO moves the whole transfer at once (the card says how much, not the channel)
static void sd_dma(u32 x){ (void)x; if(!sd.left) return; if(!(REG(MC+0x2C)&8)) return; if(!sd.arm) return;
  for(int c=0;c<8;c++){ u32 b=0xF3000100+c*32,cfg=REG(b+0x10); if(!(cfg&1)||!sd_fifo(REG(b+(sd.dir?0:4)))) continue; u32 n=sd.left,at=0; if(n>sizeof sdb) n=sizeof sdb; if(sd.dir) sd_io(sdb,n,0); u32 l=REG(b+8); int g=0;
    while(at<n){ u32 k=REG(b+12),w=1u<<(k>>(sd.dir?21:18)&7),sw=1u<<(k>>18&7); u32 m=(k&0xFFF)*sw; if(!m||m>n-at||!(l&~3u)) m=n-at; u32 ma=REG(b+(sd.dir?4:0)); u8*h=phys(ma); (void)w; if(h){ if(sd.dir) memcpy(h,sdb+at,m); else memcpy(sdb+at,h,m); } else soc.nanderr++; at+=m; REG(b+(sd.dir?4:0))=ma+m; REG(b+12)=k&~0xFFFu;
      if(at<n){ u32*p=(u32*)phys(l&~3u); if(!p||++g>4096) break; for(int i=0;i<4;i++) REG(b+i*4)=p[i]; l=p[2]; } }
    if(!sd.dir) sd_io(sdb,n,1); REG(0xF3000014)|=1u<<c; if(cfg&0x8000) REG(0xF3000004)|=1u<<c; REG(b+0x10)=cfg&~1u; REG(0xF300001C)&=~(1u<<c); soc.dmas[c]++; dma_irq(); sd_end(); return; } 
  after(50000,sd_dma,0); }
static u32 sd_rd(u32 a){ if(a==MC+0x34){ u32 s=REG(a); if(sd.left&&!(REG(MC+0x2C)&8)) s|=sd.dir?0x228000:0x54000; return s; } if(a==MC+0x30) return sd.left;
  if(sd_fifo(a)){ u32 v=0; if(sd.left&&sd.dir){ u32 n=sd.left<4?sd.left:4; sd_io((u8*)&v,n,0); sd.left-=n; if(!sd.left) sd_end(); } return v; } return REG(a); }
static void sd_wr(u32 a,u32 v){ if(a==MC+0xC){ REG(a)=v; if(v&0x400) sd_cmd(v); return; } if(a==MC+0x38){ REG(MC+0x34)&=~v; mc_irq(); return; } if(a==MC+0x34) return;
  if(sd_fifo(a)){ if(sd.left&&!sd.dir){ u32 n=sd.left<4?sd.left:4; sd_io((u8*)&v,n,1); sd.left-=n; if(!sd.left) sd_end(); } return; }
  REG(a)=v; if(a==MC+0x2C) sd_data(v); if(a==MC+0x3C) mc_irq(); }
