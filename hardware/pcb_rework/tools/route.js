const {cfg,maxSec,out}=__CLI__.args;
const pcbs=await eda.dmt_Pcb.getAllPcbsInfo(); const info=pcbs.find(p=>p.name==='PCB_Volti_Core');
await eda.dmt_EditorControl.openDocument(info.uuid); await new Promise(s=>setTimeout(s,1500));
const t0=Date.now();
const h=await eda.pcb_Document.startAutoRouting({optimization:2,existingPrimitiveMode:'keep',engineConfig:cfg});
let st;
while(true){ await new Promise(s=>setTimeout(s,3000)); st=await eda.pcb_Document.getAutoJobStatus(h.jobId); if(!st||['completed','failed','canceled'].includes(st.state)) break; if((Date.now()-t0)/1000>maxSec){ await eda.pcb_Document.cancelAutoJob(h.jobId); st={...st,timeout:true}; break; } }
let log=null; try{ log=await eda.pcb_Document.getAutoJobLog(h.jobId); }catch(e){ log=String(e); }
await eda.sys_FileSystem.saveFileToFileSystem(out,new File([JSON.stringify({st,log})],'l.json'));
await eda.pcb_Document.save();
return {st,sec:(Date.now()-t0)/1000};
