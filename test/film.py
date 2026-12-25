# film.py A B: lines that are not the same in each frame of two films
import sys,numpy as np
a,b=[np.fromfile(f,np.uint8).reshape(-1,312,160) for f in sys.argv[1:3]]
d=(a!=b).any(2); n=d.sum(1); print(len(a),'frames,',(n>0).sum(),'not the same')
k=0
for i in np.where(n>0)[0][:40]: l=np.where(d[i])[0]; print(i,n[i],l[:14])
c=d.sum(0); print('lines',[(int(i),int(c[i])) for i in np.argsort(-c)[:20] if c[i]])
