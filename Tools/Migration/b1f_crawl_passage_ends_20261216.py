# -*- coding: utf-8 -*-
"""L_B1F_Factory 플레이어 전용 통로 2개: 선반 콜라이더에 막힌 바깥쪽 끝을 선반 뒤 빈 바닥으로 옮긴다.

b1f_colliders_shelves_20261216.py가 B1F 선반 랙에 SceneryProp 상자를 붙이면서
  - 인형창고 통로 020d4fca의 바깥 끝(exitPoint, 월드 1935, -3475)이 선반 A review.011 안에,
  - 상층 통로 0c4938c6의 바깥 끝(entryPoint, 월드 1596, -50)이 선반 A review.012 안에 들어갔다.
TraversalComponent::PassThrough는 끝 지점에 설 자리가 없으면 플레이어를 입구로 되돌린다 (통로를 못 지나감).
통로 축(로컬 x)을 따라 선반 뒤 처음 비는 곳(-190, 반지름 30 + 여유)보다 조금 더 나간 -205로 옮긴다.

B1F 아트는 기어가는 구멍 세 곳(인형창고 · 상층 · 하층 서쪽) 앞에 선반 A(review.011 · 012 · 013)를 세워 두었다.
기는 동안 TraversalComponent::Step이 매 걸음 높이 75cm로 IsFree를 보므로, 선반 상자(바닥 30cm부터)에 막혀 되돌아간다.
선반 맨 아래 칸 판은 약 54cm 높이라 그 밑은 비어 있다. 이 세 선반만 상자 바닥을 80cm로 올려
기어가기(75cm)는 밑으로 지나가고, 서 있는 플레이어(120cm)와 스티치는 그대로 막는다.

인형창고 통로는 상호작용 상자(Custom 센서, 사거리 판정)가 월드 x 1914~2196이라, 선반 뒤(x 1873 이하)에 선
플레이어가 상자 안에 들어갈 수 없어 바깥에서 진입이 안 됐다. 상자를 x 1800~2196으로 늘린다 (센서라 몸을 막지 않는다).

실행: python -I -B Tools/Migration/b1f_crawl_passage_ends_20261216.py   (여러 번 실행해도 결과가 같다)
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level
import b1f_colliders_shelves_20261216 as C

ROOT = C.ROOT
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
NODE = 'acd17a56'  # Crawl Passage · 기능
ENDS = {  # 통로 id 앞자리: (필드, 새 로컬 값)
    '020d4fca': ('exitPoint', [-205.0, -100.0, 0.0]),
    '0c4938c6': ('entryPoint', [-205.0, -100.0, 0.0]),
}


RACKS = 'Game/Content/BabyDoll/B1F/Props/B1F_StorageRackA/B1F_StorageRackA.gltf'
CRAWL_RACKS = ('SM_B1F_StorageRack_A | review.011', 'SM_B1F_StorageRack_A | review.012', 'SM_B1F_StorageRack_A | review.013')
RACK_BOTTOM, RACK_TOP = 80.0, 380.0


def main():
    lv = Level(ROOT, MAP)
    racks = next(x for x in lv.out if x.get('prefab') == RACKS)
    for name in CRAWL_RACKS:
        box = next(a for a in racks['addedComponents'] if a.get('targetName') == name and a['type'] == 'BoxColliderComponent')
        f = box['fields']
        f['localCenter'] = [f['localCenter'][0], (RACK_BOTTOM + RACK_TOP) / 2, f['localCenter'][2]]
        f['localHalfExtents'] = [f['localHalfExtents'][0], (RACK_TOP - RACK_BOTTOM) / 2, f['localHalfExtents'][2]]
        print(name, '콜라이더 높이', RACK_BOTTOM, '~', RACK_TOP)
    for prefix, (field, value) in ENDS.items():
        o = next(x for x in lv.out if x['id'].startswith(prefix))
        ov = next(x for x in o['overrides'] if x['target'].startswith(NODE) and x['component'] == 'PassageContentComponent' and x['field'] == field)
        print(o['name'], prefix, field, ov['value'], '->', value)
        ov['value'] = value
    doll = next(x for x in lv.out if x['id'].startswith('020d4fca'))
    for field, value in (('localCenter', [-57.0, -100.0, 0.0]), ('localHalfExtents', [198.0, 100.0, 120.0])):
        ov = next((x for x in doll['overrides'] if x['target'].startswith(NODE) and x['component'] == 'BoxColliderComponent' and x['field'] == field), None)
        if ov is None:
            node = next(x for x in doll['overrides'] if x['target'].startswith(NODE))
            ov = {'target': node['target'], 'targetName': node['targetName'], 'component': 'BoxColliderComponent', 'field': field, 'value': value}
            doll['overrides'].append(ov)
        ov['value'] = value
        print('인형창고 통로 상호작용 상자', field, value)
    lv.save()


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
