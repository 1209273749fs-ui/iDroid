# SPDX-License-Identifier: GPL-3.0-or-later
# Where the time of some processes went, out of simpleperf recordings of heat_test.sh:
#   python3 -I where_time.py A5.perf.gz gpuhost,backboardd > A5.where.txt
# Without the names it lists the processes that took 1% or more. For each: its threads, the libraries, the kernel's work and the hottest 256 bytes of code.
import struct,sys,gzip,collections,bisect
d=gzip.open(sys.argv[1]).read(); u64=lambda o:struct.unpack_from('<Q',d,o)[0]
ao,al,do,dl=[u64(o) for o in(24,32,40,48)]; st=u64(ao+24)
comm={};pcomm={};tcomm=collections.defaultdict(collections.Counter);S=[];M=collections.defaultdict(list);o=do
while o<do+dl:
    t,m,s=struct.unpack_from('<IHH',d,o)
    if s==0:break
    if t==3:
        p,q=struct.unpack_from('<II',d,o+8); comm[q]=d[o+16:o+s].split(b'\0')[0].decode(errors='replace')
        if p==q: pcomm[p]=comm[q]
        # An iOS process is libikernel.so to Android, and its threads that gave themselves no name have
        # the program's.
        else: tcomm[p][comm[q]]+=1
    if t in(1,10):
        p,q,a,l,pg=struct.unpack_from('<IIQQQ',d,o+8); n=d[o+(40 if t==1 else 72):o+s].split(b'\0')[0].decode(errors='replace'); M[p].append((a,a+l,pg,n))
    if t==7:
        p,pp=struct.unpack_from('<II',d,o+8)
        if p!=pp: M[p]=M[p] or list(M[pp]); pcomm.setdefault(p,pcomm.get(pp,'?'))
    if t==9:
        q=o+8; pid=tid=ip=0;per=1
        if st&(1<<16): q+=8
        if st&1: ip=u64(q); q+=8
        if st&2: pid,tid=struct.unpack_from('<II',d,q); q+=8
        for b in(4,8,64,512):
            if st&b: q+=8
        if st&128: q+=8
        if st&256: per=u64(q); q+=8
        ch=()
        if st&32: n=u64(q); ch=struct.unpack_from('<%dQ'%n,d,q+8)
        S.append((pid,tid,ip,ch,per))
    o+=s
def vi(b,p):
    r=s=0
    while 1:
        c=b[p];p+=1;r|=(c&127)<<s;s+=7
        if c<128:return r,p
def msg(b):
    p=0
    while p<len(b):
        k,p=vi(b,p);w=k&7
        if w==0:v,p=vi(b,p)
        elif w==2:n,p=vi(b,p);v=b[p:p+n];p+=n
        elif w==1:v=0;p+=8
        else:v=0;p+=4
        yield k>>3,v
fo=do+dl; bits=[i for i in range(256) if d[72+i//8]>>(i%8)&1]; K=[];F={}
for k,b in enumerate(bits):
    if b!=129: continue
    p=u64(fo+16*k); e=p+u64(fo+16*k+8)
    while p<e:
        s=struct.unpack_from('<I',d,p)[0];p+=4; f=list(msg(d[p:p+s]));p+=s
        path=next((v for a,v in f if a==1),b'').decode(errors='replace'); L=[]
        for a,v in f:
            if a==4:
                m=dict(msg(v)); L.append((m.get(1,0),m.get(2,0),m.get(3,b'').decode(errors='replace')))
        (K if 'kallsyms' in path else F.setdefault(path,[])).extend(L)
K.sort();A=[k[0] for k in K]
def ks(a):
    i=bisect.bisect_right(A,a)-1; return K[i][2] if i>=0 else hex(a)
tot=sum(s[4] for s in S)
def program(p):
    n=pcomm.get(p,comm.get(p,''))
    if 'libikernel' in n and tcomm[p]: n=tcomm[p].most_common(1)[0][0]
    return n
prog={p:program(p) for p in {s[0] for s in S}}
if len(sys.argv)<3:  # every process that took 1% or more
    A2=collections.Counter()
    for s in S: A2[(prog[s[0]],s[0])]+=s[4]
    [print('%5.1f%% %s %d'%(100*v/tot,k[0],k[1])) for k,v in A2.most_common() if v>=tot/100]
    sys.exit()
for want in sys.argv[2].split(','):
    P=[s for s in S if want in prog[s[0]]]; n=sum(s[4] for s in P)
    if not n: print(want,'none',sorted(collections.Counter(prog.values()).items())[:60]); continue
    print('=====',want,'%.1f%% of all'%(100*n/tot))
    T=collections.Counter();D=collections.Counter();U=collections.Counter();KK=collections.Counter()
    for pid,tid,ip,ch,per in P:
        T[comm.get(tid,tid)]+=per
        if ip>>48:
            D['[kernel]']+=per; st=[ks(a) for a in ch if a>>48==0xffff and a<0xfffffffffffff000]
            KK[' < '.join([x for x in st if not x.startswith(('el0','invoke','do_el0','__arm64','el0t'))][-2:])]+=per
            continue
        for a,b,pg,nm in M[pid]+M.get(4294967295,[]):
            if a<=ip<b: break
        else: nm='?';a=pg=0
        D[nm.split('/')[-1]]+=per; U[(nm.split('/')[-1],(ip-a+pg)&~0xff if nm!='?' else ip&~0xfff)]+=per
    for t,c in(('threads',T),('dso',D),('kernel',KK),('user 256 B',U)): print('--',t); [print('  %5.1f%% %s'%(100*v/n,(k if isinstance(k,str) else k[0]+' '+hex(k[1]) if isinstance(k,tuple) else k))) for k,v in c.most_common(16)]
