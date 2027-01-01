# list return addresses on a stack range: stk.py DUMP START END
import sys
m=open(sys.argv[1],'rb').read();a,b=int(sys.argv[2],16),int(sys.argv[3],16)
B=0x40000000-0x30000
w=lambda x:int.from_bytes(m[x-B:x-B+4],'little')
def code(v):
    if not 0x46400000<=v<0x48000000: return None
    p=(v&~1)-4
    if v&1:
        h=int.from_bytes(m[p-B:p-B+2],'little');l=int.from_bytes(m[p-B+2:p-B+4],'little')
        if h>>11==0x1E and l>>11 in(0x1F,0x1D): return 't'
        return 't' if l&0xFF00==0x4700 else None
    return 'a' if w(p)>>24&0xF==0xB or w(p)>>25==0x7D else None
for x in range(a,b,4):
    v=w(x);c=code(v)
    if c: print('%x: %x %s'%(x,v,c))
