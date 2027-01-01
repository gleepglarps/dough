"""Inputs for ebl.c: python emu/core/mkebl.py psi slb fls eep dfat   -> dump/sim/ebl.state, dump/sim/packets.bin"""
import sys,struct,glob,collections,array
SUF={'psi':'_psi_paging.flb','slb':'_slb_paging.flb','fls':'.fls','eep':'.eep','dfat':'_CUST.dfat'}
def container(p):
    d=open(glob.glob('dump/unpacked/wdb/*'+SUF[p])[0],'rb').read();o=0;r=collections.defaultdict(list)
    while o+12<=len(d):
        t,s,_=struct.unpack_from('<3I',d,o)
        if s<12: break
        r[t].append(d[o+12:o+s]);o+=s
    return r
parts=sys.argv[1:] or ['psi','slb'];first=None
out=open('dump/sim/packets.bin','wb')
def put(c,d,ck=0xFFFFFFFF): out.write(struct.pack('<3I',c,len(d),ck)+d)
for p in parts:
    f=container(p);first=first or f[19][0][20:];sp=f[15][0];put(0x204,sp)
    for i,pay in enumerate(f[12]):
        a,room,size,_=struct.unpack_from('<4I',sp,0x780+16*i);d=pay[28:28+size]
        if i==0: put(0x805,struct.pack('<2I',a,a+size));put(0x806,bytes(4))
        put(0x802,struct.pack('<I',a));d=d.ljust((size+3)&~3,b'\xff');x=0
        for o in range(0,size,0x800):
            c=d[o:o+0x800]
            for w in array.array('I',c): x^=w
            put(0x804,c,(x^x>>16)&0xFFFF)
    put(0x205,b'\0\0')
s=open('dump/sim/ebl.state','wb')
s.write(struct.pack('<4sII',b'RAM ',0x82000,len(first))+first);s.write(struct.pack('<4sII',b'CPU ',0,68)+struct.pack('<17I',0xA8000,*[0]*14,0x82000,0xD3))
