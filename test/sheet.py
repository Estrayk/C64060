# sheet.py: the pictures of games.sh on sheets, five per game
from PIL import Image,ImageDraw; import os
pal=[(0,0,0),(255,255,255),(136,57,50),(103,182,189),(139,63,150),(85,160,73),(64,49,141),(191,206,114),(139,84,41),(87,66,0),(184,105,98),(80,80,80),(120,120,120),(148,224,137),(120,105,196),(159,159,159)]
L=[]
for k in (1,0): 
    for i,n in enumerate(open('/tmp/c64/games%d.txt'%k)): L.append((os.path.basename(n.strip()),k,i+1))
L.sort()
for p in range(0,len(L),10):
    W=Image.new('RGB',(5*204,10*140))
    for y,(n,k,i) in enumerate(L[p:p+10]):
        for s in range(5):
            f='/tmp/c64/g/%d/%02d_%d.pgm'%(k,i,s+1)
            if os.path.exists(f):
                im=Image.open(f).convert('L'); im.putpalette(sum(map(list,pal),[])+[0]*720) if im.mode=='P' else None
                q=Image.frombytes('P',im.size,im.tobytes()); q.putpalette(sum(map(list,pal),[])+[0]*720)
                W.paste(q.convert('RGB').crop((76,30,452,290)).resize((200,136)),(s*204,y*140))
        ImageDraw.Draw(W).text((2,y*140+122),n,fill=(255,255,0))
    W.save('/tmp/c64/sheet%d.png'%(p//10))
