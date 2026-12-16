// Blender가 내보낸 실제 본 트랙을 30Hz 스킨 행렬과 공유 NPC 부품 웨이트로 포장한다.
import {readFile,writeFile} from 'node:fs/promises';
import assert from 'node:assert/strict';
const root=new URL('../',import.meta.url),base=new URL('SimpleGame/Assets/Models/',root);
const json=async url=>JSON.parse((await readFile(url,'utf8')).replace(/^\uFEFF/,''));
async function glb(url) {
 const b=await readFile(url);assert.equal(b.readUInt32LE(0),0x46546c67);
 let d,bin;for(let o=12;o<b.length;){const n=b.readUInt32LE(o),t=b.readUInt32LE(o+4);o+=8;
  if(t===0x4e4f534a)d=JSON.parse(b.subarray(o,o+n));if(t===0x004e4942)bin=b.subarray(o,o+n);o+=n;}
 const accessor=id=>{const a=d.accessors[id],v=d.bufferViews[a.bufferView],size={5121:1,5123:2,5125:4,5126:4}[a.componentType];
  const count={SCALAR:1,VEC2:2,VEC3:3,VEC4:4,MAT4:16}[a.type],stride=v.byteStride||size*count,start=(v.byteOffset||0)+(a.byteOffset||0);
  const method={5121:'readUInt8',5123:'readUInt16LE',5125:'readUInt32LE',5126:'readFloatLE'}[a.componentType];
  return Array.from({length:a.count},(_,i)=>Array.from({length:count},(_,j)=>bin[method](start+i*stride+j*size)));};
 return {d,accessor};
}
const identity=()=>[1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1];
const multiply=(a,b)=>Array.from({length:16},(_,i)=>{const r=i%4,c=Math.floor(i/4);let n=0;for(let k=0;k<4;k++)n+=a[r+k*4]*b[k+c*4];return n;});
function transform(t,q,s) {
 const [x,y,z,w]=q;return [1-2*(y*y+z*z),2*(x*y+w*z),2*(x*z-w*y),0,
  2*(x*y-w*z),1-2*(x*x+z*z),2*(y*z+w*x),0,2*(x*z+w*y),2*(y*z-w*x),1-2*(x*x+y*y),0,...t,1]
  .map((v,i)=>i<12?v*s[Math.floor(i/4)]:v);
}
const bytes=[],u=n=>{const b=Buffer.alloc(4);b.writeUInt32LE(n);bytes.push(b);},f=values=>{const b=Buffer.alloc(values.length*4);values.forEach((v,i)=>{assert.ok(Number.isFinite(v));b.writeFloatLE(v,i*4);});bytes.push(b);};
const info=await json(new URL('LostOrbit_Animations/clips.json',base));
bytes.push(Buffer.from('LOA1'));u(1);u(info.clips.length);u(21);u(64);
let jointNames,restSockets;const rootCurves=[];
for(const clip of info.clips) {
 const {d,accessor}=await glb(new URL('LostOrbit_Animations/'+clip.file,base));
 const skin=d.skins[0],names=skin.joints.map(n=>d.nodes[n].name),inverse=accessor(skin.inverseBindMatrices);
 if(jointNames)assert.deepEqual([...names].sort(),[...jointNames].sort());else jointNames=names;
 // Blender versions need not emit joints in the same order. Runtime weights use the first clip's ordering.
 const joints=jointNames.map(name=>names.indexOf(name));
 const tracks=d.animations[0].channels.map(c=>{const s=d.animations[0].samplers[c.sampler];return {node:c.target.node,path:c.target.path,times:accessor(s.input).flat(),values:accessor(s.output),interpolation:s.interpolation};});
 const parents=Array(d.nodes.length).fill(-1);d.nodes.forEach((n,i)=>(n.children||[]).forEach(j=>parents[j]=i));
 const frames=clip.last_frame+1;u(frames);f([clip.duration_seconds]);u(clip.loop?1:0);
 const curve=[];let initialRoot;
 for(let frame=0;frame<frames;frame++) {
  const locals=d.nodes.map(n=>({translation:(n.translation||[0,0,0]).slice(),rotation:(n.rotation||[0,0,0,1]).slice(),scale:(n.scale||[1,1,1]).slice()}));
  const time=frame/info.fps;
  for(const track of tracks) {
   let i=0;while(i+1<track.times.length&&track.times[i+1]<=time+1e-6)i++;
   const j=Math.min(i+1,track.times.length-1),mix=track.interpolation==='STEP'||i===j?0:(time-track.times[i])/(track.times[j]-track.times[i]);
   let v=track.values[i].map((a,k)=>a+(track.values[j][k]-a)*mix);
   if(track.path==='rotation'){const length=Math.hypot(...v);v=v.map(n=>n/length);}
   locals[track.node][track.path]=v;
  }
  const globals=[];const global=i=>globals[i]||(globals[i]=multiply(parents[i]<0?identity():global(parents[i]),transform(locals[i].translation,locals[i].rotation,locals[i].scale)));
  const origin=global(skin.joints[names.indexOf('Root')]);initialRoot??=[origin[12],origin[14]];
  curve.push(origin[14]-initialRoot[1]);
  if(!restSockets)restSockets=['Socket.Rifle','Socket.Pickaxe'].map(name=>{const n=names.indexOf(name),m=inverse[n];
   // 역 바인드의 회전 전치로 원래 소켓 위치를 복원한다.
   return [0,1,2].map(r=>-(m[r*4]*m[12]+m[r*4+1]*m[13]+m[r*4+2]*m[14]));});
  for(const j of joints) {const m=multiply(global(skin.joints[j]),inverse[j]);m[12]-=origin[12]-initialRoot[0];m[14]-=origin[14]-initialRoot[1];f(m);}
 }
 rootCurves.push(curve);
}
const catalog=(await json(new URL('LostOrbit_Companion_v2/Data/mesh_catalog.json',base))).assets;
const groups=['CHR_BODY','CHR_HEAD','CHR_FACE','CHR_HAIR','CHR_SPECIES','CHR_UPPER','CHR_LOWER','CHR_FEET','CHR_GLOVES','CHR_HEADGEAR','CHR_PACK','CHR_ACCESSORY'];
const bone=name=>{const i=jointNames.indexOf(name);assert.ok(i>=0,name);return i;};
const blend=(lo,hi,y,a,b)=>{const w=Math.max(0,Math.min(1,(y-a)/(b-a)));return [bone(lo),bone(hi),1-w];};
function weights(group,p,center) {
 const side=center[0]>0?'R':'L',y=p[1];
 const one=name=>[bone(name),bone(name),1];
 if([1,2,3,4,9].includes(group))return one('Head');if(group===10)return one('Chest');if(group===11)return one('Pelvis');
 if(group===7||group===8)return one((group===7?'Foot.':'Hand.')+side);
 if(group===6)return Math.abs(center[0])>.06?blend('Shin.'+side,'Thigh.'+side,y,.345,.454):one('Pelvis');
 if(Math.abs(center[0])>.29)return group===0?one('Hand.'+side):blend('Forearm.'+side,'UpperArm.'+side,y,.856,.976);
 if(center[1]>=1.115)return one('Chest');return y<.82?blend('Pelvis','Spine',y,.695,.82):blend('Spine','Chest',y,.82,.99);
}
for(const asset of catalog.slice(0,64)) {
 const {d,accessor}=await glb(new URL('LostOrbit_Companion_v2/'+asset.glb,base));const values=[];
 for(const primitive of d.meshes[0].primitives) {
  const ps=accessor(primitive.attributes.POSITION),indices=accessor(primitive.indices).flat(),parents=ps.map((_,i)=>i);
  const find=i=>parents[i]===i?i:(parents[i]=find(parents[i]));
  // 재질 경계에서 복제된 정점도 같은 연결 성분으로 묶는다.
  const equal=new Map();ps.forEach((p,i)=>{const k=p.map(v=>v.toFixed(5)).join(',');if(equal.has(k))parents[find(i)]=find(equal.get(k));else equal.set(k,i);});
  for(let i=0;i<indices.length;i+=3)for(let j=1;j<3;j++)parents[find(indices[i+j])]=find(indices[i]);
  const centers=new Map();ps.forEach((p,i)=>{const k=find(i),c=centers.get(k)||[0,0,0,0];p.forEach((v,j)=>c[j]+=v);c[3]++;centers.set(k,c);});
  for(const i of indices) {const c=centers.get(find(i));values.push(weights(groups.indexOf(asset.group),ps[i],c.slice(0,3).map(v=>v/c[3])));}
 }
 u(values.length);for(const [a,b,w] of values){const v=Buffer.alloc(8);v.writeUInt16LE(a);v.writeUInt16LE(b,2);v.writeFloatLE(w,4);bytes.push(v);}
}
f(restSockets.flat());
const binary=Buffer.concat(bytes),dest=new URL('BlenderRuntime/character-animations.bin',base);
const header='// Generated by Tools/PackCharacterAnimations.mjs.\n#pragma once\n#include <array>\nnamespace AnimationData {\n'+
 'inline constexpr std::array<double,'+info.clips.length+'> Durations = {'+info.clips.map(c=>c.duration_seconds).join(',')+'};\n'+
 'inline constexpr int RifleSocket = '+bone('Socket.Rifle')+', PickaxeSocket = '+bone('Socket.Pickaxe')+', RightHand = '+bone('Hand.R')+', LeftHand = '+bone('Hand.L')+';\n'+
 rootCurves.map((c,i)=>'inline constexpr std::array<double,'+c.length+'> Root'+i+' = {'+c.map(v=>Number(v.toFixed(6))).join(',')+'};').join('\n')+'\n}\n';
if(process.argv.includes('--check')){assert.deepEqual(await readFile(dest),binary);assert.equal((await readFile(new URL('SimpleGame/AnimationData.h',root),'utf8')).replace(/\s/g,''),header.replace(/\s/g,''),'generated animation data (format independent)');}
else {await writeFile(dest,binary);await writeFile(new URL('SimpleGame/AnimationData.h',root),header);}
console.log(`PASS: ${info.clips.length} authored clips, 21 bones, 64 retargeted parts, root-motion curves; ${binary.length} bytes`);
