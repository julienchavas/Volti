import sys,importlib,json
sys.path.insert(0,'/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools')
import render as R,pl
from PIL import Image
# usage: crop.py out.png x0 y0 x1 y1 [legal]
out=sys.argv[1]; x0,y0,x1,y1=map(float,sys.argv[2:6])
P=json.load(open('pl_legal.json')) if len(sys.argv)>6 else dict(pl.pl)
S=40; M=4
R.render(P,pl.W,pl.H,pl.HOLES,'/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools/_full.png',S=S)
im=Image.open('/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools/_full.png')
box=(int((x0+M)*S),int((pl.H-y1+M)*S),int((x1+M)*S),int((pl.H-y0+M)*S))
im.crop(box).save(out)
