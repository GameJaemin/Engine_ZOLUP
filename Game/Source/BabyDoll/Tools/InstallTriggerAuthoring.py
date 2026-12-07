"""Install only game-owned authoring components; preserve trigger logic/poses."""
from InstallContentAuthoring import PLACEMENT_TYPES
import json
from pathlib import Path
ROOT=Path(__file__).resolve().parents[4]
def apply(data):
    byid={o['id']:o for o in data['objects']};remove=set();count=0
    for o in data['objects']:
        f=next((c['fields'] for c in o['components'] if c['type'] in PLACEMENT_TYPES),{})
        if f.get('role')!='trigger':continue
        count+=1
        t=next(c['fields'] for c in o['components'] if c['type']=='TransformComponent')
        for n in range(3):t['scale'][n]*=f['halfExtents'][n]/50
        f['halfExtents']=[50,50,50]
        if not any(c['type']=='PrototypeTriggerVolumeComponent' for c in o['components']):o['components'].insert(1,dict(type='PrototypeTriggerVolumeComponent',fields=dict(previewEnabled=True)))
        frame=next(c['fields'] for c in o['components'] if c['type']=='PrototypeTriggerVolumeComponent')
        frame.setdefault('mesh',{'path':'Game/Content/BabyDoll/TriggerAuthoring/Frame.gltf|#0'})
        style='Disabled' if not f.get('enabled',True) else 'Area' if f.get('triggerEvent')=='enter' else 'Event'
        frame.setdefault('material',{'path':'Game/Content/BabyDoll/TriggerAuthoring/'+style+'.material.json'})
        for cid in list(o.get('children',[])):
            child=byid[cid]
            if child['name']=='Editor trigger outline (hidden in Play)' and not child.get('children'):
                remove.add(cid);o['children'].remove(cid)
    data['objects']=[o for o in data['objects'] if o['id'] not in remove]
    return count
def assets():
    import sys
    sys.dont_write_bytecode=True
    import ApplyLevelPresentation as base
    out=ROOT/'Game/Content/BabyDoll/TriggerAuthoring';out.mkdir(exist_ok=True)
    previous=base.OUT;base.OUT=out;m=base.Mesh()
    for axis in range(3):
        for a in (-1,1):
            for b in (-1,1):
                if axis==0:m.box((0,a*49,b*49),(100,2,2))
                if axis==1:m.box((a*49,0,b*49),(2,100,2))
                if axis==2:m.box((a*49,b*49,0),(2,2,100))
    m.save('Frame');base.OUT=previous
    for name,color in [('Area',[.15,1,.65]),('Event',[1,.65,.12]),('Disabled',[.4,.4,.4])]:
        (out/(name+'.material.json')).write_text(json.dumps(dict(baseColor=color,roughness=.8,metallic=0)),encoding='utf8')
if __name__=='__main__':
    assets()
    p=ROOT/'Game/Content/Maps/Map_Prototype.level.json';data=json.loads(p.read_text(encoding='utf-8-sig'));count=apply(data)
    p.write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf8')
    p=ROOT/'Game/Content/BabyDoll/LevelDesign/ImportReport.json';report=json.loads(p.read_text());report['objects']=len(data['objects']);report['triggerAuthoringVolumes']=count;p.write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf8')
    print('Installed game-only trigger authoring components:',count)
