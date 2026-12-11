import sys,importlib
sys.path.insert(0,'/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools')
import render as R,pl
importlib.reload(pl)
from render import *
zones=[(0,0,31,pl.H,(35,30,28),'POWER'),(31,0,63,pl.H,(26,32,36),'DIGITAL'),(63,0,pl.W,pl.H,(24,36,30),'ANALOG')]
only=sys.argv[2:] if len(sys.argv)>2 else None
P={k:v for k,v in pl.pl.items()}
R.render(P,pl.W,pl.H,pl.HOLES,sys.argv[1],zones=zones,S=22)
o=overlaps(P,0.2,pl.W,pl.H,pl.HOLES)
print('issues:',o)
print('ratlen/crossings',ratlen(P))
