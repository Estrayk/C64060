#!/usr/bin/env python3
"""chunks.py dir - where each function is in dir/run: name, address, size"""
import re,subprocess,sys
from layout import CORES
def nm(f): return [l.split() for l in subprocess.run(['m68k-linux-gnu-nm','-n',f],capture_output=True,text=True).stdout.splitlines() if len(l.split())==3]
D=sys.argv[1]; A={n:int(a,16) for a,t,n in nm(D+'/run') if t in 'Tt'}; ren={l.split()[1]:l.split()[0] for l in open(D+'/ren')}; out=[]
def addr(n): return A.get(n,A.get(ren.get(n,''),A.get(n[1:])))
for o in open(D+'/objs').read().split():
    b=o.split('/')[-1][:-2]
    if b=='data': continue
    size=int(subprocess.run(['m68k-linux-gnu-size',o],capture_output=True,text=True).stdout.splitlines()[1].split()[0])
    S=nm(o); off={n:int(a,16) for a,t,n in S if t in 'Tt'}; g=next((n for a,t,n in S if t=='T' and addr(n)),None)
    if not g: continue           # only a hole
    base=addr(g)-off[g]
    if b in CORES:
        src=open(o[:-2]+'.asm').read(); src=src[src.index('section	code'):]; L=[]; new=False
        for l in src.split('\n'):
            if re.match(r'\s+cnop\s+0,16',l): new=True; continue
            k=re.match(r'(\w+)(:|\b)',l)
            if new and k and '\tequ' not in l: 
                if k[1] in off: L.append(k[1])
                new=False
            if 'section' in l and 'data' in l: break
        for i,n in enumerate(L): e=off[L[i+1]] if i+1<len(L) else size; out.append((b+':'+n.replace('_%s_'%b,'_cpu6502_'),base+off[n],e-off[n]))
    elif b.startswith('part'):
        L=re.findall(r'^\t\.globl (\S+)',open(o[:-2]+'.s').read(),re.M)
        for i,n in enumerate(L): e=off[L[i+1]] if i+1<len(L) else size; out.append((n,base+off[n],e-off[n]))
    else: out.append((b,base,size))
for n,a,s in sorted(out,key=lambda x:x[1]): print(n,'%x'%a,'%x'%s)
