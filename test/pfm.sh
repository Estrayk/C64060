#!/bin/sh
# pfm.sh game [skip] [n] - the profile, by modules
B=${RUN:-/tmp/c64/run}; O=${O:-/tmp/c64}
m68k-linux-gnu-nm -n $B | grep ' [tTwW] ' > /tmp/all.sym
python3 - "$O" <<'P'
import subprocess,sys
O=sys.argv[1]; A=[l.split() for l in open('/tmp/all.sym')]
addr={}; 
for a,t,n in A: addr.setdefault(n,int(a,16))
out=[]
for o in ('cpu','cpuc','cpuf','c64','cart','drive','disk','cpud','cia','vic','vicline','vicspr','sched','video','run'):
    try: L=[l.split() for l in subprocess.run(['m68k-linux-gnu-nm','-n',f'{O}/{o}.o'],capture_output=True,text=True).stdout.splitlines() if len(l.split())==3]
    except: continue
    g=[(int(x[0],16),x[2]) for x in L if x[1]=='T']
    if not g: continue
    off,n=g[0]; n=n if n in addr else n[1:]
    if n in addr: out.append((addr[n]-off,'M_'+o))
last=max(a for a,_ in out); b=addr['_bench_frame']
for a,t,n in A:
    if n=='main' or n=='_main': out.append((int(a,16),'M_main'))
z=[int(a,16) for a,t,n in A if n=='memcpy' or n=='memset']
for a,t,n in A:
    if n in('memcpy','memset'): out.append((int(a,16),n))
# libc after run
e=[int(a,16) for a,t,n in A if int(a,16)>b and n.startswith('__libc')]
if e: out.append((min(e),'M_libc'))
out.append((b,'_lynx_frame'))
open('/tmp/mod.sym','w').write(''.join('%08x T %s\n'%x for x in sorted(out)))
P
BATCH=1 TOP=16 SYM=/tmp/mod.sym SKIP=${2:-900} LIM=${3:-60} /home/claude/lynx/ext/qemusrc/build/qemu-m68k -cpu m68040 -plugin /home/claude/lynx/prof.so $B /tmp/r64 bench "$1" $((${2:-900}+${3:-60}))
