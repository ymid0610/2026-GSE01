// 원본 프리팹을 보존하고, 게임용 가구 배치만 벽을 따라 재구성한다.
import assert from 'node:assert/strict';

const rotate=(angle,x,y)=>[x*Math.cos(angle)-y*Math.sin(angle),x*Math.sin(angle)+y*Math.cos(angle)];
const overlaps=(a,b,gap=0)=>a[0]<b[2]+gap&&a[2]>b[0]-gap&&a[1]<b[3]+gap&&a[3]>b[1]-gap;

export function layoutFurniture(prefab, models) {
    if(prefab.category!=='building')return new Map();
    const [width,depth]=prefab.footprint_m, inset=.22, gap=.16;
    const door=prefab.components.find(c=>c.role==='door');
    assert.ok(door,'building entrance');
    const doorModel=models.get(door.asset_id),doorTransform=door.export_y_up_transform;
    const doorX=doorTransform.position_m[0]+(doorModel.bounds[0]+doorModel.bounds[3])*.5;
    const entrance=[doorX-.85,-1.45,doorX+.85,.4];
    const occupied=[],result=new Map();
    const furniture=prefab.components.filter(c=>c.role==='furniture').map(c=>{
        const b=models.get(c.asset_id).bounds,s=c.export_y_up_transform.scale;
        return {c,b,area:(b[3]-b[0])*s[0]*(b[5]-b[2])*s[2]};
    }).sort((a,b)=>b.area-a.area||a.c.component_index-b.c.component_index);
    for(const {c,b} of furniture) {
        let best;
        const original=c.export_y_up_transform,scale=original.scale;
        for(const [wall,baseAngle] of [['north',0],['west',-Math.PI/2],['east',Math.PI/2],['south',Math.PI]]) {
            // 침상처럼 긴 가구는 긴 변을 벽과 나란히 둬 통로 쪽 돌출을 줄인다.
            const angle=baseAngle+((b[5]-b[2])*scale[2]>(b[3]-b[0])*scale[0]*1.3?Math.PI/2:0);
            const corners=[0,1,2,3].map(i=>rotate(angle,b[i&1?3:0]*scale[0],b[i&2?5:2]*scale[2]));
            const bounds=[Math.min(...corners.map(p=>p[0])),Math.min(...corners.map(p=>p[1])),
                          Math.max(...corners.map(p=>p[0])),Math.max(...corners.map(p=>p[1]))];
            const horizontal=wall==='north'||wall==='south';
            const span=horizontal?width:depth;
            for(let along=inset;along<=span-inset;along+=.05) {
                const centerX=(bounds[0]+bounds[2])*.5,centerY=(bounds[1]+bounds[3])*.5;
                const x=horizontal?along-centerX:wall==='west'?inset-bounds[0]:width-inset-bounds[2];
                const y=!horizontal?-along-centerY:wall==='north'?-depth+inset-bounds[1]:-inset-bounds[3];
                const placed=[bounds[0]+x,bounds[1]+y,bounds[2]+x,bounds[3]+y];
                if(placed[0]<inset-.00001||placed[2]>width-inset+.00001||
                   placed[1]<-depth+inset-.00001||placed[3]>-inset+.00001||
                   overlaps(placed,entrance)||occupied.some(box=>overlaps(placed,box,gap)))continue;
                const cost=(x-original.position_m[0])**2+(y-original.position_m[2])**2;
                if(!best||cost<best.cost)best={cost,wall,bounds:placed,transform:{
                    position_m:[x,original.position_m[1],y],
                    rotation_xyzw:[0,-Math.sin(angle/2),0,Math.cos(angle/2)],scale:scale.slice()}};
            }
        }
        assert.ok(best,`${prefab.prefab_id}: no wall placement for ${c.asset_id}`);
        occupied.push(best.bounds);result.set(c.component_index,best);
    }
    return result;
}
