import json,math
MIL=0.0254
d=json.load(open('dump.json')); fpbb=json.load(open('fpbb.json'))
parts={}
for c in d['comps']:
    a=-math.radians(c['rotation'])
    pads=[]
    for p in c['pins']:
        dx=p['x']-c['x']; dy=p['y']-c['y']
        x=dx*math.cos(a)-dy*math.sin(a); y=dx*math.sin(a)+dy*math.cos(a)
        shp=p['pad']; 
        pads.append({'num':p['padNumber'],'x':round(x*MIL,4),'y':round(y*MIL,4),'shape':shp[0],
            'w':(shp[1] if (p['hole'] and shp[1]<10) else shp[1]*MIL) if shp[0]!='POLY' else None,'h':shp[2]*MIL if shp[0]!='POLY' else None,
            'rot':round(((p['rotation']-c['rotation'])%360),3),'net':p['net'] or '',
            'hole':p['hole'],'raw':shp,'layer':p['layer']})
    fb=fpbb.get(c['footprint']['uuid'],{}).get('bb',{})
    # courtyard: union of pads and layer48 (component shape)
    xs=[];ys=[]
    for pd in pads:
        w=pd['w'] or 0.5; h=pd['h'] or 0.5
        if pd['shape'] in ('ELLIPSE','OVAL','RECT') and pd['rot']%180==90: w,h=h,w
        xs+= [pd['x']-w/2,pd['x']+w/2]; ys+=[pd['y']-h/2,pd['y']+h/2]
    if '48' in fb:
        b=fb['48']; xs+=[b[0]*MIL,b[2]*MIL]; ys+=[b[1]*MIL,b[3]*MIL]
    elif '3' in fb:
        b=fb['3']; xs+=[b[0]*MIL,b[2]*MIL]; ys+=[b[1]*MIL,b[3]*MIL]
    parts[c['designator']]={'id':c['primitiveId'],'fp':c['footprint']['name'],'val':c['name'],
        'court':[min(xs),min(ys),max(xs),max(ys)],'pads':pads,'body':fb.get('48')}
json.dump(parts,open('parts.json','w'),indent=0)
# print hole/TH info & odd pads
for k,v in sorted(parts.items()):
    th=[p for p in v['pads'] if p['hole']]
    poly=[p for p in v['pads'] if p['shape'] not in ('RECT','OVAL','ELLIPSE')]
    if th or poly: print(k, v['fp'], 'TH:',[(p['num'],p['shape'],p['raw'][1:3],p['hole']) for p in th][:3], 'POLY:',[(p['num'],str(p['raw'])[:80]) for p in poly][:2])
