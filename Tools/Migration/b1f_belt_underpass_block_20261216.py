# -*- coding: utf-8 -*-
"""L_B1F_Factory: 컨베이어 벨트 통로(급식엘베 샤프트) 바닥으로 걸어 들어가지 못하게 막는다.

인형창고와 벨트 샤프트 사이 벽(x 2690~2710)은 z -3765~-3211에서 바닥부터 320cm까지 비어 있다
(상행 벨트 타는 상자 계단 · 하행 벨트 옆 하차 구역이 이 구멍을 쓴다). 벨트(x 2710~2950)는 그림뿐이고
밑에 충돌이 없어서, 이 구멍으로 들어가면 벨트 밑 바닥을 따라 샤프트 끝까지 걸어 다닐 수 있었다.

샤프트 바닥 전체(x 2745~2950, z -4040~910)에 높이 0~70cm 투명 상자(SceneryProp)를 둔다.
  - 바닥에 선 플레이어(키 120)와 스티치는 막힌다 (GameplaySpace::IsFree는 높이가 겹치면 막는다. 계단 오르기 없음).
  - 벨트 위(경로 높이 76~708cm)는 상자 위라 막히지 않는다. 벨트 이동 · 옆 하차(ride 4)는 Place로 옮겨 충돌을 보지 않는다.
  - 상행 벨트 타기 상자 계단(y 77, x ~2740까지)도 상자 위라 그대로다.
  - SceneryProp은 소리를 막지 않는다 (SceneryWall만 막는다).

실행: python -I -B Tools/Migration/b1f_belt_underpass_block_20261216.py   (여러 번 실행해도 결과가 같다)
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level, nid
import b1f_colliders_shelves_20261216 as C

ROOT = C.ROOT
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
X0, X1, Z0, Z1, TOP = 2745.0, 2950.0, -4040.0, 910.0, 70.0


def main():
    lv = Level(ROOT, MAP)
    oid = nid('b1f.belt.underpass.block')
    obj = {'id': oid, 'name': '벨트 밑 바닥 막기 (충돌만 · 벨트 위는 통과)', 'folder': 'B1F_Floor_Lower', 'components': [
        {'type': 'TransformComponent', 'fields': {'position': [(X0 + X1) / 2, TOP / 2, (Z0 + Z1) / 2], 'rotationQuaternion': [0.0, 0.0, 0.0, 1.0], 'scale': [1.0, 1.0, 1.0]}},
        {'type': 'BoxColliderComponent', 'fields': {'collisionPreset': 'SceneryProp', 'customCollision': [], 'localCenter': [0.0, 0.0, 0.0],
                                                    'localHalfExtents': [(X1 - X0) / 2, TOP / 2, (Z1 - Z0) / 2]}}]}
    if oid in lv.by:
        lv.by[oid].update(obj)
    else:
        lv.add(obj)
    print(obj['name'], obj['components'][0]['fields']['position'], obj['components'][1]['fields']['localHalfExtents'])
    lv.save()


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
