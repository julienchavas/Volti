import sys,json
sys.path.insert(0,'/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools')
import render as R, pl, zoom
K=0.0254
def load(f):
    d=json.load(open(f)); H=pl.H
    T=[(l[0]*K,l[1]*K+H,l[2]*K,l[3]*K+H,l[4]*K,l[5],l[6],l[7]) for l in d['L']]
    V=[(v[0]*K,v[1]*K+H,v[2]*K,v[3]*K,v[4],v[5]) for v in d['V']]
    return T,V,d
if __name__=='__main__':
    T,V,d=load(sys.argv[1]); out=sys.argv[2]
    zones=[(0,0,31,pl.H,(35,30,28),'POWER'),(31,0,63,pl.H,(26,32,36),'DIGITAL'),(63,0,pl.W,pl.H,(24,36,30),'ANALOG')]
    if len(sys.argv)>3:
        x0,y0,x1,y1=map(float,sys.argv[3:7])
        zoom.zoom(out,x0,y0,x1,y1,S=float(sys.argv[7]) if len(sys.argv)>7 else 40,tracks=[t[:7] for t in T],vias=[(v[0],v[1],v[2],v[4]) for v in V],netlabels=False)
    else:
        R.render(pl.pl,pl.W,pl.H,pl.HOLES,out,zones=zones,S=22,tracks=[t[:7] for t in T],vias=[(v[0],v[1],v[2],v[4]) for v in V],show_rats=False,labels=False)
