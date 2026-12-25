import sys
n=sys.argv[1]; d=open('/tmp/c64/d'+n,'rb').read()[0x2000:]; r=open('/home/claude/c64/tests/interrupts/irqdma/dumps/%s.dump'%n,'rb').read()[2:]
lim=int(sys.argv[2]) if len(sys.argv)>2 else 32768
bad=[i for i in range(0,lim) if d[i]!=r[i]]
print(n,'different',len(bad),'of',lim)
g={}
for i in bad: g.setdefault(i>>8,[]).append(i&255)
for k in list(g)[:6]: print('d015 block %02x:'%k,len(g[k]),' '.join('%02x:%02x/%02x'%(j,d[k*256+j],r[k*256+j]) for j in g[k][:14]))
