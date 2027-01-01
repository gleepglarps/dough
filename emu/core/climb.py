"""Climb callers of a function and mark what ran. climb.py DUMP ADDR [LEVELS]   (thumb BL callers + pointers; needs dump/sim/cov.txt)"""
import sys,numpy as np,bisect
b=open(sys.argv[1],'rb').read()[0x30000:];h=np.frombuffer(b,'<u2');w=np.frombuffer(b,'<u4')
cov=sorted(int(l.split()[0],16) for l in open('dump/sim/cov.txt'))
i=np.where(((h[:-1]&0xF800)==0xF000)&(((h[1:]&0xD000)==0xD000)|((h[1:]&0xD001)==0xC000)))[0]
hi,lo=h[i].astype(np.int64),h[i+1].astype(np.int64);s=(hi>>10)&1;I1=1-(((lo>>13)&1)^s);I2=1-(((lo>>11)&1)^s)
off=(-s<<24)|(I1<<23)|(I2<<22)|((hi&0x3FF)<<12)|((lo&0x7FF)<<1);src=0x40000000+i*2;pc=src+4;x=(lo&0x1000)==0;pc=np.where(x,pc&~3,pc);dst=pc+off
def start(a):
    k=(a-0x40000000)//2
    for j in range(k,max(k-6000,0),-1):
        if (h[j]&0xFF00)==0xB500 or h[j]==0xE92D or (j%2==1 and (h[j]&0xFFF0)==0xE920): return 0x40000000+j*2
    return a
def ran(a,e): j=bisect.bisect_left(cov,a);return j<len(cov) and cov[j]<=e
seen=set()
def go(f,l,d):
    if f in seen or l<0: return
    seen.add(f)
    for c in src[dst==f]:
        c=int(c);g=start(c);print('  '*d+f'{f:x} <- call {c:x} in {g:x}'+(' RAN' if ran(g,g+2) else '')+(' (call reached)' if ran(c+4,c+4) else ''))
        if not ran(g,g+2): go(g,l-1,d+1)
    for v in (f,f|1):
        for q in np.where(w==v)[0][:6]: print('  '*d+f'{f:x} <- pointer at {0x40000000+int(q)*4:x}')
if __name__=='__main__': go(int(sys.argv[2],16),int(sys.argv[3]) if len(sys.argv)>3 else 4,0)
