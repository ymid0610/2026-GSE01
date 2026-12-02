import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {layoutFurniture} from '../Tools/BuildingLayout.mjs';

const root=new URL('../SimpleGame/Assets/Models/',import.meta.url);
const json=async name=>JSON.parse((await readFile(new URL(name,root),'utf8')).replace(/^\uFEFF/,''));
const source=(await json('LostOrbit_Companion_v2/Data/prefab_library.json')).prefabs;
const manifest=await json('BlenderRuntime/manifest.json');
const models=new Map(manifest.models.map(m=>[m.id,m]));
let count=0;
for(const prefab of source.filter(p=>p.category==='building')) {
    const layout=layoutFurniture(prefab,models);
    assert.deepEqual([...layout], [...layoutFurniture(prefab,models)],'deterministic placement');
    const [width,depth]=prefab.footprint_m, boxes=[];
    const door=prefab.components.find(c=>c.role==='door');
    const model=models.get(door.asset_id);
    const doorX=door.export_y_up_transform.position_m[0]+(model.bounds[0]+model.bounds[3])*.5;
    for(const [component,item] of layout) {
        const [left,top,right,bottom]=item.bounds;
        assert.ok(left>=.21999 && right<=width-.21999 && top>=-depth+.21999 && bottom<=-.21999,
                  'furniture stays within walls');
        assert.ok(Math.min(left,width-right,top+depth,-bottom)<.22001,'furniture touches a wall margin');
        assert.ok(!(left<doorX+.85&&right>doorX-.85&&top<.4&&bottom>-1.45),'door approach remains clear');
        for(const b of boxes)assert.ok(!(left<b[2]+.15999&&right>b[0]-.15999&&top<b[3]+.15999&&bottom>b[1]-.15999),
                                       'furniture does not overlap neighbors');
        boxes.push(item.bounds);
        const packed=manifest.buildingLayouts[prefab.prefab_index].furniture.find(f=>f.component===component);
        assert.deepEqual(packed.bounds,item.bounds,'packed layout matches placement');
        ++count;
    }
    assert.equal(layout.size,prefab.components.filter(c=>c.role==='furniture').length,'all furniture retained');
}
console.log(`PASS: 24 buildings / ${count} furniture pieces; wall placement, spacing, entrance clearance, deterministic packing`);
