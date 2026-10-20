import assert from 'node:assert/strict';
import {readFile,unlink} from 'node:fs/promises';
import {spawn} from 'node:child_process';
import http from 'node:http';
function fetch(url,options={}){
 return new Promise((resolve,reject)=>{
  const req=http.request(url,{method:options.method||'GET',agent:false},res=>{
   const chunks=[];res.on('data',c=>chunks.push(c));res.on('error',reject);
   res.on('end',()=>{const text=Buffer.concat(chunks).toString('utf8');resolve({status:res.statusCode,ok:res.statusCode===200,headers:{get:k=>res.headers[k]??null},text:async()=>text,json:async()=>JSON.parse(text)});});
  });req.setTimeout(3000,()=>req.destroy(Error('request timeout')));req.on('error',reject);req.end();
 });
}
console.log('Checking JSON fixture...');
const fixture=JSON.parse(await readFile('monitoring-fixture.json','utf8'));
assert.equal(fixture.type,'world_snapshot'); assert.equal(fixture.summary.npcTotal,210);
assert.equal(fixture.summary.mobTotal,126); assert.equal(fixture.agents.length,337);
assert.equal(fixture.houses.length,252); assert.equal(fixture.news.length,7); assert.equal(fixture.mail.length,21);
assert.ok(fixture.agents.filter(a=>a.role==='courier').length===14);
assert.equal(fixture.runtime.paused,true); assert.equal(fixture.summary.moneyDrift,0);
assert.equal(fixture.events.length,512);
assert.equal(fixture.events.at(-1).message,'한국어 "quote" \\path\n\t\r\x01 🚀');
assert.equal(fixture.rumors[0].holders.length,2);
assert.ok(fixture.agents.find(a=>a.id===3).rumors.includes(fixture.rumors[0].id));
assert.equal(fixture.towns.reduce((n,t)=>n+t.residents,0),210);
await unlink('monitoring-fixture.json');
console.log('Starting local server test...');
const child=spawn('x64/Tests/MonitoringTests.exe',['--serve'],{stdio:['ignore','pipe','pipe']});
let output='';child.stdout.on('data',b=>output+=b);child.stderr.on('data',b=>output+=b);
const done=new Promise((resolve,reject)=>{child.on('error',reject);child.on('exit',(code)=>code===0?resolve():reject(Error(output)));});
const base='http://127.0.0.1:18765';
let connected=false;
for(let i=0;i<60;i++){
 try{const r=await fetch(base+'/api/health');if(r.ok){connected=true;break;}}catch{}
 await new Promise(r=>setTimeout(r,100));
}
assert.ok(connected,'local server ready');
console.log('Local HTTP connected');
const health=await (await fetch(base+'/api/health')).json(); assert.equal(health.status,'ok');
const html=await (await fetch(base+'/')).text();assert.ok(html.includes('소문 전파망'));
const response=await fetch(base+'/api/state');assert.match(response.headers.get('content-type'),/application\/json/);
assert.equal(response.headers.get('access-control-allow-origin'),null);
const first=await response.json();assert.equal(first.type,'world_snapshot');
await new Promise(r=>setTimeout(r,600));
const second=await(await fetch(base+'/api/state')).json();
assert.ok(second.sequence>first.sequence);assert.ok(second.worldTime>first.worldTime);
assert.equal((await fetch(base+'/missing')).status,404);
assert.equal((await fetch(base+'/api/state',{method:'POST'})).status,405);
assert.equal((await fetch(base+'/../SimpleGame.cpp')).status,404);
await Promise.all(Array.from({length:8},async()=>assert.equal((await fetch(base+'/api/state')).status,200)));
console.log('HTTP assertions complete; waiting for shutdown...');
await done;
await assert.rejects(()=>fetch(base+'/api/state'));
await unlink('monitoring-fixture.json').catch(()=>{});
console.log('PASS: real JSON parsing/Unicode, API/HTML, live updates, concurrent clients, read-only routes, port conflict and clean shutdown');