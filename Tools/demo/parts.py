"""Builds slow drop-A guitar parts from single clean notes: parts.py NOTES_DIR OUT_DIR

Notes: git clone --depth 1 https://github.com/sfzinstruments/karoryfer.emilyguitar  (CC0), folder notes/
"""
import os, sys, wave
import numpy as np
from scipy.interpolate import interp1d
S=44100; N=sys.argv[1].rstrip('/')+'/'; os.makedirs(sys.argv[2],exist_ok=True); os.chdir(sys.argv[2]) if os.path.isabs(N) else sys.exit('NOTES_DIR must be absolute')
def rd(f):
    w=wave.open(f); b=np.frombuffer(w.readframes(w.getnframes()),np.uint8).reshape(-1,3).astype(np.int32)
    return ((b[:,0]|b[:,1]<<8|b[:,2]<<16)<<8>>8)/2**23
src={37:'db2',40:'e2',42:'gb2',45:'a2',48:'c3',51:'eb3',54:'gb3',57:'a3',60:'c4',63:'eb4',66:'gb4',69:'a4'}
cache={}
def note(m,v='f',rr=1):
    k=(m,v,rr)
    if k not in cache:
        b=min(src,key=lambda s:abs(s-m)); x=rd(f'{N}{src[b]}_{v}_rr{rr}.wav'); r=2**((m-b)/12)
        t=np.arange(0,len(x)-2,r); y=interp1d(np.arange(len(x)),x,kind='cubic')(t)
        f=int(.25*S); y[-f:]*=np.linspace(1,0,f)**2; cache[k]=y
    return cache[k]
class Part:
    def __init__(s,sec): s.x=np.zeros(int(sec*S)); s.c=0
    def play(s,t,ms,v='f',dur=None,strum=.014,g=1.):
        for i,m in enumerate(ms):
            s.c+=1; y=note(m,v,1+s.c%3).copy()
            if dur: n=min(len(y),int(dur*S)); y=y[:n]; f=min(n,int(.05*S)); y[-f:]*=np.linspace(1,0,f)
            a=int((t+i*strum)*S); n=min(len(y),len(s.x)-a)
            if n>0: s.x[a:a+n]+=y[:n]*g
    def save(s,name):
        x=s.x*(.5/np.abs(s.x).max()); w=wave.open(name,'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(S); w.writeframes((x*32767).astype('<i2').tobytes()); w.close()
P=lambda r:[r,r+7,r+12]
# tuned to A: low A1 power chords
A,C,Bb,G,D,E=33,36,34,31,38,40
def riff(sec):
    p=Part(sec); b=60/54  # 54 bpm
    for bar in range(int(sec/(b*8))+1):
        t=bar*b*8
        p.play(t,P(A),dur=b*2.9); p.play(t+b*3,P(C),dur=b*.95); p.play(t+b*4,P(Bb),dur=b*2.4); p.play(t+b*6.5,P(A),'mf',dur=b*.45); p.play(t+b*7,P(C if bar%2 else G+0 if G>=33 else D),dur=b*.95)
    return p
riff(18).save('riff.wav')
p=Part(32)   # rare chords, long gaps
for t,r in ((0.3,A),(8.3,D),(16.3,C),(24.3,A)): p.play(t,P(r))
p.save('chords.wav')
p=Part(40)   # one chord, then a sparse line on top
p.play(.3,[A,A+7,A+12,A+19])
for t,m in ((8,57),(10.5,60),(12,59),(14.5,52),(18,57),(20.5,64),(22,60),(24.5,55),(27,57)): p.play(t,[m],'mf')
p.save('melody.wav')
p=Part(36)
p.play(.3,P(A)); p.play(6,P(Bb)); p.play(12,[45],'mf'); p.play(15,[46],'mf'); p.play(18,P(A)); p.play(23,[52],'mf')
p.save('sparse.wav')
p=Part(48); r=riff(18); p.x[:len(r.x)]=r.x*1.; p.x[int(17.78*S):]=0; p.play(17.8,P(A)); 
for t,m in ((27,57),(30,60),(33,58),(36,57)): p.play(t,[m],'mf')
p.save('full.wav')
