# -*- coding: utf-8 -*-
"""L_B1F_Factory 유리 파편(Glass Tile) 6개를 B1F.json(B1F_GlassShards.gltf) 자리로 되돌린다.

b1f_glass_shards_sound_20261215.mjs가 glTF 노드 변환을 엔진 좌표로 바꾸지 않고 m → cm만 해서,
파편이 x축으로 뒤집힌 자리 · 회전에 놓였다. 엔진의 glTF 변환(GLTF ConvertTransformToEngine)과 같게
x 이동과 회전 y · z 성분의 부호를 뒤집어 맞춘다. 높이는 그대로 바닥(0)이다.

실행: python -I -B Tools/Migration/b1f_glass_shards_mirror_fix_20261216.py
여러 번 실행해도 결과가 같다 (glTF 값에서 다시 계산한다).
"""
import json, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level, r

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
GLTF = 'Game/Content/BabyDoll/B1F/Props/B1F_GlassShards/B1F_GlassShards.gltf'
PREFAB = 'Game/Content/Prefabs/Kit/Glass Tile.prefab.json'


def main():
    os.chdir(ROOT)
    nodes = {n['name']: n for n in json.load(open(GLTF, encoding='utf-8'))['nodes'] if 'mesh' in n}
    lv = Level(ROOT, MAP)
    tiles = [o for o in lv.out if o.get('prefab') == PREFAB and o['name'] in nodes]
    assert len(tiles) == len(nodes) == 6, (len(tiles), len(nodes))
    for o in tiles:
        n = nodes[o['name']]; t = n.get('translation', [0, 0, 0]); q = n.get('rotation', [0, 0, 0, 1])
        old = o['transform']['position']
        o['transform']['position'] = r([-t[0] * 100, o['transform']['position'][1], t[2] * 100])
        o['transform']['rotation'] = r([q[0], -q[1], -q[2], q[3]], 7)
        print(f"{o['name']}: {r(old, 1)} → {r(o['transform']['position'], 1)}")
    lv.save()
    # 저장기가 아주 작은 수를 지수 표기로 쓴다. 에디터 저장 형식(소수 표기)으로 되돌려 diff를 줄인다.
    raw = open(os.path.join(ROOT, MAP), 'rb').read().decode('utf-8')
    for a, b in [('-6.135377e-7', '-0.0000006135377'), ('1.332116e-7', '0.0000001332116'),
                 ('-2.9802322e-8', '-0.000000029802322'), ('2.9802322e-8', '0.000000029802322'),
                 ('4.2684803e-8', '0.000000042684803')]:
        raw = raw.replace(a, b)
    open(os.path.join(ROOT, MAP), 'wb').write(raw.encode('utf-8'))


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
