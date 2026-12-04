import fs from 'node:fs';
import crypto from 'node:crypto';
import cp from 'node:child_process';

// Data-only migration from the already audited blockout; no stashed source is applied.
const previous='Binaries/Packages/BabyDoll_LV01_Graybox.level.json';
const htmlPath='C:/Users/User/Downloads/BabyDoll_LevelEditor.html';
const html=fs.readFileSync(htmlPath,'utf8');
const p=JSON.parse(html.match(/(?:const|let|var) EMBED_PROJECT\s*=\s*(\{.*?\});/s)[1]);
const ref=p.maps.find(m=>m.id===p.active);
const scene=JSON.parse(fs.readFileSync(previous,'utf8'));
// Preserve the HTML's walk-blocking flags using stock authoring markers.
for(const item of ref.items.filter(i=>i.type==='object'&&i.blockP===false)){
 const anchor=scene.objects.find(o=>(o.folder||'').endsWith('/'+item.id)&&o.name.endsWith('원본 영역'));
 if(anchor)anchor.name=anchor.name.replace(' / 원본 영역',' [blockP=0] / 원본 영역');
}
const materialRoot='Game/Content/BabyDoll/VoxelDoll/Body.gltf|';
const commonBox='Game/Content/BabyDoll/Geometry/Box.gltf|#0';
const uid=s=>{const h=crypto.createHash('sha256').update('LV01-current/'+s).digest('hex');return `${h.slice(0,8)}-${h.slice(8,12)}-4${h.slice(13,16)}-a${h.slice(17,20)}-${h.slice(20,32)}`;};
function object(name,folder,pos=[0,0,0],scale=[1,1,1],rotation=[0,0,0,1],parent=null,extra=[]){
 const o={id:uid((parent?.id||folder)+'/'+name),name,folder,components:[{type:'TransformComponent',fields:{position:pos,rotationQuaternion:rotation,scale}},...extra]};
 if(parent){delete o.folder;(parent.children??=[]).push(o.id);}scene.objects.push(o);return o;
}
function markerBox(name,folder,pos,size,material){return object(name,folder,pos,size.map(v=>v/100),[0,0,0,1],null,[{type:'StaticMeshComponent',fields:{mesh:{path:commonBox},material:material?{path:material}:null}}]);}
// All references below already exist in the shared repository. New private asset files are forbidden.
for(const o of scene.objects)for(const c of o.components)if(c.type==='StaticMeshComponent'){
 let mat=null;
 if((o.folder||'').startsWith('01 Floors'))mat='Game/Content/BabyDoll/Materials/LampOff.material.json';
 else if((o.folder||'').startsWith('05 Scale/Route'))mat=materialRoot+'Voxel_1';
 else if((o.folder||'').startsWith('04 Openings'))mat=materialRoot+'Voxel_4';
 else if((o.folder||'').startsWith('08 HTML placements'))mat=materialRoot+(/상판|다리/.test(o.name)?'Voxel_2':'Voxel_1');
 else if((o.folder||'').startsWith('00 Review aids'))mat=materialRoot+'Voxel_3';
 else if((o.folder||'').startsWith('10 '))mat=materialRoot+'Voxel_3';
 c.fields={mesh:{path:commonBox},material:mat?{path:mat}:null};
}
// Replace both the old proxy actors and the size-station blocks by the prototype meshes.
scene.objects=scene.objects.filter(o=>!['06 References','10 크기 비교대 (맵 외부·실제 스폰 아님)'].includes(o.folder)||o.name==='1m reference cube');
scene.objects=scene.objects.filter(o=>!(o.folder||'').startsWith('00 기획 인계 안내'));
function modelPart(name,folder,asset,pos,scale,rot,parent){
 const g=JSON.parse(fs.readFileSync(asset,'utf8'));
 if(g.nodes.some(n=>n.translation||n.rotation||n.scale||n.matrix||n.skin))throw Error('Prototype source transforms changed: '+asset);
 const root=object(name,folder,pos,scale,rot,parent);
 for(let i=0;i<g.meshes.length;i++)object(`${name} mesh ${i}`,folder,[0,0,0],[1,1,1],[0,0,0,1],root,[{type:'StaticMeshComponent',fields:{mesh:{path:asset+'|#'+i},material:null}}]);
 return {root,g,pos,scale,rot};
}
function localBounds(part){
 const {g,pos,scale,rot}=part,[qx,qy,qz,qw]=rot;const matrix=[1-2*(qy*qy+qz*qz),2*(qx*qy-qw*qz),2*(qx*qz+qw*qy),2*(qx*qy+qw*qz),1-2*(qx*qx+qz*qz),2*(qy*qz-qw*qx),2*(qx*qz-qw*qy),2*(qy*qz+qw*qx),1-2*(qx*qx+qy*qy)];
 const points=[];for(const m of g.meshes){const a=g.accessors[m.primitives[0].attributes.POSITION];for(const x of [a.min[0],a.max[0]])for(const y of [a.min[1],a.max[1]])for(const z of [a.min[2],a.max[2]]){const v=[-x*100*scale[0],y*100*scale[1],z*100*scale[2]];points.push([matrix[0]*v[0]+matrix[1]*v[1]+matrix[2]*v[2]+pos[0],matrix[3]*v[0]+matrix[4]*v[1]+matrix[5]*v[2]+pos[1],matrix[6]*v[0]+matrix[7]*v[1]+matrix[8]*v[2]+pos[2]]);}}
 return points;
}
const actors=[];
function actor(enemy,x,z,folder,station=false){
 const name=enemy?'스티치':'곰돌이 웬디·테디',height=enemy?300:120,radius=enemy?50:30;
 const root=object(`${name} / ${station?'크기 비교 전용':'HTML 배치'}`,folder,[x,0,z],[1,1,1],station?[0,1,0,0]:[0,Math.SQRT1_2,0,Math.SQRT1_2]);
 const visual=object('Prototype visual',folder,[0,0,0],[1,1,1],[0,0,0,1],root);
 const names=enemy?['StitchTorsoLeft','StitchTorsoRight','StitchHeadLeft','StitchHeadRight','LeftArm','RightArm','LeftLeg','RightLeg']:['Body','Head','LeftArm','RightArm','LeftLeg','RightLeg'];
 const origins=[[0,60,0],[0,92,0],[-31,76,0],[31,76,0],[-13,28,0],[13,28,0]];
 const all=[];
 for(let i=0;i<names.length;i++){
  let pos=enemy?[0,0,0]:origins[i],scale=[1,1,1],rot=[0,0,0,1];
  if(enemy&&i>=4){const side=i%2===0?-1:1,arm=i<6;pos=[side*(arm?94:38),arm?185:78,0];scale=[2.7,2.7,2.7];const a=(arm?side*10:0)*Math.PI/180;rot=[0,0,Math.sin(a/2),Math.cos(a/2)];}
  const part=modelPart(names[i],folder,`Game/Content/BabyDoll/VoxelDoll/${names[i]}.gltf`,pos,scale,rot,visual);all.push(...localBounds(part));
 }
 const minimum=Math.min(...all.map(v=>v[1])),maximum=Math.max(...all.map(v=>v[1])),raw=maximum-minimum,s=height/raw;
 visual.components[0].fields.scale=[s,s,s];visual.components[0].fields.position=[0,-minimum*s,0];
 root.components.push({type:enemy?'BabyDollEnemyComponent':'BabyDollCharacterComponent',fields:{heightCm:height,radiusCm:radius,sourceHeightCm:raw,sourceFloorCm:minimum,visualRoot:visual.id,buildPrototypeVisual:false}});
 if(!station)root.components.push({type:'BoxColliderComponent',fields:{localCenter:[0,height/2,0],localHalfExtents:[radius,height/2,radius],collisionPreset:enemy?'BabyDollEnemy':'BabyDollCharacter',customCollision:[]}});
 const floor=markerBox(`${name} / 충돌 기준 지름 ${radius*2}cm`,folder,[x,.5,z],[radius*2,1,radius*2],materialRoot+(enemy?'Voxel_4':'Voxel_1'));
 actors.push({name,station,positionCm:[x,z],heightCm:height,rawHeightCm:raw,rawFloorCm:minimum,visibleWidthCm:(Math.max(...all.map(v=>v[0]))-Math.min(...all.map(v=>v[0])))*s,collisionDiameterCm:radius*2,root:root.id,visual:visual.id});
}
const player=ref.items.find(o=>o.type==='player'),monster=ref.items.find(o=>o.type==='monster');
actor(false,player.x,player.y,'06 Prototype characters');actor(true,monster.x,monster.y,'06 Prototype characters');
const camera=scene.objects.find(o=>o.name==='Review - structure and character scale');camera.components[0].fields.position[0]=1690;camera.components.find(c=>c.type==='CameraComponent').fields.orthographicHeight=1850;scene.activeCamera=camera.id;
for(const note of ['공용 프로젝트 에셋만 참조: 레벨 파일 하나를 같은 콘텐츠 빌드의 Game/Content/Maps에 전달','게임 등록 연결만 사용. Engine/Editor 소스 변경 없음. Character/Enemy는 외형·크기 배치 컴포넌트','PDF p2 확정 높이: 곰돌이 120cm / 스티치 300cm. 원본 복셀 외형을 비율 유지해 정규화','HTML 기준: 14개 방, 34개 벽, 14개 문 참조(겹침 포함13개 개구부), 사물·영역57개','PDF p13 캐비닛 통로140cm. 일반문330cm·벽400cm는 검토 가정','미정: HTML 일반문90cm vs 스티치 충돌기준100cm. 실제 메시 팔 너비는 더 큼','AI·협동 입력·문/이벤트/은신 동작은 미연결. 본 레벨은 공간·외형 비율 검토용','PDF p26 카드 최종 위치·반복발동·체크포인트 미정. 도면 남측200cm 틈 경계 처리 확인'])object(note,'00 인계 안내');
scene.folders=[...new Set(scene.objects.map(o=>o.folder).filter(Boolean))];
object('공간 검토 플레이: --lv01-play / WASD 이동, 마우스 회전, V 시점 전환, Tab 전체 보기, R 시작점','00 인계 안내');
object('원본 배치에서 가구·차단봉으로 일부 방 동선 단절. 크기·배치는 유지하며 Go to room 메뉴로 전체14개 방 검토','00 인계 안내');
const paths=[];for(const o of scene.objects)for(const c of o.components)for(const v of Object.values(c.fields))if(v?.path)paths.push(v.path.split('|')[0]);
const assets=[...new Set(paths)];for(const asset of assets){if(!fs.existsSync(asset))throw Error(asset);cp.execFileSync('git',['ls-files','--error-unmatch',asset],{stdio:'ignore'});}
if(new Set(scene.objects.map(o=>o.id)).size!==scene.objects.length)throw Error('Duplicate IDs');
fs.mkdirSync('Game/Content/Maps',{recursive:true});fs.writeFileSync('Game/Content/Maps/LV01_Exhibition.level.json',JSON.stringify(scene,null,2)+'\n');
// Bake the handoff to stock components so recipients need no private component build.
const portable=structuredClone(scene);
for(const o of portable.objects){
 o.components=o.components.filter(c=>!['BabyDollCharacterComponent','BabyDollEnemyComponent'].includes(c.type));
 for(const c of o.components)if(c.type==='BoxColliderComponent'&&['BabyDollCharacter','BabyDollEnemy'].includes(c.fields.collisionPreset))c.fields.collisionPreset='BlockAllDynamic';
 if(o.folder==='00 인계 안내'&&o.name.startsWith('공용 프로젝트'))o.name='전달본: 최신 main 공용 에셋 + 기본 컴포넌트만 사용. 이 JSON 하나를 에디터 File > Open으로 열기';
 if(o.folder==='00 인계 안내'&&o.name.startsWith('게임 등록'))o.name='외형·배치는 기본 메시로 저장. 게임 콘텐츠 Character/Enemy 등록은 별도 저작용이며 이 파일 로딩에 불필요';
}
fs.copyFileSync('Game/Content/Maps/LV01_Exhibition.level.json','Intermediate/AssetPipeline/LV01_Current_Authoring.json');
fs.writeFileSync('Game/Content/Maps/LV01_Exhibition.level.json',JSON.stringify(portable,null,2)+'\n');
fs.copyFileSync('Game/Content/Maps/LV01_Exhibition.level.json','Binaries/Packages/LV01_Exhibition.level.json');
const report={commit:cp.execFileSync('git',['rev-parse','HEAD'],{encoding:'utf8'}).trim(),actors,sharedAssets:assets,newExternalAssets:0,objects:scene.objects.length,physicsBodies:scene.objects.filter(o=>o.components.some(c=>c.type==='BoxColliderComponent')).length};
fs.writeFileSync('Intermediate/AssetPipeline/LV01_CurrentReport.json',JSON.stringify(report,null,2)+'\n');console.log(JSON.stringify(report,null,2));
cp.execFileSync(process.execPath,['Tools/AssetPipeline/EnableLV01EditorPlay.mjs'],{stdio:'inherit'});
