import sys,json,math
sys.path.insert(0,'/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools')
from geom import *
from PIL import Image,ImageDraw,ImageFont
import pl
def zoom(out,x0,y0,x1,y1,S=60,tracks=(),vias=(),fills=(),grid=1.0,netlabels=True,pl_=None):
    PL=pl_ or pl.pl
    im=Image.new('RGB',(int((x1-x0)*S),int((y1-y0)*S)),(16,18,22)); d=ImageDraw.Draw(im)
    T=lambda x,y:((x-x0)*S,(y1-y)*S)
    f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',max(9,int(S*0.16)))
    fb=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',max(10,int(S*0.25)))
    g=math.floor(x0)
    while g<=x1:
        d.line([T(g,y0),T(g,y1)],fill=(40,44,52) if g%5 else (70,74,90)); d.text(T(g+0.03,y1),str(g),fill=(110,110,120),font=f); g+=grid
    g=math.floor(y0)
    while g<=y1:
        d.line([T(x0,g),T(x1,g)],fill=(40,44,52) if g%5 else (70,74,90)); d.text(T(x0,g),str(g),fill=(110,110,120),font=f); g+=grid
    d.rectangle([T(0,pl.H),T(pl.W,0)],outline=(230,200,60),width=2)
    for poly,layer,net in fills:
        d.polygon([T(x,y) for x,y in poly],fill=(110,50,50) if layer==1 else (40,50,110))
    for (xa,ya,xb,yb,w,layer,net) in sorted(tracks,key=lambda t:-t[5]):
        col=(220,70,60) if layer==1 else (70,110,230)
        d.line([T(xa,ya),T(xb,yb)],fill=col,width=max(1,int(w*S)))
        r=w/2
        for (x,y) in ((xa,ya),(xb,yb)): d.ellipse([T(x-r,y+r),T(x+r,y-r)],fill=col)
    for des in PL:
        c=court_abs(des,PL)
        if c[2]<x0 or c[0]>x1 or c[3]<y0 or c[1]>y1: continue
        d.rectangle([T(c[0],c[3]),T(c[2],c[1])],outline=(100,110,120))
        d.text(T(c[0],c[3]),des,fill=(200,200,90),font=fb)
        for p in pad_abs(des,PL):
            x,y,w,h=p['ax'],p['ay'],p['aw'],p['ah']
            col=(200,170,60) if p['hole'] else (170,170,170)
            if p['net']=='GND': col=(80,150,80)
            if p['net']=='AGND': col=(60,170,170)
            if p['shape'] in ('ELLIPSE','OVAL') and abs(w-h)<0.3: d.ellipse([T(x-w/2,y+h/2),T(x+w/2,y-h/2)],outline=col,width=2)
            else: d.rectangle([T(x-w/2,y+h/2),T(x+w/2,y-h/2)],outline=col,width=2)
            if netlabels and p['net']: d.text(T(x-w/2,y+0.05),p['net'][:10],fill=(255,255,255),font=f)
    for (x,y,dia,net) in vias:
        d.ellipse([T(x-dia/2,y+dia/2),T(x+dia/2,y-dia/2)],fill=(230,230,90)); d.ellipse([T(x-0.15,y+0.15),T(x+0.15,y-0.15)],fill=(0,0,0))
    im.save(out)
if __name__=='__main__':
    a=sys.argv; zoom(a[1],*map(float,a[2:6]),S=float(a[6]) if len(a)>6 else 60)
