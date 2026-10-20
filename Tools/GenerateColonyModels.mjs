import {mkdir,writeFile} from 'node:fs/promises';
const out=new URL('../SimpleGame/Assets/Models/',import.meta.url);await mkdir(out,{recursive:true});
let vertices=[],faces=[],color=[.7,.75,.77];
const sub=(a,b)=>a.map((v,i)=>v-b[i]),cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
function tri(a,b,c){let n=cross(sub(b,a),sub(c,a)),d=Math.hypot(...n)||1;n=n.map(v=>v/d);const ids=[a,b,c].map(p=>{vertices.push({p,n,c:color});return vertices.length;});faces.push(ids);}
function quad(a,b,c,d){tri(a,b,c);tri(a,c,d);}
function box(x,y,z,sx,sy,sz,c){color=c;const p=[[-1,-1,-1],[1,-1,-1],[1,1,-1],[-1,1,-1],[-1,-1,1],[1,-1,1],[1,1,1],[-1,1,1]].map(p=>[x+p[0]*sx/2,y+p[1]*sy/2,z+p[2]*sz/2]);for(const q of [[0,3,2,1],[4,5,6,7],[0,4,7,3],[1,2,6,5],[3,7,6,2],[0,1,5,4]])quad(...q.map(i=>p[i]));}
function sphere(x,y,z,sx,sy,sz,c){color=c;const p=(u,v)=>[x+Math.cos(u)*Math.sin(v)*sx,y+Math.cos(v)*sy,z+Math.sin(u)*Math.sin(v)*sz];for(let row=0;row<6;row++)for(let col=0;col<10;col++){const u=col*Math.PI/5,v=row*Math.PI/6;quad(p(u,v),p(u+Math.PI/5,v),p(u+Math.PI/5,v+Math.PI/6),p(u,v+Math.PI/6));}}
function cylinder(x,y,z,r,h,c,n=10){color=c;for(let i=0;i<n;i++){const a=i*Math.PI*2/n,b=(i+1)*Math.PI*2/n,p=[x+Math.cos(a)*r,y,z+Math.sin(a)*r],q=[x+Math.cos(b)*r,y,z+Math.sin(b)*r],t=[p[0],y+h,p[2]],s=[q[0],y+h,q[2]];quad(p,t,s,q);tri([x,y+h,z],s,t);tri([x,y,z],p,q);}}
async function save(name){let s='# Lost Orbit reusable low-poly model / Y up / vertex RGB\n';s+=vertices.map(v=>'v '+v.p.map(n=>n.toFixed(5)).join(' ')+' '+v.c.join(' ')).join('\n')+'\n';s+=vertices.map(v=>'vn '+v.n.map(n=>n.toFixed(5)).join(' ')).join('\n')+'\n';s+=faces.map(f=>'f '+f.map(i=>i+'//'+i).join(' ')).join('\n')+'\n';await writeFile(new URL(name+'.obj',out),s);vertices=[];faces=[];}
box(0,.82,0,.5,.65,.3,[.85,.88,.85]);box(0,.86,-.23,.35,.48,.2,[.35,.44,.48]);
sphere(0,1.43,0,.34,.33,.31,[.86,.91,.92]);sphere(0,1.45,.19,.27,.18,.14,[.07,.2,.24]);
for(const x of [-.34,.34]){cylinder(x,.55,0,.11,.52,[.68,.74,.76],8);sphere(x,.54,.01,.12,.12,.12,[.16,.24,.28]);}
for(const x of [-.15,.15]){box(x,.28,0,.2,.5,.22,[.57,.65,.68]);box(x,.08,.07,.24,.16,.35,[.16,.23,.26]);}
box(.12,.91,.17,.1,.13,.02,[.2,.95,.85]);await save('Astronaut');
sphere(0,.55,0,.62,.43,.8,[.32,.42,.37]);sphere(0,.78,.63,.38,.3,.4,[.43,.52,.42]);
for(const x of [-.4,.4])for(const z of [-.5,.5])box(x,.22,z,.18,.45,.22,[.19,.27,.25]);
for(const x of [-.2,.2])sphere(x,.86,.93,.07,.05,.04,[.9,.55,.16]);
for(const z of [-.5,-.15,.2])sphere(0,.96,z,.22,.14,.18,[.51,.59,.47]);await save('Beast');
function house(body,roof){box(0,.12,0,1.9,.24,1.7,[.22,.3,.32]);box(0,.85,0,1.7,1.3,1.5,body);color=roof;const a=[-1,1.45,-.9],b=[1,1.45,-.9],c=[1,1.45,.9],d=[-1,1.45,.9],e=[0,2.02,-.9],f=[0,2.02,.9];quad(a,d,f,e);quad(e,f,c,b);tri(a,e,b);tri(d,c,f);box(0,.6,.765,.4,1.05,.04,[.12,.22,.27]);for(const x of [-.58,.58]){box(x,.93,.78,.3,.35,.03,[.92,.71,.36]);box(x,1.04,.8,.3,.035,.02,[.21,.29,.3]);}box(.55,1.88,-.4,.2,.55,.22,[.24,.3,.32]);}
house([.48,.59,.6],[.25,.4,.43]);await save('House');
house([.51,.59,.5],[.37,.48,.34]);box(0,1.15,1.25,2.4,.15,.9,[.7,.47,.23]);for(const x of [-1,1])cylinder(x,0,1.5,.06,1.1,[.46,.35,.24]);box(0,.35,1.4,2,.5,.5,[.41,.32,.24]);await save('Market');
house([.53,.57,.63],[.27,.36,.51]);box(0,1.2,1.02,1.2,.42,.1,[.19,.36,.56]);box(0,1.2,1.09,.5,.05,.03,[.92,.78,.46]);cylinder(-1.3,0,.6,.08,.9,[.31,.36,.39]);box(-1.3,1,.6,.48,.4,.4,[.23,.48,.65]);await save('PostOffice');
cylinder(0,0,0,.65,.4,[.3,.41,.43]);cylinder(0,.4,0,.4,2.7,[.42,.59,.61]);sphere(0,3.2,0,.85,.6,.85,[.61,.78,.79]);sphere(0,3.23,.55,.45,.27,.15,[.22,.82,.8]);await save('Observatory');
cylinder(0,0,0,.15,1.2,[.3,.29,.22],6);sphere(0,1.7,0,.85,1.3,.85,[.19,.39,.29]);sphere(.4,1.4,.2,.65,.85,.65,[.27,.47,.34]);await save('Tree');
box(0,0,0,1,1,1,[1,1,1]);await save('Cube');
console.log('Generated 8 reusable OBJ models');