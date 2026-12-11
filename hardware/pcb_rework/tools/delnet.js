const {nets,locked}=__CLI__.args;
const pcbs=await eda.dmt_Pcb.getAllPcbsInfo(); const info=pcbs.find(p=>p.name==='PCB_Volti_Core');
await eda.dmt_EditorControl.openDocument(info.uuid); await new Promise(s=>setTimeout(s,1000));
const r={};
for(const c of ['pcb_PrimitiveLine','pcb_PrimitiveVia']){
  const all=await eda[c].getAll(); const ids=all.filter(p=>nets.includes(p.getState_Net()) && (locked===undefined || (!!p.getState_PrimitiveLock())===locked)).map(p=>p.getState_PrimitiveId());
  if(ids.length){ for(const id of ids){ try{ await eda[c].modify(id,{primitiveLock:false}); }catch(e){} } await eda[c].delete(ids);} r[c]=ids.length; }
await eda.pcb_Document.save(); return r;
