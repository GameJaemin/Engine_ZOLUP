"""One-shot readable blockout pass; Game assets only. Safe to repeat.
Original .levelmap files remain immutable. Re-import invokes this after layout.
"""
from InstallContentAuthoring import PLACEMENT_TYPES
import json, math, struct, uuid, pathlib, sys
from PIL import Image, ImageDraw, ImageFont
ROOT=pathlib.Path(__file__).resolve().parents[4]
OUT=ROOT/'Game/Content/BabyDoll/LevelDesign/Presentation'
OUT.mkdir(parents=True,exist_ok=True)
SCALE=1.35
PREFIX='Game/Content/BabyDoll/LevelDesign/Presentation/'
def uid(key):return str(uuid.uuid5(uuid.NAMESPACE_URL,'babydoll-readable/'+key))
PALETTE=['#ede4cf','#246d73','#996347','#172b35','#d75a89','#efbf46','#7c9eab','#b4d3d7','#d8b99c','#526c66','#db7357','#fff4db','#6e514a','#b1c6aa','#d7e4e1','#5baeb6']
FONT='C:/Windows/Fonts/malgunbd.ttf'
def font(n):return ImageFont.truetype(FONT,n)
def atlas():
 im=Image.new('RGBA',(1024,1024));d=ImageDraw.Draw(im)
 for n in range(64):
  x=n%8*128;y=n//8*128;col=PALETTE[n%16];d.rectangle((x,y,x+127,y+127),fill=col)
  if n<16:
   for k in range(8):d.line((x,y+16*k,x+127,y+16*k),fill=col,width=1)
 labels=['화장실','청소 캐비닛','직원 휴게실','지하 계단','안내 데스크','기념품 판매점','고객 휴게실','특별 전시실','HAPPY B-DAY','임시 직원 카드','태엽 병아리','몸을 낮춰 통과','문을 열기','문을 닫기','숨기 / 나오기','직원 전용']
 for n,label in enumerate(labels,16):
  x=n%8*128;y=n//8*128;d.rectangle((x,y,x+127,y+127),fill='#193e49');d.rounded_rectangle((x+4,y+4,x+123,y+123),radius=10,outline='#f2d790',width=4)
  d.ellipse((x+48,y+16,x+80,y+48),fill='#efbf46')
  # Two lines keep Korean signage readable on the small physical plaque.
  lines=[label] if len(label)<8 else [label[:len(label)//2],label[len(label)//2:]]
  for k,line in enumerate(lines):
   f=font(16 if len(line)<8 else 13);bb=d.textbbox((0,0),line,font=f);d.text((x+64-(bb[2]-bb[0])/2,y+61+k*23),line,font=f,fill='#fff4db')
 im.save(OUT/'Atlas.png')
 (OUT/'Atlas.material.json').write_text(json.dumps(dict(baseColor=[1,1,1],baseColorTexture=PREFIX+'Atlas.png',roughness=.86,metallic=0)),encoding='utf8')
 # UI atlas: Korean captions are editable images, independent of engine fonts.
 ui=Image.new('RGBA',(1024,1024),(0,0,0,0));u=ImageDraw.Draw(ui)
 cards=[('분홍 커튼으로 이동','두 발을 번갈아 눌러 걸어가세요'),('안내데스크에서 팸플릿 보기','화면 중앙으로 바라보고 상호작용'),('화장실로 도망치기','문을 열고 들어가 안에서 닫으세요'),('청소 캐비닛으로 탈출','노란 캐비닛을 보고 상호작용'),('테이블 아래 숨기','누르고 숨기 · 방향을 보고 놓으면 나오기'),('고객 휴게실 찾기','크리처가 지나간 뒤 이동하세요'),('직원 휴게실 열기','캐비닛 진입 → 안쪽 손잡이 → 카드'),('태엽 병아리 가져오기','판매점 선반에서 병아리를 집으세요'),('직원 휴게실에 병아리 놓기','빈 바닥을 보고 놓은 뒤 밖으로 나오세요'),('크리처를 가두기','안으로 들어가면 바깥에서 문을 닫으세요'),('카드로 계단 문 열기','문을 두드리는 동안 지하로 이동'),('지하 시설 복구하기','전원 · 보안 패널 · 발전기 · 벨트'),('열기','가까이에서 문을 바라보세요'),('닫기','문을 바라보고 상호작용'),('집기 / 사용','화면 중앙으로 물건을 바라보세요'),('캐비닛 통과','상호작용 후 두 발을 번갈아 누르기'),('숨기 / 나오기','누르고 숨기 · 놓으면 나오기'),('물건 내려놓기','다른 물건이 없는 빈 바닥을 보세요'),('깨진 유리 구간 통과','유리를 밟으면 바로 테이블에 숨으세요'),('연출 진행 중','잠시 기다리면 조작할 수 있습니다')]
 for n,(title,sub) in enumerate(cards):
  x=n%2*512;y=n//2*96
  u.text((x+8,y+6),title,font=font(26),fill='#fff5df');u.text((x+8,y+48),sub,font=font(17),fill='#b9cfd2')
 for n,label in enumerate(['수장고','포토존','메인홀','화장실','특별전시실','고객휴게실','직원휴게실','판매점']):
  u.text((n*128+4,972),label,font=font(19),fill='#d3e3dc')
 ui.save(OUT/'HudLabels.png')
 # Room floor tones: retain contrast against the door/cabinet accents.
 for name,col in [('Storage','#4d635d'),('Photo','#986c7e'),('Hall','#c1ae8f'),('Toilet','#8caeb9'),('Exhibit','#77886d'),('Shop','#ae8d6b'),('Staff','#b4a878'),('Wall','#c4cec2')]:
  rgb=tuple(int(col[i:i+2],16) for i in (1,3,5));tex=Image.new('RGB',(128,128),rgb);dr=ImageDraw.Draw(tex)
  for k in range(0,128,32):dr.line((k,0,k,127),fill=tuple(int(v*.92) for v in rgb));dr.line((0,k,127,k),fill=tuple(int(v*.92) for v in rgb))
  tex.save(OUT/(name+'.png'));(OUT/(name+'.material.json')).write_text(json.dumps(dict(baseColor=[1,1,1],baseColorTexture=PREFIX+name+'.png',roughness=.95,metallic=0)),encoding='utf8')

# Baked box assemblies: one mesh/material per prop, not one draw per slat/leg.
class Mesh:
 def __init__(self):self.p=[];self.n=[];self.uv=[];self.idx=[]
 def box(self,c,size,tile=0,sign=False):
  # Match the engine's original Box winding and UV conventions.
  raw=json.loads((ROOT/'Game/Content/BabyDoll/Geometry/Box.gltf').read_text());buf=(ROOT/'Game/Content/BabyDoll/Geometry/Box.bin').read_bytes()
  pts=struct.unpack_from('<72f',buf,0);ns=struct.unpack_from('<72f',buf,288);uv=struct.unpack_from('<48f',buf,576);ix=struct.unpack_from('<36H',buf,768);base=len(self.p)//3
  for k in range(24):
   self.p.extend((c[j]+pts[k*3+j]*size[j])/100 for j in range(3));self.n.extend(ns[k*3:k*3+3])
   a,b=uv[k*2:k*2+2];a=.08+.84*a if sign else .25+.5*a;b=.08+.84*b if sign else .25+.5*b
   self.uv.extend(((tile%8+a)/8,(tile//8+1-b)/8))
  self.idx.extend(base+i for i in ix)
 def save(self,name):
  chunks=[struct.pack('<%sf'%len(v),*v) for v in [self.p,self.n,self.uv]]+[struct.pack('<%sI'%len(self.idx),*self.idx)]
  offs=[];blob=b''
  for chunk in chunks:offs.append(len(blob));blob+=chunk
  (OUT/(name+'.bin')).write_bytes(blob)
  mn=[min(self.p[j::3]) for j in range(3)];mx=[max(self.p[j::3]) for j in range(3)]
  d=dict(asset={'version':'2.0'},scene=0,scenes=[{'nodes':[0]}],nodes=[{'mesh':0}],meshes=[{'primitives':[{'attributes':{'POSITION':0,'NORMAL':1,'TEXCOORD_0':2},'indices':3,'material':0}]}],materials=[{'pbrMetallicRoughness':{'metallicFactor':0,'roughnessFactor':.8}}],buffers=[{'uri':name+'.bin','byteLength':len(blob)}],bufferViews=[{'buffer':0,'byteOffset':o,'byteLength':len(c)} for o,c in zip(offs,chunks)],accessors=[{'bufferView':0,'componentType':5126,'count':len(self.p)//3,'type':'VEC3','min':mn,'max':mx},{'bufferView':1,'componentType':5126,'count':len(self.n)//3,'type':'VEC3'},{'bufferView':2,'componentType':5126,'count':len(self.uv)//2,'type':'VEC2'},{'bufferView':3,'componentType':5125,'count':len(self.idx),'type':'SCALAR'}])
  (OUT/(name+'.gltf')).write_text(json.dumps(d),encoding='utf8')

def apply(data):
 if any(o.get('id')==uid('installed') for o in data['objects']):return data
 atlas();byid={o['id']:o for o in data['objects']};remove=set()
 def fields(o):return next((c['fields'] for c in o['components'] if c['type'] in PLACEMENT_TYPES),None)
 def add(key,name,pos,model=None,rot=None,role='wayfinding'):
  o=dict(id=uid(key),name=name,folder='Presentation',children=[],components=[dict(type='TransformComponent',fields=dict(position=pos,rotationQuaternion=rot or [0,0,0,1],scale=[1,1,1])),dict(type='PrototypePlacementComponent',fields=dict(kind=1,behavior=0,designID='presentation.'+key,role=role,halfExtents=[1,1,1],enabled=True,collision=False))])
  if model:o['components'].append(dict(type='StaticMeshComponent',fields=dict(mesh={'path':PREFIX+model+'.gltf|#0'},material={'path':PREFIX+'Atlas.material.json'})))
  data['objects'].append(o);byid[o['id']]=o;return o
 def appearance(root,m,name,rot=None):
  m.save(name)
  # Replace generated placeholder children, preserving authored model/prefab slots.
  f=fields(root)
  if f.get('visualAsset'):return
  for cid in list(root['children']):
   ch=byid[cid]
   if ch['name'].startswith('Art '):remove.add(cid);root['children'].remove(cid)
  cid=uid(name+'/art');obj=dict(id=cid,name='Art readable blockout (replaceable)',folder='',children=[],components=[dict(type='TransformComponent',fields=dict(position=[0,0,0],rotationQuaternion=rot or [0,0,0,1],scale=[1,1,1])),dict(type='StaticMeshComponent',fields=dict(mesh={'path':PREFIX+name+'.gltf|#0'},material={'path':PREFIX+'Atlas.material.json'}))]);root['children'].append(cid);data['objects'].append(obj);byid[cid]=obj
 # More maneuvering space, same room connections and event order. Props retain
 # their actual size; architecture, openings and trigger footprints grow together.
 for o in list(data['objects']):
  f=fields(o)
  if not f:continue
  key=f.get('designID','');t=o['components'][0]['fields'];p=t['position']
  if p[1]<-100 or key.startswith(('L2:','TRG02','ending.','belt.','b1.','cargo.','facility.','chapter.','light.2')):continue
  p[0]*=SCALE;p[2]*=SCALE
  structural=f.get('kind')==11 or f.get('role') in ('room','trigger','passage','oneway') or '/wall' in key or f.get('behavior')==3
  if structural:
   f['halfExtents'][0]*=SCALE;f['halfExtents'][2]*=SCALE
   if f.get('role')=='passage':
    for q in ('entryPoint','exitPoint'):
     f[q][0]*=SCALE;f[q][2]*=SCALE
   for cid in o['children']:
    cf=byid[cid]['components'][0]['fields'];cf['position'][0]*=SCALE;cf['position'][2]*=SCALE;cf['scale'][0]*=SCALE;cf['scale'][2]*=SCALE
  # Keep the cabinet's crawl line clear of the two nearby sink colliders.
  if key=='L1:io8wadezodu9y':
   for q in ('entryPoint','exitPoint'):f[q][2]-=20
  if f.get('kind')==11:
   n=o['name'];tone='Toilet' if '화장실' in n else 'Photo' if '포토' in n else 'Exhibit' if '특별' in n else 'Staff' if '직원' in n or '고객' in n else 'Shop' if '기념' in n else 'Storage' if '수장' in n else 'Hall'
   for cid in o['children']:
    for c in byid[cid]['components']:
     if c['type']=='StaticMeshComponent':c['fields']['material']={'path':PREFIX+tone+'.material.json'}
  if '/wall' in key:
   for cid in o['children']:
    for c in byid[cid]['components']:
     if c['type']=='StaticMeshComponent':c['fields']['material']={'path':PREFIX+'Wall.material.json'}
 # Native structural props, each baked to a single mesh.
 for o in list(data['objects']):
  f=fields(o)
  if not f:continue
  key=f.get('designID','');p=o['components'][0]['fields']['position']
  if p[1]<-100 or not(key.startswith('L1:') or key in ('staff.door','stairs.door','toilet.m','toilet.f','barricade','break.table','staff.lever','pamphlet','radio.target')):continue
  x,y,z=[v*2 for v in f['halfExtents']];m=Mesh();model=key.replace(':','_').replace('/','_')
  if '/wall' in key:
   m.box((0,0,0),(x,y,z),14);m.box((0,-y/2+28,0),(x+.5,56,z+.5),1);m.box((0,y/2+15,0),(x,30,z),14)
   appearance(o,m,model);continue
  if key=='L1:tnnifsh3oe1tb':
   # This link shares the curtain opening; it must not add an opaque slab.
   for cid in list(o['children']):
    remove.add(cid);o['children'].remove(cid)
   continue
  if key=='L1:ul10we2moal6m':
   f.update(behavior=0,role='curtain',collision=False)
   w=max(x,z);m.box((0,130,0),(w+35,28,20),4);m.box((-w/2,0,0),(24,280,22),4);m.box((w/2,0,0),(24,280,22),4);m.box((0,130,13),(w*.8,24,2),24,True)
   appearance(o,m,model,[0,math.sin(math.pi/4),0,math.cos(math.pi/4)] if x<z else None)
  elif f.get('role')=='passage' and key!='L1:tnnifsh3oe1tb':
   w=max(x,z);m.box((-w/2,-45,0),(16,210,42),5);m.box((w/2,-45,0),(16,210,42),5);m.box((0,52,0),(w+16,20,44),5);m.box((0,-145,0),(w,10,42),3);m.box((0,25,24),(w-14,48,4),17,True)
   for a in (-1,1):m.box((a*(w/2+15),-45,25),(30,160,8),5)
   appearance(o,m,model,[0,math.sin(math.pi/4),0,math.cos(math.pi/4)] if x<z else None)
  elif f.get('behavior')==3:
   w=max(x,z);h=y;vertical=x<z
   tile=16 if key.startswith('toilet') else 18 if key=='staff.door' else 19 if key=='stairs.door' else 31
   m.box((0,0,0),(w-8,h-16,14),1 if key.startswith('toilet') else 2)
   
   for face in (-1,1):
    m.box((0,55,face*8),(w*.55,55,3),tile,True);m.box((w*.3,-15,face*12),(7,8,15),5)
   m.box((0,-h*.3,8),(w*.72,4,2),6)
   rot=[0,math.sin(math.pi/4),0,math.cos(math.pi/4)] if vertical else None
   appearance(o,m,model,rot)
   frame=Mesh();frame.box((-w/2-6,0,0),(12,h+12,24),6);frame.box((w/2+6,0,0),(12,h+12,24),6);frame.box((0,h/2,0),(w+24,18,24),6);frame.box((0,h/2+22,0),(w,34,8),tile,True);frame.save(model+'_frame');add(key+'.frame','Door frame / destination sign',p.copy(),model+'_frame',rot)
   if key!='barricade':f['openOffset']=[w/2 if vertical else -w/2,0,-w/2];f['openYaw']=90
  elif f.get('behavior')==1:
   m.box((0,y/2-6,0),(x,12,z),2)
   for a,b in [(-1,-1),(-1,1),(1,-1),(1,1)]:m.box((a*(x/2-6),-6,b*(z/2-6)),(10,y-12,10),2)
   m.box((0,y/2+1,0),(x*.72,2,z*.65),4 if 'tutorial' in key else 0)
   appearance(o,m,model)
  elif f.get('role')=='doll':
   m.box((0,8,0),(22,20,18),5);m.box((0,21,7),(16,14,14),5);m.box((0,19,16),(10,5,9),10);m.box((-7,-4,0),(7,5,15),10);m.box((7,-4,0),(7,5,15),10);m.box((0,7,-13),(16,4,8),6);appearance(o,m,model)
  elif f.get('role')=='card1':
   m.box((0,0,0),(26,3,17),5);m.box((0,2,0),(20,1,12),25,True);appearance(o,m,model)
  elif key=='radio.target':
   m.box((0,20,0),(46,30,24),2);m.box((-8,20,13),(20,19,2),3);m.box((14,17,14),(7,7,3),5);m.box((0,44,0),(27,5,5),6);appearance(o,m,model)
  elif any(k in o['name'] for k in ('진열','선반')) and f.get('collision'):
   m.box((0,0,-z/2+3),(x,y,6),2)
   for a in (-1,1):m.box((a*(x/2-4),0,0),(8,y,z),2)
   for n in range(3):
    yy=-y/2+8+n*(y-16)/2;m.box((0,yy,0),(x,8,z),2)
    for k in range(3):m.box(((k-1)*x*.26,yy+14,0),(x*.16,22,z*.4),[4,5,15][k])
   appearance(o,m,model)
  elif f.get('collision') and f.get('behavior',0)==0:
   n=o['name']
   if '사물함' in n:
    m.box((0,0,0),(x,y,z),9);m.box((0,0,z/2+1),(x-8,y-10,3),1);m.box((x*.28,0,z/2+4),(5,20,5),5)
   elif '세면대' in n:
    m.box((0,-y*.18,0),(x*.5,y*.65,z*.6),14);m.box((0,y*.35,0),(x,12,z),14);m.box((0,y*.5,-z*.25),(5,15,5),6)
   elif '데스크' in n or '계산대' in n:
    m.box((0,0,0),(x-8,y-12,z-8),1);m.box((0,y/2-5,0),(x,10,z),2);m.box((0,0,z/2),(x*.65,y*.6,3),20,True)
   elif '소파' in n:
    m.box((0,-y*.15,0),(x,y*.5,z),4);m.box((0,y*.2,-z*.38),(x,y*.8,z*.2),4)
    for v in (-1,1):m.box((v*(x/2-7),0,0),(14,y*.7,z),4)
   elif '포토 월' in n:
    m.box((0,0,0),(x,y,14),4);m.box((0,y*.2,9),(x*.8,y*.5,3),24,True)
   elif '파티 테이블' in n:
    m.box((0,y/2-5,0),(x,10,z),4)
    for a,b in [(-1,-1),(-1,1),(1,-1),(1,1)]:m.box((a*(x/2-8),-5,b*(z/2-8)),(8,y-10,8),2)
   else:
    m.box((0,0,0),(x,y,z),2);m.box((0,y/2+1,0),(x*.8,2,z*.8),4)
   appearance(o,m,model)
 # Room landmark signs at navigational decisions (not a glowing breadcrumb trail).
 for key,label,pos in [('storage','수장고',[-1150,220,-500]),('photo','포토존',[-600,220,-430]),('reception','안내 데스크',[-150,175,-150]),('toilets','화장실',[-600,240,200]),('exhibition','특별 전시실',[-250,245,430]),('lounge','고객 휴게실',[800,200,320]),('shop','기념품 판매점',[590,230,0]),('staff','직원 휴게실',[880,235,-35])]:
  if key in ('toilets','staff'):continue
  n={'reception':20,'toilets':16,'exhibition':23,'lounge':22,'shop':21,'staff':18,'photo':24,'storage':31}[key]
  m=Mesh();m.box((0,0,0),(105,55,8),n,True);m.save('sign_'+key);add('sign.'+key,label+' / landmark',[pos[0]*SCALE,pos[1],pos[2]*SCALE],'sign_'+key)
 # Play-only ceiling removes the renderer's fallback clear color from the
 # interior. Its authoring transform is tiny so the editor stays open-top.
 ceiling=Mesh()
 for obj in data['objects']:
  ff=fields(obj)
  if ff and ff.get('kind')==11 and obj['components'][0]['fields']['position'][1]>-100:
   q=obj['components'][0]['fields']['position'];e=ff['halfExtents'];ceiling.box((q[0],0,q[2]),(e[0]*2,10,e[2]*2),14)
 ceiling.save('Ceiling');roof=add('ceiling','Museum ceiling (Play only)',[0,355,0],'Ceiling',role='playCeiling');roof['components'][0]['fields']['scale']=[.001]*3
 add('installed','Readable presentation version 1',[0,0,0],role='marker')
 data['objects']=[o for o in data['objects'] if o['id'] not in remove]
 return data
if __name__=='__main__':
 path=ROOT/'Game/Content/Maps/Map_Prototype.level.json';d=json.loads(path.read_text(encoding='utf-8-sig'))
 if not any(o.get('id')==uid('installed') for o in d['objects']):
  (ROOT/'Intermediate/ReadabilityOriginal.level.json').write_text(json.dumps(d,ensure_ascii=False),encoding='utf8')
 apply(d);path.write_text(json.dumps(d,ensure_ascii=False,indent=2),encoding='utf8')
 print('Applied readable blockout, 1F horizontal scale',SCALE,'objects',len(d['objects']))
