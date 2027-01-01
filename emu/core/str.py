"""Text in a dump: python str.py DUMP REGEX  (case ignored; prints address and string)"""
import re,sys
b=open(sys.argv[1],'rb').read()[0x30000:]; r=re.compile(sys.argv[2],re.I)
for m in re.finditer(rb'[\x20-\x7e\r\n\t]{5,}',b[0x6000000:]):
    s=m.group().decode()
    if r.search(s): print('%x %r'%(0x46000000+m.start(),s[:150]))
