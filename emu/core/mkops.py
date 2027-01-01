"""Writes ops.h: one small function per instruction shape, so the compiler folds the decoding away. Logic stays in cpu.c (arm_body, thumb_body)."""
o=[]; t=[0]*4096; names=set()
for n in range(4096):
    c=n>>9                                   # bits 27-25
    k=n if c==0 else (n if c==3 else (n&0xFF0 if c!=7 else -1))
    if k==-1: k=0xF00|(n&1)|(n>>8&1)<<8 if 0 else n&0xF01
    t[n]=k
    if k in names: continue
    names.add(k)
    mask,const={0:(0xF00FFF0F,(k>>4)<<20|(k&15)<<4),3:(0xF00FFF0F,(k>>4)<<20|(k&15)<<4)}.get(c,(0xF00FFFFF,(k>>4)<<20))
    if c==7: mask,const=0xF0FFFFFF,0x0F000000 if k&0x100 else 0x0E000000   # coprocessor and SWI: the body looks at the rest
    o.append('static PN void A%x(u32 i,u32 at,int k){ arm_body((i&0x%Xu)|0x%Xu,at); NEXT }'%(k,mask,const))
o.append('static PN void (*const armt[4096])(u32,u32,int)={%s};'%','.join('A%x'%k for k in t))
for n in range(1024): o.append('static PN void T%x(u32 i,u32 at,int k){ thumb_body((i&0x3Fu)|0x%Xu,at); NEXT }'%(n,n<<6))
o.append('static PN void (*const thumbt[1024])(u32,u32,int)={%s};'%','.join('T%x'%n for n in range(1024)))
o.insert(0,'static PN void (*const armt[4096])(u32,u32,int);static PN void (*const thumbt[1024])(u32,u32,int);')
open('emu/core/ops.h','w',newline='\n').write('// made by mkops.py\n'+'\n'.join(o)+'\n')
