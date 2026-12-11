import json,collections,sys
def nums(path):
    # yield (x,y) coordinate pairs from EasyEDA path arrays
    out=[]
    def walk(a):
        if not isinstance(a,list): return
        if a and isinstance(a[0],str):
            k=a[0]
            if k=='CIRCLE': out.extend([(a[1]-a[3],a[2]-a[3]),(a[1]+a[3],a[2]+a[3])]); return
            if k=='R': x,y,w,h=a[1:5]; out.extend([(x,y),(x+w,y-h)]); return
        buf=[v for v in a if isinstance(v,(int,float))]
        sub=[v for v in a if isinstance(v,list)]
        for s in sub: walk(s)
        # sequences like [x,y,'L',x,y,...] or ['ARC',..]
        cur=[]
        for v in a:
            if isinstance(v,(int,float)): cur.append(v)
        for i in range(0,len(cur)-1,2): out.append((cur[i],cur[i+1]))
    walk(path)
    return out
fps={}
cur=None
for l in open('cur.epcb2'):
    l=l.rstrip('\n'); l=l[:-1] if l.endswith('|') else l
    p=l.split('||'); h=json.loads(p[0]); b=json.loads(p[1]) if len(p)>1 and p[1] else None
    if h['type']=='DOCHEAD':
        cur=b if b.get('docType')=='FOOTPRINT' else None
        if cur: fps[cur['uuid']]={'layers':collections.defaultdict(list),'title':None}
        continue
    if not cur or not b: continue
    F=fps[cur['uuid']]
    if h['type']=='META': F['title']=b.get('title')
    if h['type'] in ('POLY','FILL'):
        F['layers'][b.get('layerId')].extend(nums(b.get('path')))
    if h['type']=='PAD':
        x,y=b['centerX'],b['centerY']; dp=b.get('defaultPad') or {}
        w=dp.get('width',0) or 0; hh=dp.get('height',0) or 0
        if (b.get('padAngle') or 0)%180==90: w,hh=hh,w
        F['layers']['pad'].extend([(x-w/2,y-hh/2),(x+w/2,y+hh/2)])
res={}
for u,F in fps.items():
    bb={}
    for L,pts in F['layers'].items():
        if not pts: continue
        xs=[p[0] for p in pts]; ys=[p[1] for p in pts]
        bb[str(L)]=[min(xs),min(ys),max(xs),max(ys)]
    res[u]={'title':F['title'],'bb':bb}
json.dump(res,open('fpbb.json','w'))
for u,r in res.items():
    s=r['title'][:42].ljust(42)
    for L in ['pad','3','48','13']:
        if L in r['bb']:
            b=r['bb'][L]; s+=' %s:%.1fx%.1f[%.1f,%.1f]'%(L,(b[2]-b[0])*0.0254,(b[3]-b[1])*0.0254,(b[0]+b[2])/2*0.0254,(b[1]+b[3])/2*0.0254)
    print(s)
