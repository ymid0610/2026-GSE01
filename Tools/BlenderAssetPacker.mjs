// Blender의 단품 GLB를 공유 메시로, 프리팹 JSON을 인스턴스 배치로 포장한다.
import {readFile, writeFile, mkdir} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import path from 'node:path';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {layoutFurniture} from './BuildingLayout.mjs';
const root=fileURLToPath(new URL('../',import.meta.url));
const source=path.join(root,'SimpleGame/Assets/Models/LostOrbit_Companion_v2');
const destination=path.join(root,'SimpleGame/Assets/Models/BlenderRuntime');
const inputs=new Map();
const faunaSource='../LostOrbit_Fauna_v1/';
async function bytes(name) {
    const b=await readFile(path.join(source,name)); inputs.set(name,createHash('sha256').update(b).digest('hex')); return b;
}
async function json(name) { return JSON.parse((await bytes(name)).toString('utf8').replace(/^\uFEFF/,'')); }
const catalog=(await json('Data/mesh_catalog.json')).assets;
const library=await json('Data/npc_part_library.json');
const profiles=(await json('Data/npc_appearance_presets.json')).profiles;
const prefabs=(await json('Data/prefab_library.json')).prefabs;
const themes=(await json('Data/planet_art_themes.json')).themes;
await json('Data/equipment_library.json'); await bytes('LostOrbit_Companion_V2_Master.blend');
assert.equal(catalog.length,262); assert.equal(profiles.length,128); assert.equal(prefabs.length,42);
assert.equal(prefabs.filter(p=>p.category==='building').length,24);
const slots=['body','head','face','hair','species_detail','upper','lower','feet','gloves','headgear','backpack','accessory'];
assert.equal(slots.reduce((n,s)=>n+library.slots[s].length,0),64); assert.equal(library.species.length,8);
const animals=(await json(faunaSource+'Data/animal_catalog.json')).animals;
const faunaMeshes=(await json(faunaSource+'Data/mesh_catalog.json')).meshes;
const faunaPresets=(await json(faunaSource+'Data/appearance_presets.json')).presets;
const faunaMaterials=(await json(faunaSource+'Data/material_catalog.json')).materials;
await bytes(faunaSource+'LostOrbit_Fauna_V1_Master.blend');
assert.equal(animals.length,24);assert.equal(faunaMeshes.length,229);assert.equal(faunaPresets.length,72);
const faunaMaterialById=new Map(faunaMaterials.map(m=>[m.material_id,m]));
const faunaRoles=['Coat','Belly','Armor','Accent','Inner','Membrane'];
const faunaBegin=prefabs.length,faunaVariantBegin=faunaBegin+24;
const meshIds=new Set(faunaMeshes.map(m=>m.mesh_id));assert.equal(meshIds.size,229);
for(const [i,animal] of animals.entries()) {
    assert.equal(animal.species_index,i);assert.equal(animal.theme_index,Math.floor(i/4));
    assert.equal(animal.local_index,i%4);assert.equal(animal.parts.length,animal.part_count);
    assert.equal(animal.parts.reduce((n,p)=>n+p.triangles,0),animal.triangles);
    animal.parts.forEach((p,i)=>{assert.equal(p.part_index,i);assert.ok(meshIds.has(p.mesh_id));});
}
for(const [i,m] of faunaMeshes.entries()) {
    catalog.push({...m,asset_id:m.mesh_id,group:'FAUNA_PART',index:i,label_ko:m.slot,
                  glb:faunaSource+m.glb,fauna:true});
}
const appendAnimal=preset=>{
    const a=animals[preset.species_index];
    assert.ok(a&&preset.palette_index>=0&&preset.palette_index<3);
    assert.deepEqual(preset.source_meshes,a.parts.map(p=>p.mesh_id));
    prefabs.push({prefab_index:prefabs.length,prefab_id:preset.appearance_id,
        label_ko:'['+a.theme+'] '+a.label_ko+' / '+preset.label_ko,category:'fauna',species_index:a.species_index,
        palette_index:preset.palette_index,footprint_m:a.size_m,components:a.parts.map(part=>({asset_id:part.mesh_id,
            role:'fauna',fauna:true,material_overrides:preset.material_overrides,export_y_up_transform:{
                position_m:[0,0,0],rotation_xyzw:[0,0,0,1],scale:[1,1,1]}}))});
};
for(const a of animals) appendAnimal(faunaPresets.find(p=>p.species_index===a.species_index&&p.palette_index===0));
for(const a of animals) for(let palette=1;palette<3;++palette)
    appendAnimal(faunaPresets.find(p=>p.species_index===a.species_index&&p.palette_index===palette));
assert.equal(catalog.length,491);assert.equal(prefabs.length,114);
const roles=['Skin','Hair','Ivory','Fabric','Accent','Extra'];
const roleOf=(name,fauna)=>fauna?faunaRoles.indexOf(name.split('_').at(-1)):roles.indexOf(name);
const ids=new Map(catalog.map((a,i)=>[a.asset_id,i])); assert.equal(ids.size,catalog.length);
const groups=[...new Set(catalog.map(a=>a.group))];
const srgb=v=>v<=.0031308?v*12.92:1.055*v**(1/2.4)-.055;
const hex=s=>{assert.match(s,/^#[\da-f]{6}$/i);return [1,3,5].map(i=>parseInt(s.slice(i,i+2),16)/255);};
const finite=v=>assert.ok(v.every(Number.isFinite));
const add=(a,b)=>a.map((v,i)=>v+b[i]), mul=(a,b)=>a.map((v,i)=>v*b[i]);
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const rotate=(q,v)=>add(v,cross(q.slice(0,3),add(cross(q.slice(0,3),v),v.map(n=>q[3]*n))).map(n=>2*n));
const qmul=(a,b)=>[a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1],a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0],
    a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3],a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]];
const identity={position_m:[0,0,0],rotation_xyzw:[0,0,0,1],scale:[1,1,1]};
const corners=b=>Array.from({length:8},(_,i)=>[b[i&1?3:0],b[i&2?4:1],b[i&4?5:2]]);
const bounds=ps=>[0,1,2].map(i=>ps.reduce((n,p)=>Math.min(n,p[i]),Infinity))
    .concat([0,1,2].map(i=>ps.reduce((n,p)=>Math.max(n,p[i]),-Infinity)));
const buffer=(n,fn)=>{const b=Buffer.alloc(n);fn(b);return b;};
const floats=(b,o,vs)=>{finite(vs);vs.forEach((v,i)=>b.writeFloatLE(v,o+4*i));};
const string=s=>{const b=Buffer.from(s,'utf8');assert.ok(b.length>0&&b.length<=512);return Buffer.concat([buffer(2,h=>h.writeUInt16LE(b.length)),b]);};

// 파일에 포함된 인덱스·stride·오프셋을 검사하며 외부 텍스처 없는 GLB를 읽는다.
function glb(b) {
    assert.equal(b.readUInt32LE(0),0x46546c67);assert.equal(b.readUInt32LE(4),2);assert.equal(b.readUInt32LE(8),b.length);
    let doc,bin;
    for(let o=12;o<b.length;) {
        const n=b.readUInt32LE(o),t=b.readUInt32LE(o+4);o+=8;assert.ok(o+n<=b.length);
        if(t===0x4e4f534a)doc=JSON.parse(b.subarray(o,o+n).toString('utf8'));
        if(t===0x004e4942)bin=b.subarray(o,o+n);o+=n;
    }
    assert.ok(doc&&bin);
    const accessor=id=>{
        const a=doc.accessors[id],v=doc.bufferViews[a.bufferView];assert.ok(!a.sparse&&!a.normalized&&v.buffer===0);
        const size=({5121:1,5123:2,5125:4,5126:4})[a.componentType],count=({SCALAR:1,VEC3:3,VEC4:4})[a.type];assert.ok(size&&count);
        const start=(v.byteOffset||0)+(a.byteOffset||0),stride=v.byteStride||size*count;
        assert.ok(start+(a.count-1)*stride+count*size<=bin.length);
        const read=({5121:'readUInt8',5123:'readUInt16LE',5125:'readUInt32LE',5126:'readFloatLE'})[a.componentType];
        return Array.from({length:a.count},(_,i)=>Array.from({length:count},(_,j)=>bin[read](start+i*stride+j*size)));
    };
    return {doc,accessor};
}
const geometry=[],ranges=[],metadata=[],wallSlices=[];let vertexCount=0;
for(const asset of catalog) {
    const {doc,accessor}=glb(await bytes(asset.glb));assert.equal(doc.meshes.length,1);
    assert.ok(doc.nodes.every(n=>!n.matrix&&!n.translation&&!n.rotation&&!n.scale),asset.asset_id);
    const palette=Array(18).fill(1),vs=[],ps=[];
    for(const m of doc.materials) {
        const role=roleOf(m.name,asset.fauna);
        if(role>=0)palette.splice(role*3,3,...(m.pbrMetallicRoughness.baseColorFactor||[1,1,1]).slice(0,3).map(srgb));
    }
    for(const p of doc.meshes[0].primitives) {
        assert.equal(p.mode??4,4);
        const positions=accessor(p.attributes.POSITION),normals=accessor(p.attributes.NORMAL),indices=accessor(p.indices).flat();
        assert.equal(indices.length%3,0);
        const m=doc.materials[p.material],base=m.pbrMetallicRoughness.baseColorFactor||[1,1,1,1],role=roleOf(m.name,asset.fauna)+1;
        const e=(m.emissiveFactor||[0,0,0]).map(v=>v*(m.extensions?.KHR_materials_emissive_strength?.emissiveStrength||1));
        const glow=Math.min(16,Math.max(...e)/Math.max(.001,...base.slice(0,3)));
        for(const i of indices) {
            assert.ok(i>=0&&i<positions.length);const n=normals[i],length=Math.hypot(...n);assert.ok(length>.001);
            ps.push(positions[i]);vs.push(...positions[i],...n.map(v=>v/length),...base.slice(0,3).map(srgb),role,base[3]??1,glow);
        }
    }
    finite(vs);const count=vs.length/12;assert.equal(count/3,asset.triangles,asset.asset_id);
    geometry.push(buffer(vs.length*4,b=>floats(b,0,vs)));ranges.push([vertexCount,count]);vertexCount+=count;
    metadata.push({bounds:bounds(ps),palette,group:groups.indexOf(asset.group)});
    // 허리 아래 단면에서 연결된 X 구간을 합쳐 문틀의 빈 공간을 보존한다.
    const slices=[];
    if(asset.group==='BUILD_MODULE') for(let i=0;i<ps.length;i+=3) {
        const points=[];
        for(let j=0;j<3;++j) {
            const a=ps[i+j],b=ps[i+(j+1)%3];
            if((a[1]>.6)===(b[1]>.6))continue;
            const t=(.6-a[1])/(b[1]-a[1]);points.push(a.map((v,k)=>v+(b[k]-v)*t));
        }
        if(points.length===2)slices.push(bounds(points));
    }
    slices.sort((a,b)=>a[0]-b[0]);
    const merged=[];
    for(const b of slices) {
        const last=merged.at(-1);
        if(last&&b[0]<=last[3]+.0001) {
            for(let k=0;k<3;++k){last[k]=Math.min(last[k],b[k]);last[k+3]=Math.max(last[k+3],b[k+3]);}
        } else merged.push(b.slice());
    }
    wallSlices.push(merged);
}
assert.ok(metadata[7].bounds[2]>0 && metadata[52].bounds[5]<0,'GLB face +Z and pack -Z');
const appearanceData=profiles.map((p,i)=>{
    assert.equal(p.profile_index,i);assert.ok(p.race_index>=0&&p.race_index<8);
    const parts=slots.map(slot=>{
        const index=p.parts[slot];if(index===-1)return -1;const a=library.slots[slot][index];assert.equal(a.index,index);
        const id=ids.get(a.asset_id);assert.ok(Number.isInteger(id)&&id<64);return id;
    });
    assert.ok(parts[0]>=0&&parts[1]>=0&&parts[2]>=0);
    const a=p.appearance,v=library.appearance_values;
    const colors=[v.skin[a.skin],v.hair_color[a.hair_color],...v.outfit_palette[a.outfit_palette]].flatMap(hex);
    colors.push(1,1,1);
    return buffer(136,b=>{parts.forEach((n,j)=>b.writeInt32LE(n,j*4));floats(b,48,colors);b.writeFloatLE(library.gender_frame_width_scale[p.gender_index],120);
        b.writeInt32LE(p.equipment.main_hand,124);b.writeInt32LE(p.equipment.off_hand,128);b.writeInt32LE(p.race_index,132);});
});
const prefabData=[],components=[],collisionBoxes=[],collisionRanges=[],buildingInteriors=[],buildingDoors=[],buildingLayouts=[];
const buildingStations=[],stationRanges=[];
const modelsForLayout=new Map(catalog.map((a,i)=>[a.asset_id,metadata[i]]));
for(const [i,p] of prefabs.entries()) {
    assert.equal(p.prefab_index,i);const rootTransform=p.root_transform_export_y_up||identity,ps=[],first=components.length;
    const collisionFirst=collisionBoxes.length;
    const furniture=layoutFurniture(p,modelsForLayout);
    const openWindows=p.category==='building' ? p.components
        .filter(c=>c.role==='window'&&c.asset_id.endsWith('_WindowInsert'))
        .map(c=>{
            const model=metadata[ids.get(c.asset_id)], t=c.export_y_up_transform;
            const box=bounds(corners(model.bounds)
                .map(v=>add(t.position_m,rotate(t.rotation_xyzw,mul(v,t.scale)))));
            return {component:c.component_index,box};
        }) : [];
    const usableWindows=new Set();
    const buildingComponentStart=components.length;
    if(p.category==='building') {
        assert.deepEqual(rootTransform,identity,'building root coordinate system');
        buildingInteriors.push([0,-p.footprint_m[1],p.footprint_m[0],0]);
        buildingLayouts.push({index:i,furniture:[...furniture].map(([component,v])=>({component,wall:v.wall,bounds:v.bounds}))});
        const stationFirst=buildingStations.length;
        for(const c of p.components.filter(c=>c.role==='furniture')) {
            const part=c.part_index;
            const kind=[0,1,24].includes(part)?1:[2,22].includes(part)?2:[6,7].includes(part)?3:
                [4,5,8,15,18,19,20,30,34,35].includes(part)?0:-1;
            if(kind<0)continue;
            const b=furniture.get(c.component_index).bounds;
            buildingStations.push([kind,(b[0]+b[2])*.5,(b[1]+b[3])*.5]);
        }
        stationRanges.push([stationFirst,buildingStations.length-stationFirst]);
    }
    for(const c of p.components) {
        const model=ids.get(c.asset_id);assert.ok(Number.isInteger(model));
        const t=furniture.get(c.component_index)?.transform||c.export_y_up_transform;
        const position=add(rootTransform.position_m,rotate(rootTransform.rotation_xyzw,mul(t.position_m,rootTransform.scale)));
        const rotation=qmul(rootTransform.rotation_xyzw,t.rotation_xyzw),scale=mul(rootTransform.scale,t.scale);
        assert.ok(Math.abs(Math.hypot(...rotation)-1)<.001&&scale.every(v=>v>0));
        const palette=metadata[model].palette.slice();
        for(const [name,value] of Object.entries(c.material_overrides||{})) {
            const role=c.fauna?faunaRoles.indexOf(name):roles.indexOf(name);if(role<0)continue;
            if(c.fauna) {
                const material=faunaMaterialById.get(value);assert.ok(material,'fauna material '+value);
                palette.splice(role*3,3,...material.base_color_linear_rgba.slice(0,3).map(srgb));continue;
            }
            let color=value;
            if(!value.startsWith('#')){const [theme,key]=value.split('_');color=themes.find(t=>t.code===theme)?.[key];}
            assert.ok(color,`material ${value}`);palette.splice(role*3,3,...hex(color));
        }
        // 벽 방향을 보존하고, 가릴 면은 카메라와 건물 회전으로 결정한다.
        let flags=(['roof','ceiling'].includes(c.role)?1:0)|
            (c.role==='door'?2:0)|(c.role==='furniture'?4:0);
        if(p.category==='building') {
            flags|=({wall_west:8,wall_east:16,wall_north:32,wall_south:64})[c.role]||0;
            if(['window','door','corner'].includes(c.role)) {
                const [x,y]=c.position_m,[w,d]=p.footprint_m;
                const distances=[Math.abs(x),Math.abs(x-w),Math.abs(y-d),Math.abs(y)];
                const nearest=Math.min(...distances);
                distances.forEach((v,k)=>{if(v<=nearest+.1)flags|=[8,16,32,64][k];});
            }
        }
        components.push(buffer(120,b=>{b.writeInt32LE(model);b.writeUInt32LE(flags,4);floats(b,8,[...position,...rotation,...scale,...palette]);}));
        ps.push(...corners(metadata[model].bounds).map(p=>add(position,rotate(rotation,mul(p,scale)))));
        if(p.category==='building'&&c.role==='door') {
            assert.deepEqual(rotation,[0,0,0,1],'door hinge convention');
            const b=bounds(corners(metadata[model].bounds).map(v=>add(position,rotate(rotation,mul(v,scale)))));
            buildingDoors.push([b[0],b[2],b[3],b[5],position[0],position[2]]);
        }
        // 지붕·바닥·문짝 장식은 제외한다. 단면 렌더링으로 숨긴 벽도 충돌은 유지한다.
        if(p.category==='building'&&(c.role.startsWith('wall_')||c.role==='corner')) {
            assert.ok(Math.abs(rotation[0])+Math.abs(rotation[2])<.0001,'upright building walls');
            const yaw=2*Math.atan2(rotation[1],rotation[3]);
            assert.ok(Math.abs(Math.sin(2*yaw))<.0001,'axis-aligned prefab modules');
            assert.ok(wallSlices[model].length>0,'wall collision slice');
            for(const box of wallSlices[model]) {
                const b=bounds(corners(box).map(v=>add(position,rotate(rotation,mul(v,scale)))));
                const along=b[3]-b[0]>b[5]-b[2]?0:2;
                const across=2-along;
                const isWindowWall=c.asset_id.endsWith('_WallWindow')||c.asset_id.endsWith('_WallShopfront');
                const opening=isWindowWall && openWindows.find(({box:w})=>
                    w[1]<=1.12&&w[4]>=2&&w[along]>b[along]+.04&&w[along+3]<b[along+3]-.04&&
                    w[across]<b[across+3]&&w[across+3]>b[across]&&w[along+3]-w[along]>.7);
                const addWall=(low,high,vaultable=false)=>{
                    const piece=b.slice();
                    piece[along]=low;piece[along+3]=high;
                    collisionBoxes.push([piece[0],piece[2],piece[3],piece[5],vaultable]);
                };
                if(opening) {
                    // 창문 아래턱만 넘기고 기둥 쪽은 기존 충돌을 유지한다.
                    const lo=opening.box[along]+.05,hi=opening.box[along+3]-.05;
                    addWall(b[along],lo);
                    addWall(lo,hi,true);
                    addWall(hi,b[along+3]);
                    usableWindows.add(opening.component);
                } else addWall(b[along],b[along+3]);
            }
        }
    }
    for(const index of usableWindows) {
        const component=components[buildingComponentStart+index];
        assert.equal(p.components[index].component_index,index,'window component index');
        component.writeUInt32LE(component.readUInt32LE(4)|128,4);
    }
    if(p.category==='building')collisionRanges.push([collisionFirst,collisionBoxes.length-collisionFirst]);
    prefabData.push(buffer(32,b=>{b.writeUInt32LE(first);b.writeUInt32LE(components.length-first,4);floats(b,8,bounds(ps));}));
}
const header=buffer(28,b=>{b.write('LOV4');[4,catalog.length,vertexCount,128,prefabs.length,components.length].forEach((n,i)=>b.writeUInt32LE(n,4+i*4));});
const binary=Buffer.concat([header,...ranges.map(r=>buffer(8,b=>r.forEach((n,i)=>b.writeUInt32LE(n,i*4)))),...geometry,...appearanceData,
    ...metadata.map(m=>buffer(100,b=>{floats(b,0,[...m.bounds,...m.palette]);b.writeUInt32LE(m.group,96);})),...prefabData,...components,
    ...catalog.flatMap(a=>[string(a.label_ko),string(a.asset_id)]),...prefabs.flatMap(p=>[string(p.label_ko),string(p.prefab_id)])]);
const generated='// Generated by Tools/BlenderAssetPacker.mjs. 원본 JSON의 인덱스를 유지한다.\n#pragma once\n\nnamespace BlenderAssets\n{\n'+
    `    constexpr int MeshCount = ${catalog.length}, AppearanceCount = 128, PrefabCount = ${prefabs.length}, PartCount = 64;\n`+
    `    constexpr int FaunaBegin = ${faunaBegin}, FaunaVariantBegin = ${faunaVariantBegin}, FaunaSpeciesCount = 24;\n`+
    groups.map(g=>`    constexpr int ${g} = ${catalog.findIndex(a=>a.group===g)};`).join('\n')+'\n}\n';
assert.equal(collisionRanges.length,24);
assert.equal(buildingDoors.length,24);
const number=n=>Math.abs(n)<.000001?'0':String(Number(n.toFixed(6)));
const collisionHeader='// Generated by Tools/BlenderAssetPacker.mjs. GLB 벽 단면 기반, OpenGL 독립.\n#pragma once\n\nnamespace BlenderCollision\n{\n'+
    '    struct Box { double minX, minY, maxX, maxY; };\n    struct Range { int first, count; };\n'+
    '    struct Door { Box closed; double hingeX, hingeY; };\n'+
    '    struct Station { int kind; double x, y; };\n'+
    '    inline constexpr Station Stations[] = {\n'+buildingStations.map(b=>'        {'+b.map(number).join(', ')+'},').join('\n')+'\n    };\n'+
    '    inline constexpr Range StationRanges[] = {\n'+stationRanges.map(b=>'        {'+b.join(', ')+'},').join('\n')+'\n    };\n'+
    '    struct Wall { double minX, minY, maxX, maxY; bool vaultable; };\n'+
    '    inline constexpr Wall Walls[] = {\n'+collisionBoxes.map(b=>'        {'+b.slice(0,4).map(number).join(', ')+', '+b[4]+'},').join('\n')+'\n    };\n'+
    '    inline constexpr Range Buildings[] = {\n'+collisionRanges.map(b=>'        {'+b.join(', ')+'},').join('\n')+'\n    };\n'+
    '    inline constexpr Box Interiors[] = {\n'+buildingInteriors.map(b=>'        {'+b.map(number).join(', ')+'},').join('\n')+'\n    };\n'+
    '    inline constexpr Door Doors[] = {\n'+buildingDoors.map(b=>'        {{'+b.slice(0,4).map(number).join(', ')+'}, '+b.slice(4).map(number).join(', ')+'},').join('\n')+'\n    };\n}\n';
const manifest=JSON.stringify({schema:4,faunaSource:'LostOrbit_Fauna_v1',source:'LostOrbit_Companion_v2',format:'shared GLB geometry + 12-slot appearances + prefab components',
    exportUp:'+Y',exportForward:'+Z',actualFaceForward:'+Z',modelCount:catalog.length,appearanceCount:128,prefabCount:prefabs.length,faunaSpeciesCount:24,faunaAppearanceCount:72,componentCount:components.length,
    vertexCount,byteLength:binary.length,sha256:createHash('sha256').update(binary).digest('hex'),
    groups:groups.map(g=>({name:g,first:catalog.findIndex(a=>a.group===g),count:catalog.filter(a=>a.group===g).length})),
    models:catalog.map((a,i)=>({id:a.asset_id,label:a.label_ko,group:a.group,index:a.index,...metadata[i],first:ranges[i][0],vertices:ranges[i][1]})),
    prefabs:prefabs.map((p,i)=>({id:p.prefab_id,label:p.label_ko,category:p.category,index:i,components:p.components.length,species:p.species_index,palette:p.palette_index})),
    buildingLayouts,
    inputs:Object.fromEntries([...inputs].sort(([a],[b])=>a.localeCompare(b,'en')))},null,2)+'\n';
if(process.argv.includes('--check')) {
    assert.deepEqual(await readFile(path.join(destination,'models.bin')),binary,'current packed models');
    assert.equal((await readFile(path.join(destination,'manifest.json'),'utf8')).replace(/\r\n/g,'\n'),manifest,'current manifest');
    assert.equal((await readFile(path.join(root,'SimpleGame/BlenderAssetIds.h'),'utf8')).replace(/^\uFEFF/,'').replace(/\r\n/g,'\n'),generated,'generated IDs');
    assert.equal((await readFile(path.join(root,'SimpleGame/BlenderCollisionData.h'),'utf8')).replace(/\s/g,''),collisionHeader.replace(/\s/g,''),'generated wall collisions and furniture stations');
} else {
    await mkdir(destination,{recursive:true});await writeFile(path.join(destination,'models.bin'),binary);
    await writeFile(path.join(destination,'manifest.json'),manifest);await writeFile(path.join(root,'SimpleGame/BlenderAssetIds.h'),'\uFEFF'+generated);
    await writeFile(path.join(root,'SimpleGame/BlenderCollisionData.h'),collisionHeader);
}
console.log(`PASS: Companion + Fauna: ${catalog.length} shared meshes, 128 NPC appearances, 24 animals/72 palettes, ${prefabs.length} prefabs/${components.length} components, ${vertexCount/3} triangles, ${binary.length} bytes`);
