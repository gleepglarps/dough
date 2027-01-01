"""Picture of the phone's screen memory. python emu/core/shot.py DUMP OUT.png"""
import sys,struct
from PIL import Image
with open(sys.argv[1],'rb') as f:
    f.seek(0x30000+0x1ca4348); d=f.read(192000)
im=Image.new('RGB',(240,400)); im.putdata([((v>>11)*255//31,(v>>5&63)*255//63,(v&31)*255//31) for (v,) in struct.iter_unpack('<H',d)]); im.save(sys.argv[2]); print(len(set(d[i:i+2] for i in range(0,len(d),2))),'colours')
