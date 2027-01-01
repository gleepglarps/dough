// register behaviour that is more than storage
// touch panel: a TSC2007-style chip at I2C 48h (command C0 = X, D0 = Y, 12 bits), pen pin F43001B4 (bit 9 low = finger down), interrupt F44000F4.
// Raw numbers follow LG's default calibration (X 3700..260, Y 3820..265).
static int tcx=120,tcy=200,tcd;
void soc_touch(int x,int y,int down){ tcx=x<0?0:x>239?239:x; tcy=y<0?0:y>399?399:y; if(down&&!tcd) src_raise(0xF44000F4); tcd=down; }
// keypad F4D00000: +18 holds positions 0-31, +1C 32-63, pressed = 0. Press raises +F0, release +FC. While the phone starts, the power key (position 22) counts as held.
static u64 kdown; static u64 keys(void){ return ~(kdown|(now<4000000000ull?1ull<<22:0)); }
void soc_key(int pos,int down){ u64 b=1ull<<(pos&63); if(!!(kdown&b)==!!down) return; kdown^=b; src_raise(down?0xF4D000F0:0xF4D000FC); }
u8 i2c_dev_read(int d,int r,u8*g){ if(d==0x48){ int v=(r&0xF0)==0xC0?3700-(tcx*2+1)*3440/480:(r&0xF0)==0xD0?3820-(tcy*2+1)*3555/800:0; return r&1?(v&15)<<4:v>>4; } return g[r&255]; }
static u32 rd_reg(u32 a){
  if(a>=MC&&a<MC+0x7000) return sd_rd(a);
  if(a>=SM+0x10&&a<SM+0x2000) return sim_rd(a);
  if((a>>20)==0xF49||(a>>20)==0xF4A){ int u=(a>>20)&1?0:1; switch(a&0xFF){ case 0x54: return gt_val(u,2); case 0x34: return gt_val(u,0); case 0x44: return gt_val(u,1); } }
  if((a>>20)==0xF40||(a>>20)==0xF41){ int u=a>>20&1; if((a&0xFF)==0x40) return cc_val(u,0); if((a&0xFF)==0x48) return cc_val(u,1); }
  switch(a){
    case 0xF2800018:{ u32 p,k=best(1,&p); return k; }
    case 0xF280001C:{ u32 p,k=best(0,&p); if(k){ soc.irqcount[k]++; } return k; }
    case 0xF280000C:{ u32 p,k=best(0,&p); if((cpu.cpsr&31)==IRQ) soc.irqcount[k&255]++; return (REG(a)&0xFF000000)|p<<16|k; }
    case 0xF2800008:{ u32 p,k=best(1,&p); return (REG(a)&0xFF000000)|p<<16|k; }
    case 0xF4B00010: return stm(); case 0xF4B00014: return stm()>>4; case 0xF4B00018: return stm()>>8; case 0xF4B0001C: return stm()>>12; case 0xF4B00020: return stm()>>16; case 0xF4B00024: return stm()>>20; case 0xF4B00028: return stm()>>32; case 0xF4B0002C: return stmcap;
    case FC+8: return 0xF00FC022; case FC+0x6C: if(nf.pend) return 0; return nf.st; case FC+0x28: return nf.stat; case FC+0x3C: case FC+0x40: return 0;
    case FC+0x8000: case FC+0x8004: case FC+0x8008: case FC+0x800C:{ int i=(a&15)/4,last=(REG(FC+0x2C)&0x10)&&nf.cmd!=0x90?3:0; u32 v=0; if(nf.rp+i*4<nf.rn) memcpy(&v,nf.rb+nf.rp+i*4,4); if(i==last) nf.rp+=last*4+4; return v; }
    case 0xF3000160: case 0xF300012C: case 0xF3000130: case 0xF3000170: if(nf.pend) nand_chain(0); return REG(a);
    case DI+0xA8: case DI+0x38: return 0;
    case I2+0xC000:{ u32 v=0; int n=ic.nrx-ic.rp; if(n>0){ memcpy(&v,ic.rx+ic.rp,n>4?4:n); ic.rp+=4; } return v; }
    case I2+0x74: return ic.p; case I2+0x64: case I2+0x24: return 0; case I2+0x30: return ic.rps; case I2+0x38: return ic.nrx>ic.rp?(ic.nrx-ic.rp+3)/4:0; case I2+0x80: return ic.ris;
  }
  if(a==0xF4D00018) return (u32)keys(); if(a==0xF4D0001C) return keys()>>32; if(a==0xF4D00020) return keys()>>56&0xFF;
  if(a==0xF43001B4) return tcd?REG(a)&~0x200u:REG(a)|0x200;     // pen pin: low = finger on the screen
  if(a==0xF43001E0) return sdf?REG(a)&~0x200u:REG(a)|0x200;     // memory card switch: low = a card is in
  if(a==0xF43000F4) return REG(a)|0x200;                         // headset pin: high = nothing plugged in
  if(a==0xF43000A0) return REG(a)|0x200;                         // charger detect pin: high = no charger plugged in
  if(a==0xF45000C8) return REG(a)|0xE000;                        // PLL locked
  if(a==0xF6400014) return REG(a)&~0x10000u;                     // radio serial link never busy
  if(a==0xF4700018&&REG(0xF4700014)&1){ u32 r=REG(a)&0xFFFF; return r|(r+(u32)((now-rtc_last)%1000000000ull*(0x10000-r)/1000000000ull))<<16; }
  if(a==0xF4700014) return REG(a)|0x8000;                        // real-time clock registers may be accessed
  if(a==0xF4400044) return REG(a)|(REG(a)&1)<<4;
  if(a==0xF0000058) return (REG(a)&~0xA00)|(REG(a)>>1&0xA00);      // EBU: set bit n+1, hardware answers in bit n
  if(a==0xF0000070) return REG(a)|(REG(a)>>2&0x1000);
  return REG(a); }
static void wr_reg(u32 a,u32 v,int size){
  int i=(a&0xFF)>=0xA0||a==0xF45000CC||a-0xF4400408u<0x18?srcidx(a):-1; if(i>=0){ src_write(i,a,v); return; }
  if((a>>20)==0xF49||(a>>20)==0xF4A){ int u=(a>>20)&1?0:1; switch(a&0xFF){ case 0x54: gt_set(u,2,v); return; case 0x34: gt_set(u,0,v); return; case 0x44: gt_set(u,1,v); return;
      case 0x60:{ u32 r=REG(a)&0x1100; if(v&0x200)r|=0x100; if(v&0x400)r&=~0x100u; if(v&0x2000)r|=0x1000; if(v&0x4000)r&=~0x1000u; if((v&0x600)==0x600) r|=0x100; if((v&0x6000)==0x6000) r|=0x1000; REG(a)=r|(v&0xFF); gt_go(u,2,r>>8&1); gt_go(u,0,v&1); gt_go(u,1,v>>4&1); return; } } }
  if((a>>20)==0xF40||(a>>20)==0xF41){ int u=a>>20&1,o=a&0xFF; if(o==0x40||o==0x48){ cc_set(u,o>>3&1,v); return; } if(o==0x10){ REG(a)=v; cc_con(u,v); return; } if(o==0x14||o==0x18){ REG(a)=v; cc_all(u); return; } if(o>=0x50&&o<0x70){ REG(a)=v; cc_arm(u,(o-0x50)/4); return; } }
  if(a>=MC&&a<MC+0x7000){ sd_wr(a,v); return; }
  if(a>=SM+0x10&&a<SM+0x2000){ sim_wr(a,v); return; }
  switch(a){
    // signal processor stand-in: +1C sets / +20 clears / +24 shows the shared flags, SCU+30 rings its bell; it clears flag 0 after taking a boot command
    case 0xF600001C: REG(0xF6000024)|=v; return; case 0xF6000020: REG(0xF6000024)&=~v; return;
    case 0xF6000010: REG(0xF6000018)&=~v; return; case 0xF6000014: REG(0xF6000018)|=v; return;
    case 0xF4700014: REG(a)=v; rtc_go(); return;
    case 0xF4700010: REG(a)=v&0x100?v&~2u:v; return;
    case 0xF4700024: REG(a)=(v&0x555)|(REG(a)&0xAAA); return;       // enable bits; the request bits change through +28 only
    case 0xF4700028: REG(a)=v; REG(0xF4700024)=(REG(0xF4700024)&~((v&0x555)<<1))|(v&0xAAA); return;
    case 0xF4400030: REG(a)=v; if(v&0xFFFF){ REG(0xF6000024)&=~(v&0xFFFF); pcm_cmd(); if(soc.vdsp){ printf("%8.3f dsp bell %x:",now/1e6,v); for(u32 k=4;k<0x40;k+=2) printf(" %x",REG(0xF6001000+(k&~3u))>>(k&2?16:0)&0xFFFF); printf("  lr %x\n",cpu.r[14]); } } return;
    case 0xF2800014: irq_update(); return; case 0xF2800010: irq_update(); return;
    case 0xF280000C: case 0xF2800008: REG(a)=v; irq_update(); return;
    case FC+0x14: if(v==0xC2000000&&(REG(0xF3000170)&1)){ nf.pend=1; REG(a)=v; after(20000,nand_chain,0); return; } REG(a)=v; level(soc.fcirq,0); nand_word(v,0); fc_irq(); return;
    case FC+0x70: REG(a)=v; fc_irq(); return; case FC+0x78: REG(a)=v; fc_ack(v); return;
    case FC+0x4000: case FC+0x4004: case FC+0x4008: case FC+0x400C: if(nf.wn<4196){ memcpy(nf.wb+nf.wn,&v,4);nf.wn+=4; } nf.left-=4; return;
    case DI+0x8000: lcd_tx(v,size); return;
    case I2+0x8000: i2c_tx(v); return; case I2+0x78: ic.p&=~v; i2c_irq(); return; case I2+0x8C: ic.ris&=~v; i2c_irq(); return; case I2+0x84: case I2+0x70: REG(a)=v; i2c_irq(); return;
    case 0xF3000008: REG(0xF3000004)&=~v; REG(0xF3000014)&=~v; dma_irq(); return; case 0xF3000010: REG(0xF300000C)&=~v; dma_irq(); return;
  }
  if(a>=0xF2800030&&a<0xF28002D8){ REG(a)=v; irq_update(); return; }
  if(a>=0xF3000100&&a<0xF3000200&&(a&31)==0x10){ int c=(a>>5)&7; REG(a)=v; if(v&1){ REG(0xF300001C)|=1u<<c; u32 d=REG(a-12); if((c==3&&d==FC+0x14)||c==1&&(REG(a-16)>>16==0xF720||d>>16==0xF720)) return; after(5000,dma_run,c); } else REG(0xF300001C)&=~(1u<<c); return; }
  REG(a)=v; }
