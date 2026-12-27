"""carts.py: makes small cartridges that try all that RGCD, GMod3 and Zaxxon can do, runs them and looks at what they left in the memory"""
import struct,subprocess,os,sys
RUN=sys.argv[1] if len(sys.argv)>1 else '/tmp/c64/run'
class A:
    def __init__(s,org): s.o=org; s.b=bytearray(); s.l={}; s.f=[]
    def pc(s): return s.o+len(s.b)
    def lab(s,n): s.l[n]=s.pc()
    def e(s,*x):
        for v in x:
            if isinstance(v,str):
                if v[0]=='>': s.f.append((len(s.b),v[1:],1)); s.b.append(0)
                else: s.f.append((len(s.b),v,2)); s.b+=b'\0\0'
            else: s.b.append(v&255)
    def w(s,op,a): s.e(op,a&255,a>>8)
    def done(s):
        for p,n,k in s.f:
            t=s.l[n]
            if k==1: s.b[p]=(t-(s.o+p+1))&255
            else: s.b[p]=t&255; s.b[p+1]=t>>8
        return bytes(s.b)
LDA=0xad; STA=0x8d
def head(a,start='go'):
    a.e(start,start,0xc3,0xc2,0xcd,0x38,0x30); a.lab('go'); a.e(0x78,0xa2,0xff,0x9a,0xd8,0xa9,0x37,0x85,1,0xa9,0x2f,0x85,0)
def crt(name,t,ex,gm,chips,sub=0):
    d=b'C64 CARTRIDGE   '+struct.pack('>IHHBBB',64,0x101,t,ex,gm,sub)+b'\0'*5+name.encode().ljust(32,b'\0')
    for b,ad,c in chips: d+=b'CHIP'+struct.pack('>IHHHH',len(c)+16,0,b,ad,len(c))+c
    f='/tmp/cart_'+name+'.crt'; open(f,'wb').write(d); return f
def run(f):
    subprocess.run(['qemu-m68k','-cpu','m68040',RUN,'../rom','demo',f,'5','/tmp/dm/ct'],env=dict(os.environ,DUMP='4',DUMPN='1',EVERY='1000',BATCH='1'),stdout=subprocess.DEVNULL,cwd=os.path.dirname(os.path.abspath(__file__)))
    return open('/tmp/dump.ram','rb').read()
def check(n,got,want): print(('ok   ' if bytes(got)==bytes(want) else 'BAD  ')+n,'' if bytes(got)==bytes(want) else bytes(got).hex()+' instead of '+bytes(want).hex())
def copyram(a,src,n):   # code to $C000
    a.e(0xa2,0); a.lab('cp'); a.e(0xbd,src); a.e(0x9d,0,0xc0,0xbd); a.f.append((len(a.b),src+'2',2)); a.b+=b'\0\0'; a.e(0x9d,0,0xc1,0xe8,0xd0,'>cp',0x4c,0,0xc0)
def withram(ramcode,org=0x8000):
    a=A(org); head(a); copyram(a,'ram',512); a.lab('ram'); a.l['ram2']=a.pc()+256; a.b+=ramcode.ljust(512,b'\xea'); return a.done()

# ---- Zaxxon
z=A(0x8000); head(z); z.e(0x4c,'main')
z.lab('sub'); z.w(LDA,0xbfff); z.w(STA,0x0803); z.e(0x60)
z.lab('main'); z.w(LDA,0x8000); z.w(LDA,0xa000); z.w(STA,0x0800); z.w(LDA,0x9000); z.w(LDA,0xa000); z.w(STA,0x0801)
z.w(LDA,0xb000); z.w(STA,0x0802)        # the program itself runs at $8000: choses 0 again, but only if it comes from the other half
z.e(0x20); z.f.append((len(z.b),'subh',2)); z.b+=b'\0\0'     # jsr sub+$1000
z.w(LDA,0xbfff); z.w(STA,0x0804); z.e(0xa2,0x10,0xbd,0xf0,0x8f); z.w(LDA,0xa000); z.w(STA,0x0805); z.w(LDA,0x9ffe); z.w(STA,0x0806)
z.lab('end'); z.e(0x4c,'end'); z.l['subh']=z.l['sub']+0x1000; zc=bytearray(z.done().ljust(4096,b'\0')); zc[0xffe]=0x77
f=crt('zaxxon',18,0,0,[(0,0x8000,bytes(zc)),(0,0xa000,b'\x10'*8192),(1,0xa000,b'\x20'*8192)]); m=run(f)
# after LDA $9000 the next opcode is at $8xxx: the fetch chooses 0 again, as in the real one
check('Zaxxon: reads and jumps',m[0x800:0x807],[0x10,0x10,0x10,0x20,0x10,0x10,0x77])

# ---- RGCD, both orders
for sub in (0,1):
    r=A(0xc000); r.e(0xa2,0); r.lab('n'); r.e(0x8e,0,0xde); r.w(LDA,0x9fff); r.e(0x9d,0,8,0xe8,0xe0,8,0xd0,'>n',0xa9,0x5a); r.w(STA,0x9ffe); r.e(0xa9,8); r.w(STA,0xde00); r.w(LDA,0x9ffe); r.w(STA,0x0808)
    r.e(0xa9,0); r.w(STA,0xde00); r.w(LDA,0x9ffe); r.w(STA,0x0809); r.lab('end'); r.e(0x4c,'end'); c=withram(r.done())
    f=crt('rgcd%d'%sub,57,0,1,[(b,0x8000,c.ljust(8190,b'\0')+bytes([0,0x30+b])) for b in range(8)],sub); m=run(f)
    check('RGCD %s'%('back to front' if sub else 'normal'),m[0x800:0x80a],[0x30+(7-b if sub else b) for b in range(8)]+[0x5a,0x5a])

# ---- GMod3
r=A(0xc000)
def bankto(b): r.e(0xa9,b&255); r.w(STA,0xde00+(b>>8))
for i,b in enumerate((0,1,64,255,256,300,511,1)): bankto(b); r.w(LDA,0x9ffe); r.w(STA,0x800+i*2); r.w(LDA,0x9fff); r.w(STA,0x801+i*2)
bankto(300); r.w(LDA,0xde00); r.w(STA,0x810); r.w(LDA,0xde08); r.w(STA,0x811)
# vectors: an IRQ goes to $000c
r.e(0xa9,0x4c,0x85,12,0xa9,'<irq'if 0 else 0,0x85,13,0xa9,0,0x85,14); irqfix=len(r.b)
r.w(LDA,0xfffe); r.w(STA,0x812); r.e(0xa9,0x20); r.w(STA,0xde08); r.w(LDA,0xfffe); r.w(STA,0x813); r.w(LDA,0xffff); r.w(STA,0x814)
r.e(0xa9,0x7f); r.w(STA,0xdc0d); r.w(LDA,0xdc0d); r.e(0xa9,0x35,0x85,1,0xa9,0x81); r.w(STA,0xdc0d); r.e(0xa9,0x20); r.w(STA,0xdc04); r.e(0xa9,3); r.w(STA,0xdc05); r.e(0xa9,0x11); r.w(STA,0xdc0e)
r.e(0x58,0xa2,0); r.lab('wt'); r.e(0xca,0xd0,'>wt'); r.e(0x88,0xd0,'>wt',0x78,0xa9,0x37,0x85,1); r.e(0xa9,0); r.w(STA,0xde08); r.w(LDA,0xfffe); r.w(STA,0x816)
# serial flash
def out(*bs):
    for b in bs: r.e(0xa9,b); r.e(0x20,'send')
def cs(on): r.e(0xa9,0 if on else 0x40); r.w(STA,0xde00)
r.e(0xa9,0x80); r.w(STA,0xde08)
def cmd(bs,n=0,to=0):
    cs(1); out(*bs)
    for i in range(n): r.e(0x20,'recv'); r.w(STA,to+i)
    cs(0)
cmd([0x9f],3,0x820); ad=300*8192+0x100
A3=lambda a:[a>>16&255,a>>8&255,a&255]
cmd([3]+A3(300*8192+8190),4,0x823); cmd([2]+A3(ad)+[1,2,3]); cmd([3]+A3(ad),3,0x827)     # not enabled: nothing
cmd([6]); cmd([5],1,0x82a); cmd([2]+A3(ad)+[0x12,0x34,0x56]); cmd([5],1,0x82b); cmd([3]+A3(ad),4,0x82c)
cmd([6]); cmd([0x20]+A3(300*8192)); cmd([3]+A3(ad),2,0x830); cmd([0x0b]+A3(300*8192+8191)+[0],1,0x832)
r.e(0xa9,0); r.w(STA,0xde08); bankto(300); r.w(LDA,0x8100); r.w(STA,0x833); r.w(LDA,0x9fff); r.w(STA,0x834)
r.lab('end'); r.e(0x4c,'end')
r.lab('irq'); r.w(LDA,0xdc0d); r.w(0xee,0x815); r.e(0x40)
r.lab('send'); r.e(0x85,2,0xa0,8); r.lab('s1'); r.e(0xa9,0,0x06,2,0x90,'>s2',0xa9,0x10); r.lab('s2'); r.w(STA,0xde00); r.e(0x09,0x20); r.w(STA,0xde00); r.e(0x29,0x10); r.w(STA,0xde00); r.e(0x88,0xd0,'>s1',0x60)
r.lab('recv'); r.e(0xa0,8); r.lab('r1'); r.w(LDA,0xde00); r.e(0x0a,0x26,2,0xa9,0x20); r.w(STA,0xde00); r.e(0xa9,0); r.w(STA,0xde00); r.e(0x88,0xd0,'>r1',0xa5,2,0x60)
code=bytearray(r.done()); i=irqfix-12+5; code[i]=r.l['irq']&255; code[i+4]=r.l['irq']>>8
assert len(code)<1500,len(code)
a=A(0x8000); head(a); a.e(0xa2,0); a.lab('c')
for k in range(6): a.e(0xbd,(0x200)&255,0x82+k,0x9d,0,0xc0+k)
a.e(0xe8,0xd0,'>c',0xa9,0); a.w(STA,0x815); a.e(0x4c,0,0xc0); first=a.done().ljust(512,b'\0')+bytes(code)
chips=[]
for b in range(512): chips.append((b,0x8000,(first if b==0 else b'\xff'*8190).ljust(8190,b'\0')[:8190]+bytes([b>>8,b&255])))
f=crt('gmod3',62,0,1,chips); m=run(f)
want=[]; [want.extend((b>>8,b&255)) for b in (0,1,64,255,256,300,511,1)]
check('GMod3: banks',m[0x800:0x812],want+[300&255,1]); check('GMod3: vectors',[m[0x812],m[0x813],m[0x814],m[0x816]],[0x48,0x0c,0,0x48]); check('GMod3: interrupts through them',[m[0x815]>5],[1])
check('GMod3: flash, its name and reading',m[0x820:0x827],[0xef,0x40,0x16,1,44,0xff,0xff]); check('GMod3: write while it is off',m[0x827:0x82a],[255]*3)
check('GMod3: write',m[0x82a:0x830],[2,0,0x12,0x34,0x56,0xff]); check('GMod3: erase 4K',m[0x830:0x833],[255,255,44]); check('GMod3: the banks see it',m[0x833:0x835],[255,44])
