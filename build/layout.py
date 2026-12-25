#!/usr/bin/env python3
"""layout.py amiga|elf outdir [order] - builds the emulator a function at a time

The instruction cache of the 68060 has 8K, and what a function costs depends on
where the others are: two that work together must not be in the same place of
the cache. This compiles the C to assembler, takes it apart in functions, and
puts them, with the modules in assembler, in the order of order.txt, that
place.py finds with the traces of some games. The code is the same for the
Amiga and for the tests in qemu."""
import re,subprocess,sys,os
from corecut import cut,join
HERE=os.path.dirname(os.path.abspath(__file__)); SRC=HERE+'/../src'
TC=os.environ.get('TOOLCHAIN','/home/claude/amiga/bin')
CMODS=['c64','cia','vic','cart','disk','drive']
def sh(c):
    r=subprocess.run(c,shell=True,capture_output=True,text=True)
    if r.returncode: print(c[:300]); print((r.stdout+r.stderr)[-3000:]); sys.exit(1)
def pieces(out):
    """-> [(name, text, is it code)], data"""
    P=[]; data=[]
    for mi,m in enumerate(CMODS):
        sh(f'{TC}/m68k-amigaos-gcc -m68060 -msoft-float -mcrt=nix20 -O2 -fno-strict-aliasing -fomit-frame-pointer -w -S -o {out}/{m}.s {SRC}/{m}.c')
        t=open(f'{out}/{m}.s').read()
        glob=set(re.findall(r'\.globl\s+(\S+)',t)); defs=set(re.findall(r'^(_[\w.]+):',t,re.M))|set(re.findall(r'\.lcomm\s+(_[\w.]+)',t))
        ren={d:f'_{m}__{d[1:].replace(".","_")}' for d in defs-glob}
        t=re.sub(r'(?<![\w.$])LC(\d+)\b',lambda k:f'_{m}_LC{k[1]}',t); t=re.sub(r'(?<![\w.$])L(\d+)\b',lambda k:f'L{mi}x{k[1]}',t)
        t=re.sub(r'(?<![\w.$])_[A-Za-z][\w.]*(?![\w.])',lambda k:ren.get(k[0],k[0]),t)
        t=re.sub(r'\bj(?:bsr|sr)\s+(_\w+)\s*$',r'jsr \1.l',t,flags=re.M); t=re.sub(r'\b(?:jbra|jra|jmp)\s+(_\w+)\s*$',r'jmp \1.l',t,flags=re.M)      # the same size at any distance
        sec='text'; cur=None
        for l in t.split('\n'):
            s=l.strip()
            if not s or s.startswith('#') or s.startswith('.globl') or s.startswith('.align') or s.startswith('.even'): 
                if s=='#APP' or s=='#NO_APP': pass
                continue
            if s in('.text','.data','.bss'): sec=s[1:]; cur=None if sec!='text' else cur; continue
            k=re.match(r'\.lcomm\s+(\S+),(\d+)',s)
            if k: data.append(f'\t.bss\n\t.balign 4\n\t.globl {k[1]}\n{k[1]}:\t.skip {k[2]}'); continue
            k=re.match(r'\.comm\s+(\S+),(\d+)',s)
            if k: data.append(f'\t.bss\n\t.balign 4\n\t.globl {k[1]}\n{k[1]}:\t.skip {k[2]}'); continue
            k=re.match(r'(_[\w.]+):',s)
            if sec!='text':
                if k: data.append(f'\t.{sec}\n\t.balign 4\n\t.globl {k[1]}')
                data.append(l); continue
            if k: cur=[k[1],[f'\t.globl {k[1]}']]; P.append(cur)
            cur[1].append(l)
    R=[]
    for n,L in P:
        code=any(re.match(r'\s+[a-z]',x) for x in L[1:])
        R.append((n,'\n'.join(L)+'\n',code))
    return R,'\n'.join(data)+'\n'
CORES={'cpu':(3,0),'cpuc':(3,1),'cpuf':(3,2),'cpud':(4,0)}
def asm(kind,out,order,trace):
    V='vasmm68k_mot -I%s -m68060 -%s -quiet'%(SRC,'Fhunk' if kind=='amiga' else 'Felf'); N=[]
    c='-DCPU_CMOS=0 -DIDLE_SKIP=1 -DUNSTABLE=\\$ee'
    sh(f'cd {SRC} && python3 vicline.py')
    for n,(mode,cart) in CORES.items():
        h,B,t,d=cut(open(SRC+'/cpu6502_060.asm').read(),{'CPU_CMOS':0,'MEM_MODE':mode,'CART':cart,'IDLE_SKIP':1,'UNSTABLE':0xee})
        o=[]; k=False
        for x in order:         # its blocks, and the holes between them
            if x[0]=='+': o.append(x) if k else None
            else:
                k=x.startswith(n+':')
                if k: o.append(x.split(':')[1])
        while o and o[-1][0]=='+': o.pop()
        hot={x for x,b in B}
        x=join(h,B,t,d,o,hot)
        if n!='cpu': x=x.replace('_cpu6502_','_%s_'%n)
        open(f'{out}/{n}.asm','w').write(x); D=f'-DCPU_CMOS=0 -DIDLE_SKIP=1 -DUNSTABLE=\\$ee -DMEM_MODE={mode} -DCART={cart}'
        sh(f'bash {SRC}/../test/fixb.sh {out}/{n}.asm {D}; {V} {D} -o {out}/{n}.o {out}/{n}.asm'); N.append(n)
    for n in('sched','vicfast','vicline','vicspr','video','vlut'): sh(f'grep -vx "[[:space:]]end[[:space:]]*" {SRC}/{n}.asm > {out}/{n}.asm; printf "\\n\\tsection\\tcode,code\\n" >> {out}/{n}.asm; printf "\\n\\tcnop\\t0,16\\n" >> {out}/{n}.asm; {V} -o {out}/{n}.o {out}/{n}.asm'); N.append(n)
    return N
def build(kind,out,order=None,trace=0):
    """objects in out/objs, in their order; and the list of the names"""
    os.makedirs(out,exist_ok=True); P,data=pieces(out); A=asm(kind,out,order or [],trace); T={n:t for n,t,c in P}
    names=[n for n,t,c in P if c]+A; const=[n for n,t,c in P if not c]
    # the holes inside of a core are already there
    q=[]; inside=False; L=order or []
    for i,x in enumerate(L):
        if ':' in x:
            m=x.split(':')[0]
            if m not in q: q.append(m)
        elif x[0]=='+':
            nx=next((y for y in L[i+1:] if y[0]!='+'),''); pv=next((y for y in reversed(L[:i]) if y[0]!='+'),'')
            if not(':' in nx and ':' in pv and nx.split(':')[0]==pv.split(':')[0]): q.append(x)
        elif x in names: q.append(x)
    o=q+[n for n in names if n not in q]
    AS=(TC+'/m68k-amigaos-as' if kind=='amiga' else 'm68k-linux-gnu-as --register-prefix-optional')+' -m68060'
    objs=[]; part=[]
    def flush():
        if not part: return
        f=f'{out}/part{len(objs)}'; open(f+'.s','w').write('\t.text\n'+''.join(part)+'\t.balign 16\n'); sh(f'{AS} -o {f}.o {f}.s'); objs.append(f+'.o'); part.clear()
    for n in o:
        if n[0]=='+': part.append('\t.skip %d\n'%int(n[1:])); continue
        if n in T: part.append('\t.balign 16\n'+T[n])
        else: flush(); objs.append(f'{out}/{n}.o')
    flush()
    open(f'{out}/data.s','w').write('\t.text\n'+''.join('\t.balign 4\n'+T[n] for n in const)+data); sh(f'{AS} -o {out}/data.o {out}/data.s'); objs.append(f'{out}/data.o')
    oc='m68k-linux-gnu-objcopy' if kind=='elf' else TC+'/m68k-amigaos-objcopy'
    for n in A: sh(f'{oc} --rename-section code=.text --rename-section CODE=.text --rename-section data=.data {out}/{n}.o')
    if kind=='amiga':
        for n,t in('hot0','_hot_start:\n'),('hot1','_hot_end:\n\t.skip 16\n'): open(f'{out}/{n}.s','w').write('\t.text\n\t.globl %s\n'%t.split(':')[0]+t); sh(f'{AS} -o {out}/{n}.o {out}/{n}.s')
        objs=[f'{out}/hot0.o']+objs[:-1]+[f'{out}/hot1.o',objs[-1]]
    open(f'{out}/objs','w').write(' '.join(objs)); return o
if __name__=='__main__':
    f=sys.argv[3] if len(sys.argv)>3 else HERE+'/order.txt'
    build(sys.argv[1],sys.argv[2],open(f).read().split() if os.path.exists(f) else None,int(os.environ.get('TRACE','0')))
