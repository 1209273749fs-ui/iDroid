import re,sys
base=sys.argv[1]; d=base+'/v2.2.4/'; s=base+'/v224side/'
rd=lambda f:open(f,encoding='utf-8',errors='replace').read().split('\n')
logs={'AB':rd(s+'ikernel.AB.log'),'C':rd(s+'ikernel.C.log')}
marks=[l.split(' ',2) for l in rd(s+'marks') if l.strip()]
for m in marks: print(*m)
keep=re.compile(r'frames: |pictures come late|touch: ')
def summ(lines):
    c=t=l=m=g=0
    for x in lines:
        if '); ' in x:
            for w in x.split('); ',1)[1].replace('<','').split():
                a=w.split('+')
                if len(a)!=2: continue
                try: i,h=int(a[0]),int(a[1])
                except: continue
                c+=1;t+=h;l+=h>17;m=max(m,h);g+=25<i<300
    return c,l,(t/c if c else 0),m,g
for k,(n,tm,txt) in enumerate(marks):
    g=txt.split('：')[0]
    if g not in('A1','B1','A2','B2','C1','C2'): continue
    log=logs['C' if g[0]=='C' else 'AB']; mid=int(open(d+g+'.mid').read()); end=int(marks[k+1][0])
    for nm,a,b in(('cc',int(n),mid),('nc',mid,end)):
        L=[x for x in log[a:b] if keep.search(x)]
        open(f'{base}/{g}.{nm}.log','w',encoding='utf-8',newline='\n').write('\n'.join(L)+'\n')
        c,l,av,m,gp=summ(L); late=sum('pictures come late' in x for x in L); th=sum('touch: down' in x for x in L)
        print(f'{g} {nm}：{c} 张，亮得晚（超过 17 毫秒）{l} 张，平均 {av:.1f} 毫秒，最晚 {m}；和上一张隔 25～300 毫秒 {gp} 次；come late {late} 行，触摸 {th}')
    cl=[x.split() for x in open(d+g+'.clocks')][1:]; v=[int(x[1]) for x in cl if len(x)>1]; print(f'{g}：显卡平均 {sum(v)/len(v):.0f} MHz，全速占 {sum(x>=1400 for x in v)*100/len(v):.0f}%')
print('\n'.join(x for x in logs['C'] if 'pictures come late' in x)[:1500]); print('held'); print('\n'.join(x for x in logs['C'] if 'held as' in x or 'motion sensor' in x))