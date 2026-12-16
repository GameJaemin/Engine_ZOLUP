# -*- coding: utf-8 -*-
"""L_B1F_Factory: 숨는 테이블 · 책상의 상호작용 트리거를 테이블 네 면 모두로 넓힌다.

숨는 자리 컴포넌트는 진입 방향이 네 면 모두 허용(hidingEntryMask 15, hidingEntrySideOnly 꺼짐)인데,
트리거 박스(Hiding Spot · 기능의 BoxCollider, Pawn 겹침)는 진입 마커 앞쪽에만 있었다.
그래서 진입 마커가 아닌 면에 서면 컴포넌트상 들어갈 수 있는 방향인데도 '숨기' 문구가 뜨지 않았다.
트리거를 숨는 위치(hidePoint) 가운데에 두고 테이블 몸체(halfExtents)에 REACH만큼 더한 크기로 바꾼다.
벽 너머에서는 시선 검사가, 막힌 면에서는 CanEnter가 그대로 거른다.

실행: python -I -B Tools/Migration/b1f_hiding_trigger_all_sides_20261216.py   (여러 번 실행해도 결과가 같다)
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level
import b1f_colliders_shelves_20261216 as C

MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
HIDE = 'Game/Content/Prefabs/Kit/Hiding Spot.prefab.json'
FN = ('2a3521c1-767b-48a0-bd82-b8d542ea24d6', 'Hiding Spot · 기능')
DEFAULT_HALF = [40.0, 45.0, 25.0]
DEFAULT_HIDE = [0.0, -45.0, 0.0]
REACH = 120.0   # 테이블 면에서 바깥으로 (플레이어 반경 30 + 다가서는 여유)


def main():
    lv = Level(C.ROOT, MAP)
    n = 0
    for o in lv.out:
        if o.get('prefab') != HIDE:
            continue
        ov = {(x['target'], x['component'], x['field']): x['value'] for x in o.get('overrides', [])}
        half = ov.get((FN[0], 'HidingContentComponent', 'halfExtents'), DEFAULT_HALF)
        hide = ov.get((FN[0], 'HidingContentComponent', 'hidePoint'), DEFAULT_HIDE)
        box = [round(half[0] + REACH, 1), 150.0, round(half[2] + REACH, 1)]
        C.set_ov(o, *FN, 'BoxColliderComponent', 'localCenter', list(hide))
        C.set_ov(o, *FN, 'BoxColliderComponent', 'localHalfExtents', box)
        n += 1
        print(o['id'][:8], o['name'], '트리거', hide, box)
    lv.save()
    print('숨는 자리', n, '개 트리거를 네 면으로')


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
