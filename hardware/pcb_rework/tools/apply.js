const {pl,W,H,outR}=__CLI__.args;
const K=1/0.0254, X=x=>+(x*K).toFixed(3), Y=y=>+((y-H)*K).toFixed(3);
const pcbs=await eda.dmt_Pcb.getAllPcbsInfo();
const info=pcbs.find(p=>p.name==='PCB_Volti_Core');
await eda.dmt_EditorControl.openDocument(info.uuid);
await new Promise(s=>setTimeout(s,2500));
const log={};
const del=async(cls,getter='getAllPrimitiveId')=>{ try{ const ids=await eda[cls][getter](); if(ids&&ids.length){ await eda[cls].delete(ids);} log[cls]=(ids||[]).length; }catch(e){ log[cls]='ERR '+e; } };
for(const c of ['pcb_PrimitiveLine','pcb_PrimitiveVia','pcb_PrimitiveArc','pcb_PrimitivePolyline','pcb_PrimitivePour','pcb_PrimitiveFill','pcb_PrimitiveRegion','pcb_PrimitiveString']) await del(c);
// outline
const poly=eda.pcb_MathPolygon.createPolygon(['R',0,0,X(W),+(H*K).toFixed(3),0,+(outR*K).toFixed(3)]);
log.outline=!!(await eda.pcb_PrimitivePolyline.create('',11,poly,10));
// holes
const hp={volti_m3_1:[3.8,H-3.8],volti_m3_2:[W-3.8,H-3.8],volti_m3_3:[3.8,3.8],volti_m3_4:[W-3.8,3.8]};
for(const [id,[x,y]] of Object.entries(hp)){ try{ await eda.pcb_PrimitivePad.modify(id,{x:X(x),y:Y(y)}); }catch(e){ log['hole_'+id]=String(e);} }
// components
const comps=await eda.pcb_PrimitiveComponent.getAll();
let n=0, miss=[];
for(const c of comps){
  const d=c.getState_Designator(); const p=pl[d];
  if(!p){ miss.push(d); continue; }
  await eda.pcb_PrimitiveComponent.modify(c.getState_PrimitiveId(),{x:X(p[0]),y:Y(p[1]),rotation:((p[2]%360)+360)%360,layer:1});
  n++;
}
log.moved=n; log.miss=miss;
await eda.pcb_Document.save();
return log;
