"""One-shot B1 presentation pass. Preserves room layout and stable design IDs.
Corrects the conveyor mouth, loading surfaces and 3D interaction anchors.
Replace visualAsset / generated Art child with final art in the native editor.
Never re-import an artist-edited map to rebuild just the UI labels.
"""
from InstallContentAuthoring import PLACEMENT_TYPES
import json, math, sys, uuid
from pathlib import Path
from PIL import Image, ImageDraw
sys.dont_write_bytecode = True
import ApplyLevelPresentation as base
ROOT = base.ROOT
OUT = ROOT / 'Game/Content/BabyDoll/LevelDesign/Presentation/B1'
PREFIX = 'Game/Content/BabyDoll/LevelDesign/Presentation/B1/'
def uid(key): return str(uuid.uuid5(uuid.NAMESPACE_URL, 'babydoll-readable-b1/' + key))
def fields(o): return next((c['fields'] for c in o['components'] if c['type'] in PLACEMENT_TYPES), None)
def transform(o): return next(c['fields'] for c in o['components'] if c['type']=='TransformComponent')

def refresh_details(data):
    """Refresh only owned generated mesh files; preserve every native placement."""
    previous=base.OUT;base.OUT=OUT
    byid={o['id']:o for o in data['objects']}
    design={fields(o)['designID']:o for o in data['objects'] if fields(o)}
    # Preserve room/puzzle connections, clear the display-store door approach.
    transform(design['L2:eve67czrnqrla'])['position']=[-140,-1235,-110]
    transform(design['L2:shelf_1'])['position']=[38,-1250,207.5]
    transform(design['L2:shelf_1'])['rotationQuaternion']=[0,math.sin(math.pi/4),0,math.cos(math.pi/4)]
    transform(design['L2:ajxnz3a1o6gf1'])['rotationQuaternion']=[0,math.sin(math.pi/4),0,math.cos(math.pi/4)]
    owners={'doll.shutter':'doll.room','L2:k32b7y9emqtde':'control.room','L2:0vjzctb9mrbl8':'L2:v4qyzpk4m9jnj','L2:xgwlhss2mqvga':'L2:t3sukbjam4jvb','L2:76qekhfupju8n':'L2:4mdwkhn7m0wov','L2:etcjwi10ncl1g':'L2:wf77xjq4nc8h2'}
    for door,room in owners.items():fields(design[door])['triggerTarget']=room
    if 'doll.bait' not in design:
        data['objects'].append(dict(id=uid('doll.bait'),name='B1 lure placement / editable guide marker',folder='B1 Navigation',children=[],components=[dict(type='TransformComponent',fields=dict(position=[-620,-1280,250],rotationQuaternion=[0,0,0,1],scale=[1,1,1])),dict(type='PrototypePlacementComponent',fields=dict(kind=1,behavior=0,designID='doll.bait',role='marker',enabled=True,collision=False,halfExtents=[30,1,30]))]))
    if 'doll.bait' in design:transform(design['doll.bait'])['position']=[-620,-1280,250]
    a=transform(design['belt.start'])['position'];b=transform(design['belt.finish'])['position']
    def curve(t):
        h=max(0,min(1,(t-1/12)/(10/12)))
        return [a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*h,a[2]+(b[2]-a[2])*t]
    def bind(root,model):
        for cid in root['children']:
            child=byid[cid]
            if not child['name'].startswith('Art '):continue
            for c in child['components']:
                if c['type']=='StaticMeshComponent':
                    c['fields']['mesh']={'path':PREFIX+model+'.gltf|#0'}
                    c['fields']['material']={'path':PREFIX+'Atlas.material.json'}
    for o in data['objects']:
        f=fields(o)
        if not f or f.get('visualAsset'):continue
        key=f['designID'];x,y,z=[v*2 for v in f['halfExtents']]
        if key=='L2:0s48pyk5o3o79/wall0':
            # The 2D import sealed the conveyor mouth with a solid wall.
            # Keep its authored frame, opening only this existing belt connection.
            f['collision']=False;f['role']='beltOpening'
            m=base.Mesh()
            for side in (-1,1):m.box((side*(x/2-3),0,0),(6,y,z),6)
            m.box((0,y/2+10,0),(x+12,20,z+8),5)
            m.save(key.replace(':','_').replace('/','_'));continue
        if key in ('belt.top','belt.bottom'):
            floor=-f['halfExtents'][1]
            f['entryPoint']=[0,floor,0] if key=='belt.top' else [0,50,0]
            m=base.Mesh();m.box((0,floor,0),(x,10,z),5)
            # Leave the corridor side open. A loading pad is not a cage.
            m.box((-x/2-3,floor+45,0),(8,90,z),6)
            for side in (-1,1):m.box((0,floor+145,side*3),(110,45,3),45 if key=='belt.top' else 46,True)
            m.save(key);continue
        if key.startswith('belt.art.'):
            n=int(key.rsplit('.',1)[1]);lo=curve(n/12);hi=curve((n+1)/12)
            t=transform(o);t['position']=[(lo[j]+hi[j])/2 for j in range(3)];t['position'][1]-=12
            pitch=math.atan2(lo[1]-hi[1],hi[2]-lo[2]);t['rotationQuaternion']=[math.sin(pitch/2),0,0,math.cos(pitch/2)]
            z=math.dist(lo,hi)+2;f['halfExtents'][2]=z/2
            m=base.Mesh();m.box((0,0,0),(x,y,z),3)
            for side in (-1,1):m.box((side*(x/2-5),12,0),(10,30,z),5)
            for zz in (-z*.4,0,z*.4):m.box((0,y/2+1,zz),(x-20,3,7),6)
            m.save(key);bind(o,key);continue
        if key.startswith('L2:beltpart_'):
            n=int(key.rsplit('_',1)[1]);f['role']='beltPart';f['order']=n
            t=transform(o);t['position']=curve(n/6);t['position'][1]+=15
            m=base.Mesh();m.box((0,0,0),(36,20,18),8);m.box((-13,2,0),(12,22,20),4)
            if n%3==0:
                m.box((0,5,0),(32,30,28),4)
                for side in (-1,1):m.box((side*8,10,15),(5,5,2),11)
            model=key.replace(':','_');m.save(model);bind(o,model);continue
        if key.startswith('L2:tower_') or key in ('L2:lamp_gen','L2:lamp_conv','L2:emerg_doll'):
            f['role']='marker';continue
        if key.startswith('belt.alarm.'):
            n=int(key.rsplit('.',1)[1]);original=design.get('L2:tower_'+str(n))
            ratio=(transform(original)['position'][2]-a[2])/(b[2]-a[2]) if original else 1-n/6
            p=curve(ratio);p[0]=transform(original)['position'][0] if original else p[0]-130
            p[1]+=150 if '.art.' in key else 310;transform(o)['position']=p
            if '.art.' in key:
                m=base.Mesh();m.box((0,0,0),(18,300,18),6);m.box((0,155,0),(34,28,34),10);m.box((0,-145,0),(55,10,55),3)
                m.save(key);bind(o,key)
            continue
        if f.get('behavior')==6 and key.startswith('L2:'):
            m=base.Mesh();m.box((0,0,0),(x,y,z),7)
            for xx,zz in [(-x*.2,-z*.15),(x*.1,z*.1),(x*.28,-z*.3)]:m.box((xx,y/2+1,zz),(3,2,z*.35),6);m.box((xx+7,y/2+1,zz+z*.15),(16,2,3),6)
            model=key.replace(':','_');m.save(model);bind(o,model);continue
        if key in ('shutter.panel','belt.panel'):
            m=base.Mesh();depth=max(z,38);m.box((0,37,0),(x,80,depth),3)
            f['entryPoint']=[0,58,(depth/2+5)*(1 if key=='shutter.panel' else -1)]
            for side in (-1,1):
                m.box((0,58,side*(depth/2+4)),(min(x-12,150),45,3),40 if key=='shutter.panel' else 41,True)
                for n in range(4):m.box((-x*.3+n*x*.2,18,side*(depth/2+7)),(12,12,5),15 if key=='shutter.panel' else 5)
            m.save(key)
        elif f.get('role')=='generator':
            f['entryPoint']=[0,85,118]
        elif f.get('role')=='radio':
            f['entryPoint']=[0,20,0]
            f['mechanismSeconds']=13.2 # design: 3.2s crackle + 10s loud
        elif f.get('role')=='doll':
            f['entryPoint']=[0,20,0]
        elif f.get('role')=='card2':
            # The 2D card had no desk support. Place it visibly on the new
            # security counter instead of leaving it as a floor-height slab.
            f['entryPoint']=[0,55,0]
            m=base.Mesh();m.box((0,52.5,0),(40,5,27),10);m.box((-10,55.5,0),(10,1,12),5);m.box((0,55.5,0),(28,1,18),44,True)
            m.save(key.replace(':','_').replace('/','_'))
        elif key=='L2:crt_sec':
            m=base.Mesh();m.box((0,35,0),(12,130,12),6);m.box((0,-25,0),(55,10,40),3)
            m.box((0,90,0),(60,50,14),3);m.box((0,90,9),(50,38,3),1)
            for xx in (-12,0,12):m.box((xx,90,11),(2,28,2),7)
            for yy in (80,94):m.box((0,yy,11),(40,2,2),7)
            model=key.replace(':','_');m.save(model);bind(o,model)
        elif key.startswith('ending.creature.'):
            m=base.Mesh();m.box((0,-5,0),(x*.8,y*.43,z),12)
            for side in (-1,1):m.box((side*x*.52,-y*.1,0),(x*.23,y*.6,z*.55),12);m.box((side*x*.23,-y*.4,0),(x*.25,y*.28,z*.65),12)
            m.box((0,y*.31,0),(x*.78,y*.27,z*.9),4)
            for side in (-1,1):m.box((side*x*.2,y*.34,z*.48),(10,10,3),11)
            m.box((0,y*.23,z*.48),(x*.48,4,3),3)
            m.save(key.replace(':','_').replace('/','_'))
        elif f.get('role')=='map' and key.startswith('L2:'):
            if key=='L2:o3n4h9g9nxf7c':transform(o)['rotationQuaternion']=[0,math.sin(math.pi/4),0,math.cos(math.pi/4)]
            m=base.Mesh()
            for side in (-1,1):m.box((0,75,side*3),(min(x,160),65,3),60,True)
            m.save(key.replace(':','_').replace('/','_'))
    # Personnel doors and remotely controlled fire shutters are distinct visual
    # layers; the existing authoritative door/shutter collision state is reused.
    masks=[]
    for o in data['objects']:
        f=fields(o)
        if not f or f.get('role')!='shutter' or f.get('visualAsset'):continue
        key=f['designID'];x,y,z=[v*2 for v in f['halfExtents']];w=max(x,z)
        name=o['name'];tile=32 if key=='doll.shutter' else 35 if '동력' in name else 36 if '경비' in name else 34 if '진열대' in name else 33 if '제어실' in name else 61
        m=base.Mesh();m.box((0,0,0),(w-10,y-12,12),1)
        for side in (-1,1):m.box((w*.3,-18,side*12),(8,10,15),5);m.box((0,50,side*8),(w*.7,48,3),tile,True)
        m.save(key.replace(':','_').replace('/','_'))
        f['openYaw']=90;f['openOffset']=[w/2 if x<z else -w/2,0,-w/2]
        maskkey='shutter.'+key;maskid=uid(maskkey)
        if any(q['id']==maskid for q in data['objects']):continue
        cover=base.Mesh();cover.box((0,0,0),(w-6,y-8,15),6)
        for yy in range(-int(y/2)+15,int(y/2),24):cover.box((0,yy,10),(w-12,4,5),3)
        cover.box((0,-y/2+10,13),(w-10,12,8),10)
        model=('Shutter_'+key).replace(':','_').replace('/','_');cover.save(model)
        t=transform(o)
        masks.append(dict(id=maskid,name='Fire shutter / '+name,folder='B1 Presentation',children=[],components=[dict(type='TransformComponent',fields=dict(position=t['position'].copy(),rotationQuaternion=[0,math.sin(math.pi/4),0,math.cos(math.pi/4)] if x<z else [0,0,0,1],scale=[1,1,1])),dict(type='PrototypePlacementComponent',fields=dict(kind=1,behavior=0,designID='presentation.b1.'+maskkey,role='stateVisual',triggerCondition='shutterClosed:'+key,enabled=True,collision=False,halfExtents=[1,1,1])),dict(type='StaticMeshComponent',fields=dict(mesh={'path':PREFIX+model+'.gltf|#0'},material={'path':PREFIX+'Atlas.material.json'}))]))
    data['objects'].extend(masks)
    if not any(o['id']==uid('security.desk') for o in data['objects']):
        m=base.Mesh();m.box((0,0,0),(100,80,70),6);m.box((0,37,0),(110,6,80),2)
        for side in (-1,1):
            m.box((side*25,0,37),(40,60,4),1);m.box((side*25,10,41),(12,5,5),5)
        m.save('SecurityDesk')
        data['objects'].append(dict(id=uid('security.desk'),name='Security card counter / replaceable',folder='B1 Presentation',children=[],components=[dict(type='TransformComponent',fields=dict(position=[-558,-1240,-604],rotationQuaternion=[0,0,0,1],scale=[1,1,1])),dict(type='PrototypePlacementComponent',fields=dict(kind=1,behavior=0,designID='presentation.b1.security.desk',role='wayfinding',enabled=True,collision=True,halfExtents=[50,40,35])),dict(type='StaticMeshComponent',fields=dict(mesh={'path':PREFIX+'SecurityDesk.gltf|#0'},material={'path':PREFIX+'Atlas.material.json'}))]))
    if not any(o['id']==uid('shell') for o in data['objects']):
        m=base.Mesh()
        for xx in (-925,925):m.box((xx,497,-400),(20,995,2500),6)
        for zz in (-1660,860):m.box((0,497,zz),(1870,995,20),6)
        m.save('IndustrialShell')
        data['objects'].append(dict(id=uid('shell'),name='B1 high industrial perimeter (replaceable)',folder='B1 Presentation',children=[],components=[dict(type='TransformComponent',fields=dict(position=[0,-1280,0],rotationQuaternion=[0,0,0,1],scale=[1,1,1])),dict(type='PrototypePlacementComponent',fields=dict(kind=1,behavior=0,designID='presentation.b1.shell',role='wayfinding',enabled=True,collision=False,halfExtents=[1,1,1])),dict(type='StaticMeshComponent',fields=dict(mesh={'path':PREFIX+'IndustrialShell.gltf|#0'},material={'path':PREFIX+'Atlas.material.json'}))]))
    for key,pos,role,color in [('security.light',[-230,-1110,170],'securityIndicator',[.08,1,.55]),('generator.alarm',[800,-1060,360],'generatorAlarm',[1,.06,.02]),('control.alarm',[-215,-1100,580],'panelAlarm',[1,.06,.02])]:
        if any(o['id']==uid(key) for o in data['objects']):continue
        data['objects'].append(dict(id=uid(key),name='B1 '+key,folder='B1 Presentation',children=[],components=[dict(type='TransformComponent',fields=dict(position=pos,rotationQuaternion=[0,0,0,1],scale=[1,1,1])),dict(type='PrototypePlacementComponent',fields=dict(kind=3,behavior=0,designID='presentation.b1.'+key,role=role,enabled=True,collision=False,halfExtents=[1,1,1],intensity=.8,range=240,color=color))]))
    if not any(fields(o) and fields(o)['designID']=='stairs.approach' for o in data['objects']):
        door=next(o for o in data['objects'] if fields(o) and fields(o)['designID']=='stairs.door')
        p=transform(door)['position'];e=fields(door)['halfExtents']
        data['objects'].append(dict(id=uid('stairs.approach'),name='1F stair card door approach / editable',folder='1F Navigation',children=[],components=[dict(type='TransformComponent',fields=dict(position=[p[0]-54,p[1]-e[1],p[2]],rotationQuaternion=[0,0,0,1],scale=[1,1,1])),dict(type='PrototypePlacementComponent',fields=dict(kind=1,behavior=0,designID='stairs.approach',role='marker',enabled=True,collision=False,halfExtents=[1,1,1]))]))
    base.OUT=previous

def assets():
    OUT.mkdir(parents=True, exist_ok=True)
    im = Image.open(OUT.parent/'Atlas.png').convert('RGBA'); d = ImageDraw.Draw(im)
    labels = ['인형 창고','제어실','진열대 창고','동력 제어실','경비실','메인 홀','화물 승강기','컨베이어 A',
              '방화셔터 제어','컨베이어 제어','동력 발전기','끊어진 연결부','마스터 카드','하행 · 탑승','상행 · 탑승',
              '통창 · 통과 불가','전용 통로','탈출 · 승강기','라디오','소리 인형','큰 소음 주의','동력 없음',
              '동력 공급','회로 연결','커넥터','닫힘','열림','셔터 파손','지하 안내도','안전 구역','상층부 복도','지하 계단']
    for n,label in enumerate(labels,32):
        x,y=n%8*128,n//8*128
        d.rectangle((x,y,x+127,y+127),fill='#66352f' if n==53 else '#205d45' if n==54 else '#123741')
        d.rounded_rectangle((x+4,y+4,x+123,y+123),8,outline='#efbf46',width=3)
        d.line((x+25,y+24,x+101,y+24),fill='#6ed7d1',width=9)
        lines=[label] if len(label)<8 else [label[:len(label)//2],label[len(label)//2:]]
        for k,line in enumerate(lines):
            f=base.font(16 if len(line)<8 else 13); b=d.textbbox((0,0),line,font=f)
            d.text((x+64-(b[2]-b[0])/2,y+51+k*24),line,font=f,fill='#fff5df')
    im.save(OUT/'Atlas.png')
    (OUT/'Atlas.material.json').write_text(json.dumps(dict(baseColor=[1,1,1],baseColorTexture=PREFIX+'Atlas.png',roughness=.87,metallic=.05)),encoding='utf8')
    for name,color in [('Hall',(85,96,100)),('Control',(65,111,121)),('Dolls',(140,114,76)),('Display',(124,91,80)),('Power',(132,128,75)),('Security',(75,98,132)),('Upper',(154,159,153))]:
        tex=Image.new('RGB',(128,128),color); dr=ImageDraw.Draw(tex)
        for k in range(0,128,32): dr.line((0,k,127,k),fill=tuple(int(c*.86) for c in color));dr.line((k,0,k,127),fill=tuple(int(c*.86) for c in color))
        tex.save(OUT/(name+'.png'))
        (OUT/(name+'.material.json')).write_text(json.dumps(dict(baseColor=[1,1,1],baseColorTexture=PREFIX+name+'.png',roughness=.95,metallic=0)),encoding='utf8')

def apply(data):
    if any(o['id']==uid('installed') for o in data['objects']): return data
    assets(); old_out=base.OUT; base.OUT=OUT
    byid={o['id']:o for o in data['objects']}; remove=set()
    def appearance(root,m,key,rot=None):
        key=key.replace(':','_').replace('/','_')
        f=fields(root)
        if f and f.get('visualAsset'): return
        m.save(key)
        for cid in list(root['children']):
            if byid[cid]['name'].startswith('Art '): remove.add(cid); root['children'].remove(cid)
        o=dict(id=uid(key+'/art'),name='Art B1 readable prototype (replaceable)',folder='',children=[],components=[dict(type='TransformComponent',fields=dict(position=[0,0,0],rotationQuaternion=rot or [0,0,0,1],scale=[1,1,1])),dict(type='StaticMeshComponent',fields=dict(mesh={'path':PREFIX+key+'.gltf|#0'},material={'path':PREFIX+'Atlas.material.json'}))])
        root['children'].append(o['id']); data['objects'].append(o);byid[o['id']]=o
    def add(key,name,pos,m=None,rot=None,role='wayfinding',condition=''):
        o=dict(id=uid(key),name=name,folder='B1 Presentation',children=[],components=[dict(type='TransformComponent',fields=dict(position=pos,rotationQuaternion=rot or [0,0,0,1],scale=[1,1,1])),dict(type='PrototypePlacementComponent',fields=dict(kind=1,behavior=0,designID='presentation.b1.'+key,role=role,enabled=True,collision=False,halfExtents=[1,1,1],triggerCondition=condition))])
        data['objects'].append(o);byid[o['id']]=o
        if m: appearance(o,m,key)
        return o
    def sign(m,c,w,h,tile):
        for z in (-1,1): m.box((c[0],c[1],c[2]+z*3),(w,h,3),tile,True)
    def state(key,pos,condition,tile):
        m=base.Mesh(); sign(m,(0,0,0),75,32,tile)
        add(key,key+' / state sign',pos,m,role='stateVisual',condition=condition)
    # Native dimensions and trigger footprints are intentionally unchanged.
    for o in list(data['objects']):
        f=fields(o)
        if not f: continue
        key=f['designID'];t=transform(o);p=t['position'];name=o['name']
        if not (key.startswith(('L2:','belt.art.','belt.alarm.art.')) or key in ('cargo.door','cargo.reader','cargo.head.prop','belt.top','belt.bottom','belt.panel','shutter.panel','generator','connector.slot','doll.shutter') or key.startswith('ending.creature.')): continue
        x,y,z=[v*2 for v in f['halfExtents']]; m=base.Mesh(); model=key.replace(':','_').replace('/','_')
        if f.get('kind')==11:
            tone='Upper' if p[1]>-900 else 'Control' if '제어실-방향' in name else 'Power' if '동력' in name else 'Security' if '경비' in name else 'Display' if '진열대' in name else 'Dolls' if '인형창고' in name else 'Hall'
            for cid in o['children']:
                for c in byid[cid]['components']:
                    if c['type']=='StaticMeshComponent':c['fields']['material']={'path':PREFIX+tone+'.material.json'}
            continue
        if '/wall' in key:
            if '통창' in name:
                # Open view with a solid gameplay barrier, visible mullions,
                # lower sill and glass-edge highlights instead of an opaque slab.
                m.box((0,-y/2+18,0),(x,36,z),6);m.box((0,y/2-5,0),(x,10,z),6)
                count=max(1,int(x/220))
                for n in range(count+1):m.box((-x/2+n*x/count,0,0),(7,y,z),6)
                m.box((0,-y*.13,1),(x,3,z+1),7)
                if x>120:sign(m,(0,-y/2+38,0),100,24,47)
            else:
                m.box((0,0,0),(x,y,z),6);m.box((0,-y/2+35,0),(x+.5,70,z+.5),1)
            appearance(o,m,model);continue
        if f.get('role')=='shutter' or key=='cargo.door':
            w=max(x,z);rot=[0,math.sin(math.pi/4),0,math.cos(math.pi/4)] if x<z else None
            m.box((0,0,0),(w-10,y-12,12),6)
            for yy in range(-int(y/2)+15,int(y/2),24):m.box((0,yy,8),(w-14,4,4),3)
            sign(m,(0,25,10),min(w*.75,110),42,38 if key=='cargo.door' else 32 if key=='doll.shutter' else 33 if '제어실 문'==name else 35 if '동력' in name else 34 if '진열대' in name else 61)
            appearance(o,m,model,rot)
            frame=base.Mesh()
            for side in (-1,1):frame.box((side*(w/2+6),0,0),(12,y+35,30),5)
            frame.box((0,y/2+14,0),(w+28,28,40),3)
            add(key+'.frame','B1 shutter track / door frame',p.copy(),frame,rot)
            continue
        if f.get('role')=='passage':
            w=max(x,z);rot=[0,math.sin(math.pi/4),0,math.cos(math.pi/4)] if x<z else None
            for side in (-1,1):m.box((side*(w/2-5),-90,0),(10,120,40),15)
            m.box((0,-25,0),(w+10,14,42),15);sign(m,(0,-8,0),w,30,48)
            for side in (-1,1):m.box((side*(w/2-5),-140,0),(10,10,62),5)
            appearance(o,m,model,rot);continue
        if f.get('behavior')==1:
            m.box((0,y/2-6,0),(x,12,z),2)
            for a,b in [(-1,-1),(-1,1),(1,-1),(1,1)]:m.box((a*(x/2-6),-6,b*(z/2-6)),(10,y-12,10),6)
            m.box((0,y/2+1,0),(x*.7,2,z*.7),1);appearance(o,m,model);continue
        if key in ('shutter.panel','belt.panel'):
            m.box((0,37,0),(x,80,max(z,38)),3);sign(m,(0,58,-max(z,38)/2-4),min(x-12,150),45,40 if key=='shutter.panel' else 41)
            for n in range(4):m.box((-x*.3+n*x*.2,18,-max(z,38)/2-7),(12,12,5),15 if key=='shutter.panel' else 5)
            appearance(o,m,model)
            if key=='belt.panel':state('belt.off',[p[0],p[1]+105,p[2]],'!power',53);state('belt.on',[p[0],p[1]+105,p[2]],'power',54)
            continue
        if key=='generator':
            m.box((0,65,0),(110,130,180),6);m.box((0,138,0),(125,16,195),5)
            for n in range(12):
                a=n*math.tau/12;m.box((-63,75+45*math.sin(a),45*math.cos(a)),(12,12,12),3)
            m.box((-65,75,0),(15,12,90),3);m.box((0,60,105),(90,65,20),1);sign(m,(0,85,118),96,42,42)
            m.box((0,165,-30),(30,38,30),10);sign(m,(0,30,118),90,25,52);appearance(o,m,model)
            state('generator.off',[p[0],p[1]+170,p[2]+120],'!power',53);state('generator.on',[p[0],p[1]+170,p[2]+120],'power',54)
            continue
        if key.startswith('L2:cable_'):
            m.box((0,55,0),(x,14,z),5);appearance(o,m,model);continue
        if key=='connector.slot':
            m.box((0,50,0),(82,45,12),3)
            for side in (-1,1):m.box((side*30,55,10),(18,20,20),5)
            sign(m,(0,90,0),100,30,43);f['entryPoint']=[0,55,0];appearance(o,m,model)
            on=base.Mesh();on.box((0,55,16),(42,17,17),15);add('connector.bridge','Inserted connector',[*p],on,role='stateVisual',condition='power')
            continue
        if f.get('role')=='connector':
            m.box((0,50,0),(44,22,22),5)
            for side in (-1,1):m.box((side*26,50,0),(10,14,14),6)
            f['entryPoint']=[0,50,0];appearance(o,m,model);continue
        if f.get('role')=='card2':
            m.box((0,15,0),(40,5,27),10);m.box((-10,18,0),(10,1,12),5);sign(m,(0,20,0),28,18,44);appearance(o,m,model);continue
        if f.get('role')=='radio':
            m.box((0,18,0),(50,36,26),2);m.box((-10,18,-15),(24,24,3),3);m.box((16,17,-17),(7,7,5),5);m.box((0,42,0),(26,5,6),6);m.box((17,56,4),(3,45,3),6);appearance(o,m,model);continue
        if f.get('role')=='doll':
            m.box((0,15,0),(28,30,22),8);m.box((0,37,0),(26,22,24),8);m.box((0,18,-13),(16,15,3),3)
            for side in (-1,1):m.box((side*20,20,0),(10,22,10),8);m.box((side*10,-3,-3),(12,9,18),8)
            m.box((18,34,-8),(8,15,3),10);appearance(o,m,model);continue
        if key=='L2:belt_A':
            for cid in list(o['children']):
                if byid[cid]['name'].startswith('Art '):remove.add(cid);o['children'].remove(cid)
            continue
        if key.startswith('belt.art.'):
            m.box((0,0,0),(x,y,z),3)
            for yy in (-1,1):m.box((yy*(x/2-5),12,0),(10,30,z),5)
            for zz in (-z*.4,0,z*.4):m.box((0,y/2+1,zz),(x-20,3,7),6)
            appearance(o,m,model);continue
        if key in ('belt.top','belt.bottom'):
            m.box((0,0,0),(x,10,z),5)
            for side in (-1,1):m.box((side*(x/2+3),45,0),(8,90,z),6)
            sign(m,(0,100,0),110,45,45 if key=='belt.top' else 46);appearance(o,m,model);continue
        if key=='cargo.reader':
            m.box((0,45,0),(35,90,30),3);m.box((0,75,-18),(30,38,5),10);m.box((0,55,-21),(24,4,5),5);sign(m,(0,100,0),100,35,38);f['entryPoint']=[0,65,0];appearance(o,m,model)
            state('cargo.off',[p[0],p[1]+145,p[2]],'!elevator.power',53);state('cargo.on',[p[0],p[1]+145,p[2]],'elevator.power',54);continue
        if f.get('role') in ('sign','map'):
            sign(m,(0,75,0),min(x,160),65,40 if f['role']=='sign' else 37);f['entryPoint']=[0,75,0];appearance(o,m,model);continue
        if '망가진 진열대' in name:
            for side in (-1,1):m.box((side*(x/2-4),35,0),(8,130,z),2)
            for yy in (0,50):m.box((0,yy,0),(x,8,z),2)
            m.box((0,90,-z*.25),(x*.8,10,z*.5),6);appearance(o,m,model);continue
        if key.startswith('ending.creature.') or key=='cargo.head.prop':
            if key!='cargo.head.prop':
                m.box((0,-5,0),(x*.8,y*.43,z),12)
                for side in (-1,1):m.box((side*x*.52,-y*.1,0),(x*.23,y*.6,z*.55),12);m.box((side*x*.23,-y*.4,0),(x*.25,y*.28,z*.65),12)
            m.box((0,y*.31 if key!='cargo.head.prop' else 0,0),(x*.78,y*.27 if key!='cargo.head.prop' else y,z*.9),4)
            for side in (-1,1):m.box((side*x*.2,y*.34 if key!='cargo.head.prop' else 10,-z*.48),(10,10,3),11)
            if key=='cargo.head.prop':
                for n in range(5):m.box(((n-2)*14,-y*.4,-15+n%2*18),(12,12,12),11)
            appearance(o,m,model);continue
        if f.get('collision') and not f.get('behavior'):
            m.box((0,35,0),(x,70,z),2);m.box((0,73,0),(x*.85,6,z*.85),1);appearance(o,m,model)
    # Room names above real passages / decisions, shared by map and 3D signs.
    for key,pos,tile in [('dolls',[-600,-1060,605],32),('control',[-250,-1060,605],33),('display',[100,-1060,605],34),('power',[550,-1060,605],35),('security',[-550,-1080,-700],36),('upper',[450,-410,-1120],62),('exit',[-450,-300,-1150],49)]:
        m=base.Mesh();sign(m,(0,0,0),150,55,tile);add('room.'+key,'B1 room sign '+key,pos,m)
    # A high industrial roof keeps the lower hall visible from upper windows.
    roof=base.Mesh()
    for o in list(data['objects']):
        f=fields(o)
        if not f or f.get('kind')!=11 or not f['designID'].startswith('L2:'):continue
        p=transform(o)['position'];e=f['halfExtents'];roof.box((p[0],0,p[2]),(e[0]*2,10,e[2]*2),6)
    ceiling=add('ceiling','B1 industrial ceiling (Play only)',[0,-285,0],roof,role='playCeiling');transform(ceiling)['scale']=[.001]*3
    add('installed','B1 readable presentation installed',[0,-1280,0],role='marker')
    data['objects']=[o for o in data['objects'] if o['id'] not in remove]
    base.OUT=old_out
    refresh_details(data)
    return data

if __name__=='__main__':
    p=ROOT/'Game/Content/Maps/Map_Prototype.level.json';data=json.loads(p.read_text(encoding='utf-8-sig'))
    apply(data)
    if '--refresh-details' in sys.argv: assets();refresh_details(data)
    p.write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf8')
    report=ROOT/'Game/Content/BabyDoll/LevelDesign/ImportReport.json';r=json.loads(report.read_text(encoding='utf8'))
    r.update(objects=len(data['objects']),placements=sum(fields(o) is not None for o in data['objects']),presentation='1F / B1 readable replaceable meshes, see-through window frames, room colors, industrial landmarks and Korean ImGui guidance')
    report.write_text(json.dumps(r,ensure_ascii=False,indent=2),encoding='utf8')
    print('B1 presentation / conveyor fixes installed:',len(data['objects']),'objects')
