import fs from 'node:fs';
import assert from 'node:assert/strict';
const path='Game/Content/Maps/LV01_Exhibition.level.json';
const scene=JSON.parse(fs.readFileSync(path));
const player=scene.objects.find(o=>o.components.some(c=>c.type==='LevelWalkBodyComponent'));
const enemy=scene.objects.find(o=>o.name==='스티치 / HTML 배치');
assert(player&&enemy);
for(const [actor,isEnemy] of [[player,false],[enemy,true]]){
 assert(actor.children?.length===1,'existing prototype visual root');
 const type=isEnemy?'BabyDollEnemyComponent':'BabyDollCharacterComponent';
 if(!actor.components.some(c=>c.type===type))actor.components.push({type,fields:{heightCm:isEnemy?300:120,radiusCm:isEnemy?50:30,sourceHeightCm:isEnemy?329.6:124,sourceFloorCm:isEnemy?2.4:0,visualRoot:actor.children[0],buildPrototypeVisual:false}});
 if(isEnemy){const collision=actor.components.find(c=>c.type==='LevelCollisionBoxComponent');assert(collision);assert.deepEqual(collision.fields.halfExtents,[50,150,50]);}
}
fs.writeFileSync(path,JSON.stringify(scene,null,2)+'\n');
fs.copyFileSync(path,'Binaries/Packages/LV01_Exhibition.level.json');
console.log('Connected existing teddy/Stitch authoring components; visual roots, positions and collision dimensions preserved.');
