import fs from 'node:fs';
import assert from 'node:assert/strict';
const path='Game/Content/Maps/LV01_Exhibition.level.json';
const scene=JSON.parse(fs.readFileSync(path));
const actor=scene.objects.find(o=>o.components.some(c=>c.type==='LevelWalkBodyComponent'));assert(actor);
const byID=new Map(scene.objects.map(o=>[o.id,o]));
const descend=o=>[o,...(o.children||[]).flatMap(id=>descend(byID.get(id)))];
if(!descend(actor).some(o=>o.components.some(c=>c.type==='VoxelDollComponent'))){
 const root=(actor.children||[]).map(id=>byID.get(id)).find(o=>o.children?.length===6);assert(root,'six-part prototype visual');
 const parts=root.children.map(id=>byID.get(id));
 const fields={};for(const name of ['Body','Head','LeftArm','RightArm','LeftLeg','RightLeg']){const part=parts.find(o=>o.name===name);assert(part,name);fields[name[0].toLowerCase()+name.slice(1)]=part.id;}
 root.components.push({type:'VoxelDollComponent',fields});
}
fs.writeFileSync(path,JSON.stringify(scene,null,2)+'\n');fs.copyFileSync(path,'Binaries/Packages/LV01_Exhibition.level.json');
console.log('Bound existing prototype body/head/arms/legs by serialized references; no new visual assets.');
