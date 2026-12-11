import json,math,sys,colorsys,hashlib
from PIL import Image,ImageDraw,ImageFont
sys.path.insert(0,'/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools')
from geom import *
def render(pl,W,H,holes,out,zones=(),S=20,tracks=None,vias=None,show_rats=True,skipnets=('GND','AGND'),labels=True,fills=None):
    M=4
    im=Image.new('RGB',(int((W+2*M)*S),int((H+2*M)*S)),(18,22,28)); d=ImageDraw.Draw(im)
    T=lambda x,y:((x+M)*S,(H-y+M)*S)
    try: f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',int(S*0.55)); fb=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',int(S*0.9))
    except: f=fb=ImageFont.load_default()
    for (x0,y0,x1,y1,col,name) in zones:
        d.rectangle([T(x0,y1),T(x1,y0)],fill=col)
        d.text(T(x0+0.3,y1-0.2),name,fill=(90,100,110),font=fb)
    d.rectangle([T(0,H),T(W,0)],outline=(230,200,60),width=2)
    for hx,hy in holes:
        d.ellipse([T(hx-1.6,hy+1.6),T(hx+1.6,hy-1.6)],outline=(200,200,200),width=2)
        d.ellipse([T(hx-3.0,hy+3.0),T(hx+3.0,hy-3.0)],outline=(90,90,90),width=1)
    if fills:
        for poly,layer,net in fills:
            col=(120,60,60) if layer==1 else (50,60,120)
            d.polygon([T(x,y) for x,y in poly],fill=col)
    if tracks:
        for (x0,y0,x1,y1,w,layer,net) in sorted(tracks,key=lambda t:-t[5]):
            col=(220,70,60) if layer==1 else (70,110,230)
            d.line([T(x0,y0),T(x1,y1)],fill=col,width=max(1,int(w*S)))
            r=w/2
            d.ellipse([T(x0-r,y0+r),T(x0+r,y0-r)],fill=col); d.ellipse([T(x1-r,y1+r),T(x1+r,y1-r)],fill=col)
    for des in pl:
        c=court_abs(des,pl)
        d.rectangle([T(c[0],c[3]),T(c[2],c[1])],outline=(120,130,140),width=1)
    nets={}
    for des in pl:
        for p in pad_abs(des,pl):
            x,y,w,h=p['ax'],p['ay'],p['aw'],p['ah']
            col=(200,170,60) if p['hole'] else (190,190,190)
            if p['net']=='GND': col=(80,150,80)
            if p['net']=='AGND': col=(60,170,170)
            if p['shape'] in ('ELLIPSE','OVAL') and not (abs(w-h)>0.3):
                d.ellipse([T(x-w/2,y+h/2),T(x+w/2,y-h/2)],fill=col)
            else:
                d.rectangle([T(x-w/2,y+h/2),T(x+w/2,y-h/2)],fill=col)
            if p['net']: nets.setdefault(p['net'],[]).append((x,y))
    if vias:
        for (x,y,dia,net) in vias:
            d.ellipse([T(x-dia/2,y+dia/2),T(x+dia/2,y-dia/2)],fill=(230,230,90)); d.ellipse([T(x-0.15,y+0.15),T(x+0.15,y-0.15)],fill=(0,0,0))
    if show_rats:
        for n,pts in nets.items():
            if n in skipnets or len(pts)<2: continue
            h=int(hashlib.md5(n.encode()).hexdigest()[:6],16)/0xffffff
            col=tuple(int(c*255) for c in colorsys.hsv_to_rgb(h,0.8,1))
            # MST
            used=[pts[0]]; rest=pts[1:]
            while rest:
                best=None
                for a in used:
                    for b in rest:
                        dd=(a[0]-b[0])**2+(a[1]-b[1])**2
                        if best is None or dd<best[0]: best=(dd,a,b)
                _,a,b=best; d.line([T(*a),T(*b)],fill=col,width=1); used.append(b); rest.remove(b)
    if labels:
        for des in pl:
            c=court_abs(des,pl); cx=(c[0]+c[2])/2; cy=(c[1]+c[3])/2
            d.text(T(cx,cy),des,fill=(255,255,255),font=f,anchor='mm')
    im.save(out)
def overlaps(pl,gap=0.25,W=None,H=None,holes=(),hole_r=3.3):
    ks=list(pl); C={k:court_abs(k,pl) for k in ks}; out=[]
    for i,a in enumerate(ks):
        A=C[a]
        if W is not None and (A[0]<-0.01 or A[1]<-0.01 or A[2]>W+0.01 or A[3]>H+0.01):
            if a not in ('USB2',): out.append(('EDGE',a,[round(v,2) for v in A]))
        for hx,hy in holes:
            dx=max(A[0]-hx,0,hx-A[2]); dy=max(A[1]-hy,0,hy-A[3])
            if dx*dx+dy*dy<hole_r**2: out.append(('HOLE',a,(hx,hy)))
        for b in ks[i+1:]:
            B=C[b]
            if A[0]<B[2]+gap and B[0]<A[2]+gap and A[1]<B[3]+gap and B[1]<A[3]+gap:
                out.append(('OVL',a,b))
    return out
def ratlen(pl,skip=('GND','AGND')):
    nets={}
    for des in pl:
        for p in pad_abs(des,pl):
            if p['net'] and p['net'] not in skip: nets.setdefault(p['net'],[]).append((p['ax'],p['ay']))
    tot=0; segs=[]
    for n,pts in nets.items():
        used=[pts[0]]; rest=pts[1:]
        while rest:
            best=min(((math.dist(a,b),a,b) for a in used for b in rest))
            tot+=best[0]; segs.append((best[1],best[2],n)); used.append(best[2]); rest.remove(best[2])
    # crossings
    def cross(p1,p2,p3,p4):
        def o(a,b,c): return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
        d1=o(p3,p4,p1);d2=o(p3,p4,p2);d3=o(p1,p2,p3);d4=o(p1,p2,p4)
        return (d1*d2<0) and (d3*d4<0)
    nc=0
    for i in range(len(segs)):
        for j in range(i+1,len(segs)):
            if segs[i][2]!=segs[j][2] and cross(segs[i][0],segs[i][1],segs[j][0],segs[j][1]): nc+=1
    return tot,nc
