const {out}=__CLI__.args;
const pcbs=await eda.dmt_Pcb.getAllPcbsInfo(); const info=pcbs.find(p=>p.name==='PCB_Volti_Core');
await eda.dmt_EditorControl.openDocument(info.uuid); await new Promise(s=>setTimeout(s,1500));
const L=(await eda.pcb_PrimitiveLine.getAll()).map(l=>[l.getState_StartX(),l.getState_StartY(),l.getState_EndX(),l.getState_EndY(),l.getState_LineWidth(),l.getState_Layer(),l.getState_Net(),l.getState_PrimitiveLock()?1:0,l.getState_PrimitiveId()]);
const V=(await eda.pcb_PrimitiveVia.getAll()).map(v=>[v.getState_X(),v.getState_Y(),v.getState_Diameter(),v.getState_HoleDiameter(),v.getState_Net(),v.getState_PrimitiveLock()?1:0,v.getState_PrimitiveId()]);
let A=[]; try{ A=(await eda.pcb_PrimitiveArc.getAll()).map(a=>{const s={}; for(const k of Object.getOwnPropertyNames(a)) if(typeof a[k]!=='function') s[k]=a[k]; return s;}); }catch(e){}
const P=(await eda.pcb_PrimitivePour.getAll()).map(p=>({id:p.getState_PrimitiveId(),net:p.getState_Net(),layer:p.getState_Layer(),name:p.getState_PourName?p.getState_PourName():''}));
await eda.sys_FileSystem.saveFileToFileSystem(out,new File([JSON.stringify({L,V,A,P})],'c.json'));
return {L:L.length,V:V.length,A:A.length,P};
