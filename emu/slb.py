"""Run LG's second-stage loader (SLB), continuing from emu/psi.py in the same emulator. Logs hardware not seen in the first loader.
Usage: python emu/slb.py [--nand dump/sim/nand.pkl] [--bare] [--blocks N]   --bare: no hardware replies beyond what the first loader needed"""
import os,sys,io,struct,collections,contextlib,time
from unicorn import *
from unicorn.arm_const import *
args=sys.argv[1:];SBARE='--bare' in args;MAXB=int(args[args.index('--blocks')+1]) if '--blocks' in args else 2_000_000
sys.argv=['psi.py']+(['--nand',args[args.index('--nand')+1]] if '--nand' in args else []);g={'__name__':'psi'}
with contextlib.redirect_stdout(io.StringIO()) as first: exec(compile(open('emu/psi.py').read(),'emu/psi.py','exec'),g)
assert 'identical to LG file: True' in first.getvalue(),'first loader failed'
uc,regs,log,pc,name,stall,SLB,fc=(g[k] for k in('uc','regs','log','pc','name','stall','SLB','fc'))
g['BLOCK'].update({0xF0D00000:'?F0D',0xF2200000:'USB',0xF4900000:'GPTU0',0xF4A00000:'GPTU1',0xF7700000:'?F77'})
psi_regs={a for _,a in log};log.clear();n_psi=len(fc.reads)
uc.hook_del(g['code_hook']);uc.mem_map(0,0x10000)   # RAM at 0: the loader installs its exception vectors there
ring=collections.deque(maxlen=40);hot=collections.Counter();blocks=[0];park=[0];path=collections.deque(maxlen=400)
def block(uc,a,size,_):
    pc[0]=a;blocks[0]+=1;ring.append(a);hot[a]+=1
    if blocks[0]>MAXB: uc.emu_stop()
    if len(ring)==40 and ring[0]==a and ring[20]==a and ring[38]==a and len(set(ring))==1 and uc.mem_read(a+size-4,4)==b'\xfe\xff\xff\xea': park[0]=a;uc.emu_stop()   # 'b .' dead end
    elif a!=(path[-1] if path else 0): path.append(a)
uc.hook_add(UC_HOOK_BLOCK,block)
tcm=g['tcm']
def cp15(uc,a,size,_):
    w=struct.unpack('<I',uc.mem_read(a,4))[0];r=UC_ARM_REG_R0+(w>>12&15);k=w>>5&7
    if w>>20&1: uc.reg_write(r,tcm.get(k,0))
    else: tcm[k]=uc.reg_read(r)
    uc.reg_write(UC_ARM_REG_PC,a+4)
for i in range(0,len(SLB)-3,4):
    if struct.unpack_from('<I',SLB,i)[0]&0x0FEF0F1F==0x0E090F11: uc.hook_add(UC_HOOK_CODE,cp15,begin=0x40000000+i,end=0x40000000+i)
RM,WM=g['RM'],g['WM']
sys.path.insert(0,'emu');import models
models.attach(uc,regs,RM,WM);Nand=models.Nand;i2c=models.I2c();nf=Nand(g['nand'])
if '--chip' in args: Nand.ID=int(args[args.index('--chip')+1],16)        # other NAND ID, e.g. BA98 Toshiba, BAAD Hynix, 1234 unknown
if '--fcdp' in args: Nand.CTRL=int(args[args.index('--fcdp')+1],16)
if not SBARE:
    i2c.install();nf.install();lcd=models.Lcd();lcd.install()
    RM[0xF4B00010]=lambda v:blocks[0]*16+log.get(('R',0xF4B00010),[0])[0]*64      # free-running system timer (not real speed)
def draw(uc,a,size,_):                  # LG's draw routine: r1 x0, r2 y0, r3 x1, stack: y1, pixels, 1=picture/0=one colour
    y1,src,pic=struct.unpack('<3I',uc.mem_read(uc.reg_read(UC_ARM_REG_SP),12));lcd.src=src
    lcd.next=[uc.reg_read(UC_ARM_REG_R1),uc.reg_read(UC_ARM_REG_R2),uc.reg_read(UC_ARM_REG_R3),y1]
if not SBARE:
    uc.hook_add(UC_HOOK_CODE,draw,begin=0x400021fc,end=0x400021fc)
    uc.hook_add(UC_HOOK_CODE,lambda *_:lcd.window(*lcd.next),begin=0x400022a8,end=0x400022a8)     # panel window set, pixels follow
    def fin(*_): lcd.win=None
    uc.hook_add(UC_HOOK_CODE,fin,begin=0x40002374,end=0x40002374)
core=[0]
def jump(uc,a,size,_): core[0]=uc.reg_read(UC_ARM_REG_R0);uc.emu_stop()      # LG's loader is about to start the core system: stop here
uc.hook_add(UC_HOOK_CODE,jump,begin=0x40001050,end=0x40001050)
entry=struct.unpack_from('<I',SLB)[0];print(f'{"BARE" if SBARE else "MODELLED"} run of second loader from {entry:#x}')
t=time.time();why=''
try: uc.emu_start(entry,0,timeout=50_000_000)
except UcError as e: why=f'CPU error: {e}'
R=lambda r:uc.reg_read(r);st='T' if R(UC_ARM_REG_CPSR)&32 else 'A'
print(f'stopped after {blocks[0]} code blocks, {time.time()-t:.0f}s; pc {R(UC_ARM_REG_PC):#x} ({st}) lr {R(UC_ARM_REG_LR):#x} sp {R(UC_ARM_REG_SP):#x} {why}')
print('r0-r7',' '.join(f'{R(UC_ARM_REG_R0+i):x}' for i in range(8)))
if core[0]:
    print(f'HAND-OFF: loader jumps to the core system at {core[0]:#x} (not run)')
    for f,at in(('00000cd0',0x46400000),('00a3a14c',0x46F00000)):
        c=open(f'dump/unpacked/parts/_fls/{f}_t12.bin','rb').read()[28:];m=bytes(uc.mem_read(at,len(c)))
        ok=sum(m[i:i+2048]==c[i:i+2048] for i in range(0,len(c),2048));print(f'  core part at {at:#x}: {ok} of {(len(c)+2047)//2048} 2 KB pieces in RAM identical to LG file, whole part identical: {m==c}')
if park[0]: print(f'PARKED: LG code is in a deliberate endless loop at {park[0]:#x} (error stop)')
if stall[0]: print(f'STALL: block {stall[0][2]:#x} keeps reading {name(stall[0][1])} ({stall[0][1]:08X}) = {stall[0][3]:#x}')
print('recent blocks',' '.join(f'{a:x}' for a in ring));print('hottest',[(hex(a),c) for a,c in hot.most_common(6)])
print('NAND',dict(nf.log),'| sectors read',[hex(x) for x in nf.reads[:12]],'... last',[hex(x) for x in nf.reads[-12:]],'blocks',sorted({x>>8 for x in nf.reads})[:30],'| erased',nf.erased[:20],'| programmed',len(nf.prog))
if i2c.log: print('I2C',len(i2c.log),'transfers:',' | '.join(i2c.log[:60]))
if not SBARE and lcd.draws:
    for r,c in lcd.draws[:30]: print('DRAW',r,sum(c.values()),'pixels, colours',[(f'{k:x}',n) for k,n in c.most_common(5)])
    os.makedirs('shots',exist_ok=True);lcd.png('shots/slb-screen.png');print('LCD setup',' '.join(lcd.tx[:400]))
new=[k for k in log if k[1] not in psi_regs];print(f'\n{len({a for _,a in log})} registers used, {len({a for _,a in new})} of them new:')
for rw,a in new:
    c,v,at=log[rw,a];print(f'  {a:08X} {name(a):<18}{rw} x{c:<7} first in block {at:x}  '+' '.join(f'{x:x}' for x in v))
if '--dis' in args:                     # --dis ADDR LEN: disassemble what is in RAM now (the loader copies parts of itself to 0x8xxxx)
    import capstone
    i=args.index('--dis');A=int(args[i+1],16);md=capstone.Cs(capstone.CS_ARCH_ARM,capstone.CS_MODE_ARM);md.skipdata=True
    for x in md.disasm(bytes(uc.mem_read(A,int(args[i+2],16))),A):
        n=''
        if x.mnemonic.startswith('ldr') and '[pc' in x.op_str and '#' in x.op_str: n=' ; =%#x'%struct.unpack('<I',uc.mem_read(x.address+8+int(x.op_str.split('#')[1].rstrip(']'),0),4))[0]
        print(f'{x.address:x} {x.mnemonic} {x.op_str}{n}')
if '--mem' in args:                     # --mem ADDR WORDS: dump memory as words
    i=args.index('--mem');A=int(args[i+1],16);n=int(args[i+2]);w=struct.unpack(f'<{n}I',uc.mem_read(A,n*4))
    for k in range(0,n,7): print(f'{A+k*4:x}',' '.join(f'{x:08x}' for x in w[k:k+7]))
if '--path' in args: print('path',' '.join(f'{a:x}' for a in path))
if core[0] and '--save' in args:        # --save FILE: machine state at the hand-off, starting point for emu/core
    import pickle
    st={'entry':core[0],'regs':dict(regs),'ram80000':bytes(uc.mem_read(0x80000,0x42000)),'low':bytes(uc.mem_read(0,0x10000)),'sdram':bytes(uc.mem_read(0x40000000,0x8000000)),
        'tcm':bytes(uc.mem_read(0xFFFF0000,0x4000)),'i2c':{d:dict(v) for d,v in i2c.dev.items()},'nand':nf.n,'r':[R(UC_ARM_REG_R0+i) for i in range(13)],'sp':R(UC_ARM_REG_SP),'cpsr':R(UC_ARM_REG_CPSR),'fb':lcd.fb}
    pickle.dump(st,open(args[args.index('--save')+1],'wb'));print('state saved')
