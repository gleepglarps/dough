# who calls / points at an address: xref.py DUMP ADDR...   (ARM bl/b/blx, Thumb bl/blx, pointers)
import sys,numpy as np
b=open(sys.argv[1],'rb').read()[0x30000:];L=0x40000000
h=np.frombuffer(b,'<u2').astype(np.int64);a=np.frombuffer(b,'<u4').astype(np.int64);lo=(0x6400000)
ai=np.arange(len(a));A=L+ai*4;op=a>>24&15;off=a&0xFFFFFF;off=np.where(off>0x7FFFFF,off-0x1000000,off)*4
tgt=np.where((op==10)|(op==11),A+8+off,0)
hh=h[:-1];hl=h[1:];hi=hh&0x7FF;hi=np.where(hi>0x3FF,hi-0x800,hi);H=L+np.arange(len(hh))*2
tt=np.where((hh>>11==0x1E)&((hl>>11==0x1F)|(hl>>11==0x1D)),H+4+(hi<<12)+((hl&0x7FF)<<1),0);tt=np.where(hl>>11==0x1D,tt&~3,tt)
def find(t): return [('a',x) for x in A[(tgt==t)&(A>=0x45C00000)]]+[('t',x) for x in H[(tt==t)&(H>=0x45C00000)]]+[('p',x) for x in A[(a==t)|(a==t+1)]]
if __name__=='__main__':
    for s in sys.argv[2:]: print(s,' '.join('%s:%x'%x for x in find(int(s,16))[:40]))
