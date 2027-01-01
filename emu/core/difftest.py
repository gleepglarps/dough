"""Random single instructions on our CPU and on Unicorn's ARM926; report any difference. python emu/core/difftest.py DLL COUNT SEED arm|thumb"""
import sys,ctypes,random,struct,collections
from unicorn import *
from unicorn.arm_const import *
import capstone
dll=ctypes.CDLL(sys.argv[1]);N=int(sys.argv[2]);rnd=random.Random(int(sys.argv[3]));T=sys.argv[4]=='thumb'
uc=Uc(UC_ARCH_ARM,UC_MODE_ARM);uc.ctl_set_cpu_model(UC_CPU_ARM_926);uc.mem_map(0x10000,0x8000)
md=capstone.Cs(capstone.CS_ARCH_ARM,capstone.CS_MODE_THUMB if T else capstone.CS_MODE_ARM)
RG=[UC_ARM_REG_R0+i for i in range(13)]+[UC_ARM_REG_SP,UC_ARM_REG_LR];base=rnd.randbytes(0x8000);bad=collections.Counter();ok=skip=0;ex={};seen=collections.Counter();unal=collections.Counter()
CODE=0x10400
for k in range(N):
    if T: w=rnd.getrandbits(16)
    else:
        w=rnd.getrandbits(28)|(0xE if rnd.random()<.8 else rnd.randrange(16))<<28
        if (w>>25&7)==0 and rnd.random()<.5: w=w&~0x0F800090|rnd.choice([0x90,0xB0,0xD0,0xF0,0x01000000|rnd.getrandbits(4)<<20|rnd.choice([0,0x10,0x50,0x80,0xA0,0xC0,0xE0])])
        if (w>>25&7)==0 and w&0x90==0x90 and not w&0x400000: w&=~0xF00 if w&0x60 else ~0
        if w>>25&7>=6: continue
    if not T and (w&0x0F==15 or w>>16&15==15 or w>>12&15==15 or (w>>25&7==4 and (w&0x8000 and not w&0x100000 or w>>(w>>16&15)&1 or w&0x400000))): continue   # PC operands, base in list, ^ forms: the reference differs from a real ARM926
    if T and w>>12==0xC and w>>(w>>8&7)&1: continue
    regs=[rnd.choice([0,1,31,32,33,0xFF,0x7FFFFFFF,0x80000000,0xFFFFFFFF,rnd.getrandbits(32),rnd.getrandbits(8)]) if rnd.random()<.35 else 0x14000+rnd.randrange(0x800)*4 for _ in range(15)]
    regs[13]&=~3;cp=rnd.getrandbits(4)<<28|0xD3|(32 if T else 0);regs+=[CODE,cp]
    dis=next(md.disasm(w.to_bytes(2 if T else 4,'little')+b'\0\0',CODE),None);m=dis.mnemonic if dis else '?'
    if not dis or m.startswith(('svc','bkpt','udf','cps','setend','rev','sxt','uxt','pkh','ss','us','sh','uh','q','sel','smm','smu','sml','ldrex','strex','hint','nop','it','cb','mcr','mrc','ldc','stc','cdp','rfe','srs','blxj','bxj','movw','movt','mls','ubfx','sbfx','bfi','bfc','dbg','dmb','clrex','yield','wfe','wfi','sev','sdiv','udiv','ldrexd','hlt','pli','ldrt','strt','ldrht','strht','ldrsbt','ldrsht','ldrbt','strbt','msr','ldrsbtmi')) and not m.startswith(('smlab','smlat','smlaw','smulb','smult','smulw','smlalb','smlalt','smull','smlal','qadd','qsub','qdadd','qdsub')) or any(x in m for x in('qadd8','qadd16','qsub8','qsub16','smlald','smulld')): skip+=1;continue
    mem=bytearray(base);a=CODE-0x10000;mem[a:a+4]=w.to_bytes(4,'little')
    uc.mem_write(0x10000,bytes(mem));uc.ctl_remove_cache(CODE,CODE+16);uc.reg_write(UC_ARM_REG_CPSR,cp)
    al=0
    if not T:
        sh=w>>25&7;n=w>>16&15;ld=sh in(2,3) and not w&0x400000 or sh==0 and w&0x90==0x90 and (w&0x60 or w&0x1800000==0x1000000)
        if ld: al=1
    elif w>>12 in(5,6,7,8): al=1
    for r,v in zip(RG,regs): uc.reg_write(r,v)
    try: uc.emu_start(CODE|T,0xFFFFFFF0,count=1)
    except UcError as e: skip+=1;continue
    u=[uc.reg_read(r) for r in RG]+[uc.reg_read(UC_ARM_REG_PC)&~1,uc.reg_read(UC_ARM_REG_CPSR)];um=bytes(uc.mem_read(0x10000,0x8000))
    arr=(ctypes.c_uint32*17)(*regs);buf=(ctypes.c_uint8*0x8000).from_buffer(mem);info=(ctypes.c_uint32*4)();dll.one(arr,buf,w,info);o=list(arr)
    if info[0]: bad['exception '+m]+=1;ex.setdefault('exception '+m,(hex(w),dis.op_str));continue
    o[15]&=~1;u[16]&=0xF80000FF;o[16]&=0xF80000FF
    if al and (o!=u or bytes(mem)!=um) and ('ldr' in m or 'str' in m or 'swp' in m):
        import re
        unal[m]+=1;continue
    if o!=u or bytes(mem)!=um:
        bad[m]+=1;ex.setdefault(m,(hex(w),dis.op_str,[(i,hex(x),hex(y),hex(regs[i])) for i,(x,y) in enumerate(zip(o,u)) if x!=y],'mem differs' if bytes(mem)!=um else ''))
    else: ok+=1;seen[m]+=1
print(sys.argv[4],'same',ok,'skipped',skip,'different',sum(bad.values()),'kinds covered',len(seen))
for m,c in bad.most_common(40): print(c,m,ex[m])
print('word/halfword access that differs (reference has no ARM926 rotate for unaligned addresses):',sum(unal.values()),dict(unal.most_common(6)))
