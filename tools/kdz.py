"""Unpack an old LG .kdz: RC4 (key = MD5 of a password looked up from the file size) around a CAB archive.  kdz.py FILE.kdz OUTDIR
The password table is from michaelwright235/kdz_decrypt_encrypt, MIT, Copyright (c) 2022 Michael Wright; see LICENSE-kdz_decrypt_encrypt.txt."""
import hashlib,os,shutil,subprocess,sys
from Crypto.Cipher import ARC4
TABLE='JS16bglqyz CLU150ejnk AEIPRW037c 47afilmpwx BFH6cgkrvz DGKMNOZ28k CJQTX49eno A03780ckwx 8ioqrtvwxy LGCNSkang0 dy8913ksh7 KLNPQSVY03 b2PXfFSHv3'.split()
def unpack(kdz,out):
    n=str(os.path.getsize(kdz)); key=''.join(TABLE[len(n)-1-i][int(c)] for i,c in enumerate(n)) if len(n)<=len(TABLE) else ''
    c=ARC4.new(hashlib.md5(key.encode()).digest()); d=c.decrypt(open(kdz,'rb').read())
    if d[:4]!=b'MSCF': sys.exit(kdz+' is not a KDZ of this type (after decryption it is not a CAB archive).')
    os.makedirs(out,exist_ok=True); cab=os.path.join(out,'package.cab'); open(cab,'wb').write(d)
    win=os.path.join(os.environ.get('SystemRoot','C:/Windows'),'System32','tar.exe')
    tries=[[win,'-xf',cab,'-C',out]] if os.name=='nt' else []
    tries+=[['bsdtar','-xf',cab,'-C',out],['cabextract','-q','-d',out,cab],['7z','x','-y','-o'+out,cab]]+([['tar','-xf',cab,'-C',out]] if sys.platform=='darwin' else [])
    for t in tries:
        if (shutil.which(t[0]) or os.path.exists(t[0])) and subprocess.run(t,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL).returncode==0: os.remove(cab); return
    sys.exit('Could not open the CAB archive. Install cabextract, 7-Zip or bsdtar (libarchive-tools) and try again.')
if __name__=='__main__': unpack(*sys.argv[1:3])
