"""list.py filter... : the tests that can run now (a .prg that gives an exit code; PAL, old CIA and VIC, no other hardware)"""
import sys,os
base='/home/claude/c64/tests/testbench/'
skip=('mountcrt','mountd64','mountg64','mountp64','mounttap','vicii-ntsc','vicii-ntscold','vicii-drean','vicii-new','cia-new','sid-new','reu','geo','plus60k','plus256k','dqbb','ramcart','isepic','extrajoystick','cartridge','expect','comp','vdc','dtv','mountd','digimax')
n=0
for l in open(base+'c64-testlist.in'):
    l=l.strip()
    if not l or l[0]=='#': continue
    f=l.split(',')
    if len(f)<4 or f[2]!='exitcode' or not f[1].endswith('.prg'): continue
    if any(o.split(':')[0].startswith(skip) for o in f[4:]): continue
    p=os.path.normpath(base+f[0]+f[1])
    if len(sys.argv)>1 and not any(a in p for a in sys.argv[1:]): continue
    if os.path.exists(p): print(p,f[3])
