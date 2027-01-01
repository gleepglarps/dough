"""Disassemble a memory dump made with core.exe -dump. python -I emu/core/disa.py DUMP a|t START END   (physical = virtual for this firmware)"""
import sys,struct,capstone,mmap
f=open(sys.argv[1],'rb');m=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)
def off(a): return a if a<0x20000 else 0x20000+(a&0xFFFF) if a>=0xFFFF0000 else 0x30000+a-0x40000000 if 0x40000000<=a<0x48000000 else None
def rd(a,n): o=off(a);return m[o:o+n] if o is not None else b'\0'*n
def st(a):
    if off(a) is None: return ''
    s=rd(a,60).split(b'\0')[0]
    return ' "'+s.decode('ascii')+'"' if len(s)>3 and all(32<=c<127 or c==10 for c in s) else ''
if __name__=='__main__':
    T=sys.argv[2]=='t';A,E=int(sys.argv[3],16),int(sys.argv[4],16);md=capstone.Cs(capstone.CS_ARCH_ARM,capstone.CS_MODE_THUMB if T else capstone.CS_MODE_ARM);md.skipdata=True
    for x in md.disasm(rd(A,E-A),A):
        n='';s=x.op_str
        if x.mnemonic.startswith('ldr') and '[pc' in s:
            k=s.split('#')[1].rstrip(']!') if '#' in s else '0';k=int(k,0);a=(x.address+(4 if T else 8)&~3)+k;v=struct.unpack('<I',rd(a,4))[0];n=f' ; ={v:#x}{st(v)}'
        elif 'pc, #' in s and x.mnemonic in('add','adr','sub'): a=x.address+8+int(s.split('#')[1],0)*(1 if x.mnemonic!='sub' else -1);n=f' ; {a:#x}{st(a)}'
        elif x.mnemonic=='adr': a=(x.address+4&~3)+int(s.split('#')[1],0);n=f' ; {a:#x}{st(a)}'
        print(f'{x.address:x} {x.mnemonic} {s}{n}')
