"""Memory card images (FAT16 up to 2 GB, FAT32 above) without any extra package.
  Card('card.img').make(MB) | .tree() | .read('/a/b.mp3') | .write('/a/b.mp3',bytes) | .mkdir('/a') | .delete('/a/b.mp3')"""
import os,struct,time
class Card:
    def __init__(s,path):
        s.path=path; s.f=None
        if os.path.exists(path): s.open()
    def close(s):
        if s.f: s.f.close(); s.f=None
    def make(s,mb=1900,label='DOUGH'):
        s.close(); n=mb*2048//1024*1024; start=8192 if mb>64 else 128; v=n-start; big=mb>2048; spc=64 if mb>1024 else 32 if mb>512 else 16 if mb>256 else 8; res=32 if big else 1
        c=v//spc; fs=(c*(4 if big else 2)+511)//512+1; root=0 if big else 32
        with open(s.path,'wb') as f:
            f.truncate(n*512); m=bytearray(512); m[446:462]=struct.pack('<B3sB3sII',0,b'\x20\x21\0',0x0C if big else 6,b'\xfe\xff\xff',start,v); m[510:]=b'\x55\xaa'; f.write(m)
            b=bytearray(512); b[:3]=b'\xeb\x58\x90' if big else b'\xeb\x3c\x90'; b[3:11]=b'MSDOS5.0'; b[11:36]=struct.pack('<HBHBHHBHHHII',512,spc,res,2,0 if big else 512,0,0xF8,0 if big else fs,63,255,start,v)
            ser=int(time.time())&0xFFFFFFFF; L=label.ljust(11)[:11].encode()
            if big: b[36:90]=struct.pack('<IHHIHH12sBBBI11s8s',fs,0,0,2,1,6,b'',0x80,0,0x29,ser,L,b'FAT32   ')
            else: b[36:62]=struct.pack('<BBBI11s8s',0x80,0,0x29,ser,L,b'FAT16   ')
            b[510:]=b'\x55\xaa'; f.seek(start*512); f.write(b)
            if big:
                i=bytearray(512); i[:4]=b'RRaA'; i[484:496]=b'rrAa'+struct.pack('<II',0xFFFFFFFF,3); i[510:]=b'\x55\xaa'; f.seek((start+1)*512); f.write(i); f.seek((start+6)*512); f.write(b); f.write(i)
            for k in (0,1): f.seek((start+res+k*fs)*512); f.write(struct.pack('<III',0x0FFFFFF8,0x0FFFFFFF,0x0FFFFFFF) if big else struct.pack('<HH',0xFFF8,0xFFFF))
            f.seek((start+res+2*fs)*512); f.write(struct.pack('<11sB20x',L,8))
        s.open(); return s
    def open(s):
        s.f=open(s.path,'r+b'); m=s.f.read(512); s.o=struct.unpack_from('<I',m,454)[0]*512 if m[446+4] else 0; s.f.seek(s.o); b=s.f.read(512)
        bps,s.spc,res,s.nf,rn,t16,_,f16=struct.unpack_from('<HBHBHHBH',b,11); t=t16 or struct.unpack_from('<I',b,32)[0]; fs=f16 or struct.unpack_from('<I',b,36)[0]
        s.fa=s.o+res*512; s.fs=fs*512; s.ra=s.fa+s.nf*s.fs; s.rl=rn*32; s.da=s.ra+s.rl; s.n=(t*512-(s.da-s.o))//(s.spc*512)+2; s.w=4 if s.n>65526 else 2; s.cb=s.spc*512; s.rc=struct.unpack_from('<I',b,44)[0] if s.w==4 else 0
        s.f.seek(s.fa); s.fat=bytearray(s.f.read(s.fs)); s.hint=2
    def g(s,c): return struct.unpack_from('<I',s.fat,c*4)[0]&0x0FFFFFFF if s.w==4 else struct.unpack_from('<H',s.fat,c*2)[0]
    def p(s,c,v): struct.pack_into('<I' if s.w==4 else '<H',s.fat,c*s.w,v&(0x0FFFFFFF if s.w==4 else 0xFFFF)); s.dirty=True
    def sync(s):
        for k in range(s.nf): s.f.seek(s.fa+k*s.fs); s.f.write(s.fat)
        s.f.flush()
    def chain(s,c):
        r=[]; e=0x0FFFFFF8 if s.w==4 else 0xFFF8
        while 2<=c<s.n and c<e and len(r)<s.n: r.append(c); c=s.g(c)
        return r
    def at(s,c): return s.da+(c-2)*s.cb
    def alloc(s,n):
        r=[]; c=s.hint
        while len(r)<n:
            if c>=s.n: raise OSError('The card is full.')
            if s.g(c)==0: r.append(c)
            c+=1
        s.hint=c
        for a,b in zip(r,r[1:]+[0x0FFFFFFF]): s.p(a,b)
        return r
    def spans(s,c): return [(s.ra,s.rl)] if c==0 and s.w==2 else [(s.at(x),s.cb) for x in s.chain(c or s.rc)]
    def rows(s,c):
        for a,n in s.spans(c):
            s.f.seek(a); d=s.f.read(n)
            for i in range(0,n,32): yield a+i,d[i:i+32]
    def ls(s,c=0):
        out=[]; l={}; la=[]
        for a,e in s.rows(c):
            if e[0]==0: break
            if e[0]==0xE5: l={};la=[]; continue
            if e[11]==15: l[e[0]&31]=e[1:11]+e[14:26]+e[28:32]; la.append(a); continue
            if e[11]&8: l={};la=[]; continue
            n=b''.join(l[k] for k in sorted(l)).decode('utf-16-le','replace').split('\0')[0] if l else ''
            if not n:
                x,y=e[:8].decode('cp437').rstrip(),e[8:11].decode('cp437').rstrip(); x=x.lower() if e[12]&8 else x; y=y.lower() if e[12]&16 else y; n=x+('.'+y if y else '')
            if n not in('.','..'): out.append(dict(name=n,dir=bool(e[11]&16),size=struct.unpack_from('<I',e,28)[0],c=struct.unpack_from('<H',e,26)[0]|struct.unpack_from('<H',e,20)[0]<<16,at=la+[a]))
            l={};la=[]
        return out
    def find(s,path):
        c=0; e=dict(dir=True,c=0,name='')
        for n in [x for x in path.replace('\\','/').split('/') if x]:
            e=next((x for x in s.ls(c) if x['name'].lower()==n.lower()),None)
            if not e: return None
            c=e['c']
        return e
    def read(s,path):
        e=s.find(path)
        if not e or e['dir']: raise FileNotFoundError(path)
        r=b''.join((s.f.seek(s.at(c)),s.f.read(s.cb))[1] for c in s.chain(e['c'])); return r[:e['size']]
    def tree(s,c=0,pre=''):
        for e in s.ls(c):
            yield pre+'/'+e['name'],e['dir'],e['size']
            if e['dir']: yield from s.tree(e['c'],pre+'/'+e['name'])
    def delete(s,path,sync=True):
        e=s.find(path)
        if not e or not e['name']: return
        if e['dir']:
            for x in s.ls(e['c']): s.delete(path+'/'+x['name'],False)
        for a in e['at']: s.f.seek(a); s.f.write(b'\xe5')
        for c in s.chain(e['c']): s.p(c,0)
        s.hint=2
        if sync: s.sync()
    def add(s,parent,name,attr,first,size):
        used={e['name'].lower() for e in s.ls(parent)}; st,_,x=name.rpartition('.') if '.' in name[1:] else (name,'',''); ok=lambda t: ''.join(q if q.isascii() and (q.isalnum() or q in '_-') else '_' for q in t.upper())
        short=set()
        for a,e in s.rows(parent):
            if e[0]==0: break
            if e[0]!=0xE5 and e[11]!=15: short.add(bytes(e[:11]))
        for k in range(1,9999):
            t='~%d'%k; sn=(ok(st)[:8-len(t)]+t).ljust(8).encode()+ok(x)[:3].ljust(3).encode()
            if sn not in short: break
        q=0
        for b in sn: q=((q&1)<<7)+(q>>1)+b&255
        u=name.encode('utf-16-le'); u+=b'\0\0' if len(u)%26 else b''; u+=b'\xff'*(-len(u)%26); parts=[u[i:i+26] for i in range(0,len(u),26)]
        t=time.localtime(); tm,dt=t.tm_hour<<11|t.tm_min<<5|t.tm_sec//2,(t.tm_year-1980)<<9|t.tm_mon<<5|t.tm_mday
        ent=[bytes([i+1|(64 if i==len(parts)-1 else 0)])+w[:10]+b'\x0f\0'+bytes([q])+w[10:22]+b'\0\0'+w[22:] for i,w in reversed(list(enumerate(parts)))]+[struct.pack('<11sBBBHHHHHHHI',sn,attr,0,0,tm,dt,dt,first>>16,tm,dt,first&0xFFFF,size)]
        run=[]
        for a,e in s.rows(parent):
            run=run+[a] if e[0] in(0,0xE5) else []
            if len(run)==len(ent): break
        else:
            if parent==0 and s.w==2: raise OSError('The main folder of the card is full.')
            c=s.alloc(1)[0]; s.p(s.chain(parent or s.rc)[-1],c); s.f.seek(s.at(c)); s.f.write(bytes(s.cb)); run=[s.at(c)+32*i for i in range(len(ent))]
        for a,e in zip(run,ent): s.f.seek(a); s.f.write(e)
    def mkdir(s,path):
        cur=''; c=0
        for n in [x for x in path.replace('\\','/').split('/') if x]:
            cur+='/'+n; e=s.find(cur)
            if not e:
                k=s.alloc(1)[0]; s.f.seek(s.at(k)); d=lambda nm,cl: struct.pack('<11sB8xH4xHI',nm,16,cl>>16,cl&0xFFFF,0); s.f.write((d(b'.'.ljust(11),k)+d(b'..'.ljust(11),c)).ljust(s.cb,b'\0')); s.add(c,n,16,k,0); c=k
            else: c=e['c']
        s.sync(); return c
    def write(s,path,data):
        path=path.replace('\\','/'); d,_,n=path.rpartition('/'); c=s.mkdir(d) if d.strip('/') else 0
        if s.find(path): s.delete(path)
        k=s.alloc((len(data)+s.cb-1)//s.cb) if data else []
        for i,x in enumerate(k): s.f.seek(s.at(x)); s.f.write(data[i*s.cb:(i+1)*s.cb])
        s.add(c,n,32,k[0] if k else 0,len(data)); s.sync()
    def free(s): return sum(1 for c in range(2,s.n) if s.g(c)==0)*s.cb
