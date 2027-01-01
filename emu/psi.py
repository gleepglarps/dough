"""Run LG's first-stage loader (PSI) in Unicorn and log every hardware register it touches.
Usage: python emu/psi.py [--nand dump/sim/nand.pkl] [--bare]      --bare: registers are plain memory, no models (shows the real stalls)
Simulated, not LG code: the chip's boot ROM (loads page 0, jumps to the header's entry), NAND contents, register replies."""
import sys,struct,collections
from unicorn import *
from unicorn.arm_const import *
BARE='--bare' in sys.argv
part=lambda n:open(f'dump/unpacked/parts/_{n}_paging_flb/00000cd0_t12.bin','rb').read()[28:]
PSI,SLB=part('psi'),part('slb')
BLOCK={0xF0000000:'EBU',0xF1000000:'USART0',0xF2800000:'VIC',0xF3000000:'DMAC',0xF4300000:'GPIO',0xF4400000:'SCU',0xF4500000:'CGU',
 0xF4600000:'SCCU',0xF4700000:'RTC',0xF4B00000:'STM',0xF7200000:'FCDP(NAND)',0xF7600000:'I2C',0xF1800000:'USART1',0xF7100000:'DIF(LCD)'}
def name(a):
    return f'{BLOCK.get(a&0xFFF00000,"?%X"%(a>>20))}+{a&0xFFFFF:X}'

# --- NAND, 2048+64 byte pages, 64 pages per block, addressed as 528-byte sectors (4 per page) -------------
nand={}                                     # sector number -> 528 bytes
sec=lambda b:b.ljust(512,b'\0')[:512]+b'\xff'*16
for i in range(32): nand[i*4]=sec(PSI[i*512:i*512+512])      # block 0: one sector per page (the loader asks for page = sector)
SLB_BLOCK=1
nand[SLB_BLOCK*256]=sec(struct.pack('<3I',0,0,len(SLB)))     # ASSUMED header: loader only reads the size at +8
for n in range((len(SLB)+511)//512):                         # same mapping as the loader's function at 0x913f0
    v=n+4+(n+4)//255+0x0; nand[(SLB_BLOCK+(v>>8))*256+(v&255)]=sec(SLB[n*512:n*512+512])
if '--nand' in sys.argv:                      # flash written by LG's own flasher (emu/flash.py) instead of my guessed layout
    import pickle;nand=pickle.load(open(sys.argv[sys.argv.index('--nand')+1],'rb'))
if '--corrupt' in sys.argv: nand[SLB_BLOCK*256+4]=sec(b'\0'*512)

uc=Uc(UC_ARCH_ARM,UC_MODE_ARM);uc.ctl_set_cpu_model(UC_CPU_ARM_926)
uc.mem_map(0x80000,0x42000); uc.mem_map(0x40000000,0x8000000); uc.mem_map(0xFFFF0000,0x4000)
regs={};log=collections.OrderedDict();pc=[0];trace=[];run=[None,0];stall=[None]
def note(rw,a,v):
    k=(rw,a);e=log.setdefault(k,[0,[],pc[0]]);e[0]+=1
    if len(e[1])<4 and v not in e[1]: e[1].append(v)
    k=(rw,a,pc[0],v)
    if run[0]==k:
        run[1]+=1
        if run[1]>20000: stall[0]=k;uc.emu_stop()
    elif rw=='R': run[0],run[1]=k,0
    else: run[0]=None                                   # a write in between means it is not just waiting

class Fcdp:
    """Behaviour inferred from the loader: +14 takes command words, +6C says what is pending, +78 acknowledges."""
    def __init__(s): s.st=0;s.row=0;s.col=0;s.buf=b'';s.reads=[];s.unk=set()
    def write(s,o,v):
        if o==0x78:
            if s.st in(2,4) and v&6: s.st=2 if s.buf else 8
            elif s.st==8 and v&8: s.st=0
            elif s.st==1 and v&1: s.st=0
        elif o==0x14:
            t=v>>24
            if v==0xC2000000: s.st=1                     # start / continue sequence
            elif t==0xC1: s.st=0                         # end of sequence
            elif t==1: s.st=1                            # NAND command byte (00h, 30h)
            elif t==2: s.col=v&0xFFFF;s.st=1        # column address in 16-bit words
            elif t==0: s.row=v;s.st=1                    # row (page) address
            elif t==4:                                   # read (v & 0xFF) words
                n=s.row*4+s.col//264;s.reads.append((n,pc[0]));d=nand.get(n,b'\xff'*528)[:(v&0xFF)*4 if regs.get(0xF720002C,0)&0x10 else 512]   # +2C bit 4: include the 16 spare bytes (inferred)
                if regs.get(0xF3000130,0)&1:             # DMA channel enabled: copy straight to memory
                    uc.mem_write(regs[0xF3000124],d);regs[0xF3000130]&=~1;s.st=8
                else: s.buf=d;s.st=2
            else: s.unk.add(v)
    def data(s):
        w,s.buf=s.buf[:4],s.buf[4:];return struct.unpack('<I',w)[0] if w else 0
fc=Fcdp();RM={};WM={}            # extra register models added by emu/slb.py: address -> function
def rd(uc,off,size,base):
    a=base+off;v=regs.get(a,0)
    if not BARE:
        if a==0xF720006C: v=fc.st
        elif a==0xF7208000: v=fc.data()
        elif a==0xF720003C: v=0                          # no bit errors
        elif a==0xF4400044: v|=0x110                     # "ready" bits the loader waits for (bit 4, bit 8)
        elif a==0xF0000070: v|=0x1000                    # SDRAM ready
    if a in RM: v=RM[a](v)&0xFFFFFFFF
    note('R',a,v);return v
def wr(uc,off,size,v,base):
    a=base+off;v&=0xFFFFFFFF;note('W',a,v);regs[a]=v
    if a in WM: WM[a](v)
    if not BARE and a>>20==0xF72: fc.write(a&0xFFFFF,v)
for b in range(0xF0000000,0xF8000000,0x1000000): uc.mmio_map(b,0x1000000,rd,b,wr,b)
steps=[0];MARK={0x90040:'entry (from header)',0x900a8:'load remaining pages of itself',0x90288:'watchdog setup (F4400024/28)',0x901bc:'I2C: 3 writes to device 62h (probably the power chip)',
 0x9033c:'copy/zero its memory areas',0x903e8:'main',0x904b4:'pads, clocks, SDRAM',0x9042c:'more clock dividers',0x91380:'MMU table',0x908d4:'NAND + DMA setup',0x90b1c:'bad-block check',0x907a8:'copy second loader to RAM'}
seen=set();tcm={}
def code(uc,a,size,_):
    pc[0]=a;steps[0]+=1
    w=struct.unpack('<I',uc.mem_read(a,4))[0]
    if w&0x0FEF0F1F==0x0E090F11:                         # CP15 c9,c1: tightly coupled memory base; Unicorn lacks it
        r=UC_ARM_REG_R0+(w>>12&15);k=w>>5&7
        if w>>20&1: uc.reg_write(r,tcm.get(k,0))
        else: tcm[k]=uc.reg_read(r);print(f'  {"instruction" if k else "data"} TCM = {tcm[k]:#x}')
        uc.reg_write(UC_ARM_REG_PC,a+4);return
    if a in MARK and a not in seen: seen.add(a);print(f'  step {steps[0]:>7} {a:x}  {MARK[a]}')
    if a>=0x40000000 and a<0x48000000: trace.append(a);uc.emu_stop()
code_hook=uc.hook_add(UC_HOOK_CODE,code)
uc.hook_add(UC_HOOK_INTR,lambda uc,n,_:(print('  exception/SVC',n,'at',hex(pc[0]),'r0=',hex(uc.reg_read(UC_ARM_REG_R0))),uc.emu_stop()))
uc.hook_add(UC_HOOK_MEM_INVALID,lambda uc,t,a,s,v,_:(print(f'  UNMAPPED access {a:#x} from {pc[0]:#x}'),False)[1])
# --- what the boot ROM does (ASSUMED): first 512 bytes to the header's address, then jump to its entry ------
load,inv,entry=struct.unpack_from('<3I',PSI,0x30);assert load^inv==0xFFFFFFFF
uc.mem_write(load,PSI[:512]);uc.reg_write(UC_ARM_REG_SP,0xA8000)
print(f'{"BARE" if BARE else "MODELLED"} run: load {load:#x}, entry {entry:#x}')
try: uc.emu_start(entry,0,count=20_000_000)
except UcError as e: print('  CPU error:',e)
p=uc.reg_read(UC_ARM_REG_PC);print(f'stopped after {steps[0]} instructions, last pc {pc[0]:#x}')
if stall[0]: print(f'STALL: {pc[0]:#x} keeps reading {name(stall[0][1])} = {stall[0][3]:#x}')
if trace:
    m=bytes(uc.mem_read(0x40000000,len(SLB)));print(f'HAND-OFF to second loader at {trace[0]:#x}; copy in RAM identical to LG file: {m==SLB}')
    if m!=SLB: print('first difference',next(i for i in range(len(SLB)) if m[i]!=SLB[i]))
print('self-load identical:',bytes(uc.mem_read(load,0x15c0))==PSI[:0x15c0],'| NAND sector reads:',len(fc.reads),'| unknown FCDP words:',fc.unk)
print(f'\n{len({a for _,a in log})} registers:')
for (rw,a),(c,v,at) in sorted(log.items(),key=lambda x:(x[0][1],x[0][0]=='W')): print(f'  {a:08X} {name(a):<18}{rw} x{c:<7} first at {at:x}  '+' '.join(f'{x:x}' for x in v))
