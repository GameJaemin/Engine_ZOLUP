# -*- coding: utf-8 -*-
"""L_B1F_Factory: 인형창고 강화문 · 경비실 문 · 진열대 창고 문의 공통 문 아트(B1F_DoorBreak)에 Door_Open 클립을 연결한다.

- 각 문의 '부서지는 문'(Door_Break, 조건 broken:<id>) 위에 부모 '열리는 문 (Door_Open)'을 끼운다.
  조건 doorOpen:<id> = 문 자체가 열려 있을 때(플레이어 · 스티치 · 대본이 연 문, 부서지지 않음) 문짝이 열리는
  클립을 재생하고, 문이 닫히면 PropAnimation이 처음 자세(닫힌 문)로 되돌린다.
  (방화셔터 잠금 shutterClosed와는 다른 층이다. 잠금이 아니어도 문은 닫혀 있을 수 있다.)
  한 오브젝트에는 PropAnimation이 하나라 부모를 따로 둔다.
- 셔터 기능의 openYaw(프리팹 기본 90)와 leafOpenYaw는 0으로 둔다. openYaw는 문이 열릴 때 문 아트까지 통째로
  돌려 벽 속에 넣었고(경비실 · 인형창고 문이 안 보이던 원인), leafOpenYaw는 같은 문짝을 코드로 돌려 클립과 겹친다.
- 경비실 문 · 진열대 창고 문의 'Fire shutter / …'(presentation.b1.shutter.<id>)는 메시가 없는데,
  이것이 있으면 셔터가 닫혔을 때 문 아트 전체를 숨긴다(RefreshScenarioVisuals). 닫힌 문이 보이도록 지운다.

실행: python -I -B Tools/Migration/b1f_shutter_door_open_anim_20261216.py   (여러 번 실행해도 결과가 같다)
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level, nid
import b1f_colliders_shelves_20261216 as C

MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
TAG = 'b1f-shutter-door-open-20261216'
DOORS = {  # 셔터 인스턴스 접두 -> (designID, 부서지는 문 접두)
    '5ee540e9': ('doll.shutter', '9cca9ab6'),
    '517edb61': ('L2:76qekhfupju8n', '825635ff'),
    '8aa8a261': ('L2:0vjzctb9mrbl8', 'c79051b1'),  # 진열대 창고 문 (제어실 옆)
}
EMPTY_PRESENTATIONS = ('c627ebe3',   # Fire shutter / 경비실 문 (mesh 없음)
                       'ad201268')   # Fire shutter / 진열대 창고 문 (mesh 없음)


def main():
    lv = Level(C.ROOT, MAP)
    for door_prefix, (design, break_prefix) in DOORS.items():
        door = C.by_prefix(lv, door_prefix)
        brk = C.by_prefix(lv, break_prefix)
        wid = nid(TAG + '|' + door['id'])
        fn = next(x for x in door['overrides'] if x['component'] == 'ShutterContentComponent')
        for field in ('openYaw', 'leafOpenYaw'):
            C.set_ov(door, fn['target'], fn['targetName'], 'ShutterContentComponent', field, 0.0)
        condition = f'doorOpen:{design}'
        if wid in lv.by:
            for c in lv.by[wid]['components']:
                if c['type'] == 'PropAnimationComponent':
                    c['fields']['condition'] = condition
            continue
        for a in door.get('addedObjects') or []:
            if brk['id'] in a['children']:
                a['children'][a['children'].index(brk['id'])] = wid
                break
        else:
            raise SystemExit('부서지는 문이 셔터 아래에 없음: ' + door['name'])
        lv.add({'id': wid, 'name': '열리는 문 (Door_Open)', 'children': [brk['id']], 'components': [
            {'type': 'TransformComponent', 'fields': {'position': [0.0, 0.0, 0.0],
                                                      'rotationQuaternion': [0.0, 0.0, 0.0, 1.0],
                                                      'scale': [1.0, 1.0, 1.0]}},
            {'type': 'PropAnimationComponent', 'fields': {
                'clip': 'Door_Open', 'trigger': 2, 'condition': condition,
                'hiddenUntil': False, 'loop': False, 'replay': False, 'radiusCm': 300.0, 'verticalCm': 300.0}}]})
        print('열림 애니메이션 연결:', door['name'])
    hits = [o for o in lv.out if o['id'][:8] in EMPTY_PRESENTATIONS]
    for o in hits:
        print('지움:', o['name'])
        lv.detach(o['id']); lv.delete(o['id'])
    lv.save()


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
