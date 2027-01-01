"""List an Infineon .fls/.eep/.dfat/.flb container. Usage: fls.py file [outdir]  (outdir: save big payloads)"""
import sys,os,struct
d=open(sys.argv[1],'rb').read();o=0;out=sys.argv[2] if len(sys.argv)>2 else None
if out: os.makedirs(out,exist_ok=True)
while o+12<=len(d):
    t,s,x=struct.unpack_from('<3I',d,o)
    if s<12 or o+s>len(d): print(f'stop at {o:#x}: type {t} size {s:#x}');break
    b=d[o+12:o+s];print(f'{o:#9x} type={t:<5} size={s:#x} sub={x} {b[:48].hex()}')
    if t==11:
        for i in range(0,len(b)-31,32):
            e=b[i:i+32]
            if any(e): print('      map',e.hex(),e[16:32].split(b'\0')[0])
    if out and s>4096: open(f'{out}/{o:08x}_t{t}.bin','wb').write(b)
    o+=s
print('end',hex(o),'of',hex(len(d)))
