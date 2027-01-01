"""Text messages as they go over the air (GSM 03.40 and 03.38): deliver() makes an arriving one, submit() reads one the phone sends."""
import time
G="@£$¥èéùìòÇ\nØø\rÅåΔ_ΦΓΛΩΠΨΣΘΞ\x1bÆæßÉ !\"#¤%&'()*+,-./0123456789:;<=>?¡ABCDEFGHIJKLMNOPQRSTUVWXYZÄÖÑÜ§¿abcdefghijklmnopqrstuvwxyzäöñüà"
X={'^':20,'{':40,'}':41,'\\':47,'[':60,'~':61,']':62,'|':64,'€':101}; Y={v:k for k,v in X.items()}
def seven(t):   # the 7-bit alphabet, or None if the text needs more
    o=[]
    for c in t:
        if c in G and c!='\x1b': o.append(G.index(c))
        elif c in X: o+=[27,X[c]]
        else: return None
    return o
def pack(v,skip=0):
    n=0
    for i,x in enumerate(v): n|=x<<(7*i+skip)
    return n.to_bytes((7*len(v)+skip+7)//8,'little')
def unpack(b,n,skip=0):
    v=int.from_bytes(b,'little')>>skip; o='';e=0
    for i in range(n):
        x=v>>7*i&127
        if e: o+=Y.get(x,''); e=0
        elif x==27: e=1
        else: o+=G[x]
    return o
def address(n):
    if n.lstrip('+').isdigit():
        d=n.lstrip('+'); p=d+'F'*(len(d)&1); return bytes([len(d),0x91 if n[0]=='+' else 0x81])+bytes(int(p[i+1]+p[i],16) for i in range(0,len(p),2))
    b=pack((seven(n) or seven('Unknown'))[:11]); return bytes([2*len(b),0xD0])+b   # a name instead of a number
def deliver(frm,text,ref=1):   # one or more messages, each as hex
    v=seven(text); now=time.localtime(); q=int(-(time.altzone if now.tm_isdst>0 and time.daylight else time.timezone)/900)
    ts=bytes((x%10)<<4|x//10 for x in (now.tm_year%100,now.tm_mon,now.tm_mday,now.tm_hour,now.tm_min,now.tm_sec,abs(q))); ts=ts[:6]+bytes([ts[6]|(8 if q<0 else 0)])
    if v is not None: parts=[v] if len(v)<=160 else []
    else: u=text.encode('utf-16be'); parts=[u] if len(u)<=140 else []
    if not parts:
        s,k=(v,153) if v is not None else (u,134); i=0
        while i<len(s):
            j=min(len(s),i+k)
            if j<len(s) and (s[j-1]==27 if v is not None else 0xD8<=s[j-2]<0xDC): j-=1 if v is not None else 2   # never through the middle of a character
            parts.append(s[i:j]); i=j
    out=[]
    for i,p in enumerate(parts[:255]):
        m=len(parts)>1; h=bytes([5,0,3,ref&255,len(parts),i+1]) if m else b''
        body=bytes([len(p)+(7 if m else 0)])+h+pack(p,1 if m else 0) if v is not None else bytes([len(p)+len(h)])+h+p
        out.append((bytes.fromhex('0491000100')[:1]+bytes.fromhex('91000100')+bytes([0x44 if m else 4])+address(frm)+bytes([0,0 if v is not None else 8])+ts+body).hex())
    return out
def submit(hx):   # -> number, text, (reference, parts, this one) or None
    b=bytes.fromhex(hx); b=b[1+b[0]:]; f=b[0]; n=b[2]; k=(n+1)//2; num=''.join('%x%x'%(x&15,x>>4) for x in b[4:4+k])[:n]; num=('+' if b[3]&0x70==0x10 else '')+num.replace('a','*').replace('b','#')
    i=4+k; dcs=b[i+1]; i+=2+{0:0,2:1,1:7,3:7}[f>>3&3]; n=b[i]; d=b[i+1:]; h=0; part=None
    if f&0x40:
        h=d[0]+1; u=d[1:h]; j=0
        while j+1<len(u):
            if u[j]==0: part=(u[j+2],u[j+3],u[j+4])
            elif u[j]==8: part=(u[j+2]<<8|u[j+3],u[j+4],u[j+5])
            j+=2+u[j+1]
    if dcs&0x0C==8: return num,d[h:n].decode('utf-16be','replace'),part
    if dcs&0x0C==4: return num,d[h:n].decode('latin-1'),part
    s=(h*8+6)//7; return num,unpack(d,n-s,s*7),part
if __name__=='__main__':   # a check of both directions
    for t in ('Hello from Dough!','Cześć, zażółć gęślą jaźń','x'*400,'[€] {ok}','ż'*150,'e'*152+'€'*9):
        g=''
        for h in deliver('+48600100200',t):
            b=bytes.fromhex(h); c=1+b[0]; a=c+3+(b[c+1]+1)//2+2; sub=b[:c]+bytes([b[c]&0x40|1,0])+b[c+1:a]+b[a+7:]; n,x,p=submit(sub.hex()); assert n=='+48600100200',n; g+=x
        assert g==t,(g,t)
    print('messages: ok')
