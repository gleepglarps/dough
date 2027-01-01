"""After a run of a -DPROF build: busiest 32-byte blocks, merged into loops"""
import array
a=array.array('I'); a.frombytes(open('dump/sim/prof.bin','rb').read()); T=sum(a); r=[]
for i,v in enumerate(a):
    if v>T/2000:
        if r and i-r[-1][1]<=2: r[-1][1]=i; r[-1][2]+=v
        else: r.append([i,i,v])
for s,e,v in sorted(r,key=lambda x:-x[2])[:28]: print('%x-%x %.1f%%'%(0x40000000+s*32,0x40000020+e*32,100*v/T))
