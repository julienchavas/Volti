import json,math
P=json.load(open('/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools/parts.json'))
def rot(x,y,r):
    a=math.radians(r); return (x*math.cos(a)-y*math.sin(a), x*math.sin(a)+y*math.cos(a))
def pad_abs(des,pl):
    x0,y0,r=pl[des][:3]
    out=[]
    for p in P[des]['pads']:
        dx,dy=rot(p['x'],p['y'],r)
        w=p['w'] or 0.4; h=p['h'] or 0.4
        pr=(p['rot']+r)%180
        if abs(pr-90)<1: w,h=h,w
        out.append(dict(p,ax=x0+dx,ay=y0+dy,aw=w,ah=h,des=des))
    return out
def court_abs(des,pl,margin=0.0):
    x0,y0,r=pl[des][:3]
    c=P[des]['court']
    pts=[rot(c[0],c[1],r),rot(c[2],c[1],r),rot(c[2],c[3],r),rot(c[0],c[3],r)]
    xs=[x0+p[0] for p in pts]; ys=[y0+p[1] for p in pts]
    return [min(xs)-margin,min(ys)-margin,max(xs)+margin,max(ys)+margin]
