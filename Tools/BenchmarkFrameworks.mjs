import {spawn} from 'node:child_process';
import {readdir,readFile,writeFile,mkdir,copyFile,open} from 'node:fs/promises';
import path from 'node:path';
import assert from 'node:assert/strict';
const [baselineArg,glfwArg]=process.argv.slice(2);
const uncapped=process.argv.includes('--uncapped');
if(!baselineArg||!glfwArg)throw Error('Usage: node Tools/BenchmarkFrameworks.mjs <FreeGLUT exe> <GLFW exe>');
const destination=path.resolve(uncapped?'x64/Tests/FrameworkComparisonUncapped':'x64/Tests/FrameworkComparison');
await mkdir(destination,{recursive:true});
const entries=[];
async function run(executable,framework,scenario,repeat){
 const directory=path.dirname(executable),profiling=path.join(directory,'Profiling');
 const before=new Set(await readdir(profiling).catch(()=>[]));
 const label=framework+'-'+scenario+'-'+repeat;
 const out=await open(path.join(destination,label+'.log'),'w'),err=await open(path.join(destination,label+'-error.log'),'w');
 const args=['--benchmark','360','--no-monitor'];
 if(scenario==='moving')args.push('--benchmark-moving');
 if(framework==='GLFW')args.push('--vsync',uncapped?'0':'1');
 await new Promise((resolve,reject)=>{const p=spawn(executable,args,{cwd:directory,stdio:['ignore',out.fd,err.fd]});p.on('error',reject);p.on('exit',c=>c===0?resolve():reject(Error(label+' exit '+c)));});
 await out.close();await err.close();
 const files=(await readdir(profiling)).filter(f=>!before.has(f));
 const frames=files.find(f=>f.endsWith('_frames.csv'));
 assert.ok(frames,'profiling generated');
 const stem=frames.slice(0,-'_frames.csv'.length);
 for(const suffix of ['frames.csv','gpu.csv','events.log'])await copyFile(path.join(profiling,stem+'_'+suffix),path.join(destination,label+'_'+suffix));
 entries.push({framework,scenario,repeat,label});
 console.log('Recorded '+label);
}
for(let repeat=1;repeat<=2;repeat++)for(const scenario of ['stationary','moving'])for(const [framework,executable]of [['FreeGLUT',path.resolve(baselineArg)],['GLFW',path.resolve(glfwArg)]])await run(executable,framework,scenario,repeat);
function csv(text){const lines=text.trim().split(/\r?\n/),head=lines.shift().split(',');return lines.map(l=>Object.fromEntries(l.split(',').map((v,i)=>[head[i],Number(v)])));}
const q=(a,p)=>{a=[...a].sort((a,b)=>a-b);return a[Math.floor((a.length-1)*p)];};
const summary=[];
const loaded=new Map();
for(const e of entries){
 const rows=csv(await readFile(path.join(destination,e.label+'_frames.csv'),'utf8')).filter(r=>r.frame>120);
 const gpu=csv(await readFile(path.join(destination,e.label+'_gpu.csv'),'utf8')).filter(r=>r.frame>120);
 assert.equal(rows.length,360);loaded.set(e.label,rows);
 const metric=key=>({median:q(rows.map(r=>r[key]),.5),p95:q(rows.map(r=>r[key]),.95)});
 summary.push({...e,samples:rows.length,cpu:metric('cpu_render_ms'),update:metric('update_ms'),frame:metric('frame_interval_ms'),
  gpu:{median:q(gpu.map(r=>r.gpu_render_ms),.5),p95:q(gpu.map(r=>r.gpu_render_ms),.95)},draws:metric('draw_total')});
}
for(const e of entries.filter(e=>e.framework==='GLFW')){
 const a=loaded.get('FreeGLUT-'+e.scenario+'-'+e.repeat),b=loaded.get(e.label);
 for(let i=0;i<a.length;i++)for(const key of ['draw_total','world','hud','dynamic_upload_bytes','static_upload_bytes','mesh_objects','triangle_instances','viewport_width','viewport_height'])assert.equal(a[i][key],b[i][key],'same deterministic workload '+key+' at '+i);
}
const result={method:uncapped?'Same 60Hz simulation, 120 warmup + 360 samples, 2 interleaved repeats; both uncapped. CPU render includes deterministic update work.':'Same 60Hz simulation, 120 warmup + 360 samples, 2 interleaved repeats; FreeGLUT 16ms timer vs GLFW VSync=1. CPU render includes deterministic update work.',workloadMatch:true,runs:summary};
await writeFile(path.join(destination,'summary.json'),JSON.stringify(result,null,2));
console.log(JSON.stringify(result,null,2));