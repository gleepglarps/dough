"""python sound.py IN.pcm OUT.wav : turns a -pcm recording into a WAV, with the silences between sounds kept, and says what is in it."""
import struct,sys,wave,array
d=open(sys.argv[1],'rb').read(); p=0; blocks=[]
while p+16<=len(d):
    t,n,ch,hz=struct.unpack_from('<4I',d,p); p+=16; a=array.array('h'); a.frombytes(d[p:p+2*n*ch]); p+=2*n*ch; blocks.append((t,n,ch,hz,a))
if not blocks: sys.exit('no sound')
R=44100; t0=blocks[0][0]; out=array.array('h'); loud=0
for t,n,ch,hz,a in blocks:
    at=int((t-t0)*R/1e6)*2
    if at>len(out)+R//25*2: out.extend([0]*(at-len(out)))
    for i in range(n*R//hz):
        j=i*hz//R; out.append(a[j*ch]); out.append(a[j*ch+ch-1])
    loud=max(loud,max(a),-min(a))
w=wave.open(sys.argv[2],'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(R); w.writeframes(out.tobytes()); w.close()
print('%d buffers, %.2f s, %s, loudest %d of 32767, buffer %s frames'%(len(blocks),len(out)/2/R,sorted({(b[3],b[2]) for b in blocks}),loud,sorted({b[1] for b in blocks})))
