"""How long things take in the live window, in real time: feel.py EXE  (wake the phone, unlock, open the menu, open an item). Prints first and last picture change after each touch."""
import os,subprocess,struct,sys,threading,time
S='dump/sim/'; e=sys.argv[1]
p=subprocess.Popen([os.path.abspath(S+e),S+'state.bin','0','-nand',S+'phone.nand','-from',S+'home2.sav','-live',S+'feel.txt'],stdin=subprocess.PIPE,stdout=subprocess.PIPE); F=[]; T=[]
def rd():
    while 1:
        h=p.stdout.read(8)
        if len(h)<8: return
        k,n=struct.unpack('<II',h); d=p.stdout.read(n)
        if k&255==70: F.append(time.time())
        if k&255==84: T.append(struct.unpack_from('<%dI'%(n//4),d)[1:])
threading.Thread(target=rd,daemon=True).start()
def s(*l,w=0.0):
    for x in l: p.stdin.write(x.encode()+b'\n')
    p.stdin.flush(); time.sleep(w)
time.sleep(1); s('k 22 1',w=.1); s('k 22 0',w=2); s('d 45 365',w=2); s('u',w=1.2); s('k 22 1',w=.1); s('k 22 0',w=2.5); r=[]
for n,x in (('menu','210 375'),('back','K'),('menu','210 375'),('back','K'),('contacts','90 375')):
    t=time.time()
    if x=='K': s('k 22 1',w=.1); s('k 22 0',w=2.4)
    else: s('d '+x,w=.1); s('u',w=2.4)
    f=[a-t for a in F if t<a<t+2.4]; r.append('%s %d pictures, %.0f to %.0f ms'%(n,len(f),f[0]*1000,f[-1]*1000) if f else n+' nothing')
s('quit'); print(e,'|',' | '.join(r)); print('   speed% / MHz',T)
