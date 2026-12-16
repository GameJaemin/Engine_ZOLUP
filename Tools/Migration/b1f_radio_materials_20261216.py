# -*- coding: utf-8 -*-
"""L_B1F_Factory 라디오 (B1F) 3개의 본체 · 다이얼 재질을 B1F.json Reception radio와 같게 적는다.

B1F.json 라디오(Level_1F/Radio.prefab.json)는 아트 노드에 재질을 명시한다.
L_B1F 라디오 루어(Common/Items/Radio Lure.prefab.json)는 재질을 비워 메시 기본 재질을 쓴다 (같은 재질이지만 명시되지 않았다).
B1F.json과 같게 본체(Part0) · 다이얼 발광(Part2)에 재질 오버라이드를 더한다. 다이얼 베젤(Part1)은 이미 명시돼 있다.

실행: python -I -B Tools/Migration/b1f_radio_materials_20261216.py
여러 번 실행해도 결과가 같다 (있는 오버라이드는 값만 바꾼다).
"""
import json, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level
import b1f_colliders_shelves_20261216 as C

ROOT = C.ROOT
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
SRC_PREFAB = 'Game/Content/Prefabs/Level_1F/Radio.prefab.json'
LURE = 'Game/Content/Prefabs/Common/Items/Radio Lure.prefab.json'
# 루어 노드 ← B1F 라디오 프리팹 노드 (같은 메시)
NODES = {'d72314ed-381b-5d11-8bb7-06596796eb20': ('Art: SM_Radio_Part0 (body)', '36e04f38-2749-40d2-859d-0d59efdeabb4'),
         '5a56ef62-2f80-5dce-b852-63d2fe41af75': ('Art: SM_Radio_Part2 (dial emissive)', 'b8663cfe')}


def main():
    os.chdir(ROOT)
    src = json.load(open(SRC_PREFAB, encoding='utf-8'))['objects']
    lv = Level(ROOT, MAP)
    radios = [o for o in lv.out if o.get('prefab') == LURE and o['name'] == '라디오 (B1F)']
    assert len(radios) == 3, len(radios)
    for target, (name, src_id) in NODES.items():
        node = next(o for o in src if o['id'].startswith(src_id))
        mats = next(c['fields']['materials'] for c in node['components'] if c['type'] == 'StaticMeshComponent')
        assert mats
        for o in radios:
            C.set_ov(o, target, name, 'StaticMeshComponent', 'materials', json.loads(json.dumps(mats)))
        print(f"{name}: 재질 {[m['path'].split('|')[-1] for m in mats]} (라디오 {len(radios)}개)")
    lv.save()
    raw = open(os.path.join(ROOT, MAP), 'rb').read().decode('utf-8')
    for a, b in [('-6.135377e-7', '-0.0000006135377'), ('1.332116e-7', '0.0000001332116'),
                 ('-2.9802322e-8', '-0.000000029802322'), ('2.9802322e-8', '0.000000029802322'),
                 ('4.2684803e-8', '0.000000042684803')]:
        raw = raw.replace(a, b)
    open(os.path.join(ROOT, MAP), 'wb').write(raw.encode('utf-8'))


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
