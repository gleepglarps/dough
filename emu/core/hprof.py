"""python hprof.py EXE : busiest spots of the emulator program itself, with the machine code around them"""
import sys,struct,collections,capstone
e=open(sys.argv[1],'rb').read(); pe=struct.unpack_from('<I',e,60)[0]; ns=struct.unpack_from('<H',e,pe+6)[0]; op=struct.unpack_from('<H',e,pe+20)[0]
S=[struct.unpack_from('<8sIIII',e,pe+24+op+40*i) for i in range(ns)]
L=[int(x,16) for x in open('dump/sim/hprof.txt')]; c=collections.Counter(L); inexe=[x for x in L if x<0x10000000]; print(len(L),'samples,',len(L)-len(inexe),'outside the program')
b=collections.Counter(x>>6 for x in inexe)
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_64)
for k,v in b.most_common(int(sys.argv[2]) if len(sys.argv)>2 else 14):
    top=max((x for x in c if x>>6==k),key=c.get); print('== %x: %.1f%%, hottest %x (%d)'%(k<<6,100*v/len(L),top,c[top]))
for a in [x for x,_ in c.most_common(4)]:
    for n,vs,va,rs,ro in S:
        if va<=a<va+vs:
            for back in range(40,90):
                l=list(md.disasm(e[ro+a-va-back:ro+a-va+24],a-back))
                if any(i.address==a for i in l): print('--- around %x'%a); print('\n'.join(('>' if i.address==a else ' ')+'%x %s %s'%(i.address,i.mnemonic,i.op_str) for i in l)); break
