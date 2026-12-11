import sys,json,math
sys.path.insert(0,'/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools')
from geom import *
def legalize(pl,W,H,holes,fixed=(),gap=0.25,iters=400,hole_r=3.4,edge=0.3):
    pl={k:list(v) for k,v in pl.items()}
    area=lambda k:(lambda c:(c[2]-c[0])*(c[3]-c[1]))(P[k]['court'])
    for it in range(iters):
        moved=False
        ks=list(pl); C={k:court_abs(k,{k:pl[k]}) for k in ks}
        for i,a in enumerate(ks):
            A=C[a]
            # edges
            if a not in fixed:
                dx=dy=0
                if A[0]<edge: dx=edge-A[0]
                if A[2]>W-edge: dx=(W-edge)-A[2]
                if A[1]<edge: dy=edge-A[1]
                if A[3]>H-edge: dy=(H-edge)-A[3]
                for hx,hy in holes:
                    ddx=max(A[0]-hx,0,hx-A[2]); ddy=max(A[1]-hy,0,hy-A[3])
                    if ddx*ddx+ddy*ddy<hole_r**2:
                        # push away along the larger axis
                        cx=(A[0]+A[2])/2; cy=(A[1]+A[3])/2
                        if abs(cx-hx)>abs(cy-hy): dx+= (hole_r-ddx+0.05)*(1 if cx>hx else -1)
                        else: dy+= (hole_r-ddy+0.05)*(1 if cy>hy else -1)
                if dx or dy:
                    pl[a][0]+=dx; pl[a][1]+=dy; moved=True; C[a]=court_abs(a,{a:pl[a]}); A=C[a]
            for b in ks[i+1:]:
                B=C[b]
                ox=min(A[2],B[2])-max(A[0],B[0])+gap; oy=min(A[3],B[3])-max(A[1],B[1])+gap
                if ox>0 and oy>0:
                    # choose who moves: the smaller non-fixed
                    cand=[k for k in (a,b) if k not in fixed]
                    if not cand: continue
                    m=min(cand,key=area); o=b if m==a else a
                    M=C[m]; O=C[o]
                    mcx=(M[0]+M[2])/2; mcy=(M[1]+M[3])/2; ocx=(O[0]+O[2])/2; ocy=(O[1]+O[3])/2
                    if ox<oy: pl[m][0]+= (ox+0.01)*(1 if mcx>=ocx else -1)
                    else: pl[m][1]+= (oy+0.01)*(1 if mcy>=ocy else -1)
                    C[m]=court_abs(m,{m:pl[m]}); moved=True
                    if m==a: A=C[a]
        if not moved: break
    return {k:(round(v[0],3),round(v[1],3),v[2]) for k,v in pl.items()},it
if __name__=='__main__':
    import pl as PL
    BIG=['U1','J_PWR_IN','J_AMP_OUT','Q_RP','Q_AMP','J_CTRL','J_DMX','J_LED','J_AUDIO_IN','J_AUDIO_OUT','USB2','U35','L1','U4','C_BULK','J_PWR_BTN']
    out,it=legalize(PL.pl,PL.W,PL.H,PL.HOLES,fixed=BIG)
    moves={k:(round(out[k][0]-PL.pl[k][0],2),round(out[k][1]-PL.pl[k][1],2)) for k in out if (abs(out[k][0]-PL.pl[k][0])+abs(out[k][1]-PL.pl[k][1]))>0.01}
    print('iters',it,'moved',moves)
    json.dump(out,open('/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools/pl_legal.json','w'))
