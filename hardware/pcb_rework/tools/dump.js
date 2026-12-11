const {out}=__CLI__.args;
const pcbs=await eda.dmt_Pcb.getAllPcbsInfo();
const info=pcbs.find(p=>p.name==='PCB_Volti_Core'||p.title==='PCB_Volti_Core')||pcbs;
const st=o=>{ const s={}; for(const k of Object.getOwnPropertyNames(o)) { const v=o[k]; if(typeof v!=='function') s[k]=v; } return s; };
const r={pcbs};
if(!Array.isArray(info)){
  await eda.dmt_EditorControl.openDocument(info.uuid);
  await new Promise(s=>setTimeout(s,3000));
  const comps=await eda.pcb_PrimitiveComponent.getAll();
  r.comps=[];
  for(const c of comps){
    const s=st(c);
    try{ const pins=await eda.pcb_PrimitiveComponent.getAllPinsByPrimitiveId(c.getState_PrimitiveId()); s.pins=(pins||[]).map(st);}catch(e){ s.pinErr=String(e); }
    r.comps.push(s);
  }
  try{ r.nets=(await eda.pcb_Net.getAllNets()).map(n=>typeof n==='object'?st(n):n);}catch(e){ r.netErr=String(e); }
  try{ r.polylines=(await eda.pcb_PrimitivePolyline.getAll()).map(st);}catch(e){ r.plErr=String(e); }
  try{ r.pads=(await eda.pcb_PrimitivePad.getAll()).map(st);}catch(e){ r.padErr=String(e); }
  try{ r.pours=(await eda.pcb_PrimitivePour.getAll()).map(st);}catch(e){ r.pourErr=String(e); }
  try{ r.regions=(await eda.pcb_PrimitiveRegion.getAll()).map(st);}catch(e){ r.regErr=String(e); }
  try{ r.fills=(await eda.pcb_PrimitiveFill.getAll()).map(st);}catch(e){ r.fillErr=String(e); }
  try{ r.strings=(await eda.pcb_PrimitiveString.getAll()).map(st);}catch(e){ r.strErr=String(e); }
}
await eda.sys_FileSystem.saveFileToFileSystem(out,new File([JSON.stringify(r)],'d.json')); return 'ok';
