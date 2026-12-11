const {fills,regions,engine}=__CLI__.args;
const pcbs=await eda.dmt_Pcb.getAllPcbsInfo(); const info=pcbs.find(p=>p.name==='PCB_Volti_Core');
await eda.dmt_EditorControl.openDocument(info.uuid); await new Promise(s=>setTimeout(s,1000));
const r={};
if(fills&&fills.length){ await eda.pcb_PrimitiveFill.delete(fills); r.f=fills.length; }
if(regions&&regions.length){ await eda.pcb_PrimitiveRegion.delete(regions); r.r=regions.length; }
if(engine){ // delete unlocked lines/vias/arcs (engine output), keep locked hand copper
  for(const c of ['pcb_PrimitiveLine','pcb_PrimitiveVia','pcb_PrimitiveArc']){
    const all=await eda[c].getAll(); const ids=all.filter(p=>!p.getState_PrimitiveLock()).map(p=>p.getState_PrimitiveId());
    if(ids.length) await eda[c].delete(ids); r[c]=ids.length;
  }
  for(const c of ['pcb_PrimitivePour']){ const ids=await eda[c].getAllPrimitiveId(); if(ids.length) await eda[c].delete(ids); r[c]=ids.length; }
}
await eda.pcb_Document.save();
return r;
