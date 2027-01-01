"""Lists every place that sends a command to the signal processor: python dspcmd.py DUMP  (calls of 46a0ab60: r0 = command, r1 = words, r2 = data)"""
import struct,sys
b=open(sys.argv[1],'rb').read()[0x30000:]; B=0x40000000; T=int(sys.argv[2],16) if len(sys.argv)>2 else 0x46a0ab60
import re
names=[(B+m.start(),m.group(1).decode()) for m in re.finditer(rb'(?:\\)?((?:aud|dsp)_?[a-z0-9_]*\.c)\0',b)]
for a in range(0x46400000,0x47400000,4):
    w=struct.unpack_from('<I',b,a-B)[0]
    if (w>>24)&15 in(10,11) and w>>28<15:
        o=w&0xFFFFFF; o-=(o>>23)<<24
        if a+8+o*4==T:
            r={}
            for k in range(1,14):
                x=struct.unpack_from('<I',b,a-4*k-B)[0]
                if x&0x0FFF0000==0x03A00000 and (x>>12&15) not in r: v=x&255; s=(x>>8&15)*2; r[x>>12&15]=(v>>s|v<<(32-s))&0xFFFFFFFF if s else v
                elif (x>>12&15) not in r and (x>>26&3)==0: r[x>>12&15]=None
            n=min((n for n in names if n[0]>a),default=(0,''))[1]
            h=lambda v:'?' if v is None else '%x'%v
            print('%x cmd %s words %s  next file name %s'%(a,h(r.get(0)),h(r.get(1)),n))
