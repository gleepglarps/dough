# climb: for each address show the function that holds it and who calls that (levels up): fun.py DUMP ADDR [LEVELS]
import sys,importlib.util,os
sys.argv_=sys.argv;spec=importlib.util.spec_from_file_location('xref',os.path.join(os.path.dirname(os.path.abspath(__file__)),'xref.py'));x=importlib.util.module_from_spec(spec);spec.loader.exec_module(x)
def start(k,a):
    for i in range(3000):
        p=a-i*(4 if k=='a' else 2);v=int(x.a[(p-x.L)//4]) if k=='a' else int(x.h[(p-x.L)//2])
        if (k=='a' and v>>16 in(0xE92D,) and v&0x4000) or (k!='a' and v>>8==0xB5) or (k=='a' and v==0xE52DE004): return p
    return a
seen=set()
def up(k,a,n,ind):
    s=start(k,a)
    if (s in seen): print('  '*ind+'%x (see above)'%s);return
    seen.add(s);f=x.find(s);print('  '*ind+'%x in %s %x  <- %s'%(a,k,s,' '.join('%s:%x'%q for q in f[:14])))
    if n: [up(q[0],q[1],n-1,ind+1) for q in f[:8] if q[0]!='p']
up('a' if '-t' not in sys.argv else 't',int(sys.argv[2],16),int(sys.argv[3]) if len(sys.argv)>3 else 3,0)
