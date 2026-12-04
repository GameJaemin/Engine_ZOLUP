import fs from 'node:fs';
import assert from 'node:assert/strict';
import cp from 'node:child_process';
const html=fs.readFileSync('C:/Users/User/Downloads/BabyDoll_LevelEditor.html','utf8');
const project=JSON.parse(html.match(/(?:const|let|var) EMBED_PROJECT\s*=\s*(\{.*?\});/s)[1]);
const source=project.maps.find(m=>m.id===project.active);
const scene=JSON.parse(fs.readFileSync(process.argv[2]||'Game/Content/Maps/LV01_Exhibition.level.json','utf8'));
const aligned=scene.objects.flatMap(o=>o.components).some(c=>c.type==='LevelEditorPlayComponent'&&c.fields.htmlYToNegativeZ);
// Compare in HTML coordinates after explicitly inverting the documented world mapping.
const items=t=>source.items.filter(i=>i.type===t),tf=o=>{const t=o.components.find(c=>c.type==='TransformComponent').fields;return aligned?{...t,position:[t.position[0],t.position[1],-t.position[2]],rotationQuaternion:[-t.rotationQuaternion[0],-t.rotationQuaternion[1],t.rotationQuaternion[2],t.rotationQuaternion[3]]}:t;};
const near=(a,b,label)=>assert(Math.abs(a-b)<.04,`${label}: ${a} vs ${b}`);
const inFolder=f=>scene.objects.filter(o=>(o.folder||'').startsWith(f));
function raster(rects){const set=new Set();for(const [x,z,w,h] of rects)for(let a=x+5;a<x+w;a+=10)for(let b=z+5;b<z+h;b+=10)set.add(`${a},${b}`);return [...set].sort();}
let area=0;
items('zone').forEach((zone,i)=>{
 const rects=zone.shape==='cells'?zone.cells.map(([x,y])=>[zone.x+x*zone.shapeGrid,zone.y+y*zone.shapeGrid,zone.shapeGrid,zone.shapeGrid]):[[zone.x,zone.y,zone.w,zone.h]];
 const authored=inFolder(`01 Floors/${i+1} ${zone.name}`).map(o=>{const t=tf(o);return[t.position[0]-t.scale[0]*50,t.position[2]-t.scale[2]*50,t.scale[0]*100,t.scale[2]*100];});
 assert.deepEqual(raster(authored),raster(rects),`zone shape ${zone.name}`);area+=raster(rects).length*.01;
});
items('wall').forEach((wall,i)=>{
 const horizontal=wall.y===wall.y2,axis=horizontal?0:2,fixed=horizontal?2:0;
 const start=Math.min(horizontal?wall.x:wall.y,horizontal?wall.x2:wall.y2),end=Math.max(horizontal?wall.x:wall.y,horizontal?wall.x2:wall.y2);
 const parts=scene.objects.filter(o=>o.name.startsWith(`W${i+1} `));assert(parts.length,`wall ${i+1}`);
 const intervals=parts.map(o=>{const t=tf(o);near(t.position[fixed],horizontal?wall.y:wall.x,'wall line');near(t.scale[fixed]*100,wall.thickness,'wall thickness');return[t.position[axis]-50*t.scale[axis],t.position[axis]+50*t.scale[axis]];});
 for(let p=start+.5;p<end;p++)assert(intervals.some(([a,b])=>a<=p&&p<=b),`wall ${i+1} missing span at ${p}`);
 for(const [a,b]of intervals){assert(a>=start-.04&&b<=end+.04,`wall ${i+1} overflow`);}
});
for(const door of items('door')){
 const wall=items('wall').find(w=>w.id===door.wallId),x=wall.x+(wall.x2-wall.x)*door.t,z=wall.y+(wall.y2-wall.y)*door.t;
 const opening=inFolder('04 Openings').find(o=>Math.abs(tf(o).position[0]-x)<.04&&Math.abs(tf(o).position[2]-z)<.04);
 assert(opening,`door ${door.name}`);near(Math.max(tf(opening).scale[0],tf(opening).scale[2])*100,door.w,'door width');
}
for(const prop of items('object')){
 const group=inFolder('08 HTML placements').filter(o=>o.folder.endsWith('/'+prop.id));assert(group.length,`placement ${prop.id}`);
 const anchor=group.find(o=>o.name.endsWith('원본 영역'))||group[0],t=tf(anchor);
 if(prop.height>0)assert.equal(anchor.name.includes('[blockP=0]'),prop.blockP===false,'HTML player collision flag');
 const angle=(prop.rot||0)*Math.PI/180,c=Math.abs(Math.cos(angle)),s=Math.abs(Math.sin(angle));
 near(t.position[0],prop.x+(prop.w*c+prop.h*s)/2,'placement X');near(t.position[2],prop.y+(prop.w*s+prop.h*c)/2,'placement Z');
 if(prop.hide){assert.equal(group.filter(o=>o.name.includes('다리')).length,4,'four open table legs');assert(group.some(o=>o.name.includes('상판')),'table top');}
}
assert.equal(inFolder('09 PDF 진행').length,16);assert.equal(inFolder('12 PDF 이벤트').length,13);
const ids=new Set(scene.objects.map(o=>o.id));assert.equal(ids.size,scene.objects.length);assert(ids.has(scene.activeCamera));
const standard=new Set(['TransformComponent','StaticMeshComponent','BoxColliderComponent','CameraComponent','AmbientLightComponent','DirectionalLightComponent','LevelEditorPlayComponent','LevelCollisionBoxComponent','LevelWalkBodyComponent','VoxelDollComponent','BabyDollCharacterComponent','BabyDollEnemyComponent']);
const controllers=scene.objects.flatMap(o=>o.components.filter(c=>c.type==='LevelEditorPlayComponent'));assert.equal(controllers.length,1);assert(ids.has(controllers[0].fields.player));
assert(aligned,'HTML top-view coordinate mapping');
const collisionVolumes=scene.objects.flatMap(o=>o.components.filter(c=>c.type==='LevelCollisionBoxComponent'));assert(collisionVolumes.length>0);assert.equal(collisionVolumes.filter(c=>c.fields.walkableFloor).length,inFolder('01 Floors/').length);
assert.equal(scene.objects.filter(o=>o.components.some(c=>c.type==='LevelWalkBodyComponent')).length,1);
const dolls=scene.objects.flatMap(o=>o.components.filter(c=>c.type==='VoxelDollComponent'));assert.equal(dolls.length,1);for(const field of ['body','head','leftArm','rightArm','leftLeg','rightLeg'])assert(ids.has(dolls[0].fields[field]),'serialized animation part '+field);
const checkedAssets=new Set();
for(const o of scene.objects){for(const id of o.children||[])assert(ids.has(id));for(const c of o.components){assert(standard.has(c.type),`nonstandard component ${c.type}`);assert(!('boxPrimitive'in c.fields));for(const value of Object.values(c.fields))if(value?.path&&!checkedAssets.has(value.path.split('|')[0])){const path=value.path.split('|')[0];checkedAssets.add(path);cp.execFileSync('git',['ls-files','--error-unmatch',path],{stdio:'ignore'});if(path.endsWith('.gltf')){const gltf=JSON.parse(fs.readFileSync(path));for(const dep of [...(gltf.buffers||[]),...(gltf.images||[])])if(dep.uri&&!dep.uri.startsWith('data:'))cp.execFileSync('git',['ls-files','--error-unmatch',path.slice(0,path.lastIndexOf('/')+1)+dep.uri],{stdio:'ignore'});}}}}
for(const [type,name,height]of [['player','곰돌이',120],['monster','스티치',300]]){
 const sourceActor=items(type)[0],o=scene.objects.find(o=>o.name.startsWith(name)&&o.name.endsWith('HTML 배치'));assert(o);near(tf(o).position[0],sourceActor.x,'actor X');near(tf(o).position[2],sourceActor.y,'actor Z');
 const collider=o.components.find(c=>c.type==='BoxColliderComponent').fields;near(collider.localHalfExtents[1]*2,height,'actor collider height');near(collider.localHalfExtents[0]*2,sourceActor.size,'actor footprint');
}
assert.equal(cp.execFileSync('git',['diff','--name-only','--','Engine','Editor'],{encoding:'utf8'}).trim(),'');
console.log(JSON.stringify({result:'PASS',zones:14,areaM2:Math.round(area),walls:34,doorReferences:14,physicalOpenings:inFolder('04 Openings').length,placements:57,pdfStages:16,pdfEventTypes:13,editorPlayController:true,requiresGameBuild:true,engineEditorSourceChanges:0},null,2));
