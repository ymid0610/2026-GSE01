import assert from 'node:assert/strict';
import {spawn} from 'node:child_process';
import {mkdir,writeFile} from 'node:fs/promises';
import http from 'node:http';
const origin=process.argv[2]||'http://127.0.0.1:8765';
function get(url){return new Promise((resolve,reject)=>{const req=http.get(url,{agent:false},r=>{let s='';r.setEncoding('utf8');r.on('data',c=>s+=c);r.on('end',()=>resolve(JSON.parse(s)));});req.on('error',reject);req.setTimeout(2000,()=>req.destroy(Error('timeout')));});}
await mkdir('x64/Tests/MonitorBrowserCDP',{recursive:true});
const chrome=spawn('C:/Program Files/Google/Chrome/Application/chrome.exe',
 ['--headless','--disable-gpu','--no-first-run','--no-default-browser-check',
 '--remote-debugging-port=18766','--user-data-dir='+process.cwd()+'/x64/Tests/MonitorBrowserCDP','about:blank'],
 {stdio:'ignore'});
let ws;
try{
 let pages;
 for(let i=0;i<100;i++){try{pages=await get('http://127.0.0.1:18766/json/list');if(pages.length)break;}catch{}await new Promise(r=>setTimeout(r,100));}
 assert.ok(pages?.length,'headless browser ready');
 ws=new WebSocket(pages.find(p=>p.type==='page').webSocketDebuggerUrl);
 await new Promise((resolve,reject)=>{ws.onopen=resolve;ws.onerror=reject;});
 let next=0;const pending=new Map(),errors=[];
 ws.onmessage=e=>{const m=JSON.parse(e.data);if(m.method==='Runtime.exceptionThrown')errors.push(m.params.exceptionDetails.text);if(m.id){const p=pending.get(m.id);if(p){pending.delete(m.id);clearTimeout(p.timer);m.error?p.reject(Error(JSON.stringify(m.error))):p.resolve(m.result);}}};
 const cdp=(method,params={})=>new Promise((resolve,reject)=>{const id=++next;const timer=setTimeout(()=>{pending.delete(id);reject(Error('CDP timeout '+method));},5000);pending.set(id,{resolve,reject,timer});ws.send(JSON.stringify({id,method,params}));});
 const evaluate=async expression=>{const r=await cdp('Runtime.evaluate',{expression,returnByValue:true,awaitPromise:true});if(r.exceptionDetails)throw Error(r.exceptionDetails.text);return r.result.value;};
 const until=async expression=>{for(let i=0;i<60;i++){if(await evaluate(expression))return;await new Promise(r=>setTimeout(r,100));}throw Error('UI condition timeout: '+expression);};
 await cdp('Runtime.enable');await cdp('Page.enable');
 await cdp('Emulation.setDeviceMetricsOverride',{width:1440,height:1000,deviceScaleFactor:1,mobile:false});
 await cdp('Page.navigate',{url:origin});
 let ready=false;
 for(let i=0;i<80;i++){ready=await evaluate("typeof state !== 'undefined' && state !== null");if(ready)break;await new Promise(r=>setTimeout(r,100));}
 assert.ok(ready,'dashboard receives live JSON');
 assert.equal(await evaluate("document.querySelectorAll('#agents tr[data-id]').length"),210);
 assert.equal(await evaluate("document.querySelectorAll('#towns .town').length"),7);
 assert.equal(await evaluate("document.getElementById('connectionText').textContent"),'연결됨 · HTTP JSON');
 assert.equal(await evaluate("document.getElementById('kind').value='beast';document.getElementById('kind').dispatchEvent(new Event('change'));document.querySelectorAll('#agents tr[data-id]').length"),126);
 assert.equal(await evaluate("document.getElementById('kind').value='npc';document.getElementById('home').value='0';document.getElementById('home').dispatchEvent(new Event('change'));document.querySelectorAll('#agents tr[data-id]').length"),await evaluate("state.agents.filter(a=>a.home===0&&a.role!=='beast'&&a.role!=='player').length"));
 assert.equal(await evaluate("document.getElementById('search').value='탐구자';document.getElementById('search').dispatchEvent(new Event('input'));document.querySelectorAll('#agents tr[data-id]').length"),await evaluate("state.agents.filter(a=>a.home===0&&a.role==='seeker').length"));
 assert.ok(await evaluate("document.querySelector('#agents tr[data-id]').click();document.getElementById('detail').textContent.includes('탐구자')"));
 await evaluate("document.getElementById('search').value='';document.getElementById('home').value='all';document.getElementById('search').dispatchEvent(new Event('input'));document.getElementById('freeze').click()");
 assert.equal(await evaluate("document.getElementById('connectionText').textContent"),'화면 수신 일시정지');
 await evaluate("document.getElementById('freeze').click()");
 await new Promise(r=>setTimeout(r,800));
 assert.equal(await evaluate("document.querySelectorAll('#agents tr[data-id]').length"),210);
 await evaluate("document.getElementById('eventType').value='violence';document.getElementById('eventType').dispatchEvent(new Event('change'))");
 assert.ok(await evaluate("[...document.querySelectorAll('#events .event-head span')].every(e=>['살인','전투 사망'].some(t=>e.textContent.startsWith(t)))"));
 await evaluate("document.getElementById('eventType').value='all';document.getElementById('eventType').dispatchEvent(new Event('change'))");
 assert.equal(errors.length,0,'no browser JavaScript exceptions');
 const metrics=await cdp('Page.getLayoutMetrics');
 const screenshot=await cdp('Page.captureScreenshot',{format:'png',captureBeyondViewport:true,clip:{x:0,y:0,width:1440,height:Math.ceil(metrics.cssContentSize.height),scale:1}});
 await writeFile('Reports/MONITORING_PREVIEW.png',Buffer.from(screenshot.data,'base64'));
 await evaluate("globalThis.originalFetch=globalThis.fetch;globalThis.fetch=async()=>{throw Error('test disconnect')}");
 await until("document.getElementById('connectionText').textContent.includes('연결 끊김')");
 assert.ok(await evaluate("document.getElementById('connectionText').textContent.includes('연결 끊김')"));
 assert.equal(await evaluate("document.querySelectorAll('#agents tr[data-id]').length"),210,'retain last good data');
 await evaluate("globalThis.fetch=globalThis.originalFetch");
 await until("document.getElementById('connectionText').textContent==='연결됨 · HTTP JSON'");
 assert.equal(await evaluate("document.getElementById('connectionText').textContent"),'연결됨 · HTTP JSON');
 await evaluate("globalThis.fetch=async()=>({ok:true,json:async()=>({...state,publishedAtMs:Date.now()-6000})})");
 await until("document.getElementById('connectionText').textContent==='게임 상태 갱신 지연'");
 assert.equal(await evaluate("document.getElementById('connectionText').textContent"),'게임 상태 갱신 지연');
 await evaluate("globalThis.fetch=globalThis.originalFetch");
 await new Promise(r=>setTimeout(r,1000));
 await cdp('Emulation.setDeviceMetricsOverride',{width:390,height:844,deviceScaleFactor:1,mobile:false});
 assert.ok(await evaluate("document.documentElement.scrollWidth<=400"),'responsive layout has no page overflow');
 await cdp('Browser.close');
 console.log('PASS: real Chrome JSON reception, counts, filters/search, selection, pause/resume, event filtering, reconnect, responsive layout, screenshot');
}finally{if(ws)ws.close();chrome.kill();}
