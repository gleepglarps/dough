"""Run LG's own flashing program (the loader inside every firmware file) in Unicorn against a blank simulated NAND, playing LG's PC tool.
Usage: python emu/flash.py [psi slb fls eep dfat] [--out FILE]     default: psi slb      saves the flash to dump/sim/nand.pkl (private, LG data)
Simulated, not LG code: the cable (packets are put straight into the program's receive buffer, no UART/USB), chip registers, the NAND."""
import sys,struct,glob,collections,time,pickle,os
from unicorn import *
from unicorn.arm_const import *
sys.path.insert(0,'emu');import models
args=sys.argv[1:];OUT='dump/sim/nand.pkl'
if '--out' in args: i=args.index('--out');OUT=args[i+1];del args[i:i+2]
parts=[a for a in args if not a.startswith('--')] or ['psi','slb']
SUFFIX={'psi':'_psi_paging.flb','slb':'_slb_paging.flb','fls':'.fls','eep':'.eep','dfat':'_CUST.dfat'}
def container(p):
    d=open(glob.glob('dump/unpacked/wdb/*'+SUFFIX[p])[0],'rb').read();o=0;r=collections.defaultdict(list)
    while o+12<=len(d):
        t,s,_=struct.unpack_from('<3I',d,o)
        if s<12: break
        r[t].append(d[o+12:o+s]);o+=s
    return r
files={p:container(p) for p in parts};EBL=files[parts[0]][19][0][20:];BASE=0x82000

uc=Uc(UC_ARCH_ARM,UC_MODE_ARM);uc.ctl_set_cpu_model(UC_CPU_ARM_926)
uc.mem_map(0,0x10000);uc.mem_map(0x80000,0x42000);uc.mem_map(0x40000000,0x8000000)
regs={};log=collections.OrderedDict();RM={};WM={};last=[None,0];stop=[''];nand={}
PC=lambda:uc.reg_read(UC_ARM_REG_PC)
def halt(m): stop[0]=stop[0] or m;uc.emu_stop()
def rd(uc,off,size,base):
    a=base+off;v=regs.get(a,0)
    if a in RM: v=RM[a](v)&0xFFFFFFFF
    k=('R',a)
    if k not in log: log[k]=[0,v,PC()]
    log[k][0]+=1
    if last[0]==(a,v):
        last[1]+=1
        if last[1]>50000: halt(f'STALL: {PC():#x} keeps reading {a:08X} = {v:#x}')
    else: last[0],last[1]=(a,v),0
    return v
def wr(uc,off,size,v,base):
    a=base+off;v&=0xFFFFFFFF;k=('W',a)
    if k not in log: log[k]=[0,v,PC()]
    log[k][0]+=1;regs[a]=v;last[0]=None
    if a in WM: WM[a](v)
for b in range(0xF0000000,0xF8000000,0x1000000): uc.mmio_map(b,0x1000000,rd,b,wr,b)
models.attach(uc,regs,RM,WM);i2c=models.I2c();nf=models.Nand(nand);i2c.install();nf.install()
RM[0xF4400044]=lambda v:v|0x110;RM[0xF0000070]=lambda v:v|0x1000        # clock and SDRAM ready
tick=[0]
def tm(v): tick[0]+=400;return tick[0]
RM[0xF4B00010]=RM[0xF4B00018]=tm                                        # timer: not real speed

# --- the PC side ---------------------------------------------------------------------------------------------
def packet(c,d): return struct.pack('<HHH',2,c,len(d))+d+struct.pack('<HH',(c+len(d)+sum(d))&0xFFFF,3)
names={0x204:'sec-pack',0x205:'end-pack',0x802:'set address',0x803:'read',0x804:'write',0x805:'erase',0x806:'erase check',0x80:'version'}
sent=collections.Counter();progress=[]
def xor16(d,x=0):
    for (w,) in struct.iter_unpack('<I',d): x^=w
    return (x^x>>16)&0xFFFF
def session():                                                          # yields (command, data), receives the reply
    for p in parts:
        f=files[p];sp=f[15][0];t=time.time()
        r=yield 0x204,sp;progress.append(f'{p}: sec-pack reply {r.hex()}')
        for i,pay in enumerate(f[12]):
            addr,room,size,_=struct.unpack_from('<4I',sp,0x780+16*i);d=pay[28:28+size];assert len(d)==size
            if i==0:
                r=yield 0x805,struct.pack('<2I',addr,addr+size);progress.append(f'{p}: erase reply {r.hex()}')
                r=yield 0x806,struct.pack('<I',0);progress.append(f'{p}: erase check {r.hex()}')
            r=yield 0x802,struct.pack('<I',addr)
            d=d.ljust((size+3)&~3,b"\xff");ck=0
            for o in range(0,size,0x800):
                c=d[o:o+0x800];ck=xor16(c,ck);r=yield 0x804,c
                if o%0x200000==0: print(f'{p} {addr:x}+{o:x} {time.time()-t:.0f}s',flush=True)
                if struct.unpack('<H',r[:2])[0]!=ck: halt(f'{p}: checksum reply {r.hex()} wrong at {o:#x}')
        r=yield 0x205,b'\0\0';progress.append(f'{p}: end-pack reply {r.hex()}  ({time.time()-t:.0f}s)')
    return
pc=session();queue=[];started=[False]
def send(u,a,s,_):                                                      # LG's transmit function: r0 data, r1 length, r2 slot to release
    b,n,slot=(uc.reg_read(UC_ARM_REG_R0+i) for i in range(3));m=bytes(uc.mem_read(b,n));uc.mem_write(slot,b'\0\0')
    uc.reg_write(UC_ARM_REG_PC,uc.reg_read(UC_ARM_REG_LR))
    if not started[0]:
        started[0]=True;progress.append(f'hello from LG program, {n} bytes: {m[:48].hex()}');nxt=lambda:next(pc)
    else:
        c,l=struct.unpack_from('<HH',m,2);d=m[6:6+l]
        if c==1: halt(f'LG program reports bad packet: {d.hex()}');return
        if c!=expect[0]: progress.append(f'unexpected reply {c:x} {d[:16].hex()}');return
        nxt=lambda:pc.send(d)
    try: c,d=nxt()
    except StopIteration: halt('DONE');return
    expect[0]=c;sent[names[c]]+=1;queue.append(packet(c,d))
expect=[0]
def poll(u,a,s,_):                                                      # start of LG's receive routine: deliver one packet into its buffer
    if not queue: return
    base=struct.unpack('<I',uc.mem_read(0x9c510,4))[0];slot=struct.unpack('<I',uc.mem_read(base+0x1078,4))[0]
    if any(uc.mem_read(slot+0x80c,8)) or any(uc.mem_read(slot,2)): return
    q=queue.pop(0);uc.mem_write(slot+2,q);uc.mem_write(slot+0x810,struct.pack('<I',len(q)))
def error(u,a,s,_):
    p=uc.reg_read(UC_ARM_REG_R0);halt(f'LG ERROR "{bytes(uc.mem_read(p,60)).split(b"\0")[0].decode("latin1")}" from {uc.reg_read(UC_ARM_REG_LR):#x} r4={uc.reg_read(UC_ARM_REG_R4):x} r5={uc.reg_read(UC_ARM_REG_R5):x}')
for a,f in((0x88d3c,send),(0x832b0,poll),(0x82050,error)): uc.hook_add(UC_HOOK_CODE,f,begin=a,end=a)
uc.hook_add(UC_HOOK_INTR,lambda u,n,_:halt(f'exception {n} at {PC():#x}'))
uc.hook_add(UC_HOOK_MEM_INVALID,lambda u,t,a,s,v,_:(halt(f'UNMAPPED access {a:#x} from {PC():#x} lr {uc.reg_read(UC_ARM_REG_LR):#x}'),False)[1])
uc.mem_write(BASE,EBL);uc.reg_write(UC_ARM_REG_R0,0xA8000)              # r0 = top of stack (ASSUMED, same as for the first loader)
t=time.time()
try: uc.emu_start(BASE,0,timeout=(1500 if 'fls' in parts or 'dfat' in parts else 50)*1_000_000)
except UcError as e: stop[0]=stop[0] or f'CPU error {e}'
print(f'stopped after {time.time()-t:.0f}s at {PC():#x}: {stop[0] or "time limit"}');print('\n'.join(progress))
print('packets sent',dict(sent));print('NAND',dict(nf.log),'| blocks erased',len(set(nf.erased)),nf.erased[:8],'| pages programmed',len(nf.prog),'| last rows',[hex(x) for x in nf.prog[-4:]])
tags=collections.defaultdict(list)
for k in sorted(nand):
    if k%256==0: tags[nand[k][512+9]].append(k//256)
print('block tags (spare byte 9)',{f'{t:02x}':(b[:6],len(b)) for t,b in tags.items()})
print(len({a for _,a in log}),'registers used; I2C transfers',len(i2c.log))
if stop[0]=='DONE': os.makedirs(os.path.dirname(OUT),exist_ok=True);pickle.dump(nand,open(OUT,'wb'));print('saved',OUT,len(nand),'sectors')
