"""Show the code around the place where the last run stopped: reads 'pc .. cpsr .. lr' from stdin, disassembles from a dump."""
import sys,re,subprocess,os
t=sys.stdin.read();print(t);m=re.search(r'^pc (\w+) cpsr (\w+) lr (\w+)',t,re.M);h=os.path.dirname(os.path.abspath(__file__))
pc,cp,lr=(int(x,16) for x in m.groups())
for a,T in((pc,cp&32),(lr&~1,lr&1)):
    print('--',hex(a),'thumb' if T else 'arm');a&=~3;subprocess.run([sys.executable,'-I',h+'/dis.py',sys.argv[1],'t' if T else 'a',hex(a-64),hex(a+56)])
