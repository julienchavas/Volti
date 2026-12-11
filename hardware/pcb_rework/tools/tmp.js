const {fills,regions,H,out}=__CLI__.args;
const K=1/0.0254, X=x=>+(x*K).toFixed(3), Y=y=>+((y-H)*K).toFixed(3);
const pcbs=await eda.dmt_Pcb.getAllPcbsInfo(); const info=pcbs.find(p=>p.name==='PCB_Volti_Core');
await eda.dmt_EditorControl.openDocument(info.uuid); await new Promise(s=>setTimeout(s,1500));
const ids={fills:[],regions:[]}; const err=[];
const poly=pts=>{ const a=[X(pts[0][0]),Y(pts[0][1]),'L']; for(const p of pts.slice(1)) a.push(X(p[0]),Y(p[1])); a.push(X(pts[0][0]),Y(pts[0][1])); return eda.pcb_MathPolygon.createPolygon(a); };
const circ=(x,y,r)=>eda.pcb_MathPolygon.createPolygon(['CIRCLE',X(x),Y(y),+(r*K).toFixed(3)]);
for(const f of fills){ for(const L of f.layers){ try{ const pg=f.r?circ(f.x,f.y,f.r):poly(f.pts); const r=await eda.pcb_PrimitiveFill.create(L,pg,f.net,undefined,0,false); if(r) ids.fills.push(r.getState_PrimitiveId()); else err.push('F'+JSON.stringify(f)); }catch(e){ err.push('F '+e); } } }
for(const g of regions){ try{ const pg=g.r?circ(g.x,g.y,g.r):poly(g.pts); const r=await eda.pcb_PrimitiveRegion.create(g.layer,pg,g.rules,g.name,0,false); if(r) ids.regions.push(r.getState_PrimitiveId()); else err.push('R'+g.name); }catch(e){ err.push('R '+e); } }
await eda.sys_FileSystem.saveFileToFileSystem(out,new File([JSON.stringify(ids)],'t.json'));
await eda.pcb_Document.save();
return {nf:ids.fills.length,nr:ids.regions.length,err:err.slice(0,5)};
