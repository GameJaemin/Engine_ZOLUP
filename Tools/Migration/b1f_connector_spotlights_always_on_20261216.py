# -*- coding: utf-8 -*-
"""L_B1F_Factory: 상층 배터리 · 배터리 연결부를 비추는 스포트라이트 2개를 발전기 조명 묶음에서 뺀다.

'상층 조명 (상층 발전기 후 켜짐 · upper.generator.on)' 묶음은 Play에서 상층 발전기를 돌리기 전까지
꺼져 있다(PropAnimation hiddenUntil). 에디터에서는 조건 없이 켜져 보이므로 두 화면이 달랐다.
그 묶음 안의 Lighting030(연결부 -470, 875 를 비춤)과 Lighting037(상층 배터리 -705, 355 를 비춤)은
발전기보다 먼저 찾아야 하는 물건의 안내 조명이라 처음부터 켜져 있어야 한다.
묶음 변환은 원점 · 회전 없음이라 최상위로 옮겨도 월드 위치가 같다.

실행: python -I -B Tools/Migration/b1f_connector_spotlights_always_on_20261216.py   (여러 번 실행해도 결과가 같다)
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level
import b1f_colliders_shelves_20261216 as C

MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
GROUP = 'a7040319'
FOLDER = 'B1F_Lighting_RenderMap'
LIGHTS = ('23041e85', 'ab116271')  # Lighting030, Lighting037


def main():
    lv = Level(C.ROOT, MAP)
    group = C.by_prefix(lv, GROUP)
    t = next(c['fields'] for c in group['components'] if c['type'] == 'TransformComponent')
    assert t['position'] == [0.0, 0.0, 0.0] and t['rotationQuaternion'] == [0.0, 0.0, 0.0, 1.0], t
    for prefix in LIGHTS:
        o = C.by_prefix(lv, prefix)
        if o['id'] in (group.get('children') or []):
            lv.detach(o['id'])
            o['folder'] = FOLDER
            print('항상 켜짐:', o['name'])
    lv.save()


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
