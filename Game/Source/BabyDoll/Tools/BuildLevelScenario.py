"""One-shot source import. Normal authoring edits Map_Prototype in the stock editor.
Source files are retained for provenance. Re-running intentionally replaces generated layout.
All coordinates are centimeters. Source HTML Y becomes negative engine Z.
"""
import json, math, uuid, pathlib, collections
ROOT=pathlib.Path(__file__).resolve().parents[4]
CONTENT=ROOT/'Game/Content/BabyDoll/LevelDesign'
MAP=ROOT/'Game/Content/Maps/Map_Prototype.level.json'
objects=[]; entries={}; floors={}
def uid(key):return str(uuid.uuid5(uuid.NAMESPACE_URL,'babydoll-level-design/'+key))
def pos(x,y,level=1,fl='L'):
 return [x-1450 if level==1 else x+200,0 if level==1 else (-640 if fl=='U' else -1280),750-y if level==1 else -650-y]
def add(key,name,xyz,size=(40,40,40),kind=1,behavior=0,role='',collision=False,**kw):
 f=dict(kind=kind,behavior=behavior,designID=key,role=role,halfExtents=[max(.01,v/2) for v in size],color=[.35,.4,.45],collision=collision,enabled=True)
 f.update(kw);oid=uid(key);scale=[1,1,1]
 obj=dict(objectID=oid,name=name,childObjectIDs=[],components=[dict(type='TransformComponent',fields=dict(position=xyz,rotation=[0,0,0,1],scale=scale)),dict(type='PrototypePlacementComponent',fields=f)])
 # Placeholder visual is a child: art can be replaced without changing gameplay ID/collision.
 if kind in (1,11) and not f.get('triggerEvent') and role not in ('room','marker','oneway'):
  vid=uid(key+'/visual');obj['childObjectIDs']=[vid]
  objects.append(dict(objectID=vid,name='Art (replaceable)',childObjectIDs=[],components=[dict(type='TransformComponent',fields=dict(position=[0,-10,0] if kind==11 else [0,0,0],rotation=[0,0,0,1],scale=[size[0]/100,(20 if kind==11 else size[1])/100,size[2]/100])),dict(type='StaticMeshComponent',fields=dict(mesh={'path':'Game/Content/BabyDoll/Geometry/Box.gltf|#0'},material={'path':'Game/Content/BabyDoll/Materials/Map_Prototype/Surface_0.material.json'}))]))
 if role=='trigger':
  # Ordinary mesh children give the stock editor selectable volume outlines.
  # Runtime hides this root; no editor or renderer extension is required.
  for n,(center,extent) in enumerate([([0,2,-size[2]/2],[size[0],2,3]),([0,2,size[2]/2],[size[0],2,3]),([-size[0]/2,2,0],[3,2,size[2]]),([size[0]/2,2,0],[3,2,size[2]])]):
   vid=uid(key+f'/outline{n}');obj['childObjectIDs'].append(vid)
   objects.append(dict(objectID=vid,name='Editor trigger outline (hidden in Play)',childObjectIDs=[],components=[dict(type='TransformComponent',fields=dict(position=center,rotation=[0,0,0,1],scale=[v/100 for v in extent])),dict(type='StaticMeshComponent',fields=dict(mesh={'path':'Game/Content/BabyDoll/Geometry/Box.gltf|#0'},material={'path':'Game/Content/BabyDoll/Materials/Map_Prototype/Surface_0.material.json'}))]))
 objects.append(obj);entries[key]=obj;return obj

def trigger(key,xyz,size,event,actions,target='',condition='',once=True):
 return add(key,key,xyz,size,role='trigger',triggerEvent=event,triggerTarget=target,triggerCondition=condition,triggerActions=actions,triggerOnce=once)
def alias(old,new):
 o=entries[old];o['components'][1]['fields']['designID']=new;entries[new]=o;del entries[old]
def role(key,r):entries[key]['components'][1]['fields']['role']=r

def apply_graybox(data):
 # Native lights make the edit World readable before any game session exists.
 # The game component disables this object only in the disposable Play clone.
 preview_id=uid('editor.graybox.lighting')
 if not any(o.get('id')==preview_id for o in data['objects']):
  pitch,yaw=math.radians(55)/2,math.radians(-30)/2
  data['objects'].append(dict(id=preview_id,name='Editor graybox lighting (off in Play)',folder='',children=[],components=[
   dict(type='TransformComponent',fields=dict(position=[0,2000,0],rotationQuaternion=[math.sin(pitch)*math.cos(yaw),math.cos(pitch)*math.sin(yaw),-math.sin(pitch)*math.sin(yaw),math.cos(pitch)*math.cos(yaw)],scale=[1,1,1])),
   dict(type='AmbientLightComponent',fields=dict(enabled=True,color=[1,1,1],intensity=.3)),
   dict(type='DirectionalLightComponent',fields=dict(enabled=True,color=[1,1,1],intensity=.65)),
   dict(type='PrototypeEditorPreviewComponent',fields=dict(disableInPlay=True))]))
 byid={o['id']:o for o in data['objects']}
 for root in data['objects']:
  f=next((c['fields'] for c in root['components'] if c['type']=='PrototypePlacementComponent'),None)
  if f is None:continue
  tone='Floor' if f['kind']==11 else 'Wall' if '/wall' in f.get('designID','') else 'Door' if f.get('behavior')==3 else 'Prop'
  for child_id in root['children']:
   for c in byid[child_id]['components']:
    if c['type']!='StaticMeshComponent':continue
    if c['fields'].get('mesh',{}).get('path')!='Game/Content/BabyDoll/Geometry/Box.gltf|#0':continue
    old=c['fields'].get('material',{}).get('path','')
    if old=='Game/Content/BabyDoll/Materials/Map_Prototype/Surface_0.material.json' or '/Graybox' in old:
     c['fields']['material']={'path':f'Game/Content/BabyDoll/LevelDesign/Graybox{tone}.material.json'}
 return data


def apply_lv01_playability(data):
 # Update only generated placeholder art; preserve replacement models/materials.
 byid={o['id']:o for o in data['objects']}
 for key,xyz in [('exhibit.west',[-305,0,300]),('exhibit.east',[380,0,470])]:
  if uid(key) not in byid:
   obj=dict(id=uid(key),name=key,folder='',children=[],components=[dict(type='TransformComponent',fields=dict(position=xyz,rotationQuaternion=[0,0,0,1],scale=[1,1,1])),dict(type='PrototypePlacementComponent',fields=dict(kind=1,behavior=0,designID=key,role='marker',halfExtents=[10,10,10],enabled=True,collision=False))])
   data['objects'].append(obj);byid[obj['id']]=obj
 # Every source glass patch has visible art and shares the first breach.
 import copy
 def glass_volume(key,center,extent,target='',actions='',condition='',once=True):
  if uid(key) in byid:return
  source=next(o for o in data['objects'] if any(c['type']=='PrototypePlacementComponent' and c['fields'].get('designID')=='glass.repeat' for c in o['components']))
  clone=copy.deepcopy(source);clone['id']=uid(key);clone['name']=key
  clone['components'][0]['fields']['position']=center
  cf=next(c['fields'] for c in clone['components'] if c['type']=='PrototypePlacementComponent')
  cf.update(designID=key,halfExtents=extent,triggerTarget=target,triggerActions=actions,triggerCondition=condition,triggerOnce=once)
  clone['children']=[]
  x,y,z=[n*2 for n in extent]
  for n,(child_id,(point,size)) in enumerate(zip(source['children'],[([0,2,-z/2],[x,2,3]),([0,2,z/2],[x,2,3]),([-x/2,2,0],[3,2,z]),([x/2,2,0],[3,2,z])])):
   edge=copy.deepcopy(byid[child_id]);edge['id']=uid(key+f'/outline{n}');edge['components'][0]['fields'].update(position=point,scale=[v/100 for v in size]);clone['children'].append(edge['id']);data['objects'].append(edge);byid[edge['id']]=edge
  data['objects'].append(clone);byid[clone['id']]=clone
 glass_volume('glass.first.b',[25,0,355],[85,150,45],target='TRG01_08')
 glass_volume('glass.first.c',[128,0,499],[45,150,48],target='TRG01_08')
 glass_volume('glass.repeat.c',[128,0,499],[45,150,48],actions='noise|glass.repeat.c|1500',condition='glass.breached',once=False)
 for name,xyz,extent in [('a',[-105,0,435],[45,45]),('b',[25,0,355],[85,45]),('c',[128,0,499],[45,48])]:
  key='glass.art.'+name
  if uid(key) in byid:continue
  obj=dict(id=uid(key),name='Broken glass patch (replaceable)',folder='',children=[],components=[dict(type='TransformComponent',fields=dict(position=[xyz[0],1,xyz[2]],rotationQuaternion=[0,0,0,1],scale=[1,1,1])),dict(type='PrototypePlacementComponent',fields=dict(kind=1,behavior=0,designID=key,role='glassArt',halfExtents=[extent[0],1,extent[1]],collision=False,enabled=True))])
  # Thin separated strips distinguish broken glass from solid furniture.
  for n in range(5):
   vid=uid(key+f'/shard{n}');angle=(n*47)/2*math.pi/180
   child=dict(id=vid,name='Art glass shard (replaceable)',folder='',children=[],components=[dict(type='TransformComponent',fields=dict(position=[(n%3-1)*extent[0]*.4,1,(n%2-.5)*extent[1]],rotationQuaternion=[0,math.sin(angle),0,math.cos(angle)],scale=[extent[0]/130,.01,.05])),dict(type='StaticMeshComponent',fields=dict(mesh={'path':'Game/Content/BabyDoll/Geometry/Box.gltf|#0'},material={'path':'Game/Content/BabyDoll/LevelDesign/GrayboxDoor.material.json'}))])
   obj['children'].append(vid);data['objects'].append(child);byid[vid]=child
  data['objects'].append(obj);byid[obj['id']]=obj
 for root in list(data['objects']):
  f=next((c['fields'] for c in root['components'] if c['type']=='PrototypePlacementComponent'),None)
  if not f:continue
  key=f.get('designID','')
  if f.get('behavior')==9:f['entryPoint']=[0,10,0] # focus pickup itself, not a point behind the item
  if key in ('L1:lv4qmw2wxfogo','L1:nkdmkvfuzi481'):
   f.update(hidingEntrySideOnly=True,hidingExitMask=1)
   f['entryPoint']=[0,-f['halfExtents'][1],-f['halfExtents'][2]-42]
  if key=='L1:lv4qmw2wxfogo':
   # Source tutorial overlaps the next display; keep its size, clear both exits.
   root['components'][0]['fields']['position']=[-315,45,500]
  if key=='L1:lv6spsc3lkr2a':
   f['mechanismSeconds']=30 # design leaves duration open; editable per placement
  if key=='hall.route':root['components'][0]['fields']['position']=[-330,0,-120]
  if key=='L1:lv629be2u66mr':
   # Open a capsule-width aisle between the solid case and the northern tables.
   root['components'][0]['fields']['position']=[200,90,330]
  if key=='TRG01_04':f['triggerActions']=f['triggerActions'].replace('move|radio.target\nshot|radio.target|8|Stitch ignores you and strikes the radio','move|radio.target|8|Stitch ignores you and strikes the radio')
  if key=='TRG01_11':f['triggerCondition']='monsterInside:staff.room,!playerInside:staff.room'
  if key=='TRG01_10':f['triggerActions']='say|The chick takes priority over footsteps\nobjective|Leave the staff room and close the shop-side door once Stitch enters'
  if key in ('glass.first.b','glass.repeat'):root['components'][0]['fields']['position']=[25,0,355]
  if key=='TRG01_05':f['halfExtents'][0]=210 # cover both toilet door approaches
  if key=='TRG01_08':
   root['components'][0]['fields']['position']=[-105,0,435]
   f['halfExtents']=[45,150,45] # first actual glass patch, not an invisible corridor-wide event
   f['triggerActions']='\n'.join('patrol|exhibit.route,exhibit.west,exhibit.east' if line.startswith('patrol|exhibit.route') else line for line in f['triggerActions'].splitlines())
   if not f['triggerActions'].startswith('noise|'):
    f['triggerActions']='noise|TRG01_08|1500\n'+f['triggerActions']
  if f.get('behavior')!=1 or not key.startswith('L1:') and key!='break.table':continue
  for child_id in list(root['children']):
   child=byid[child_id]
   mesh=next((c['fields'] for c in child['components'] if c['type']=='StaticMeshComponent'),None)
   if child['name']!='Art (replaceable)' or not mesh or mesh.get('mesh',{}).get('path')!='Game/Content/BabyDoll/Geometry/Box.gltf|#0':continue
   x,y,z=[n*2 for n in f['halfExtents']]
   child['components'][0]['fields'].update(position=[0,y/2-6,0],scale=[x/100,.12,z/100])
   for n,(a,b) in enumerate([(-1,-1),(-1,1),(1,-1),(1,1)]):
    legid=uid(key+f'/grayboxleg{n}')
    if legid in byid:continue
    leg=dict(id=legid,name='Art table leg (replaceable)',folder='',children=[],components=[
     dict(type='TransformComponent',fields=dict(position=[a*(x/2-6),-6,b*(z/2-6)],rotationQuaternion=[0,0,0,1],scale=[.12,(y-12)/100,.12])),
     dict(type='StaticMeshComponent',fields=dict(mesh={'path':'Game/Content/BabyDoll/Geometry/Box.gltf|#0'},material=mesh['material'].copy()))])
    root['children'].append(legid);data['objects'].append(leg);byid[legid]=leg
 return data

def import_map(filename,level):
 d=json.loads((CONTENT/filename).read_text(encoding='utf-8-sig'));items=d['maps'][0]['items'];byid={o['id']:o for o in items};prefix=f'L{level}:'
 for o in items:
  t=o['type'];key=prefix+o['id'];fl=o.get('fl','L');p=lambda x,y:pos(x,y,level,fl)
  if t=='zone':
   xyz=p(o['x']+o['w']/2,o['y']+o['h']/2);add(key,o['name'],xyz,(o['w'],300,o['h']),role='room')
   rects=[]
   if o.get('shape')=='cells':
    grid=o.get('shapeGrid',50);rows=collections.defaultdict(list)
    for x,y in o['cells']:rows[y].append(x)
    for y,xs in rows.items():
     xs=sorted(set(xs));a=last=xs[0]
     for x in xs[1:]+[None]:
      if x is not None and x==last+1:last=x;continue
      rects.append((o['x']+a*grid,o['y']+y*grid,(last-a+1)*grid,grid));a=last=x
   else:rects=[(o['x'],o['y'],o['w'],o['h'])]
   for n,(x,y,w,h) in enumerate(rects):
    xyz=p(x+w/2,y+h/2);add(key+f'/floor{n}',o['name']+' floor',xyz,(w,20,h),kind=11,color=[.2,.22,.24])
  elif t=='wall':
   ax,ay,bx,by=o['x'],o['y'],o['x2'],o['y2'];length=math.hypot(bx-ax,by-ay);doors=[q for q in items if q.get('wallId')==o['id']];cuts=[]
   for q in doors:cuts.append((max(0,q['t']*length-q['w']/2),min(length,q['t']*length+q['w']/2)))
   spans=[];start=0
   for a,b in sorted(cuts):
    if a>start:spans.append((start,a))
    start=max(start,b)
   if start<length:spans.append((start,length))
   for n,(a,b) in enumerate(spans):
    mid=(a+b)/2;xyz=p(ax+(bx-ax)*mid/length,ay+(by-ay)*mid/length);xyz[1]+=160
    size=(max(o.get('thickness',20),abs(bx-ax)*(b-a)/length),320,max(o.get('thickness',20),abs(by-ay)*(b-a)/length))
    add(key+f'/wall{n}',o['name'],xyz,size,collision=True,soundPassThrough=o.get('partition',False) or o.get('soundPass',False),color=[.23,.27,.3])
  elif t=='door':
   w=byid[o['wallId']];x=w['x']+(w['x2']-w['x'])*o['t'];y=w['y']+(w['y2']-w['y'])*o['t'];xyz=p(x,y);xyz[1]+=150
   horizontal=abs(w['x2']-w['x'])>abs(w['y2']-w['y']);size=(o['w'],300,w.get('thickness',20)) if horizontal else (w.get('thickness',20),300,o['w'])
   if o.get('playerOnly'):
    add(key,o['name'],xyz,size,role='passage',collision=False)
    # Monster-only clearance volume; player crawls through the low entry link.
    entries[key]['components'][1]['fields']['role']='passage'
   elif o.get('oneWay'):add(key,o['name'],xyz,size,role='oneway')
   else:add(key,o['name'],xyz,size,behavior=3,role='shutter' if o.get('shutter') else 'door',collision=True,initiallyLocked=o.get('state')=='잠김',requiredKeyID=101 if o.get('key')=='임시 직원 카드' else (0 if o.get('state')!='잠김' else 999),openOffset=[0,350,0])
   entries[key]['components'][1]['fields']['triggerCondition']=o.get('state','열림')
  elif t=='object' and o.get('gimmick')!='trigger':
   w,h=o.get('w',40),o.get('h',40);xyz=p(o.get('x',0)+w/2,o.get('y',0)+h/2)
   height=max(8,o.get('height',60));xyz[1]+=height/2
   behavior=1 if o.get('hide') else 2 if o.get('gimmick')=='item' else 0
   if o.get('lure'):behavior=9
   if o.get('glass'):behavior=6
   r=o.get('act','') or ('pamphlet' if o.get('read') else 'lever' if o.get('gimmick')=='lever' else '')
   if r:behavior=10
   if o.get('lure'):r='radio' if o.get('lure')=='radio' else 'doll'
   if o.get('key')=='임시 직원 카드':r='card1';behavior=10
   if o.get('act')=='card':r='card2'
   if o.get('key')=='커넥터':r='connector';behavior=2
   add(key,o['name'],xyz,(w,height,h),behavior=behavior,role=r,collision=bool(o.get('blockP',False)),keyID=102 if r=='connector' else 101,triggerActions=o.get('text',o.get('readText','')),hidingUses=o.get('hideLife',1),interactionRadius=max(100,o.get('entryRange',70)+max(w,h)/2),mechanismSeconds=10 if r=='doll' else 13.2,mechanismRadius=2000 if r=='doll' else 1900,breakable=o.get('breakable',False),hidePoint=[0,-height/2,0],exitPoint=[0,-height/2,h/2+42],entryPoint=[0,-height/2,h/2+42],color=[.55,.38,.24] if o.get('hide') else [.4,.43,.48])
   if o.get('rot'):
    a=math.radians(o['rot'])/2;entries[key]['components'][0]['fields']['rotation']=[0,math.sin(a),0,math.cos(a)]
   if o.get('lure'):
    entries[key]['components'][1]['fields']['keyID']=5000+uuid.UUID(uid(key)).int%50000
   if o['id']=='nkdmkvfuzi481':
    entries[key]['components'][1]['fields'].update(hidingEntrySideOnly=True,hidingExitMask=1,entryPoint=[0,-height/2,-h/2-42])
  elif t=='player' and level==1:add('player.start','Wendy + Teddy',p(o['x'],o['y']),(30,120,30),kind=5,role='marker')
  elif t=='monster':add(f'monster.{level}','Stitch spawn',p(o['x'],o['y']),(30,30,30),kind=6 if level==1 else 1,role='marker')
  elif t=='patrol' and level==2:
   for n,node in enumerate(o.get('nodes',[])):add(key+f'/node{n}','B1F authored patrol '+str(n),p(node['x'],node['y']),(20,20,20),role='patrol2',order=n)
 return items

def build():
 import_map('LV01.source.levelmap',1);import_map('LV02.source.levelmap',2)
 # Design aliases refer to source IDs, never display names.
 aliases={'L1:lvj08xui6d39z':'pamphlet','L1:q3jxt9n6obumz':'barricade','L1:lv794g9dpmrcg':'break.table','L1:bfw4ge2bol6cw':'staff.door','L1:fntkecdlol8ot':'stairs.door','L1:wbc9loaeob6fo':'toilet.f','L1:0smjc526ob7m6':'toilet.m','L1:lv58z6tnovmiz':'staff.lever','L2:slot':'connector.slot','L2:secpanel':'shutter.panel','L2:pra54otyo5v1b':'belt.panel','L2:el31fhnco81a7':'generator','L2:hatch':'belt.top','L2:c14spzkppsncm':'belt.bottom','L2:door_elev':'cargo.door','L2:elev_reader':'cargo.reader','L2:9kmbj4iincjjo':'doll.shutter','L2:hene3me6mpvz9':'doll.room','L2:ll48mumolsqlo':'control.room','L1:wgot6tyu2wy11':'staff.room'}
 # typo-proof source lookup: only IDs from actual source files are accepted.
 for old,new in aliases.items():
  if old not in entries:
   if new=='toilet.f':old=next(k for k,v in entries.items() if v['name']=='여자화장실 문')
   else:raise ValueError('Missing source '+old)
  alias(old,new)
 # Distinguish closed/restricted entrances from quest cards.
 for key in ['stairs.door']:entries[key]['components'][1]['fields']['requiredKeyID']=101
 role('staff.door','staffDoor');role('staff.lever','staffLever');role('stairs.door','stairsDoor')
 role('cargo.door','cargo');role('cargo.reader','cargo');role('connector.slot','slot');role('shutter.panel','secpanel');role('belt.panel','convpanel');role('generator','generator');role('belt.top','beltDown');role('belt.bottom','beltUp')
 entries['belt.panel']['components'][1]['fields']['mechanismSeconds']=10
 entries['belt.panel']['components'][1]['fields']['entryPoint']=[0,40,-60] # panel face, rather than behind the room's back wall
 entries['belt.bottom']['components'][1]['fields']['entryPoint']=[0,50,0] # visible boarding platform, not the far side of the box stairs
 # Source toilet/cabinet route is preserved; add explicit endpoint links from wall apertures.
 for key,o in list(entries.items()):
  f=o['components'][1]['fields']
  if f.get('role')=='passage':
   xyz=o['components'][0]['fields']['position'];sx,sy,sz=[v*2 for v in f['halfExtents']];axis=[1,0,0] if sx<sz else [0,0,1]
   f.update(behavior=4,entryPoint=[-axis[0]*70,-150,-axis[2]*70],exitPoint=[axis[0]*70,-150,axis[2]*70],interactionRadius=100,passageKind=1,collision=False)
   if key=='L1:hnqevqhjodvz4':f['entryPoint']=[-25,-150,-10] # clear the source sink beside the male-to-exhibit cabinet
   if key=='L2:j0gc3o2vmr954':f['entryPoint']=[-50,-150,0] # land clear of the conveyor control panel
  if f.get('behavior')==3 and f.get('triggerCondition')=='열림':f['initiallyLocked']=False
 # Common area markers at floor height (room marker center y is intentionally floor).
 def P(x,y):return pos(x,y)
 def B(x,y,fl='L'):return pos(x,y,2,fl)
 trigger('TRG01_01',P(500,1200),(400,300,300),'start','stage|1\nshot|player.start|9|The abandoned doll awakens. Follow the pink curtain.\ncheckpoint')
 trigger('TRG01_02',P(850,1150),(280,300,280),'enter','stage|2\nflag|radio.static|1\nsay|Radio: static...\nobjective|Follow the radio into the main hall')
 trigger('TRG01_03',P(1290,750),(1180,300,480),'enter','stage|3\nflag|radio.broadcast|1\nsay|Welcome to the Happy Birthday doll museum\nobjective|Read the pamphlet at the reception desk')
 trigger('TRG01_04',P(1300,800),(100,100,100),'readClose','stage|4\nspawn|monster.1\nshot|monster.1|3|The glass elevator descends\nmove|radio.target\nshot|radio.target|8|Stitch ignores you and strikes the radio\nattack|radio.target\nflag|radio.attack|1\nobjective|Go to the toilets','pamphlet')
 add('radio.target','Reception radio',P(1465,990),(45,40,35),role='radioProp')
 trigger('TRG01_05',P(850,612),(290,300,210),'enter','stage|5\nbreak|radio.target\nflag|radio.attack|0\nflag|toilet.chase|1\nheart|max\nflag|chase|1\nobjective|Open a toilet door and escape through the cabinet',condition='radio.attack')
 trigger('toilet.arrival',P(850,350),(290,300,280),'enter','stage|6\nflag|toilet.visited|1\nheart|normal',once=False)
 trigger('TRG01_06',P(850,350),(290,300,280),'close','flag|radio.attack|0\nbreak|radio.target\nroar\npatrol|hall.route\nsay|A roar... then silence','toilets','monster.active,!chasing')
 trigger('TRG01_07',P(850,350),(290,300,280),'close','say|Ten knocks. Escape through the cleaning cabinet!','toilets','monster.active,chasing')
 trigger('TRG01_08',P(1345,350),(90,300,300),'enter','stage|10\nflag|glass.breached|1\nmove|barricade.approach\nshot|barricade|2|Stitch smashes the furniture barricade\nbreak|barricade\nmove|break.table.approach\nbreak|break.table\nshot|break.table|2|The table is destroyed\npatrol|exhibit.route\ncheckpoint',condition='monster.active,!glass.breached')
 trigger('glass.repeat',P(1475,395),(170,300,90),'enter','noise|glass.repeat|1500',condition='glass.breached',once=False)
 trigger('glass.repeat.a',P(1345,315),(90,300,90),'enter','noise|glass.repeat.a|1500',condition='glass.breached',once=False)
 trigger('TRG01_09',P(2250,400),(280,300,380),'enter','stage|12\npatrol|hall.route,shop.route,exhibit.route\nobjective|Find the staff room and lure toy')
 trigger('TRG01_13',P(2000,750),(190,300,1090),'enter','stage|14\npatrol|hall.route,shop.route,exhibit.route',condition='glass.breached')
 trigger('TRG01_10',P(2000,790),(40,40,40),'signal','say|The chick calls Stitch away from the player','lure1',once=False)
 trigger('TRG01_11',P(2450,800),(280,300,380),'close','stage|15\nflag|staff.trapped|1\nobjective|Use the temporary staff card at the stair door','staff.door','monsterInside:staff.room')
 trigger('TRG01_12',P(2200,1200),(150,300,180),'enter','stage|16\nshot|stairs.door|2|Down the only exit to B1F\nchapter|2\ncheckpoint',condition='stairs.unlocked')
 for id,x,y in [('hall.route',1300,850),('shop.route',2000,950),('exhibit.route',1600,300),('barricade.approach',1145,585),('break.table.approach',1145,380)]:add(id,id,P(x,y),(20,20,20),role='marker')
 # B1F events. Interactive mechanism handlers emit these signals after validating conditions.
 for id,target,actions in [('TRG02_01','power','stage|11\nflag|power|1\nobjective|Find the master card in the security room\ncheckpoint'),('TRG02_02','doll','say|The sound doll calls Stitch'),('TRG02_03','radio','say|Five crackles, then a loud radio lure'),('TRG02_04','confined','stage|14\nflag|confined|1\nobjective|Operate the generator while Stitch is delayed\ncheckpoint'),('TRG02_05','generator.done','stage|16\nflag|elevator.power|1\nshot|generator|2.3|The generator reaches full speed\nshot|cargo.reader|4.8|Power reaches the cargo elevator and card reader\nobjective|Return to control and reverse the belt\ncheckpoint'),('TRG02_06','belt.done','stage|17\nflag|belt.up|1\nobjective|Board the ascending belt from the doll warehouse\ncheckpoint'),('TRG02_11','belt.alarm','say|Three mistakes! The red control alarm calls Stitch'),('TRG02_07','belt.warning','stage|19\nsay|Another red warning light switches on'),('TRG02_08','belt.monster','stage|20\nsay|Stitch boards the belt behind you!'),('TRG02_09','cargo','stage|21\nshot|cargo.reader|2|The master card is accepted\nshot|cargo.door|2.4|The elevator door closes on Stitch\nflag|head.severed|1\nshot|cargo.head|2.6|The head falls inside. Stuffing spills from the seam\nstage|22\nshot|cargo.head|3|The elevator descends deeper underground\nflag|ending|1'),('TRG02_10','arrival','stage|23\nflag|ending.lights.1|1\nshot|ending.1|2|One creature stands in the dark\nflag|ending.lights.2|1\nshot|ending.2|3|Lights reveal rows of creatures\nflag|ending.lights.3|1\nshot|ending.3|4|The warehouse is full of them\nclear')]:
  trigger(id,B(-450,-1000),(30,30,30),'signal',actions,target,once=id not in ('TRG02_02','TRG02_03','TRG02_07','TRG02_11'))
 for id,x,y,fl in [('b1.start',250,640,'U'),('belt.start',-1010,410,'U'),('belt.finish',-1010,-1180,'L'),('b1.landing',-805,-1150,'L'),('b1.top',-830,410,'U'),('b1.hall',0,-450,'L'),('cargo.head',-650,750,'U')]:add(id,id,B(x,y,fl),(30,30,30),role='marker')
 # Upper corridor view through glass; native 3D height replaces the HTML layer toggle.
 # Final warehouse is deliberately a separate, editable presentation set.
 for n in range(3):
  add(f'ending.{n+1}',f'Final warehouse camera {n+1}',[3500+n*250,-1800,0],(20,20,20),role='marker')
 for n in range(18):add(f'ending.creature.{n}','Creature crowd placeholder',[3500+(n%6)*220,-1650,-600+(n//6)*400],(90,300,90),role='endingArt',color=[.35,.18,.25])
 add('ending.floor','Final warehouse floor',[4100,-1800,0],(1800,20,1800),kind=11)
 add('chapter.exit','Scenario-controlled chapter exit',[4100,-1800,0],(100,100,100),kind=13,role='marker')
 # Editable inclined belt and five physical alarm towers, matching the source endpoints.
 a=pos(-1010,410,2,'U');b=pos(-1010,-1180,2,'L');length=math.dist(a,b);pitch=math.atan2(a[1]-b[1],b[2]-a[2])
 for n in range(12):
  t=(n+.5)/12;xyz=[a[k]+(b[k]-a[k])*t for k in range(3)];xyz[1]-=12
  o=add(f'belt.art.{n}','Conveyor A replaceable belt segment',xyz,(190,20,length/12+2),role='beltArt',color=[.15,.18,.2]);o['components'][0]['fields']['rotation']=[math.sin(pitch/2),0,0,math.cos(pitch/2)]
 for n in range(1,6):
  t=n/6;xyz=[a[k]+(b[k]-a[k])*t for k in range(3)];xyz[0]-=130;xyz[1]+=150
  add(f'belt.alarm.art.{n}',f'Alarm tower {n}',xyz,(25,300,25),role='alarmArt')
  xyz[1]+=160;add(f'belt.alarm.{n}',f'Red belt warning {n}',xyz,(20,20,20),kind=3,role='beltAlarm',order=n,intensity=2,range=280,color=[1,.08,.03])
 for id,target in [('facility.indicator','generator'),('cargo.indicator','cargo.reader')]:
  xyz=entries[target]['components'][0]['fields']['position'].copy();xyz[1]+=130
  add(id,id,xyz,(20,20,20),kind=3,role='elevatorIndicator' if target=='cargo.reader' else 'powerIndicator',intensity=2,range=250,color=[1,.05,.03])
 for n in range(1,4):add(f'ending.light.{n}',f'Warehouse reveal light {n}',[3500+(n-1)*350,-1350,-400+(n-1)*300],(20,20,20),kind=3,role='endingLight',order=n,intensity=2,range=900)
 xyz=entries['cargo.head']['components'][0]['fields']['position'].copy();xyz[1]+=40
 add('cargo.head.prop','Severed head - replace art',xyz,(90,70,60),role='headProp',color=[.5,.25,.32])
 # Lighting is authored and can be replaced by art without touching scenario IDs.
 for chapter,fl,points in [(1,'L',[(850,1150),(1300,850),(850,350),(1450,320),(2000,800),(2450,800)]),(2,'U',[(0,300),(-650,640)]),(2,'L',[(-800,-1100),(-450,-1000),(450,-1000),(0,-450),(-750,-40)])]:
  for n,(x,y) in enumerate(points):
   xyz=pos(x,y,chapter,fl);xyz[1]+=300;add(f'light.{chapter}.{fl}.{n}','Authored room light',xyz,(20,20,20),kind=3,role='light',intensity=1.2,range=700,proximity=True)
 # Start looking toward the source curtain, rather than into the storage back wall.
 start=entries['player.start']['components'][0]['fields']['position'];curtain=entries['L1:ul10we2moal6m']['components'][0]['fields']['position']
 yaw=math.atan2(curtain[0]+75-start[0],curtain[2]-start[2])/2
 entries['player.start']['components'][0]['fields']['rotation']=[0,math.sin(yaw),0,math.cos(yaw)]
 # Same source dimensions; tune the collision capsule separately, not the level layout.
 session=uid('session');cam=uid('camera')
 objects.append(dict(objectID=session,name='Map_Prototype session',childObjectIDs=[],components=[dict(type='TransformComponent',fields=dict(position=[0,0,0],rotation=[0,0,0,1],scale=[1,1,1])),dict(type='CameraComponent',fields={}),dict(type='PrototypeMapComponent',fields=dict(width=1280,height=720,soloControls=False,rulesVersion=5))]))
 
 for obj in objects:
  obj['id']=obj.pop('objectID');obj['children']=obj.pop('childObjectIDs');obj['folder']='';
  for c in obj['components']:
   if c['type']=='TransformComponent':c['fields']['rotationQuaternion']=c['fields'].pop('rotation')
 data=dict(activeCamera=session,objects=objects)
 apply_graybox(data)
 apply_lv01_playability(data)
 from ApplyLevelPresentation import apply as apply_presentation
 apply_presentation(data)
 from ApplyBasementPresentation import apply as apply_basement_presentation
 apply_basement_presentation(data)
 MAP.write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf-8')
 (CONTENT/'ImportReport.json').write_text(json.dumps(dict(version=1,sourceCoordinates='cm; HTML Y -> -Z',floorHeights=[-1800,-1280,-640,0],objects=len(data['objects']),placements=sum(any(c['type']=='PrototypePlacementComponent' for c in o['components']) for o in data['objects']),unresolvedArt='All Art (replaceable) children are placeholders; visualAsset is the supported model/prefab replacement slot.'),ensure_ascii=False,indent=2),encoding='utf-8')
 print('Imported placements',len(entries),'native objects',len(objects))
if __name__=='__main__':build()
