"""Install game-owned hiding position handles, preserving all gameplay points."""
from InstallContentAuthoring import PLACEMENT_TYPES
import json
import uuid
from pathlib import Path
ROOT=Path(__file__).resolve().parents[4]
PREFIX='Game/Content/BabyDoll/HidingAuthoring/'

def apply(data):
    count=0
    for o in list(data['objects']):
        f=next((c['fields'] for c in o['components'] if c['type'] in PLACEMENT_TYPES),{})
        if f.get('behavior')!=1:continue
        count+=1
        if not any(c['type']=='PrototypeHidingAuthoringComponent' for c in o['components']):
            o['components'].insert(1,dict(type='PrototypeHidingAuthoringComponent',fields=dict(previewEnabled=True)))
        children={x['id']:x for x in data['objects'] if x['id'] in o.get('children',[])}
        for k,(label,field,shape) in enumerate([('진입 위치','entryPoint','Entry'),('숨는 위치','hidePoint','Hide'),('지정 탈출 위치','exitPoint','Exit')]):
            if any(any(c['type']=='PrototypeHidingAnchorComponent' and c['fields'].get('kind')==k for c in child['components']) for child in children.values()):continue
            oid=str(uuid.uuid5(uuid.NAMESPACE_URL,'BabyDoll/HidingAuthoring/'+o['id']+'/'+field))
            assert not any(x['id']==oid for x in data['objects'])
            data['objects'].append(dict(id=oid,name='은신 '+label,folder='',children=[],components=[
                dict(type='TransformComponent',fields=dict(position=f.get(field,[0,0,-230] if k==2 else [0,0,0]),scale=[1,1,1],rotationQuaternion=[0,0,0,1])),
                dict(type='PrototypeHidingAnchorComponent',fields=dict(kind=k,mesh={'path':PREFIX+shape+'.gltf|#0'},material={'path':PREFIX+('Entry' if k==0 else 'Hide' if k==1 else 'Clear')+'.material.json'}))]))
            o.setdefault('children',[]).append(oid)
    return count

def assets():
    import sys
    sys.dont_write_bytecode=True
    import ApplyLevelPresentation as base
    out=ROOT/PREFIX;out.mkdir(exist_ok=True);old=base.OUT;base.OUT=out
    for shape in ('Entry','Hide','Exit'):
        m=base.Mesh()
        # Thin floor cross identifies the exact anchor; raised symbols remain
        # readable above replacement furniture, without adding collision.
        m.box((0,2,0),(36,4,5));m.box((0,2,0),(5,4,36))
        m.box((0,45,0),(4,90,4))
        if shape=='Entry':
            m.box((-15,90,0),(34,4,4))
            m.box((-30,105,0),(8,34,8));m.box((-30,126,0),(28,8,8));m.box((-30,134,0),(16,8,8))
        elif shape=='Hide':
            m.box((0,112,0),(8,38,8));m.box((0,112,0),(38,8,8));m.box((0,112,0),(8,8,38))
        else:
            m.box((15,90,0),(34,4,4))
            m.box((13,108,0),(6,40,6));m.box((47,108,0),(6,40,6));m.box((30,130,0),(40,6,6))
        m.save(shape)
    base.OUT=old
    for name,color in [('Entry',[.12,.65,1]),('Hide',[.7,.3,1]),('Clear',[.1,1,.4]),('Alternative',[1,.55,.08]),('Blocked',[1,.1,.12]),('Disabled',[.4,.4,.4])]:
        (out/(name+'.material.json')).write_text(json.dumps(dict(baseColor=color,roughness=.8,metallic=0)),encoding='utf8')

if __name__=='__main__':
    assets();p=ROOT/'Game/Content/Maps/Map_Prototype.level.json'
    data=json.loads(p.read_text(encoding='utf-8-sig'));count=apply(data)
    p.write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf8')
    p=ROOT/'Game/Content/BabyDoll/LevelDesign/ImportReport.json';report=json.loads(p.read_text());report['objects']=len(data['objects']);report['hidingAuthoringObjects']=count;p.write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf8')
    print('Installed hiding authoring:',count,'props,',count*3,'handles')
