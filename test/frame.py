# frame.py out.png n film...: frame n of each film, side by side, x2
import sys,numpy as np
from PIL import Image
pal=np.array([(0,0,0),(255,255,255),(136,57,50),(103,182,189),(139,63,150),(85,160,73),(64,49,141),(191,206,114),(139,84,41),(87,66,0),(184,105,98),(80,80,80),(120,120,120),(148,224,137),(120,105,196),(159,159,159)],np.uint8)
R=[]
for f in sys.argv[3:]:
    a=np.memmap(f,np.uint8,'r').reshape(-1,312,160)[int(sys.argv[2])][20:290]; p=np.empty((270,320),np.uint8); p[:,::2]=a>>4; p[:,1::2]=a&15; R.append(pal[p]); R.append(np.zeros((270,8,3),np.uint8))
im=Image.fromarray(np.hstack(R[:-1])); im.resize((im.width*3//2,im.height*3//2),0).save(sys.argv[1])
