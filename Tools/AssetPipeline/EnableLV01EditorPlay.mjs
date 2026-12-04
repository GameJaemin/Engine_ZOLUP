import fs from 'node:fs';
import assert from 'node:assert/strict';
import cp from 'node:child_process';
const path='Game/Content/Maps/LV01_Exhibition.level.json';
const scene=JSON.parse(fs.readFileSync(path));
const aligned=scene.objects.flatMap(o=>o.components).some(c=>c.type==='LevelEditorPlayComponent'&&c.fields.htmlYToNegativeZ);
const player=scene.objects.find(o=>o.components.some(c=>c.type==='LevelWalkBodyComponent'))||scene.objects.find(o=>o.name.startsWith('곰돌이')&&o.name.endsWith('HTML 배치'));assert(player);
const folder='00 Editor Play';
const id='03e58c7d-295e-4a91-a692-52766c77d094';
scene.objects=scene.objects.filter(o=>o.id!==id);
// This reference is cloned with the currently opened editor world, not resolved by a filename.
scene.objects.push({id,name:'LV01 Play / 곰돌이 조작 카메라',folder,components:[
 {type:'TransformComponent',fields:{position:[350,180,1200],rotationQuaternion:[0,Math.SQRT1_2,0,Math.SQRT1_2],scale:[1,1,1]}},
 {type:'CameraComponent',fields:{projectionMode:0,verticalFovDegrees:65,orthographicHeight:1850,clipDistances:[2,10000],saturation:1,postProcessShaderPath:'',postProcessParameters:[]}},
 {type:'LevelEditorPlayComponent',fields:{width:1280,height:720,player:player.id,htmlYToNegativeZ:aligned}}
]});
scene.folders=[...new Set([...(scene.folders||[]),folder])];
for(const o of scene.objects)if(o.folder==='00 인계 안내'){
 if(o.name.startsWith('전달본:'))o.name='전달본: 이번 게임 소스를 함께 Git에 반영하고 빌드. 에디터에서 맵 더블클릭 → Play → LV01 Play 창 클릭';
 if(o.name.startsWith('외형·배치는'))o.name='곰돌이·스티치 외형은 공용 메시. LevelEditorPlayComponent는 현재 열린 레벨의 플레이어 참조로 동작';
 if(o.name.startsWith('공간 검토 플레이:'))o.name='에디터 Play: LV01 Play 창 / WASD 이동, 클릭 후 마우스 회전, Esc 해제, V 시점, Tab 전체, R 복귀. Stop은 원본 복원';
}
fs.writeFileSync(path,JSON.stringify(scene,null,2)+'\n');
fs.copyFileSync(path,'Binaries/Packages/LV01_Exhibition.level.json');
console.log('Enabled editor Play with serialized player reference:',player.id);
cp.execFileSync(process.execPath,['Tools/AssetPipeline/SeparateLV01Collision.mjs'],{stdio:'inherit'});
cp.execFileSync(process.execPath,['Tools/AssetPipeline/AlignLV01ToHTML.mjs'],{stdio:'inherit'});
cp.execFileSync(process.execPath,['Tools/AssetPipeline/ConnectLV01PrototypePresentation.mjs'],{stdio:'inherit'});
