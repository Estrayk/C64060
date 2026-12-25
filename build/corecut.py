"""corecut.py - takes the 6502 core apart: resolves its conditional assembly, and
gives the header (macros and constants) and its blocks, that can be in any order"""
import re
def cut(text,defs):
    V={k:v for k,v in defs.items()}; head=[]; blocks=[]; stack=[]; mac=dead=False; tail=[]
    def ev(e):
        e=re.sub(r'\$([0-9a-fA-F]+)',lambda m:str(int(m[1],16)),e.strip())
        return eval(re.sub(r'[A-Za-z_]\w*',lambda m:str(V[m[0]]),e),{})
    L=[]
    text=re.sub(r'(?m)^(\w+:)[ \t]+(if(?:eq|ne|ge|gt|nd|d|c|nc)\b.*)$',r'\1\n\t\2',text)
    for l in text.split('\n'):
        c=re.sub(r';.*','',l); s=c.split()
        if mac:
            if not dead: L.append(('m',l))
            if s and s[0]=='endm': mac=False
            continue
        live=all(stack)
        op=s[0].lower() if s and c[0] in' \t' else ''
        if op in('ifeq','ifne','ifge','ifgt','ifnd','ifd','ifc','ifnc'):
            a=c.split(None,1)[1] if len(s)>1 else ''
            if not live: stack.append(False); continue
            if op=='ifnd': stack.append(a.strip() not in V)
            elif op=='ifd': stack.append(a.strip() in V)
            else: x=ev(a); stack.append({'ifeq':x==0,'ifne':x!=0,'ifge':x>=0,'ifgt':x>0}[op])
            continue
        if op=='else': 
            if all(stack[:-1]): stack[-1]=not stack[-1]
            continue
        if op=='endif': stack.pop(); continue
        if len(s)>1 and s[1].lower()=='macro': mac=True; live and L.append(('m',l)); dead=not live; continue
        if not live: continue
        k=re.match(r'^(\w+)\s+equ\s+(.*)$',c)
        if k:
            try: V[k[1]]=ev(k[2]); L.append(('e',l)); continue
            except Exception: L.append(('q',l)); continue           # another name of a label
        if op=='section': L.append(('s',l)); continue
        L.append(('c',l))
    code=[]; cur=None; insec='code'; data=[]
    for t,l in L:
        c=re.sub(r';.*','',l).strip()
        if t in'me': head.append(l); continue
        if t=='q': tail.append(l); continue
        if t=='s': insec='data' if 'data' in l else 'code'; data.append(l) if insec=='data' else None; continue
        if insec=='data': data.append(l); continue
        if re.match(r'(xdef|xref|include)\b',c): head.append(l); continue
        if re.match(r'cnop\b',c): cur=None; continue
        if cur is None:
            if not c: continue
            cur=[]; blocks.append(cur)
        cur.append(l)
    # a block that starts with no label goes on from the one before
    B=[]
    for b in blocks:
        f=next(x for x in b if re.sub(r';.*','',x).strip())
        if re.match(r'\s+[A-Z]{3}',f): B.append(['zz%d:'%len(B)]+b)          # a macro that makes some opcodes
        elif B and not re.match(r'\w',f): B[-1]+=['	cnop	0,4']+b
        else: B.append(b)
    # the big one: a piece ends where the program can not go on
    C=[]
    for b in B:
        if not next(x for x in b if re.match(r'\w',x)).startswith('_'): C.append(b); continue
        C.append([]); end=False
        for l in b:
            c=re.sub(r';.*','',l).strip()
            if end and re.match(r'\w+:',l): C.append([])
            C[-1].append(l)
            if c and not l.strip().startswith(';'): end=bool(re.match(r'(\w+:)?\s*(rts|bra(\.\w)?|jmp)\b',c) or re.match(r'(\w+:)?\s*(DONE|NEXT|NOTTAKEN)\b',c))
    B=C
    N=[]
    for b in B:
        n=re.match(r'(\w+)',next(x for x in b if re.match(r'\w',x)))[1]; N.append((n,b))
    # a branch to another block is always long: the size does not depend on the order
    for n,b in N:
        own={m[1] for m in (re.match(r'(\w+):?',x) for x in b) if m}
        for i,x in enumerate(b): b[i]=re.sub(r'\b(b(?:ra|sr|cc|cs|eq|ne|mi|pl|gt|ge|lt|le|hi|ls|hs|lo|vc|vs))\.[bs](\s+)([A-Za-z_]\w*)',lambda m:m[0] if m[3] in own else m[1]+'.w'+m[2]+m[3],x)
    return head,N,tail,data
def join(head,blocks,tail,data,order,hot):
    """order: names of blocks, '+n' = some lines of 16 bytes; hot: these start a line of the cache"""
    T=dict(blocks); o=[x for x in order if x in T or x[0]=='+']; o+=[n for n,b in blocks if n not in o]
    out=head+['	section	code,code','	cnop	0,16']
    for n in o:
        if n[0]=='+': out.append('	dcb.b	%d,0'%int(n[1:])); continue
        out.append('	cnop	0,%d'%(16 if n in hot else 4)); out+=T[n]
    return '\n'.join(out+['	cnop	0,16']+tail+data+[''])
if __name__=='__main__':
    import sys
    h,B,t,d=cut(open(sys.argv[1]).read(),{'CPU_CMOS':0,'MEM_MODE':int(sys.argv[2]),'IDLE_SKIP':1,'UNSTABLE':0xee})
    print(len(h),len(B),len(t),len(d)); print([n for n,b in B if not n.startswith('op')]); print(sum(len(b) for n,b in B)); print('\n'.join(t[:12])); print('\n'.join(d[:8]))
