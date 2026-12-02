const $ = id => document.getElementById(id);
const token = location.hash.slice(1);
const canvas = $('scene'), ctx = canvas.getContext('2d');
const nearPlane = 12;
const axes = [[1,0,0], [0,1,0], [0,0,1]];
const axisColors = ['#ff7876', '#94e470', '#70afff'];
const corners = [[-1,-1,-1],[1,-1,-1],[1,1,-1],[-1,1,-1],[-1,-1,1],[1,-1,1],[1,1,1],[-1,1,1]];
const sides = [[0,3,2,1],[4,5,6,7],[0,4,7,3],[1,2,6,5],[0,1,5,4],[3,7,6,2]];
const overview = () => ({ center: [0, 70, 0], azimuth: -.64, elevation: .94, distance: 5950 });
let view = overview(), project, items = [], selection, mode = 'move', drag, pending = false;
let width = 1, height = 1, painted = [], handles = [], frame = 0;
const previews = new Map();
const add = (a,b) => a.map((n,i) => n+b[i]);
const sub = (a,b) => a.map((n,i) => n-b[i]);
const mul = (a,k) => a.map(n => n*k);
const dot = (a,b) => a.reduce((s,n,i) => s+n*b[i],0);
const cross = (a,b) => [a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const unit = a => mul(a,1/(Math.hypot(...a)||1));
const clamp = (n,min,max) => Math.max(min,Math.min(max,n));
const yawOf = q => 2 * Math.atan2(q[1], q[3]) * 180 / Math.PI;
const quaternion = deg => [0, Math.sin(deg*Math.PI/360), 0, Math.cos(deg*Math.PI/360)];
const selected = () => items.find(item => item.id === selection);
const isRoof = o => /ceiling|Upper floor around ladder opening/i.test(o.name) ||
  (o.name === 'Research room shell' && o.scale[1] < 1);
function rotate(p,q) {
  const v = q.slice(0,3);
  return add(p,mul(cross(v,add(cross(v,p),mul(p,q[3]))),2));
}
function transform(p,scale,rotation,position) { return add(rotate(p.map((n,i)=>n*scale[i]),rotation),position); }
function camera() {
  const offset = [Math.sin(view.azimuth)*Math.cos(view.elevation),Math.sin(view.elevation),Math.cos(view.azimuth)*Math.cos(view.elevation)];
  const eye = add(view.center,mul(offset,view.distance));
  const forward = mul(offset,-1), right = unit(cross(forward,[0,1,0])), up = cross(right,forward);
  const lens = Math.min(width,height)*1.43;
  const project = p => {
    const delta = sub(p,eye), z = dot(delta,forward);
    if (z < nearPlane - .001) return null;
    return [width/2+dot(delta,right)*lens/z,height/2-dot(delta,up)*lens/z,z];
  };
  const ray = ([x,y]) => unit(add(forward,add(mul(right,(x-width/2)/lens),mul(up,(height/2-y)/lens))));
  return { eye, forward, right, up, lens, project, ray };
}
function renderSoon() { if (!frame) frame = requestAnimationFrame(render); }
function mark(points,fill,stroke,width=1) {
  ctx.beginPath();
  points.forEach((p,i) => i ? ctx.lineTo(p[0],p[1]) : ctx.moveTo(p[0],p[1]));
  if (fill) { ctx.closePath(); ctx.fillStyle=fill; ctx.fill(); }
  if (stroke) { ctx.lineWidth=width; ctx.strokeStyle=stroke; ctx.stroke(); }
}
const shade = (color,factor) => `rgb(${color.map(n=>clamp(Math.round(n*factor*255),0,255)).join(',')})`;
function proxy(item) {
  if ([3,4,7,8,9,10,11,12].includes(item.kind)) return null;
  if (item.name === 'Ground floor') return { center: add(item.position,[0,-16,0]), half: [2200,15,1800], color: [.34,.40,.44] };
  if (item.name === 'Hide table') return { center: add(item.position,[0,50,0]), half: [130,50,105], color: [.57,.49,.36] };
  const color = item.editable ? [.82,.36,.25] : /Key|Elevator/i.test(item.name) ? [.65,.53,.31] :
    /wall|partition|screen/i.test(item.name) ? [.49,.57,.62] : [.42,.51,.55];
  return { center: item.position, half: item.scale.map(n=>50*Math.abs(n)), color };
}
function render() {
  frame=0;
  const ratio = window.devicePixelRatio || 1;
  width = canvas.clientWidth; height = canvas.clientHeight;
  if (!width || !height) return;
  const columns=Math.round(width*ratio), rows=Math.round(height*ratio);
  if (canvas.width !== columns || canvas.height !== rows) { canvas.width=columns; canvas.height=rows; }
  ctx.setTransform(ratio,0,0,ratio,0,0);
  ctx.fillStyle='#24343d'; ctx.fillRect(0,0,width,height);
  const c=camera();
  for (let n=-5000;n<=5000;n+=200) {
    for (const ends of [[[n,-12,-5000],[n,-12,5000]],[[-5000,-12,n],[5000,-12,n]]]) {
      const line=ends.map(c.project);
      if (line.every(Boolean)) mark(line,null,n===0?'#546a76':'#354953');
    }
  }
  const faces=[];
  function submit(vertices,item,color,double=false) {
    const normal=unit(cross(sub(vertices[1],vertices[0]),sub(vertices[2],vertices[0])));
    if (!double && dot(normal,sub(c.eye,vertices[0])) <= 0) return;
    const visible=[];
    for(let i=0;i<vertices.length;i++) {
      const a=vertices[i], b=vertices[(i+1)%vertices.length];
      const da=dot(sub(a,c.eye),c.forward)-nearPlane, db=dot(sub(b,c.eye),c.forward)-nearPlane;
      if(da>=0)visible.push(a);
      if((da>=0)!==(db>=0))visible.push(add(a,mul(sub(b,a),da/(da-db))));
    }
    if(visible.length<3)return;
    const points=visible.map(c.project);
    if(points.some(p=>!p))return;
    const light=double?Math.abs(dot(normal,[.3,.83,.46])):Math.max(0,dot(normal,[.3,.83,.46]));
    faces.push({points,item,z:points.reduce((s,p)=>s+p[2],0)/points.length,color:shade(color,.61+.38*light), model:double});
  }
  for (const item of items) {
    if (item.enabled===false || (!$('roof').checked && isRoof(item))) continue;
    const shape=proxy(item);
    const model=previews.get(item.id);
    if (Array.isArray(model) && model.length) {
      for (const {points,color} of model) {
        for (let j=0;j<points.length;j+=9) {
          const verts=[];
          for(let k=0;k<9;k+=3) {
            const local=transform(points.slice(j+k,j+k+3),item.visualScale??[1,1,1],item.visualRotation??[0,0,0,1],item.visualPosition??[0,0,0]);
            verts.push(transform(local,item.scale,item.rotation,item.position));
          }
          submit(verts,item,color,true);
        }
      }
    } else if (shape) {
      const verts=corners.map(p=>transform(p,shape.half,item.rotation,shape.center));
      for (const side of sides) submit(side.map(i=>verts[i]),item,shape.color);
    }
  }
  faces.sort((a,b)=>b.z-a.z);
  for(const face of faces) {
    const active=face.item.id===selection;
    mark(face.points,face.color, (!face.model || active) ? active?'#d0ffe3':'#33444c':null, active ? 1.2 : .65);
  }
  painted=faces;
  handles=[];
  const item=selected(), center=item&&c.project(item.position);
  if (!center) return;
  ctx.font='12px system-ui';
  ctx.fillStyle='#e5fff0';
  ctx.fillText(item.name,center[0]+10,center[1]-10);
  if (!item.editable) return;
  const size=center[2]/c.lens*72;
  if (mode==='move') {
    axes.forEach((axis,i)=>{
      const end=c.project(add(item.position,mul(axis,size)));
      if(!end)return;
      const delta=sub(end.slice(0,2),center.slice(0,2)), length=Math.hypot(...delta);
      if(length<7)return;
      const dir=mul(delta,1/length), side=[-dir[1],dir[0]];
      mark([center,end],null,axisColors[i],2.5);
      mark([end,add(sub(end.slice(0,2),mul(dir,12)),mul(side,5)),sub(sub(end.slice(0,2),mul(dir,12)),mul(side,5))],axisColors[i]);
      ctx.fillStyle=axisColors[i];ctx.fillText('XYZ'[i],end[0]+5,end[1]-4);
      handles.push({axis:i,center,end,size});
    });
  } else {
    const ring=Array.from({length:65},(_,i)=>c.project(add(item.position,[size*Math.sin(i*Math.PI/32),0,size*Math.cos(i*Math.PI/32)])));
    if (ring.every(Boolean)) {
      mark(ring,null,axisColors[1],3);
      handles.push({ring});
    }
  }
}
function screenDepth([x,y], polygon) {
  const a=polygon[0];
  for(let i=1;i+1<polygon.length;i++) {
    const b=polygon[i], c=polygon[i+1];
    const determinant=(b[1]-c[1])*(a[0]-c[0])+(c[0]-b[0])*(a[1]-c[1]);
    if(Math.abs(determinant)<.00001)continue;
    const u=((b[1]-c[1])*(x-c[0])+(c[0]-b[0])*(y-c[1]))/determinant;
    const v=((c[1]-a[1])*(x-c[0])+(a[0]-c[0])*(y-c[1]))/determinant;
    const w=1-u-v;
    if(Math.min(u,v,w)>=-.00001)return 1/(u/a[2]+v/b[2]+w/c[2]);
  }
  return Infinity;
}
function distanceToLine(p,a,b) {
  const delta=sub(b.slice(0,2),a.slice(0,2)), query=sub(p,a.slice(0,2));
  return Math.hypot(...sub(query,mul(delta,clamp(dot(query,delta)/(dot(delta,delta)||1),0,1))));
}
function hitHandle(p) {
  let best=10, hit;
  for(const h of handles) {
    const n=h.ring ? Math.min(...h.ring.slice(1).map((b,i)=>distanceToLine(p,h.ring[i],b))) : distanceToLine(p,h.center,h.end);
    if(n<best){best=n;hit=h;}
  }
  return hit;
}
const point=e=>{const box=canvas.getBoundingClientRect();return [e.clientX-box.left,e.clientY-box.top];};
function ringAngle(c,p,center) {
  const ray=c.ray(p);
  if(Math.abs(ray[1])<.0001)return null;
  const hit=add(c.eye,mul(ray,(center[1]-c.eye[1])/ray[1]));
  return Math.atan2(hit[0]-center[0],hit[2]-center[2]);
}
canvas.addEventListener('contextmenu',e=>e.preventDefault());
canvas.addEventListener('pointerdown',e=>{
  if(pending||!project||e.button>2)return;
  canvas.focus(); canvas.setPointerCapture(e.pointerId);
  const p=point(e), c=camera(), item=selected();
  if(e.button!==0 || e.altKey) {drag={type:e.button===1||e.shiftKey?'pan':'orbit',p};return;}
  const h=hitHandle(p);
  if(h&&item?.editable) {
    drag={type:h.ring?'rotate':'move',p,h,c,item,position:[...item.position],rotation:[...item.rotation],
      angle:ringAngle(c,p,item.position)};
    return;
  }
  let hit, nearest=Infinity;
  for(const face of painted) {
    const depth=screenDepth(p,face.points);
    if(depth<nearest){hit=face;nearest=depth;}
  }
  select(hit?.item.id);
});
canvas.addEventListener('pointermove',e=>{
  if(!drag)return;
  const p=point(e), delta=sub(p,drag.p);
  if(drag.type==='orbit'||drag.type==='pan') {
    if(drag.type==='orbit') {
      view.azimuth-=delta[0]*.008;view.elevation=clamp(view.elevation+delta[1]*.008,.13,1.52);
    }else{
      const c=camera(), ratio=view.distance/c.lens;
      view.center=add(view.center,add(mul(c.right,-delta[0]*ratio),mul(c.up,delta[1]*ratio)));
    }
    drag.p=p;
  } else {
    const snap=$('snap').checked;
    if(drag.type==='move') {
      const axis=drag.h.axis, screen=sub(drag.h.end.slice(0,2),drag.h.center.slice(0,2));
      const amount=dot(delta,screen)/dot(screen,screen)*drag.h.size;
      const position=[...drag.position];
      position[axis]=clamp(snap?Math.round((position[axis]+amount)/25)*25:Math.round((position[axis]+amount)*10)/10,-1e5,1e5);
      drag.item.position=position;
    }else{
      const current=ringAngle(drag.c,p,drag.position);
      if(current!==null&&drag.angle!==null) {
        const angle=yawOf(drag.rotation)+(current-drag.angle)*180/Math.PI;
        drag.item.rotation=quaternion(snap?Math.round(angle/15)*15:Math.round(angle*10)/10);
      }
    }
    updateInspector();
  }
  renderSoon();
});
canvas.addEventListener('pointerup',()=>{
  const d=drag;drag=null;
  if(d?.item&&(d.item.position.some((n,i)=>n!==d.position[i])||d.item.rotation.some((n,i)=>n!==d.rotation[i]))) {
    commitTransform(d.item.id,d.item.position,yawOf(d.item.rotation));
  }
});
canvas.addEventListener('pointercancel',()=>{
  if(drag?.item){drag.item.position=drag.position;drag.item.rotation=drag.rotation;}
  drag=null;updateInspector();renderSoon();
});
canvas.addEventListener('wheel',e=>{e.preventDefault();view.distance=clamp(view.distance*Math.exp(e.deltaY*.0012),160,12000);renderSoon();},{passive:false});
function setMode(next){mode=next;$('move').setAttribute('aria-pressed',next==='move');$('rotate').setAttribute('aria-pressed',next==='rotate');renderSoon();}
function focusSelection(){const item=selected();if(item){view.center=[...item.position];view.distance=item.editable?1230:1450;renderSoon();}}
$('focus').onclick=focusSelection;
$('overview').onclick=()=>{view=overview();renderSoon();};
$('move').onclick=()=>setMode('move');
$('rotate').onclick=()=>setMode('rotate');
$('roof').onchange=renderSoon;
$('search').oninput=hierarchy;
$('cue').onchange=updateInspector;
addEventListener('keydown',e=>{
  if(e.ctrlKey&&e.key.toLowerCase()==='s'){e.preventDefault();run({action:'save'});return;}
  if(['INPUT','SELECT','BUTTON'].includes(document.activeElement.tagName)||e.ctrlKey||e.metaKey)return;
  if(e.key.toLowerCase()==='w')setMode('move');
  if(e.key.toLowerCase()==='e')setMode('rotate');
  if(e.key.toLowerCase()==='f')focusSelection();
});
function hierarchy(){
  const root=$('objects'),filter=$('search').value.toLowerCase(), scroll=root.scrollTop;
  root.replaceChildren();
  const shown=items.filter(o=>o.enabled!==false&&o.name.toLowerCase().includes(filter));
  for(const item of [...shown.filter(o=>o.editable),...shown.filter(o=>!o.editable)]) {
    const button=document.createElement('button');
    button.className=item.editable?'object door':'object';
    button.textContent=item.name;button.title=item.id;button.setAttribute('aria-selected',item.id===selection);
    button.onclick=()=>select(item.id);
    button.ondblclick=()=>{select(item.id);focusSelection();};
    root.append(button);
  }
  root.scrollTop=scroll;
}
function select(id){selection=id;hierarchy();updateInspector();renderSoon();}
function updateInspector(){
  const item=selected();
  $('empty').hidden=!!item;$('selection').hidden=!item;
  if(!item)return;
  $('item-name').textContent=item.name;$('item-id').textContent=item.id;
  $('read-only').hidden=item.editable;$('door-fields').hidden=!item.editable;
  if(!item.editable)return;
  ['x','y','z'].forEach((id,i)=>$(id).value=+item.position[i].toFixed(2));
  $('yaw').value=+yawOf(item.rotation).toFixed(2);
  $('model').textContent=project.summary.doors.find(d=>d.id===item.id)?.model??'기본 모델';
  $('sound').textContent=project.summary.cues[$('cue').value].map(s=>s.split('/').pop()).join(', ');
}
for(const id of ['x','y','z','yaw']) $(id).onchange=()=>{
  const item=selected();if(!item?.editable)return;
  const values=['x','y','z','yaw'].map(key=>$(key).valueAsNumber);
  if(values.every(Number.isFinite))commitTransform(item.id,values.slice(0,3),values[3]);
  else {message('숫자를 입력하세요.',true);updateInspector();}
};
const commitTransform=(id,position,yaw)=>run({action:'transform',id,transform:{position,yaw}});
const message=(value,error=false)=>{$('status').textContent=value;$('status').dataset.error=error;};
async function api(route,request){
  const response=await fetch(route,{method:request?'POST':'GET',headers:{'x-babydoll-token':token,'Content-Type':'application/json'},
    ...(request?{body:JSON.stringify(request)}:{})});
  const result=await response.json();
  if(!response.ok)throw Error(result.error);
  return result;
}
function sync(data,clearCache=false){
  project=data;items=data.items;
  if(clearCache)previews.clear();
  $('scene-name').textContent=data.name;
  $('path').textContent=(data.dirty?'● ': '')+(data.projectFile||'저장되지 않은 프로젝트');
  select(selection);
  for(const item of items) {
    if(previews.has(item.id)||!(item.modelOverride||item.visualAsset?.endsWith('.gltf')||item.asset?.endsWith('.gltf')))continue;
    const loading = {};
    previews.set(item.id,loading);
    api('/api/preview?id='+encodeURIComponent(item.id)).then(mesh=>{
      if(previews.get(item.id)===loading){previews.set(item.id,mesh);renderSoon();}
    }).catch(error=>{
      if(previews.get(item.id)!==loading)return;
      previews.set(item.id,null);
      if(item.id===selection)message('모델 미리보기: '+error.message,true);
    });
  }
}
async function run(request){
  if(pending||!project)return;
  pending=true;
  const buttons=[...document.querySelectorAll('button[data-action]')];
  buttons.forEach(button=>button.disabled=true);
  try{
    const result=await api('/api/action',request);
    if(result.project){
      const cleared=['gallery','open','model','reset-model'].includes(request.action);
      if(['gallery','open'].includes(request.action)){view=overview();selection=null;}
      sync(result.project,cleared);
      message(result.project.dirty?'변경했습니다. 저장으로 프로젝트에 기록하세요.':'프로젝트를 열었습니다.');
      if(request.action.startsWith('save'))message('프로젝트에 저장했습니다.');
    }else if(result.output)message((request.action==='play'?'ZOLUP 실행 · ':'내보내기 완료 · ')+result.output);
    else message('취소했습니다.');
  }catch(error){
    if(request.action==='transform'){
      try { sync(await api('/api/project')); } catch { updateInspector(); }
    }
    message(error.message,true);
  }finally{pending=false;buttons.forEach(button=>button.disabled=false);}
}
for(const button of document.querySelectorAll('[data-action]'))button.onclick=()=>{
  const action=button.dataset.action;
  if(['open','gallery'].includes(action)&&project?.dirty&&!confirm('저장하지 않은 변경을 버릴까요?'))return;
  run({action,id:selection,cue:$('cue').value});
};
addEventListener('beforeunload',e=>{if(project?.dirty){e.preventDefault();e.returnValue='';}});
new ResizeObserver(renderSoon).observe(canvas);
api('/api/project').then(data=>{sync(data);message('씬을 열었습니다. 문을 선택해 편집하세요.');}).catch(error=>message(error.message,true));
