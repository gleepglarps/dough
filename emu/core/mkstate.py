"""Turn the saved hand-off state (emu/slb.py --save) into one flat file for the C emulator. python emu/core/mkstate.py IN.pkl OUT.bin"""
import sys,pickle,struct
s=pickle.load(open(sys.argv[1],'rb'));o=open(sys.argv[2],'wb')
def sec(tag,addr,d): o.write(struct.pack('<4sII',tag,addr,len(d)));o.write(d)
def ram(a,d):                                            # only non-empty 64 KB pieces
    for i in range(0,len(d),65536):
        if any(d[i:i+65536]): sec(b'RAM ',a+i,d[i:i+65536])
ram(0,s['low']);ram(0x80000,s['ram80000']);ram(0x40000000,s['sdram']);ram(0xFFFF0000,s['tcm'])
sec(b'REGS',0,b''.join(struct.pack('<II',a,v&0xFFFFFFFF) for a,v in s['regs'].items() if isinstance(v,int)))
sec(b'NAND',0,b''.join(struct.pack('<I',k)+d for k,d in sorted(s['nand'].items())))
sec(b'I2C ',0,b''.join(bytes((d,r,v)) for d,m in s['i2c'].items() for r,v in m.items()))
sec(b'CPU ',0,struct.pack('<17I',*s['r'],s['sp'],0,s['entry'],s['cpsr']));sec(b'FB  ',0,struct.pack(f'<{len(s["fb"])}H',*s['fb']))
