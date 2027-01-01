"""Makes the phone from LG's firmware file. Needed once; takes about five minutes and 3 GB of disk (1 GB stays).

  python setup_phone.py                 looks for dump/LG_KP500_V10F_06.kdz
  python setup_phone.py PATH/FILE.kdz
  python setup_phone.py --fresh         starts over: erases the phone that is there, with all that was saved in it

What happens: unpack LG's file > let LG's own flashing program write it to a simulated flash chip > run LG's two boot loaders up to the
start of the phone software > let the phone create its folders > start it, tap through the touchscreen calibration, save the home screen."""
import glob,hashlib,os,pickle,shutil,subprocess,sys,time
R=os.path.dirname(os.path.abspath(__file__)); os.chdir(R); S='dump/sim/'; U='dump/unpacked/'
NAME='LG_KP500_V10F_06.kdz'; SHA='07ee51a4'
SUF={'psi':'_psi_paging.flb','slb':'_slb_paging.flb','fls':'.fls','eep':'.eep','dfat':'_CUST.dfat'}
try: import unicorn,Crypto,ziglang
except ImportError as e: sys.exit('A Python package is missing (%s). Run:  python -m pip install -r requirements.txt'%e.name)
arg=[a for a in sys.argv[1:] if not a.startswith('-')]; fresh='--fresh' in sys.argv; kdz=arg[0] if arg else 'dump/'+NAME
if not os.path.exists(kdz): sys.exit('The firmware file is not there: %s\nIt is called %s and is about 103 MB. It belongs to LG, so it is not part of this project.'%(kdz,NAME))
if os.path.exists(S+'phone.nand') and not fresh: sys.exit('There is a phone already. Start it with:  python emu/phone.py\nTo erase it and begin again:  python setup_phone.py --fresh')
if shutil.disk_usage(R).free<3.5e9: sys.exit('This needs 3 GB of free disk space.')
T=time.time(); os.makedirs(S,exist_ok=True)
def step(n,t): print('[%d/7] %s  (%d s)'%(n,t,time.time()-T),flush=True)
def run(*a,need=''):
    r=subprocess.run([os.path.join(R,a[0]) if a[0].startswith('dump/') else a[0],*a[1:]],stdout=subprocess.PIPE,stderr=subprocess.STDOUT); o=r.stdout.decode('latin1')
    if r.returncode or need not in o: open(S+'setup-error.txt','w',encoding='utf-8').write(' '.join(a)+'\n'+o); sys.exit('This step failed: %s\n%s\nThe whole output is in %ssetup-error.txt'%(' '.join(a)[:120],o[-600:],S))
    return o
py=lambda *a,**k: run(sys.executable,*a,**k)
core=lambda ms,*a,**k: run(S+'core.exe',S+'state.bin',str(ms),*a,**k)
h=hashlib.sha256(open(kdz,'rb').read()).hexdigest()
if not h.startswith(SHA): print('Note: this is not the firmware version this was made with (V10F). Addresses inside differ, so it will most likely not start.')
step(1,'Building the emulator'); py('emu/core/build.py')
step(2,'Unpacking the firmware file'); sys.path.insert(0,'tools'); import kdz as K
shutil.rmtree(U,ignore_errors=True); K.unpack(kdz,U+'cab'); find=lambda p: (glob.glob(U+'cab/**/'+p,recursive=True) or sys.exit('The package has no '+p))[0]
py('tools/wdb.py',find('*.wdb'),find('Inf_WebDnld.dll'),U+'wdb')
for s in SUF.values(): py('tools/fls.py',(glob.glob(U+'wdb/*'+s) or sys.exit('The package has no *'+s))[0],U+'parts/'+s.replace('.','_'))
step(3,'LG\'s flashing program writes the flash chip')
def flash(out,*parts): py('emu/core/mkebl.py',*parts); run(S+'ebl.exe',S+'ebl.state',S+'packets.bin',out,need='DONE')
flash(S+'small.nand','psi','slb','fls','eep'); flash(S+'full.nand',*SUF)
step(4,'LG\'s boot loaders run')
d=open(S+'small.nand','rb').read(); E=b'\xff'*528; pickle.dump({i//528:d[i:i+528] for i in range(0,len(d),528) if d[i:i+528]!=E},open(S+'small.pkl','wb')); del d
py('emu/slb.py','--nand',S+'small.pkl','--blocks','30000000','--save',S+'handoff.pkl',need='state saved'); py('emu/core/mkstate.py',S+'handoff.pkl',S+'state.bin')
step(5,'The phone creates its folders')
core(9000,'-nand',S+'full.nand','-calls','6000','469e3494','emu/core/folders.txt','-outnand',S+'new.nand',need='flash image written: ok')
step(6,'First start, with the touchscreen calibration')
fast=lambda ms,*a: run(S+'fast.exe',S+'state.bin',str(ms),'-nand',S+'new.nand',*a,need='saved state: ok')
CROSSES=[(120,200),(20,20),(20,380),(220,380),(220,20)]
def look():
    """What the phone shows: a cross to tap, the question whether to save, or something else."""
    with open(S+'start.bin','rb') as f: f.seek(0x30000+0x1ca4348); d=f.read(192000)
    def lum(x,y): v=d[(y*240+x)*2]|d[(y*240+x)*2+1]<<8; return (v>>11)*2+(v>>5&63)+(v&31)*2
    n=len({d[i:i+2] for i in range(0,len(d),2)})
    if n>800: return 'home',n
    if lum(40,110)>150 and lum(200,240)>150 and lum(40,350)<130: return 'ask',(58,286)
    def done(x,y):   # a red dot marks a cross that was tapped
        for a in range(-3,4):
            for b in range(-3,4):
                i=((y+b)*240+x+a)*2; v=d[i]|d[i+1]<<8
                if (v>>11)>8 and (v>>11)>(v>>5&63): return True
    for x,y in CROSSES:
        if lum(x+6,y+6)>130 and not done(x,y) and all(lum(x+a,y+b)*2<lum(x+6,y+6) for a,b in ((6,0),(-6,0),(0,6),(0,-6))): return 'cross',(x,y)
    return 'wait',None
core(0,'-nand',S+'new.nand','-save',S+'boot.sav',need='saved state: ok')
t=32500; fast(t,'-save',S+'start.sav','-dump',S+'start.bin'); what=None
for k in range(30):   # look, tap what is there, go on for 1.5 s
    what,at=look(); tap=['-tap',str(t+300),str(at[0]),str(at[1]),'250'] if what in ('cross','ask') else []
    if '-v' in sys.argv: print(' ',t,what,at)
    if what=='home': break
    t+=1500; fast(t,'-from',S+'start.sav',*tap,'-save',S+'next.sav','-dump',S+'start.bin'); os.replace(S+'next.sav',S+'start.sav')
step(7,'Checking the home screen')
t+=3000; fast(t,'-from',S+'start.sav','-save',S+'next.sav','-dump',S+'start.bin'); os.replace(S+'next.sav',S+'start.sav')
if look()[0]!='home': sys.exit('The phone did not reach its home screen. Its last screen is in '+S+'start.bin')
os.replace(S+'new.nand',S+'phone.nand')
if fresh and os.path.exists(S+'my.sav'): os.remove(S+'my.sav')
for f in ('small.nand','full.nand','small.pkl','handoff.pkl','packets.bin','ebl.state','start.bin','setup-error.txt'):
    if os.path.exists(S+f): os.remove(S+f)
shutil.rmtree(U,ignore_errors=True)
print('Done in %d s. Start the phone with:  python emu/phone.py'%(time.time()-T))
