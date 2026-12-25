#!/usr/bin/env python3
"""align.py program map out.s - the table that align.c needs to move the fast code

A program for AmigaOS is loaded at a multiple of 8, and the lines of the cache
have 16 bytes. The table has where the program keeps addresses of the fast code
(between _hot_start and _hot_end), from the relocations of the program itself."""
import struct,sys,re
def hunks(d):
    L=lambda p:struct.unpack('>I',d[p:p+4])[0]
    assert L(0)==0x3f3; n=L(8); p=20+4*n; H=[]; h=None
    for i in range(n):
        if L(20+4*i-0)>>30==3: raise SystemExit('extended hunk size')
    while p<len(d):
        t=L(p)&0x3fffffff; p+=4
        if t in(0x3e9,0x3ea): s=L(p)*4; h=dict(t=t,at=p+4,size=s,r=[]); H.append(h); p+=4+s
        elif t==0x3eb: h=dict(t=t,at=0,size=L(p)*4,r=[]); H.append(h); p+=4
        elif t==0x3ec:
            while L(p):
                c,k=L(p),L(p+4); p+=8; h['r']+=[(L(p+4*i),k) for i in range(c)]; p+=4*c
            p+=4
        elif t in(0x3f7,0x3fc):
            W=lambda q:struct.unpack('>H',d[q:q+2])[0]
            while W(p):
                c,k=W(p),W(p+2); p+=4; h['r']+=[(W(p+2*i),k) for i in range(c)]; p+=2*c
            p+=2; p=(p+3)&~3
        elif t==0x3f0:
            while L(p): p+=4*(L(p)&0xffffff)+8
            p+=4
        elif t==0x3f1: p+=4+4*L(p)
        elif t==0x3f2: pass
        else: raise SystemExit('hunk %x at %x'%(t,p))
    return H
def table(prog,syms):
    """syms: name -> (hunk, offset)"""
    d=open(prog,'rb').read(); H=hunks(d); hh,a=syms['_hot_start']; _,b=syms['_hot_end']; th,ta=syms['_hot_table']; out=[]
    for i,h in enumerate(H):
        r=sorted(o for o,k in h['r'] if k==hh and a<=struct.unpack('>I',d[h['at']+o:h['at']+o+4])[0]<b)
        if not r: continue
        assert i in(hh,th),'relocations in hunk %d'%i
        w=[]; p=0
        for o in r:
            g=(o-p)//2; assert o%2==0
            while g>=0xffff: w.append(0xffff); g-=0xffff
            w.append(g); p=o
        # a word of 0xffff only goes on; an entry of 0 at the end cannot be, except the first
        out.append((0 if i==hh else 1, a if i==hh else ta, w))
    return out,b-a
def text(t):
    s='\t.data\n\t.balign 4\n\t.globl _hot_table\n_hot_table:\n'
    for side,off,w in t: s+='\t.long %d,%d,%d\n'%(side,off,len(w))+''.join('\t.word '+','.join(map(str,w[i:i+16]))+'\n' for i in range(0,len(w),16))+'\t.balign 4\n'
    return s+'\t.long -1\n'
def symbols(nm):
    S={}
    for l in open(nm):
        k=l.split()
        if len(k)==3: S[k[2]]=(int(k[0],16),k[1])
    return S
if __name__=='__main__':
    S=symbols(sys.argv[2]); base=min(v for v,t in S.values() if t in 'Tt'); hd=hunks(open(sys.argv[1],'rb').read())
    db=min(v for v,t in S.values() if t in 'Dd')
    t,n=table(sys.argv[1],{k:(0,S[k][0]) if k!='_hot_table' else (1,S[k][0]-int(sys.argv[4],16)) for k in('_hot_start','_hot_end','_hot_table')})
    open(sys.argv[3],'w').write(text(t)); print('fast code %d bytes, %s addresses'%(n,'+'.join(str(len(w)) for _,_,w in t)))
