"""All callers (ARM bl/blx/b, Thumb bl/blx, pointers, jump stubs) of an address. python emu/core/who.py DUMP ADDR [LEVELS]"""
import sys,struct,re
b=open(sys.argv[1],'rb').read()[0x30000:]; B=0x40000000; lo,hi=0x42600000,0x47f00000
import array
A=array.array('I'); A.frombytes(b[lo-B:hi-B]); H=array.array('H'); H.frombytes(b[lo-B:hi-B]); idx={}
for i,v in enumerate(A):
    t=None
    if v>>25&7==5:
        o=((v&0xffffff)^0x800000)-0x800000; a=lo+i*4
        if v>>28==15: t=(a+8+o*4+(v>>24&1)*2)|1
        elif (v>>28)in(14,0,1,2,3,8,9,10,11,12,13): t=a+8+o*4
    if t and lo<=t<hi: idx.setdefault(t&~1,[]).append((a,'arm'))
    elif lo<=v<hi: idx.setdefault(v&~1,[]).append((lo+i*4,'ptr'))
for i in range(len(H)-1):
    x,y=H[i],H[i+1]
    if x>>11==0x1E and y>>11 in(0x1D,0x1F):
        a=lo+i*2; o=((x&0x7ff)^0x400)-0x400; t=a+4+(o<<12)+((y&0x7ff)<<1)
        if y>>11==0x1D: t&=~3
        if lo<=t<hi: idx.setdefault(t&~1,[]).append((a,'thumb'))
def start(a,k):
    if k=='arm':
        s=a&~3
        while s>a-0x3000:
            v=A[(s-lo)//4]
            if v>>16==0xE92D and v&0x4000: return s
            s-=4
    else:
        s=a
        while s>a-0x3000:
            if H[(s-lo)//2]>>8==0xB5: return s
            s-=2
    return a
seen=set()
def go(t,d,ind):
    for a,k in idx.get(t,[])[:25]:
        s=start(a,k) if k!='ptr' else a
        if k=='ptr' and A[(a-lo)//4-1]==0xE51FF004: k='stub'; s=a-4
        print(' '*ind+f'{t:x} <- {k} {a:x}'+(f' in {s:x}' if k!='ptr' else ''))
        if d>1 and k!='ptr' and s not in seen: seen.add(s); go(s,d-1,ind+2)
go(int(sys.argv[2],16)&~1,int(sys.argv[3]) if len(sys.argv)>3 else 1,0)
