import fs from 'node:fs';
import assert from 'node:assert/strict';
// One-time legacy migration only. Runtime never reads folders or mesh bounds.
const path=process.argv[2]||'Game/Content/Maps/LV01_Exhibition.level.json';
const scene=JSON.parse(fs.readFileSync(path));
const nonblocking=new Set(scene.objects.filter(o=>o.name.includes('[blockP=0]')).map(o=>o.folder));
const add=(o,fields)=>{if(!o.components.some(c=>c.type==='LevelCollisionBoxComponent'))o.components.push({type:'LevelCollisionBoxComponent',fields:{enabled:true,localCenter:[0,0,0],halfExtents:[50,50,50],walkableFloor:false,blocksMovement:true,blocksCamera:true,areaName:'',...fields}});};
for(const o of scene.objects){
 const folder=o.folder||'',mesh=o.components.find(c=>c.type==='StaticMeshComponent');
 if(mesh&&(folder.startsWith('01 Floors/')||folder==='02 Walls'||folder==='03 Partitions'||folder.startsWith('08 HTML placements/집기·아이템/'))){
  if(!o.components.some(c=>c.type==='LevelCollisionBoxComponent'))assert(mesh.fields.mesh.path==='Game/Content/BabyDoll/Geometry/Box.gltf|#0','Legacy collision must be migrated before art replacement');
  const floor=folder.startsWith('01 Floors/'),solid=!floor&&!nonblocking.has(folder);
  add(o,{walkableFloor:floor,blocksMovement:solid,blocksCamera:solid,areaName:floor?folder.slice(10):''});
 }
 if(o.name.startsWith('스티치')&&o.name.endsWith('HTML 배치'))add(o,{localCenter:[0,150,0],halfExtents:[50,150,50]});
}
const controller=scene.objects.flatMap(o=>o.components).find(c=>c.type==='LevelEditorPlayComponent');assert(controller);
const actor=scene.objects.find(o=>o.id===controller.fields.player);assert(actor);
if(!actor.components.some(c=>c.type==='LevelWalkBodyComponent'))actor.components.push({type:'LevelWalkBodyComponent',fields:{heightCm:120,radiusCm:30,eyeHeightCm:110}});
for(const o of scene.objects)if(o.folder==='00 인계 안내'&&o.name.includes('원본 배치에서'))o.name='외형 메시와 이동 충돌은 독립 데이터. 같은 오브젝트 이동 시 함께 이동. 메시 에셋 교체·폴더/오브젝트 이름 변경 후에도 충돌 유지';
fs.writeFileSync(path,JSON.stringify(scene,null,2)+'\n');
if(path==='Game/Content/Maps/LV01_Exhibition.level.json')fs.copyFileSync(path,'Binaries/Packages/LV01_Exhibition.level.json');
console.log(JSON.stringify({collisionBoxes:scene.objects.filter(o=>o.components.some(c=>c.type==='LevelCollisionBoxComponent')).length,player:actor.id}));
