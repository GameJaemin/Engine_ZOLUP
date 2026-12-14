# -*- coding: utf-8 -*-
"""L_B1F: 신호탑 옆 주황 조명 5개 + 하층 커넥터를 제어실 책상 위로 (설계 문서 2.3 Q3, 2.5 Q5).

- 하행 벨트 구간 트리거 belt.seg.N이 belt.tower.N을 켜면, 그 신호탑 옆 Room Light
  `light.2.belt.N`(조건 belt.tower.N, 약한 주황)이 켜진다. 지나온 길이 하나씩 밝아진다.
  체크포인트로 돌아가면 플래그와 함께 꺼진다.
- 하층 커넥터 "배터리 (하층 연결부용)"를 V04대로 제어실 숨는 책상(1400, 0, -3000) 위로 옮긴다.

다시 실행해도 같은 결과다. 실행: python Tools/Migration/b1f_tower_lights_connector_20261214.py
"""
import os, sys

sys.path.insert(0, os.path.dirname(__file__))
from l1f_patch_common import Level, nid, ov, tf

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
ROOM_LIGHT = 'Game/Content/Prefabs/Level_B1F/Room Light.prefab.json'
LFN = ('f8afab78-8444-438a-8d1e-ebb28613ed86', 'Room Light')
TOWER = 'Game/Content/Prefabs/Level_B1F/Belt Warning Light.prefab.json'
FOLDER = 'B1 LV02 V04/Lower'
ORANGE = [1.0, 0.55, 0.2]
INTENSITY = 0.5
RANGE = 450.0
CONNECTOR_ID = '9b2618aa-5546-441d-b28e-f2a8911b72f8'
# 책상 상판(높이 약 90) 위, 은신 진입 쪽(-z)에서 먼 뒤쪽 모서리 가까이.
CONNECTOR_AT = [1440.0, 120.0, -2985.0]


def designID(o):
    return next((x['value'] for x in o.get('overrides', []) if x['field'] == 'designID'), None)


def main():
    lv = Level(ROOT, MAP)

    marks = {}
    for o in lv.out:
        d = designID(o) or ''
        if d.startswith('ue.belt.'):
            marks[int(d.split('.')[-1])] = o['transform']['position']
    path = [marks[i] for i in sorted(marks)]
    belt_x = path[0][0]

    def belt_y(z):
        for a, b in zip(path, path[1:]):
            lo, hi = sorted((a[2], b[2]))
            if lo <= z <= hi and hi > lo:
                return a[1] + (z - a[2]) / (b[2] - a[2]) * (b[1] - a[1])
        return path[0][1] if z > path[0][2] else path[-1][1]

    report = []
    for o in sorted((o for o in lv.out if o.get('prefab') == TOWER), key=lambda o: o['name']):
        n = int(o['name'].rsplit(' ', 1)[-1])
        tx, _, tz = o['transform']['position']
        iid = nid(f'b1f-tower-lights-20261214|{n}')
        if iid in lv.by:
            lv.delete(iid)
        # 신호탑과 벨트 사이, 벨트 위 2 m.
        pos = [round((tx + belt_x) / 2, 3), round(belt_y(tz) + 200, 3), tz]
        lv.add({'id': iid, 'name': f'신호탑 {n} 옆 주황 조명 (belt.tower.{n})', 'prefab': ROOM_LIGHT,
                'transform': tf(pos, (0, -1, 0, 0)),
                'overrides': [ov(*LFN, 'PrototypePlacementComponent', 'identityOwner', iid),
                              ov(*LFN, 'PrototypePlacementComponent', 'designID', f'light.2.belt.{n}'),
                              ov(*LFN, 'PrototypePlacementComponent', 'triggerCondition', f'belt.tower.{n}'),
                              ov(*LFN, 'PrototypePlacementComponent', 'color', ORANGE),
                              ov(*LFN, 'PrototypePlacementComponent', 'intensity', INTENSITY),
                              ov(*LFN, 'PrototypePlacementComponent', 'range', RANGE),
                              ov(*LFN, 'PointLightComponent', 'color', ORANGE),
                              ov(*LFN, 'PointLightComponent', 'intensity', INTENSITY),
                              ov(*LFN, 'PointLightComponent', 'rangeCm', RANGE)],
                'folder': FOLDER})
        report.append(f'light.2.belt.{n} {pos}')

    connector = lv.by[CONNECTOR_ID]
    connector['transform']['position'] = list(CONNECTOR_AT)

    lv.save()
    print('\n'.join(report))
    print('connector ->', CONNECTOR_AT)


if __name__ == '__main__':
    main()
