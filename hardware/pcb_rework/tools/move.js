const {pl,W,H}=__CLI__.args;
const K=1/0.0254, X=x=>+(x*K).toFixed(3), Y=y=>+((y-H)*K).toFixed(3);
const pcbs=await eda.dmt_Pcb.getAllPcbsInfo(); const info=pcbs.find(p=>p.name==='PCB_Volti_Core');
await eda.dmt_EditorControl.openDocument(info.uuid); await new Promise(s=>setTimeout(s,1500));
const comps=await eda.pcb_PrimitiveComponent.getAll(); let n=0;
for(const c of comps){ const p=pl[c.getState_Designator()]; if(!p) continue;
  const x=X(p[0]),y=Y(p[1]),r=((p[2]%360)+360)%360;
  if(Math.abs(c.getState_X()-x)>0.01||Math.abs(c.getState_Y()-y)>0.01||Math.abs(((c.getState_Rotation()%360)+360)%360-r)>0.01){ await eda.pcb_PrimitiveComponent.modify(c.getState_PrimitiveId(),{x,y,rotation:r}); n++; } }
await eda.pcb_Document.save(); return {moved:n};
