"""List the Nucleus tasks in a memory dump: name, state, priority, runs, and the call chain each one sleeps in. python emu/core/tasks.py DUMP [NAME]"""
import sys,struct
m=open(sys.argv[1],'rb').read();only=sys.argv[2] if len(sys.argv)>2 else None
off=lambda a:a if a<0x20000 else 0x20000+(a&0xFFFF) if a>=0xFFFF0000 else 0x30000+a-0x40000000 if 0x40000000<=a<0x48000000 else 0
w=lambda a:struct.unpack_from('<I',m,off(a))[0]
def call(v):                                   # is v a return address?
    if v&1: a=v&~1; return 0x46400000<=a<0x47F00000 and struct.unpack_from('<H',m,off(a-2))[0]>>11 in(0x1D,0x1F) or (0x46400000<=a<0x47F00000 and struct.unpack_from('<H',m,off(a-2))[0]&0xFF87==0x4780)
    return not v&3 and (0x46400000<=v<0x46E3A000 or v>=0xFFFF0000 or 0x4000<v<0x15000) and (w(v-4)>>24==0xEB or w(v-4)>>25==0x7D or w(v-4)&0x0FFFFFF0==0x012FFF30)
ST={0:'ready',1:'pure suspend',2:'finished',3:'terminated',4:'sleep',5:'mailbox',6:'queue',7:'pipe',8:'semaphore',9:'event',10:'partition',11:'memory',12:'driver'}
i=0
while 1:
    i=m.find(b'KSAT',i+1)
    if i<0: break
    a=i-0x30000+0x40000000-12 if i>=0x30000 else i-12
    if a&3 or not 0x40000000<=w(a+0x24)<0x48000000: continue
    n=bytes(m[off(a+16):off(a+24)]).split(b'\0')[0].decode('latin1');b=m[off(a+24):off(a+28)];sp=w(a+0x2C);t=w(sp)
    if only and n!=only: continue
    ch=[hex(x) for x in(w(sp+4*k) for k in range(1,160 if only else 70)) if call(x)][:40 if only else 7]
    print(f'{a:x} {n:<9}{ST.get(b[0],b[0]):<12} bytes {b.hex()} runs {w(a+0x1C):<6} {" ".join(ch)}')
