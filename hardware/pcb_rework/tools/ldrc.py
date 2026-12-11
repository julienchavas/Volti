import sys,math,importlib
sys.path.insert(0,'/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools')
from geom import *
def seg_pt(ax,ay,bx,by,px,py):
    dx,dy=bx-ax,by-ay; L=dx*dx+dy*dy
    t=0 if L==0 else max(0,min(1,((px-ax)*dx+(py-ay)*dy)/L))
    return math.hypot(ax+t*dx-px,ay+t*dy-py)
def seg_seg(a,b):
    ax,ay,bx,by=a; cx,cy,dx,dy=b
    def o(p,q,r): return (q[0]-p[0])*(r[1]-p[1])-(q[1]-p[1])*(r[0]-p[0])
    p1,p2,p3,p4=(ax,ay),(bx,by),(cx,cy),(dx,dy)
    if o(p3,p4,p1)*o(p3,p4,p2)<0 and o(p1,p2,p3)*o(p1,p2,p4)<0: return 0.0
    return min(seg_pt(ax,ay,bx,by,cx,cy),seg_pt(ax,ay,bx,by,dx,dy),seg_pt(cx,cy,dx,dy,ax,ay),seg_pt(cx,cy,dx,dy,bx,by))
def seg_rect(s,r):
    # distance from segment to axis-aligned rect (x0,y0,x1,y1)
    ax,ay,bx,by=s; x0,y0,x1,y1=r
    if x0<=ax<=x1 and y0<=ay<=y1: return 0.0
    if x0<=bx<=x1 and y0<=by<=y1: return 0.0
    edges=[(x0,y0,x1,y0),(x1,y0,x1,y1),(x1,y1,x0,y1),(x0,y1,x0,y0)]
    return min(seg_seg(s,e) for e in edges)
def pads_all(pl):
    out=[]
    for des in pl:
        for p in pad_abs(des,pl):
            round_=p['shape'] in('ELLIPSE','OVAL') and abs(p['aw']-p['ah'])<0.05
            layers=(1,2) if p['hole'] else (1,)
            out.append(dict(des=des,num=p['num'],net=p['net'] or None,x=p['ax'],y=p['ay'],w=p['aw'],h=p['ah'],round=round_,layers=layers))
    return out
def pad_geom_dist_seg(p,s):
    if p['round']: return max(0,seg_pt(*s,p['x'],p['y'])-p['w']/2)
    r=(p['x']-p['w']/2,p['y']-p['h']/2,p['x']+p['w']/2,p['y']+p['h']/2)
    if p.get('rr'): # obround: approximate as rect shrunk + capsule
        pass
    return seg_rect(s,r)
def check(pl,T,V,clr=0.15,extra_obst=(),quiet=False,only_near=None):
    pads=pads_all(pl); errs=[]
    # tracks vs pads
    for t in T:
        s=t[:4]; w=t[4]; L=t[5]; n=t[6]
        for p in pads:
            if L not in p['layers']: continue
            if p['net']==n: continue
            if abs(p['x']-s[0])>8 and abs(p['x']-s[2])>8: continue
            d=pad_geom_dist_seg(p,s)-w/2
            if d<clr-1e-6: errs.append(('T-P',round(d,3),n,p['des']+'.'+p['num'],p['net'],tuple(round(v,2) for v in s)))
    for i,a in enumerate(T):
        for b in T[i+1:]:
            if a[5]!=b[5] or a[6]==b[6]: continue
            d=seg_seg(a[:4],b[:4])-a[4]/2-b[4]/2
            if d<clr-1e-6: errs.append(('T-T',round(d,3),a[6],b[6],tuple(round(v,2) for v in a[:4]),tuple(round(v,2) for v in b[:4])))
    for v in V:
        x,y,dd,h,n=v
        for p in pads:
            if p['net']==n: continue
            d=pad_geom_dist_seg(p,(x,y,x,y))-dd/2
            if d<clr-1e-6: errs.append(('V-P',round(d,3),n,p['des']+'.'+p['num'],p['net'],(x,y)))
        for t in T:
            if t[6]==n: continue
            d=seg_pt(*t[:4],x,y)-dd/2-t[4]/2
            if d<clr-1e-6: errs.append(('V-T',round(d,3),n,t[6],(x,y)))
    for i,a in enumerate(V):
        for b in V[i+1:]:
            if a[4]==b[4]: continue
            d=math.hypot(a[0]-b[0],a[1]-b[1])-a[2]/2-b[2]/2
            if d<clr: errs.append(('V-V',round(d,3),a[4],b[4],(a[0],a[1])))
    return errs
def connectivity(pl,T,V,nets=None):
    pads=pads_all(pl)
    items=[]  # (kind,net,geom)
    for p in pads:
        if p['net']: items.append(('P',p['net'],p))
    for t in T: items.append(('T',t[6],t))
    for v in V: items.append(('V',v[4],v))
    par=list(range(len(items)))
    def f(i):
        while par[i]!=i: par[i]=par[par[i]]; i=par[i]
        return i
    def touch(a,b):
        ka,_,ga=a; kb,_,gb=b
        if ka=='T' and kb=='T':
            if ga[5]!=gb[5]: return False
            return seg_seg(ga[:4],gb[:4])<=1e-3
        if ka=='P' and kb=='P': return False
        if 'P' in (ka,kb):
            p=ga if ka=='P' else gb; o=gb if ka=='P' else ga; ko=kb if ka=='P' else ka
            if ko=='T':
                if o[5] not in p['layers']: return False
                return pad_geom_dist_seg(p,o[:4])<=1e-3
            return pad_geom_dist_seg(p,(o[0],o[1],o[0],o[1]))<=o[2]/2
        # T-V or V-V
        if ka=='V' and kb=='V': return math.hypot(ga[0]-gb[0],ga[1]-gb[1])<=1e-3
        v=ga if ka=='V' else gb; t=gb if ka=='V' else ga
        return seg_pt(*t[:4],v[0],v[1])<=v[2]/2
    byn={}
    for i,it in enumerate(items): byn.setdefault(it[1],[]).append(i)
    res={}
    for n,idx in byn.items():
        if nets and n not in nets: continue
        for a in range(len(idx)):
            for b in range(a+1,len(idx)):
                if touch(items[idx[a]],items[idx[b]]): par[f(idx[a])]=f(idx[b])
        groups={}
        for i in idx:
            if items[i][0]=='P': groups.setdefault(f(i),[]).append(items[i][2]['des']+'.'+items[i][2]['num'])
        res[n]=list(groups.values())
    return res
if __name__=='__main__':
    import pl,hand
    e=check(pl.pl,hand.T,hand.V)
    for x in e: print(x)
    print(len(e),'errors')
    an=['CODEC_VMID','CODEC_ADCVREF','CODEC_AVDD','A3V3','CODEC_LIN1','CODEC_RIN1','IN_L','IN_R','CODEC_LOUT1','CODEC_ROUT1','OUT_L','OUT_R','CODEC_VREF','CODEC_DVDD','CODEC_CE']
    c=connectivity(pl.pl,hand.T,hand.V,an)
    for n in an: print(n,'OK' if len(c[n])==1 else c[n])
