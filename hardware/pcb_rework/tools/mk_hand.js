const {T,V,H}=__CLI__.args;
const K=1/0.0254, X=x=>+(x*K).toFixed(3), Y=y=>+((y-H)*K).toFixed(3), D=v=>+(v*K).toFixed(3);
const pcbs=await eda.dmt_Pcb.getAllPcbsInfo(); const info=pcbs.find(p=>p.name==='PCB_Volti_Core');
await eda.dmt_EditorControl.openDocument(info.uuid); await new Promise(s=>setTimeout(s,1500));
let nl=0,nv=0,err=[];
for(const t of T){ try{ const r=await eda.pcb_PrimitiveLine.create(t[6],t[5],X(t[0]),Y(t[1]),X(t[2]),Y(t[3]),D(t[4]),true); if(r) nl++; else err.push('L'+JSON.stringify(t)); }catch(e){ err.push(String(e)); } }
for(const v of V){ try{ const r=await eda.pcb_PrimitiveVia.create(v[4],X(v[0]),Y(v[1]),D(v[3]),D(v[2]),0,null,null,true); if(r) nv++; else err.push('V'+JSON.stringify(v)); }catch(e){ err.push(String(e)); } }
await eda.pcb_Document.save();
return {nl,nv,err:err.slice(0,5)};
