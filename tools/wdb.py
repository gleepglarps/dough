"""Unpack an LG .wdb (inner package of a 2009-era .kdz). Usage: wdb.py V10F.wdb Inf_WebDnld.dll outdir
Key = MD5(size-derived password), RC4, restarted for every record. Layout: see NOTES.md."""
import sys,os,re,struct,zlib,hashlib
from Crypto.Cipher import ARC4
wdb,dll,out=sys.argv[1:4]
d=open(wdb,'rb').read();u=lambda o:struct.unpack_from('<I',d,o)[0]
def key(n): return hashlib.md5(bytes((ord(c)+ord("113841"[i%6]))&255 for i,c in enumerate(str(n)))).digest()
n=u(0);K=None
for who,size in(('dll',os.path.getsize(dll)),('wdb',len(d))):
    h=ARC4.new(key(size)).decrypt(d[4:4+n]);t=struct.unpack_from('<4I',h)
    print('key from',who,'size:',h.hex(),t)
    if t[0]==n: K=key(size);break
if not K: sys.exit('no key fits')
dec=lambda b:ARC4.new(K).decrypt(b)
print('package header',t,h[16:])
tl=u(len(d)-4);tab=dec(d[-4-tl:-4]);tab=struct.unpack('<%dI'%(tl//4),tab[:tl//4*4]);print('offset table',tab)
os.makedirs(out,exist_ok=True)
for i,o in enumerate(tab[1:1+tab[0]]):
    hl,cs=u(o),u(o+4);h=dec(d[o+8:o+8+hl]);tot,nl,size,fl=struct.unpack_from('<4I',h)
    name=h[16:16+nl].decode('latin1');print(f'#{i} off={o} hdr={hl} stored={cs} size={size} flags={fl:#x} {name!r} extra={h[16+nl:].hex()}',end=' ')
    raw=d[o+8+hl:o+8+hl+cs];data=None
    for c in (len(raw),65536,1<<17,1<<18,1<<19,1<<20,10**6,1<<21):   # restart interval of the keystream
        try: data=zlib.decompress(b''.join(dec(raw[j:j+c]) for j in range(0,len(raw),c)))  # verifies Adler-32
        except zlib.error: continue
        break
    if data is None: print('FAILED');continue
    print('block',c,'OK' if len(data)==size else f'SIZE MISMATCH {len(data)}')
    open(os.path.join(out,re.sub(r'[^\w.+-]','_',name.replace('\\','/').split('/')[-1])),'wb').write(data)
