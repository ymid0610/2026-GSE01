import assert from 'node:assert/strict';
import {spawn} from 'node:child_process';
import http from 'node:http';
import path from 'node:path';
const executable=path.resolve(process.argv[2]||'x64/Release/SimpleGame.exe');
const port=18768, origin='http://127.0.0.1:'+port;
const child=spawn(executable,['--benchmark','360','--vsync','1','--monitor-port',String(port)],{cwd:path.dirname(executable),stdio:['ignore','pipe','pipe']});
let log='';child.stdout.on('data',b=>log+=b);child.stderr.on('data',b=>log+=b);
const done=new Promise((resolve,reject)=>{child.on('error',reject);child.on('exit',code=>code===0?resolve():reject(Error(log)));});
function get(url) {
    return new Promise((resolve, reject) => {
        const req = http.get(url, {agent: false}, response => {
            let text = '';
            response.setEncoding('utf8');
            response.on('data', chunk => text += chunk);
            response.on('end', () => {
                try { resolve(JSON.parse(text)); }
                catch (error) { reject(error); }
            });
        });
        req.setTimeout(2000, () => req.destroy(Error('timeout')));
        req.on('error', reject);
    });
}
let first;
for(let i=0;i<80;i++){try{first=await get(origin+'/api/state');if(first.type==='world_snapshot')break;}catch{}await new Promise(r=>setTimeout(r,100));}
assert.equal(first?.type,'world_snapshot','GLFW main loop serves JSON');
assert.equal(first.summary.npcTotal,210);assert.equal(first.summary.mobTotal,126);
assert.equal(first.houses.length,252);assert.equal(first.towns.length,7);
await new Promise(r=>setTimeout(r,1200));
const second=await get(origin+'/api/state');
assert.ok(second.sequence>first.sequence && second.worldTime>first.worldTime,'simulation and monitor update');
await done;
assert.ok(log.includes('[Window] GLFW 3.5.1'));
assert.ok(!log.includes('OpenGL error'));
console.log('PASS: GLFW runtime, monitoring JSON, 210 NPCs, 7 towns, simulation progress, clean exit');
