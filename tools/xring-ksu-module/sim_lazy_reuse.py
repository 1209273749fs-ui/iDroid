# SPDX-License-Identifier: GPL-3.0-or-later
# lazy.rs's policy against an app-open animation: targets that grow a little each frame.
import random
M=1<<20; CAP=384*M; N=256
def step(b): return -(-b//65536)*65536
def cls(k):
    def f(b):
        b=step(b)
        if b<M: return b
        o=1<<(b.bit_length()-1); s=o//k
        return -(-b//s)*s
    return f
def frame(i,n,rng):
    t=i/(n-1); t=1-(1-t)**2          # eased 0..1
    al=lambda v:int(-(-v//32)*32)
    w,h=al(474+t*1830),al(474+t*2380)
    r=[(2007*2853*4)]*3+[w*h*4]*2+[al(w/2)*al(h/2)*8]*2+[al(w/4)*al(h/4)*8]*2
    r+=[al(w*1.75)*al(h*1.32)*4]
    r+=[rng.choice([4096,65536,262144,900000]) for _ in range(6)]
    return r
def run(size,fit,delay=3,opens=12):
    rng=random.Random(1); kept=[]; miss=mb=hit=0; live=[]; peak=0
    for o in range(opens):
        fr=[frame(i,45,rng) for i in range(45)]; fr+=[[2007*2853*4]*3]*60
        fr+=[frame(44-i,45,rng) for i in range(45)]
        for f in fr:
            got=[]
            for b in f:
                L=size(b); c=[x for x in kept if L<=x<=L*fit]
                if c: x=min(c); kept.remove(x); hit+=1
                else: x=L; miss+=1; mb+=L
                got.append(x)
            live.append(got); peak=max(peak,sum(map(sum,live))+sum(kept))
            if len(live)>delay:
                for x in live.pop(0):
                    kept.append(x)
                    while sum(kept)>CAP or len(kept)>N: kept.pop(0)
    return miss/opens, mb/opens/M, 100*hit/(hit+miss), peak/M
for d in (2,3,4):
    for n,s,f in (("now",step,1.5),("fit 2x only",step,2),("4 classes",cls(4),1.5),("8 classes",cls(8),1.5),("8 classes, fit 2x",cls(8),2)):
        print("in flight",d,f"{n:18s} miss/open %.0f  MiB/open %.0f  hit %.0f%%  peak MiB %.0f"%run(s,f,d))
