"""KP500 live window. Run:  python emu/phone.py   then open http://127.0.0.1:8500
Starts from dump/sim/my.sav if it exists (made by the Save button), otherwise from dump/sim/start.sav (made by setup_phone.py)."""
import http.server, os, queue, struct, subprocess, sys, threading
PORT=int(os.environ.get('PHONE_PORT','8500')); TAG='' if PORT==8500 else str(PORT)   # another port = a second, separate phone
R=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.chdir(R); S='dump/sim/'
start=sys.argv[1] if len(sys.argv)>1 else next((S+f for f in ('my.sav','start.sav') if os.path.exists(S+f)),'')
if not start or not os.path.exists(S+'phone.nand'): sys.exit('The phone is not set up yet. Put LG_KP500_V10F_06.kdz into the folder "dump" and run:  python setup_phone.py')
import shutil; shutil.copy(S+'fast.exe',S+'phone_core%s.exe'%TAG)   # own copy, so the emulator can be rebuilt while this runs
p=subprocess.Popen([os.path.join(R,S,'phone_core%s.exe'%TAG),S+'state.bin','0','-nand',S+'phone.nand','-from',start,'-say','46591c6c','-say','46515178','-say','46578c6c','-say','46578c70','-say','4664ebae','-live',S+'live%s.txt'%TAG],stdin=subprocess.PIPE,stdout=subprocess.PIPE)
c=threading.Condition(); st=dict(l='1,10',mhz=0,a=b'',ap=0,n=0,f=b'',t=0,speed=0,dead=False); saved=queue.Queue(); wl=threading.Lock()
def pump():
    r=p.stdout
    while True:
        h=r.read(8)
        if len(h)<8: break
        k,n=struct.unpack('<II',h); d=r.read(n); k=chr(k&255)
        with c:
            if k=='F': st['f']=d; st['n']+=1; c.notify_all()
            elif k=='T': st['t'],st['speed']=struct.unpack('<II',d[:8]); st['mhz']=struct.unpack('<I',d[8:])[0]
            elif k=='L': st['l']='%d,%d'%(d[0],d[1]); c.notify_all()
            elif k=='A':   # sound: keep the last second, ap = bytes ever received
                st['a']=(st['a']+d)[-176400:]; st['ap']+=n; c.notify_all()
            elif k=='S': saved.put(d==b'1')
    with c: st['dead']=True; c.notify_all()
threading.Thread(target=pump,daemon=True).start()
def send(t):
    with wl: p.stdin.write(t.encode()+b'\n'); p.stdin.flush()
class H(http.server.BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def log_message(self,*a): pass
    def out(self,b,ct='text/plain',code=200,**hd):
        self.send_response(code); self.send_header('Content-Type',ct); self.send_header('Content-Length',str(len(b))); self.send_header('Cache-Control','no-store')
        for k,v in hd.items(): self.send_header(k.replace('_','-'),str(v))
        self.end_headers(); self.wfile.write(b)
    def ok(self): return self.headers.get('Host','').split(':')[0] in ('127.0.0.1','localhost')
    def do_GET(self):
        if not self.ok(): return self.out(b'',code=403)
        if self.path.startswith('/frame'):
            q=dict(x.split('=') for x in self.path.split('?')[1].split('&')); n=int(q['n']); l=q.get('l','')
            with c:
                c.wait_for(lambda: st['n']!=n or st['l']!=l or st['dead'],1.0); f=st['f'] if st['n']!=n else b''; h=dict(X_N=st['n'],X_T=st['t'],X_Speed=st['speed'],X_Dead=int(st['dead']),X_Lights=st['l'],X_Mhz=st['mhz'])
            return self.out(f,'application/octet-stream',**h)
        if self.path.startswith('/sound'):
            n=int(self.path.split('=')[1])
            with c:
                if n<0: n=st['ap']
                c.wait_for(lambda: st['ap']>n or st['dead'],1.0); k=min(st['ap']-n,len(st['a'])); f=st['a'][len(st['a'])-k:] if k else b''; h=dict(X_P=st['ap'])
            return self.out(f,'application/octet-stream',**h)
        if self.path.startswith('/kit/') and self.path[5:] in os.listdir('emu/kit'): return self.out(open('emu'+self.path,'rb').read(),{'css':'text/css','js':'text/javascript','woff2':'font/woff2'}.get(self.path.split('.')[-1],'text/plain')+('' if self.path.endswith('woff2') else '; charset=utf-8'))
        if self.path=='/': return self.out(open('emu/phone.html','rb').read(),'text/html; charset=utf-8')
        self.out(b'',code=404)
    def do_POST(self):
        b=self.rfile.read(int(self.headers.get('Content-Length',0))).decode()
        if not self.ok() or self.headers.get('X-Phone')!='1': return self.out(b'',code=403)
        if self.path=='/save':
            send('save '+S+'my%s.new'%TAG)
            try: good=saved.get(timeout=30)
            except queue.Empty: good=False
            if good: os.replace(S+'my%s.new'%TAG,S+'my%s.sav'%TAG)
            return self.out(b'1' if good else b'0')
        if self.path=='/restart': send('restart '+S+'boot.sav'); return self.out(b'1')
        for l in b.split('\n'):
            w=l.split()
            if w and w[0] in 'dmuk' and len(w[0])==1 and all(x.lstrip('-').isdigit() for x in w[1:]): send(' '.join(w))
        self.out(b'')
s=http.server.ThreadingHTTPServer(('127.0.0.1',PORT),H); s.daemon_threads=True
import atexit; atexit.register(p.kill)
print('http://127.0.0.1:%d'%PORT); sys.stdout.flush()
try: s.serve_forever()
except KeyboardInterrupt: pass
finally: send('quit'); p.wait(5)
