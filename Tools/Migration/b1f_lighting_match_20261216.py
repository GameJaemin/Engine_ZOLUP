# -*- coding: utf-8 -*-
"""L_B1F_Factory 조명을 B1F.json(아트 맵)과 같게 맞춘다.

B1F.json의 조명 51개(스포트 32 · 포인트 16 · 방향광 · 스카이라이트 · 스카이박스)는 L_B1F에 이미 값 · 위치 그대로 있다.
L_B1F에만 더해진 '분위기' 조명을 지운다.
  - Map ambient lighting의 SkyLightComponent (밝기 0.18): B1F.json은 GameRig 'ambient'만 두고 하늘광을 두지 않는다.
  - Editor graybox lighting (off in Play): 그레이박스 시절 에디터용 하늘광 · 방향광 (B1F.json에 없음).
  - Room Light 프리팹(Level_B1F/Room Light.prefab.json) 배치 19개: 그레이박스 시절 방 조명 (light.2.*).
    룰 파일 · 코드에서 designID로 찾지 않는다 (LevelScenarioRuntime은 role 'light'를 조건대로 켜고 끌 뿐).
남기는 것 (게임플레이 신호): 상태 · 경보 · 벨트 경고 · 화물 표시등, 엔딩 조명, 루어(라디오 · 오리) 조명,
스티치 · 카메라 리그 조명, B1F 조명에 붙은 ProximityLightComponent(스티치 근접 깜빡임).

실행: python -I -B Tools/Migration/b1f_lighting_match_20261216.py   (여러 번 실행해도 결과가 같다)
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level
import b1f_colliders_shelves_20261216 as C

ROOT = C.ROOT
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
ROOM_LIGHT = 'Game/Content/Prefabs/Level_B1F/Room Light.prefab.json'
AMBIENT = '1d5881bb-5a5a-408a-8204-51c94b82b48c'
GRAYBOX = 'Editor graybox lighting (off in Play)'


def main():
    lv = Level(ROOT, MAP)
    amb = lv.by[AMBIENT]
    before = len(amb['components'])
    amb['components'] = [c for c in amb['components'] if c['type'] != 'SkyLightComponent']
    print('Map ambient lighting 하늘광 제거:', before - len(amb['components']))
    gone = [o for o in lv.out if o.get('prefab') == ROOM_LIGHT or o['name'] == GRAYBOX]
    for o in gone:
        assert not o.get('children') and not o.get('addedObjects'), o['name']
        lv.detach(o['id']); lv.delete(o['id'])
    print('지운 객체', len(gone), sorted({o['name'] for o in gone}))
    lv.save()


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
