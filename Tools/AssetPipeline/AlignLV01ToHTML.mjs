import fs from 'node:fs';
import assert from 'node:assert/strict';
const path='Game/Content/Maps/LV01_Exhibition.level.json';
const scene=JSON.parse(fs.readFileSync(path));
const control=scene.objects.flatMap(o=>o.components).find(c=>c.type==='LevelEditorPlayComponent');assert(control);
if(!control.fields.htmlYToNegativeZ){
 fs.copyFileSync(path,'Intermediate/AssetPipeline/LV01_Before_HTMLAlignment.level.json');
 const children=new Set(scene.objects.flatMap(o=>o.children||[]));
 const reflect=q=>[-q[0],-q[1],q[2],q[3]];
 const reflectedForward=q=>{const a=reflect(q);return[-a[2],a[3],a[0],-a[1]];};
 for(const o of scene.objects){
  if(children.has(o.id))continue; // Character asset-local hierarchy stays intact.
  const t=o.components.find(c=>c.type==='TransformComponent')?.fields;if(!t)continue;
  t.position[2]=-t.position[2];
  const actor=o.name.endsWith('HTML 배치')||o.name.endsWith('크기 비교 전용');
  if(actor){if(o.name.endsWith('크기 비교 전용'))t.rotationQuaternion=[0,0,0,1];}
  else if(o.components.some(c=>/CameraComponent|DirectionalLightComponent/.test(c.type)))t.rotationQuaternion=reflectedForward(t.rotationQuaternion);
  else t.rotationQuaternion=reflect(t.rotationQuaternion);
  if(!actor)for(const c of o.components)if(c.fields.localCenter)c.fields.localCenter[2]=-c.fields.localCenter[2];
 }
 control.fields.htmlYToNegativeZ=true;
}
// Remove review-only duplicates, not merely their capture visibility.
const removed=new Set(scene.objects.filter(o=>(o.folder||'').startsWith('10 Prototype comparison')||o.name==='1m reference cube').map(o=>o.id));
for(let previous=-1;previous!==removed.size;){previous=removed.size;for(const o of scene.objects)if(removed.has(o.id))for(const child of o.children||[])removed.add(child);}
scene.objects=scene.objects.filter(o=>!removed.has(o.id));
scene.folders=(scene.folders||[]).filter(f=>!f.startsWith('10 Prototype comparison'));
const top=scene.objects.find(o=>o.name==='Overview - orthographic');assert(top);
top.components.find(c=>c.type==='TransformComponent').fields={position:[1450,3000,-750],rotationQuaternion:[Math.SQRT1_2,0,0,Math.SQRT1_2],scale:[1,1,1]};
top.components.find(c=>c.type==='CameraComponent').fields.orthographicHeight=1462.5;
scene.activeCamera=top.id;
const playCamera=scene.objects.find(o=>o.components.some(c=>c.type==='LevelEditorPlayComponent'));assert(playCamera);
playCamera.components.find(c=>c.type==='TransformComponent').fields={...top.components.find(c=>c.type==='TransformComponent').fields};
const preview=playCamera.components.find(c=>c.type==='CameraComponent').fields;preview.projectionMode=1;preview.orthographicHeight=1462.5;
const review=scene.objects.find(o=>o.name==='Review - structure and character scale');
if(review){const t=review.components.find(c=>c.type==='TransformComponent').fields;t.position=[1690,2899.078,-1776.06042];t.rotationQuaternion=[.57357645,0,0,.81915206];}
fs.writeFileSync(path,JSON.stringify(scene,null,2)+'\n');fs.copyFileSync(path,'Binaries/Packages/LV01_Exhibition.level.json');
console.log('Aligned actual level coordinates: X = HTML x, Z = -HTML y; unflipped top camera saved.');
