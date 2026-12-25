# gcmp.py A B: the pictures of two runs of games.sh, the 384 x 272 that can be seen
import sys,glob,os
import numpy as np
A,B=sys.argv[1:3]; same=0; n=0
names={(k,i+1):os.path.basename(l.strip()) for k in (0,1) for i,l in enumerate(open('/tmp/c64/games%d.txt'%k))}
for f in sorted(glob.glob(A+'/?/*.pgm')):
    g=f.replace(A,B); n+=1
    a,b=[np.frombuffer(open(x,'rb').read()[-312*504:],np.uint8).reshape(312,504)[16:288,68:452] for x in (f,g)]
    d=(a!=b); c=int(d.sum())
    if c==0: same+=1
    else:
        y,x=np.where(d); k,r=f.split('/')[-2:]; print(names[int(k),int(r[:2])],r[3],'differ',c,'x',x.min(),x.max(),'y',y.min()+16,y.max()+16)
print(same,'of',n,'the same')
