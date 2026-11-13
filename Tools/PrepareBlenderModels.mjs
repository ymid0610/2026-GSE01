// Prepare renderer data from the authoritative Blender exports; never modifies the .blend.
// node Tools/PrepareBlenderModels.mjs [--check]
import {readFile, writeFile, mkdir} from 'node:fs/promises';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';

const root = fileURLToPath(new URL('../', import.meta.url));
const models = path.join(root, 'SimpleGame/Assets/Models');
const blender = path.join(models, 'LostOrbit_LowPoly/Blender');
const destination = path.join(models, 'BlenderRuntime');
const slots = ['body', 'hair', 'face', 'upper', 'lower', 'footwear', 'headgear', 'backpack', 'accessory'];
const roles = ['NPC_Skin', 'NPC_Hair', 'NPC_Primary', 'NPC_Secondary', 'NPC_Accent'];
const inputs = new Map();
async function read(filename) {
    const bytes = await readFile(filename);
    inputs.set(path.relative(root, filename).replaceAll('\\', '/'), createHash('sha256').update(bytes).digest('hex'));
    return bytes.toString('utf8').replace(/^\uFEFF/, '');
}
// Record the source revisions. Export OBJ/MTL again after editing a .blend.
const sources = ['LostOrbit_Modeling_Master.blend', 'LostOrbit_Verda_Field_Kit.blend',
                 'LostOrbit_Runtime_Scenery.blend'];
for (const source of sources) await read(path.join(blender, source));
const library = JSON.parse(await read(path.join(blender, 'Data/part_library.json')));
const residents = JSON.parse(await read(path.join(blender, 'Data/npc_appearance_210.json'))).npcs;
const palettes = JSON.parse(await read(path.join(blender, 'Data/materials_and_palettes.json')));
const catalog = JSON.parse(await read(path.join(blender, 'Data/mesh_catalog.json'))).assets;
const srgb = v => v <= 0.0031308 ? v * 12.92 : 1.055 * v ** (1 / 2.4) - 0.055;
function hex(text) {
    assert.match(text, /^#[0-9a-f]{6}$/i);
    return [1, 3, 5].map(i => parseInt(text.slice(i, i + 2), 16) / 255);
}
const finite = values => assert.ok(values.every(Number.isFinite), 'finite numeric data');
const meshData = [], ranges = [], names = [], labels = [];
let firstVertex = 0;
async function mesh(filename, name, label, targetSpan = 0) {
    const positions = [], normals = [], triangles = [], materials = new Map();
    let material;
    const source = await read(filename);
    // Blender's single material library is relative to its OBJ, not the process working directory.
    for (const line of source.split(/\r?\n/)) {
        const [tag, ...values] = line.trim().split(/\s+/);
        if (tag !== 'mtllib') continue;
        let active;
        for (const row of (await read(path.join(path.dirname(filename), values.join(' ')))).split(/\r?\n/)) {
            const [key, ...v] = row.trim().split(/\s+/);
            if (key === 'newmtl') {
                active = {name: v.join(' '), color: [1, 1, 1], alpha: 1, emission: [0, 0, 0]};
                materials.set(active.name, active);
            } else if (active && key === 'Kd') active.color = v.map(Number);
            else if (active && key === 'Ke') active.emission = v.map(Number);
            else if (active && key === 'd') active.alpha = Number(v[0]);
        }
    }
    const index = (text, length) => {
        const n = Number(text), i = n > 0 ? n - 1 : length + n;
        assert.ok(Number.isInteger(n) && n !== 0 && i >= 0 && i < length, `OBJ index: ${filename}`);
        return i;
    };
    for (const line of source.split(/\r?\n/)) {
        const [tag, ...values] = line.trim().split(/\s+/);
        if (tag === 'v') {
            const v = values.map(Number); finite(v);
            assert.equal(v.length, 3, 'position');
            positions.push(v);
        } else if (tag === 'vn') {
            const n = values.map(Number); finite(n); assert.equal(n.length, 3); normals.push(n);
        } else if (tag === 'usemtl') {
            material = materials.get(values.join(' '));
            assert.ok(material, `missing MTL material: ${filename}`);
        } else if (tag === 'f') {
            assert.ok(material, `face has no Blender material: ${filename}`);
            assert.ok(values.length >= 3);
            const face = values.map(token => {
                const [p, , n] = token.split('/');
                return {p: positions[index(p, positions.length)], n: n ? normals[index(n, normals.length)] : null};
            });
            for (let i = 1; i + 1 < face.length; ++i) {
                const tri = [face[0], face[i], face[i + 1]];
                const a = tri[1].p.map((v, k) => v - tri[0].p[k]);
                const b = tri[2].p.map((v, k) => v - tri[0].p[k]);
                const cross = [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]];
                const length = Math.hypot(...cross);
                if (length < 1e-12) continue;
                for (const v of tri) {
                    const normal = v.n || cross;
                    const normalLength = Math.hypot(...normal); assert.ok(normalLength > 0);
                    const color = material.color.map(srgb);
                    assert.equal(color.length, 3);
                    const role = roles.indexOf(material.name) + 1;
                    const alpha = material.alpha;
                    const glow = Math.min(16, Math.max(...material.emission) / Math.max(0.001, ...material.color));
                    const vertex = [...v.p.slice(0, 3), ...normal.map(n => n / normalLength), ...color, role, alpha, glow];
                    finite(vertex); assert.ok(alpha >= 0 && alpha <= 1);
                    triangles.push(vertex);
                }
            }
        }
    }
    assert.ok(triangles.length > 0 && triangles.length % 3 === 0, name);
    if (targetSpan) {
        // Uniform scaling preserves the model, pivot and NPC/town layout; no per-axis distortion.
        const bounds = [0, 1, 2].map(axis => {
            const values = triangles.map(v => v[axis]);
            return [values.reduce((a, b) => Math.min(a, b)), values.reduce((a, b) => Math.max(a, b))];
        });
        const span = Math.max(bounds[0][1] - bounds[0][0], bounds[2][1] - bounds[2][0]);
        const scale = targetSpan / span;
        for (const vertex of triangles) for (let axis = 0; axis < 3; ++axis) vertex[axis] *= scale;
    }
    const buffer = Buffer.alloc(triangles.length * 48);
    let offset = 0;
    for (const v of triangles) for (const n of v) { buffer.writeFloatLE(n, offset); offset += 4; }
    ranges.push([firstVertex, triangles.length]); names.push(name); labels.push(label);
    firstVertex += triangles.length; meshData.push(buffer);
}
async function authored(name, span = 0) {
    const entry = catalog.find(asset => asset.mesh_name === name);
    assert.ok(entry, `catalog entry ${name}`);
    await mesh(path.join(blender, entry.obj), name, entry.label_ko || name.split('_').at(-1), span);
}
// The groups and their indices match BlenderModels::Model, Region, Scenery and Facility.
const partModels = new Map();
for (const slot of slots) for (const [index, part] of library.slots[slot].entries()) {
    assert.equal(part.index, index, 'stable slot indices');
    partModels.set(`${slot}:${part.index}`, names.length);
    await authored(part.mesh_name);
}
assert.equal(ranges.length, 37);
for (const [id, region] of ['VER', 'NIV', 'SOL', 'MYC', 'ORB', 'NEX'].entries()) {
    const entries = catalog.filter(entry => entry.category === 'environment' && entry.biome_id === id)
        .sort((a, b) => a.index - b.index);
    assert.equal(entries.length, 12, region);
    for (const [index, entry] of entries.entries()) {
        assert.equal(entry.index, index);
        assert.ok(entry.mesh_name.startsWith(`LO_ENV_${region}_`));
        await authored(entry.mesh_name, id === 0 && index === 0 ? 1.9 : 0);
    }
}
const facilities = catalog.filter(entry => entry.category === 'shared').sort((a, b) => a.index - b.index);
assert.equal(facilities.length, 16);
for (const [index, entry] of facilities.entries()) {
    assert.equal(entry.index, index);
    await authored(entry.mesh_name, [2.4, 2.4, 1.7][index] ?? 0);
}
assert.equal(new Set(names).size, catalog.length, 'all original Blender assets are packed');
const extensions = [
    ['Environment/VER', 'LO_ENV_VER_012_Building_FieldRelay', '통신 전초소'],
    ['Environment/VER', 'LO_ENV_VER_013_Tree_LanternVine', '발광 덩굴나무'],
    ['Environment/VER', 'LO_ENV_VER_014_Ruin_RootGate', '뿌리에 감긴 고대 유적'],
    ['Environment/VER', 'LO_ENV_VER_015_Prop_OxygenCache', '산소 보급대'],
    ['Runtime', 'LO_RUNTIME_000_Beast', '돌껍질 야수'],
    ['Runtime', 'LO_RUNTIME_001_Terrain', '베르다 숲 지면'],
    ['Runtime', 'LO_RUNTIME_002_Road', '마을 연결 도로'],
    ['Runtime', 'LO_RUNTIME_003_TownFoundation', '정착지 바닥'],
    ['Runtime', 'LO_RUNTIME_004_TownLane', '정착지 중앙 통로'],
];
for (const [folder, name, label] of extensions) {
    await mesh(path.join(blender, 'Exports', folder, `${name}.obj`), name, label);
}
assert.equal(ranges.length, 134);
assert.equal(residents.length, 210);
assert.deepEqual(residents.map(n => n.agent_id).sort((a,b)=>a-b), Array.from({length:210}, (_,i)=>i+1));
const appearances = Buffer.alloc(211 * 96);
for (let id = 0; id <= 210; ++id) {
    const npc = residents.find(n => n.agent_id === (id || 1));
    const a = npc.appearance;
    let offset = id * 96;
    for (const slot of slots) {
        const part = npc.parts[slot];
        assert.ok(Number.isInteger(part) && part >= -1, 'valid part index');
        const model = part < 0 ? -1 : partModels.get(`${slot}:${part}`);
        assert.ok(Number.isInteger(model), `NPC ${id}: ${slot}`);
        if (['body','face','upper','lower','footwear','headgear','backpack'].includes(slot)) assert.ok(model >= 0);
        appearances.writeInt32LE(model, offset); offset += 4;
    }
    const colors = [palettes.skin_colors[a.skin_index], palettes.hair_colors[a.hair_color_index],
        palettes.resident_primary_colors[a.primary_color_index], palettes.resident_secondary_colors[a.primary_color_index],
        palettes.accent_colors[a.accent_color_index]];
    for (const color of colors) for (const n of hex(color)) { appearances.writeFloatLE(n, offset); offset += 4; }
}
const header = Buffer.alloc(20);
header.write('LOBM'); header.writeUInt32LE(2, 4); header.writeUInt32LE(ranges.length, 8);
header.writeUInt32LE(firstVertex, 12); header.writeUInt32LE(211, 16);
const rangeData = Buffer.alloc(ranges.length * 8);
ranges.forEach(([first,count], i) => {rangeData.writeUInt32LE(first,i*8); rangeData.writeUInt32LE(count,i*8+4);});
const labelData = labels.flatMap(label => {
    const bytes = Buffer.from(label, 'utf8');
    assert.ok(bytes.length > 0 && bytes.length <= 128, label);
    return [Buffer.from([bytes.length]), bytes];
});
const binary = Buffer.concat([header, rangeData, ...meshData, appearances, ...labelData]);
const manifest = JSON.stringify({schema:2, sources:sources.map(source => `LostOrbit_LowPoly/Blender/${source}`),
    exportUp:'+Y', exportForward:'+Z', modelCount:ranges.length, residentCount:210, vertexCount:firstVertex,
    byteLength:binary.length, sha256:createHash('sha256').update(binary).digest('hex'),
    models:names.map((name,i)=>({name,label:labels[i],first:ranges[i][0],vertices:ranges[i][1]})),
    inputs:Object.fromEntries([...inputs].sort(([a],[b])=>a < b ? -1 : a > b ? 1 : 0))}, null, 2) + '\n';
if (process.argv.includes('--check')) {
    assert.deepEqual(await readFile(path.join(destination, 'models.bin')), binary, 'prepared geometry is current');
    assert.equal(await readFile(path.join(destination, 'manifest.json'),'utf8'), manifest, 'prepared manifest is current');
} else {
    await mkdir(destination, {recursive:true});
    await writeFile(path.join(destination, 'models.bin'), binary);
    await writeFile(path.join(destination, 'manifest.json'), manifest);
}
console.log(`PASS: ${ranges.length} shared meshes, ${firstVertex / 3} triangles, 210 resident appearances, ${binary.length} bytes. Game build/run not performed.`);
