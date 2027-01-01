"""Hardware models shared by slb.py and flash.py. attach(uc,regs,RM,WM) first: RM/WM map a register address to a read/write function."""
import struct,collections
uc=regs=RM=WM=None
def attach(u,r,rm,wm):
    global uc,regs,RM,WM
    uc,regs,RM,WM=u,r,rm,wm

class I2c:
    """Infineon I2C v2, register names from hwdb (ip/ifx/32/I2Cv2.cfg). Every device acknowledges and has 256 plain registers."""
    B=0xF7600000
    def __init__(s): s.tx=b'';s.rx=b'';s.p=0;s.ris=0;s.rps=0;s.dev=collections.defaultdict(dict);s.ptr={};s.log=[]
    def txd(s,v):
        n=regs.get(s.B+0x34,0)&0x3FFF;s.tx+=struct.pack('<I',v)
        if len(s.tx)<n: s.ris|=1;return
        m,s.tx=s.tx[:n],b'';d=m[0]>>1
        if m[0]&1:
            n=regs.get(s.B+0x2C,0)&0x3FFF;p=s.ptr.get(d,0);s.rx=bytes(s.dev[d].get((p+i)&255,0) for i in range(n))
            s.rps=n;s.log.append(f'R {d:02x}[{p:02x}]={s.rx.hex()}');s.p|=0x60;s.ris|=1
        else:
            if len(m)>1: s.ptr[d]=m[1]
            for i,x in enumerate(m[2:]): s.dev[d][(m[1]+i)&255]=x
            s.log.append(f'W {d:02x}[{m[1]:02x}]={m[2:].hex()}' if len(m)>2 else f'P {d:02x} ptr={m[1:].hex()}');s.p|=0x20
    def rxd(s,v): w,s.rx=s.rx[:4],s.rx[4:];return int.from_bytes(w,'little')
    def install(s):
        B=s.B;WM[B+0x8000]=s.txd;RM[B+0xC000]=s.rxd;RM[B+0x74]=lambda v:s.p;RM[B+0x64]=lambda v:0;RM[B+0x24]=lambda v:0
        RM[B+0x30]=lambda v:s.rps;RM[B+0x38]=lambda v:(len(s.rx)+3)//4;RM[B+0x80]=lambda v:s.ris
        def clr(v): s.p&=~v
        def icr(v): s.ris&=~v
        WM[B+0x78]=clr;WM[B+0x8C]=icr

class Nand:
    """FCDP NAND controller, protocol read from LG's own driver (SLB 0x85f64-0x877f8; the flashing loader has the same one).
    Words written to +14: 01w000cc command (w bit 23 = wait until ready) | 02rcxxxx address, r row cycles, c column cycles, x = column in
    16-bit words, a raw row word follows if r>0 | 03000400+n write n words | 04000400+n read n words | 05000000 read status into +28 |
    C2000000 start/continue | C1000000 end.  +6C: 1 next word wanted, 2 data window ready (4 words if +2C bit 4 is set, else 1), 8 sector done.
    Flash contents: dict sector number -> 528 bytes, 4 sectors per page. Programming can only clear bits, as in a real chip.
    NOT modelled: ECC bytes (never generated, reads always report 'no errors'), bad blocks, busy times."""
    B=0xF7200000;ID=0xBAEC;CTRL=0xF00FC022                   # Samsung EC/BA: 2048 blocks of 128 KB, 16-bit. One of the 12 chips LG lists
    def __init__(s,nand):
        s.n=nand;s.st=0;s.row=s.col=0;s.want=False;s.cmd=0;s.rb=b'';s.wb=b'';s.left=0;s.page=[];s.stat=0;s.pending=False
        s.log=collections.Counter();s.reads=[];s.erased=[];s.prog=[]
    def sector(s): return s.row*4+s.col//264
    def get(s,n):
        o=s.col*2;d=b''
        while len(d)<n:
            x=s.n.get(s.row*4+o//528,b'\xff'*528)[o%528:];d+=x;o+=len(x)
        return d[:n]
    def program(s):
        for o,d in s.page:
            while d:
                k=s.row*4+o//528;a=o%528;m=min(528-a,len(d));old=bytearray(s.n.get(k,b'\xff'*528))
                if any(x!=255 for x in old[a:a+m]): s.log['overwrite without erase']+=1
                old[a:a+m]=(int.from_bytes(old[a:a+m],'big')&int.from_bytes(d[:m],'big')).to_bytes(m,'big')
                s.n[k]=bytes(old);o+=m;d=d[m:]
        s.prog.append(s.row);s.page=[]
    def word(s,v,dma=None):
        t=v>>24
        if v==0xC2000000: s.st=1;return
        if v==0xC1000000: s.st=0;return
        s.st=1
        if s.want: s.row=v;s.want=False;return
        if t==1:
            c=v&0xFF;s.log[f'cmd {c:02x}']+=1
            if c==0x80: s.page=[]
            elif c==0x10: s.program()
            elif c==0xD0:
                b=s.row//64;s.erased.append(b)
                for k in range(b*256,b*256+256): s.n.pop(k,None)
            s.cmd=c
        elif t==2: s.col=v&0xFFFF;s.want=bool(v>>20&7) or s.cmd==0x60
        elif t==3:
            s.left=(v&0x3FF)*4;s.wb=b''
            if dma: s.page.append((s.col*2,dma(None,s.left)));s.left=0
            else: s.st=2
        elif t==4:
            n=(v&0x3FF)*4
            if s.cmd==0x90: d=struct.pack('<I',s.ID)[:n]
            else: d=s.get(n);s.reads.append(s.sector());s.log['read']+=1
            if dma: dma(d,n)
            else: s.rb=d;s.st=2
        elif t==5: s.stat=0xC0
        else: s.log[f'UNKNOWN {v:08x}']+=1
    def w14(s,v):
        # LG starts the DMA after the first sector and appends the rest of the list while it runs, so do the work when it first polls.
        if v==0xC2000000 and regs.get(0xF3000170,0)&1: s.pending=True;return
        s.word(v)
    def chain(s):                                            # DMA channel 3 feeds the command words, channel 1 moves the data by linked list
        s.pending=False;a=regs[0xF3000160];ch=[regs.get(0xF3000120+i*4,0) for i in range(4)]
        def dma(d,n):
            nonlocal ch
            out=b''
            while n>0:
                k=min(n,(ch[3]&0xFFF)*(1<<(ch[3]>>18&7)))
                if k==0: s.log['DMA zero length']+=1;break
                if d is None: out+=uc.mem_read(ch[0],k)
                else: uc.mem_write(ch[1],d[:k]);d=d[k:]
                n-=k
                if ch[2]&~3: ch=list(struct.unpack('<4I',uc.mem_read(ch[2]&~3,16)))
                elif n>0: s.log['DMA list too short']+=1;break
            return out
        for _ in range(2_000_000):
            w=struct.unpack('<I',uc.mem_read(a,4))[0];a+=4;s.word(w,dma)
            if w==0xC1000000: break
        else: s.log['DMA chain without end']+=1
        regs[0xF3000160]=a;regs[0xF7200014]=0xC1000000;s.st=0
        for r in(0xF3000130,0xF3000170): regs[r]=regs.get(r,0)&~1
        s.log['DMA chain']+=1
    def ack(s,v):
        if s.st==2 and v&6:
            if s.cmd in(0x80,0x85):
                if s.left<=0: s.page.append((s.col*2,s.wb));s.st=1
            elif not s.rb: s.st=8 if regs.get(s.B+0x2C,0)&4 and s.cmd!=0x90 else 1
        elif s.st in(1,8) and v&(1|8): s.st=0
    def data(s,i):
        w=s.rb[i*4:i*4+4].ljust(4,b'\0');last=3 if regs.get(s.B+0x2C,0)&0x10 and s.cmd!=0x90 else 0
        if i==last: s.rb=s.rb[last*4+4:]
        return int.from_bytes(w,'little')
    def wdata(s,i,v): s.wb+=struct.pack('<I',v);s.left-=4
    def poll(s,v,a):
        if s.pending: s.chain()
        return regs.get(a,0)
    def install(s):
        B=s.B;WM[B+0x14]=s.w14;WM[B+0x78]=s.ack;RM[B+8]=lambda v:s.CTRL;RM[B+0x6C]=lambda v:s.st;RM[B+0x28]=lambda v:s.stat
        RM[B+0x3C]=RM[B+0x40]=lambda v:0
        for a in(0xF3000160,0xF300012C,0xF3000130): RM[a]=lambda v,a=a:s.poll(v,a)
        for i in range(4): RM[B+0x8000+i*4]=lambda v,i=i:s.data(i);WM[B+0x4000+i*4]=lambda v,i=i:s.wdata(i,v)

class Lcd:
    """Display interface (hwdb DIFv2). Bytes/pixels go to +8000; +28 bit 0 set = command byte. The panel itself is not modelled:
    window() is called by the harness with the rectangle LG's draw routine was given, and pixels after it fill that rectangle."""
    B=0xF7100000;W,H=240,400
    def __init__(s): s.fb=[0]*(s.W*s.H);s.tx=[];s.win=None;s.k=0;s.draws=[]
    def window(s,x0,y0,x1,y1): s.win=(x0,y0,x1,y1);s.k=0;s.draws.append([(x0,y0,x1,y1),collections.Counter()])
    def txd(s,v):
        if regs.get(s.B+0x28,0)&1 or not s.win: 
            if len(s.tx)<5000: s.tx.append(('C' if regs.get(s.B+0x28,0)&1 else 'D')+f'{v:x}')
            return
        x0,y0,x1,y1=s.win;w=x1-x0+1
        if s.k>=w*(y1-y0+1): return
        x,y=x0+s.k%w,y0+s.k//w;s.k+=1;s.draws[-1][1][v]+=1
        if 0<=x<s.W and 0<=y<s.H: s.fb[y*s.W+x]=v&0xFFFF
    def install(s): WM[s.B+0x8000]=s.txd;RM[s.B+0xA8]=lambda v:0;RM[s.B+0x38]=lambda v:0
    def png(s,path):
        import zlib
        rows=b''.join(b'\0'+b''.join(bytes(((p>>11)*255//31,(p>>5&63)*255//63,(p&31)*255//31)) for p in s.fb[y*s.W:(y+1)*s.W]) for y in range(s.H))
        ch=lambda t,d:struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
        open(path,'wb').write(b'\x89PNG\r\n\x1a\n'+ch(b'IHDR',struct.pack('>2I5B',s.W,s.H,8,2,0,0,0))+ch(b'IDAT',zlib.compress(rows))+ch(b'IEND',b''))
