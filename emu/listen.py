"""Test of a live phone's sound: python emu/listen.py PORT SECONDS OUT.wav [commands at 0.5 s, e.g. "k 27 1" "k 27 0"]"""
import sys,time,threading,urllib.request as u,wave
B='http://127.0.0.1:'+sys.argv[1]; end=time.time()+float(sys.argv[2]); d=b''; p=-1; gaps=0; first=last=None
def go():
    time.sleep(.5)
    for c in sys.argv[4:]:
        if c.startswith('wait'): time.sleep(float(c[4:])); continue
        u.urlopen(u.Request(B+'/in',c.encode(),{'X-Phone':'1'})); time.sleep(.1)
threading.Thread(target=go,daemon=True).start()
while time.time()<end:
    r=u.urlopen(B+'/sound?p=%d'%p); x=r.read(); p=int(r.headers['X-P']); t=time.time()
    if x: first=first or t; gaps=max(gaps,t-last if last else 0); last=t; d+=x
r=u.urlopen(B+'/frame?n=-1'); print('speed',r.headers['X-Speed'],'phone time',r.headers['X-T'])
if d:
    w=wave.open(sys.argv[3],'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(44100); w.writeframes(d); w.close()
    print('%.2f s of sound arrived in %.2f s, longest wait %.2f s'%(len(d)/176400,last-first,gaps))
else: print('silence')
