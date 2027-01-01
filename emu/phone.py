"""KP500 live window. Run:  python emu/phone.py   then open http://127.0.0.1:8500
Starts from dump/sim/my.sav if it exists (made by the Save button), otherwise from dump/sim/start.sav (made by setup_phone.py)."""
import http.server, json, os, queue, re, struct, subprocess, sys, threading, time, urllib.parse
PORT=int(os.environ.get('PHONE_PORT','8500')); TAG='' if PORT==8500 else str(PORT)   # another port = a second, separate phone
R=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.chdir(R); S='dump/sim/'
start=sys.argv[1] if len(sys.argv)>1 else next((S+f for f in ('my%s.sav'%TAG,'my.sav','start.sav') if os.path.exists(S+f)),'')
if not start or not os.path.exists(S+'phone.nand'): sys.exit('The phone is not set up yet. Put LG_KP500_V10F_06.kdz into the folder "dump" and run:  python setup_phone.py')
CARD,NOTE=S+'card%s.img'%TAG,S+'my%s.json'%TAG   # the memory card, and what was plugged in when the phone was saved
try: had=bool(json.load(open(NOTE))['card']) and os.path.exists(CARD) and start==S+'my%s.sav'%TAG
except (OSError,ValueError,KeyError,TypeError): had=False
import shutil; shutil.copy(S+'fast.exe',S+'phone_core%s.exe'%TAG)   # own copy, so the emulator can be rebuilt while this runs
p=subprocess.Popen([os.path.join(R,S,'phone_core%s.exe'%TAG),S+'state.bin','0','-nand',S+'phone.nand',*(['-sd',CARD] if had else []),'-from',start,'-say','46591c6c','-say','46515178','-say','46578c6c','-say','46578c70','-say','4664ebae','-live',S+'live%s.txt'%TAG],stdin=subprocess.PIPE,stdout=subprocess.PIPE)
c=threading.Condition(); st=dict(l='1,10',mhz=0,a=b'',ap=0,n=0,f=b'',t=0,speed=0,dead=False,info=None,ev=[],base=0,parts={}); saved=queue.Queue(); done=queue.Queue(); wl=threading.Lock()
sys.path.insert(0,os.path.join(R,'emu')); import sms; from fat import Card
def event(t):   # what the phone did: a line from the emulator
    w=t.split('\t')
    if w[0]=='info': st['info']=dict(sim=w[1]=='1',name=w[2],number=w[3],bars=int(w[4]),battery=int(w[5]),answer=w[6]=='1',card=w[7]=='1',calls=int(w[8])); return
    if t.startswith('sms '):
        try: to,text,part=sms.submit(t[4:])
        except (ValueError,IndexError): return
        if part:   # a long message comes in pieces
            d=st['parts'].setdefault((to,)+part[:2],{}); d[part[2]]=text
            if len(d)<part[1]: return
            text=''.join(d[i] for i in sorted(d)); del st['parts'][(to,)+part[:2]]
        st['ev'].append(dict(kind='message',who=to,text=text))
    else:
        k,_,who=t.rpartition(' ') if t.count(' ') and re.fullmatch(r'[+\d*#]+',t.split(' ')[-1]) else (t,'',''); st['ev'].append(dict(kind=k,who=who)); ask.set()
    if len(st['ev'])>50: st['ev'].pop(0); st['base']+=1
ask=threading.Event()   # the state changed: read it again
def asker():
    while True: ask.wait(); ask.clear(); send('do info')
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
            elif k=='E': event(d.decode('latin-1')); c.notify_all()
            elif k=='C': done.put(d[:1]==b'\1')
    with c: st['dead']=True; c.notify_all()
threading.Thread(target=pump,daemon=True).start()
def send(t):
    with wl: p.stdin.write(t.encode()+b'\n'); p.stdin.flush()
threading.Thread(target=asker,daemon=True).start(); ask.set()
cl=threading.Lock()
def do(t):   # one command, and whether the phone took it
    with cl:
        while not done.empty(): done.get()
        send('do '+t)
        try: ok=done.get(timeout=10)
        except queue.Empty: ok=False
    return ok
def info():   # as it is now
    with c: st['info']=None
    send('do info')
    with c: c.wait_for(lambda: st['info'] or st['dead'],5); return st['info'] or {}
def wait_phone(ms):   # phone time, not ours
    with c: t=st['t']; c.wait_for(lambda: st['t']>=t+ms or st['t']<t or st['dead'],20)
ref=[int(time.time())&255]
NUM=re.compile(r'\+?[\d*#]{1,20}')
def order(path,b):   # what the page may ask for
    try: a=json.loads(b or b'{}')
    except ValueError: return False
    if path=='/call': return bool(NUM.fullmatch(str(a.get('number','')))) and do('call '+a['number'])
    if path=='/hangup': return do('hangup')
    if path in ('/signal','/battery','/answer'): v=a.get('value'); return isinstance(v,int) and 0<=v<=5 and do('%s %d'%(path[1:],v))
    if path=='/message':
        who,text=str(a.get('from','')).strip(),str(a.get('text',''))[:1000]
        if not text or not who or len(who)>20: return False
        ref[0]=ref[0]+1&255; ok=True
        for i,h in enumerate(sms.deliver(who,text,ref[0])):
            if i: wait_phone(2500)
            ok=ok and do('sms '+h)
        return ok
    if path=='/sim':   # the phone looks at its SIM only when it starts
        n,t=str(a.get('name','')),str(a.get('number','')); gone=not n
        if not gone and not (re.fullmatch(r'[ -{}~]{1,16}',n) and '|' not in n and (not t or NUM.fullmatch(t))): return False
        send('restart '+S+'boot.sav'); return do('sim -' if gone else 'sim %s|%s'%(n,t))
    return False
tray=threading.Lock()
def blank():   # an empty 2 GB card, if there is none yet
    if not os.path.exists(CARD): k=Card(CARD+'.new'); k.make(1900); k.close(); os.replace(CARD+'.new',CARD)
def card(path,q,b):
    with tray:
        if path=='/card/out':
            if 'make' in q: blank()
            return do('sd -')
        if path=='/card/in':
            blank()
            return do('sd '+CARD)
        if path=='/card/put':   # only while it is out of the phone: two writers would spoil it
            n=re.sub(r'[\\/:*?"<>|\x00-\x1f]','_',q.get('name',[''])[0]).strip('. ')
            e=os.path.splitext(n)[1][:12]; n=n[:-len(e)][:100]+e if e else n[:100]
            if not n or not os.path.exists(CARD) or info().get('card',True): return False
            k=Card(CARD)
            try:
                if len(b)+65536>k.free(): return False
                k.write(n,b); return True
            finally: k.close()
    return False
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
                c.wait_for(lambda: st['n']!=n or st['l']!=l or st['dead'] or 'e' in q and st['base']+len(st['ev'])!=int(q['e']),1.0); f=st['f'] if st['n']!=n else b''; h=dict(X_N=st['n'],X_T=st['t'],X_Speed=st['speed'],X_Dead=int(st['dead']),X_Lights=st['l'],X_Mhz=st['mhz'],X_Events=st['base']+len(st['ev']))
            return self.out(f,'application/octet-stream',**h)
        if self.path.startswith('/sound'):
            n=int(self.path.split('=')[1])
            with c:
                if n<0: n=st['ap']
                c.wait_for(lambda: st['ap']>n or st['dead'],1.0); k=min(st['ap']-n,len(st['a'])); f=st['a'][len(st['a'])-k:] if k else b''; h=dict(X_P=st['ap'])
            return self.out(f,'application/octet-stream',**h)
        if self.path=='/state': return self.out(json.dumps(info()).encode(),'application/json')
        if self.path.startswith('/events?n='):
            n=int(self.path.split('=')[1])
            with c: e=st['ev'][max(0,n-st['base']):]
            return self.out(json.dumps(e).encode(),'application/json')
        if self.path.startswith('/kit/') and self.path[5:] in os.listdir('emu/kit'): return self.out(open('emu'+self.path,'rb').read(),{'css':'text/css','js':'text/javascript','woff2':'font/woff2'}.get(self.path.split('.')[-1],'text/plain')+('' if self.path.endswith('woff2') else '; charset=utf-8'))
        if self.path=='/': return self.out(open('emu/phone.html','rb').read(),'text/html; charset=utf-8')
        self.out(b'',code=404)
    def do_POST(self):
        n=int(self.headers.get('Content-Length',0))
        if not self.ok() or self.headers.get('X-Phone')!='1' or n>(1<<31 if self.path.startswith('/card/put?') else 1<<20): self.close_connection=True; return self.out(b'',code=403)
        b=self.rfile.read(n); u=urllib.parse.urlsplit(self.path)
        if u.path.startswith('/card/'):
            try: r=card(u.path,urllib.parse.parse_qs(u.query),b)
            except OSError: r=False
            return self.out(b'1' if r else b'0')
        if u.path in ('/call','/hangup','/signal','/battery','/answer','/message','/sim'): return self.out(b'1' if order(u.path,b) else b'0')
        b=b.decode('utf-8','replace')
        if self.path=='/save':
            send('save '+S+'my%s.new'%TAG)
            try: good=saved.get(timeout=30)
            except queue.Empty: good=False
            if good:
                os.replace(S+'my%s.new'%TAG,S+'my%s.sav'%TAG); json.dump(dict(card=info().get('card',False)),open(NOTE,'w'))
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
