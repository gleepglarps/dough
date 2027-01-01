"""Picture of a live phone: python emu/core/liveshot.py PORT OUT.png"""
import sys,urllib.request as u
from PIL import Image
d=u.urlopen('http://127.0.0.1:%s/frame?n=-1'%sys.argv[1]).read(); im=Image.new('RGB',(240,400))
im.putdata([((v>>11)*255//31,(v>>5&63)*255//63,(v&31)*255//31) for v in memoryview(d).cast('H')]); im.save(sys.argv[2])
