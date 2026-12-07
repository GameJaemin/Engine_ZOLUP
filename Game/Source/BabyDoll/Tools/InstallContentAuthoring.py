"""Migrate current authoring components without reimporting source documents."""
import json
import uuid
from pathlib import Path
ROOT=Path(__file__).resolve().parents[4]
PLACEMENT_TYPES={'PrototypePlacementComponent','HidingContentComponent','DoorContentComponent','ShutterContentComponent','PickupContentComponent','PassageContentComponent','LureContentComponent','GeneratorPuzzleComponent','WiringPuzzleComponent','TriggerContentComponent','SwitchContentComponent','ReadableContentComponent','PlayerStartContentComponent','EnemyStartContentComponent','PatrolContentComponent','GlassContentComponent','BreakableContentComponent','NoisePropContentComponent','SecurityPanelContentComponent','ConveyorContentComponent','AreaContentComponent','GroundContentComponent','CheckpointContentComponent','SoundEmitterContentComponent'}

def apply(data):
    converted=0
    for obj in data['objects']:
        c=next((c for c in obj['components'] if c['type']=='PrototypePlacementComponent'),None)
        if not c:continue
        f=c['fields'];role=f.get('role','');behavior=f.get('behavior',0);kind=f.get('kind',1)
        typ=('TriggerContentComponent' if role=='trigger' else
             'GeneratorPuzzleComponent' if role=='generator' else
             'WiringPuzzleComponent' if role=='convpanel' else
             'SecurityPanelContentComponent' if role=='secpanel' else
             'ConveyorContentComponent' if role in ('beltUp','beltDown') else
             'ShutterContentComponent' if role=='shutter' else
             {1:'HidingContentComponent',2:'PickupContentComponent',3:'DoorContentComponent',4:'PassageContentComponent',7:'BreakableContentComponent',6:'GlassContentComponent',8:'NoisePropContentComponent',9:'LureContentComponent'}.get(behavior,
             {5:'PlayerStartContentComponent',6:'EnemyStartContentComponent',7:'PatrolContentComponent'}.get(kind,'PrototypePlacementComponent')))
        if typ=='PrototypePlacementComponent':continue
        c['type']=typ;converted+=1
        if typ in ('GeneratorPuzzleComponent','WiringPuzzleComponent'):
            generator=typ=='GeneratorPuzzleComponent'
            f.update(reusableDevice=True,activationCondition='power' if generator else 'power,card2,elevator.power',completionFlag='elevator.power' if generator else 'belt.up',successSignal='generator.done' if generator else 'belt.done',failureSignal='' if generator else 'belt.alarm',alarmSeconds=2.4 if generator else 4.5)
            if not f.get('triggerEvent'):
                f.update(triggerEvent='interact',triggerTarget='$self',triggerActions='stage|15' if generator else 'stage|17',triggerOnce=False)
    for obj in data['objects']:
        c=next((c for c in obj['components'] if c['type'] in PLACEMENT_TYPES),None)
        if not c:continue
        f=c['fields']
        if f.get('reusableDevice') and f.get('successSignal') in ('generator.done','belt.done'):f.setdefault('monitoredShutter','doll.shutter')
        if f.get('role')=='shutter' and f.get('triggerTarget'):f.setdefault('ownerRoom',f['triggerTarget'])
    if not any(any(c['type']=='GameRulesComponent' for c in o['components']) for o in data['objects']):
        rules=json.loads((ROOT/'Game/Content/BabyDoll/LevelDesign/Rules.json').read_text());rules.pop('version',None)
        data['objects'].append(dict(id=str(uuid.uuid5(uuid.NAMESPACE_URL,'BabyDoll/GameRules')),name='게임 설정 · 공통 수치',folder='Game Settings',children=[],components=[dict(type='TransformComponent',fields=dict(position=[0,0,0],scale=[1,1,1],rotationQuaternion=[0,0,0,1])),dict(type='GameRulesComponent',fields=rules)]))
    return converted

if __name__=='__main__':
    p=ROOT/'Game/Content/Maps/Map_Prototype.level.json';data=json.loads(p.read_text(encoding='utf-8-sig'));count=apply(data);p.write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf8')
    p=ROOT/'Game/Content/BabyDoll/LevelDesign/ImportReport.json';report=json.loads(p.read_text());report['objects']=len(data['objects']);report['typedContentComponents']=sum(c['type'] in PLACEMENT_TYPES-{'PrototypePlacementComponent'} for o in data['objects'] for c in o['components']);p.write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf8');print('Converted content components:',count)
