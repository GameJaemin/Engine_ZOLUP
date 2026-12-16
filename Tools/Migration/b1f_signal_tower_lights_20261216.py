# -*- coding: utf-8 -*-
"""L_B1F_Factory 신호탑 5개: 주황 칸이 켜질 때 실제 빛도 켜지게 한다.

[slot] 신호탑 N 주황 (belt.tower.N) 은 PropAnimationComponent(hiddenUntil)로 자식을 SetActive 켜고 끈다.
렌더러는 꺼진 객체의 조명을 그리지 않으므로(RenderScene: IsOwnerActive), 이 슬롯 아래에 점광 자식을 두면
주황 렌즈가 나타나는 순간 빛도 함께 켜지고, 초록으로 돌아가면 함께 꺼진다.
(예전의 별도 Room Light '신호탑 N 옆 주황 조명'은 b1f_lighting_match_20261216.py에서 지웠다.)

실행: python -I -B Tools/Migration/b1f_signal_tower_lights_20261216.py   (여러 번 실행해도 결과가 같다)
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level, nid
import b1f_colliders_shelves_20261216 as C

ROOT = C.ROOT
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
COLOR = [1.0, 0.55, 0.2]
INTENSITY = 1.5
RANGE_CM = 500.0


def main():
    lv = Level(ROOT, MAP)
    slots = [o for o in lv.out if o['name'].startswith('[slot] 신호탑') and '주황 (belt.tower.' in o['name']]
    assert len(slots) == 5, [o['name'] for o in slots]
    for slot in slots:
        n = slot['name'].split('belt.tower.')[1].rstrip(')')
        lens = lv.by[slot['children'][0]]
        lens_pos = next(c['fields']['position'] for c in lens['components'] if c['type'] == 'TransformComponent')
        oid = nid('b1f.signal.tower.light.' + n)
        light = {'id': oid, 'name': f'신호탑 {n} 주황 빛 (belt.tower.{n})', 'components': [
            {'type': 'TransformComponent', 'fields': {'position': list(lens_pos), 'rotationQuaternion': [0.0, 0.0, 0.0, 1.0], 'scale': [1.0, 1.0, 1.0]}},
            {'type': 'PointLightComponent', 'fields': {'color': COLOR, 'intensity': INTENSITY, 'rangeCm': RANGE_CM, 'enabled': True, 'castShadow': False}}]}
        if oid in lv.by:
            lv.by[oid]['components'] = light['components']
        else:
            lv.add(light)
            slot['children'].append(oid)
        print(light['name'], '위치', lens_pos)
    lv.save()


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
