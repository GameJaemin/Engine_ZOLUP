# -*- coding: utf-8 -*-
"""B1F.json(아트 맵)에서 책상(철제 책상 · B1F_MetalRocker) 위 배치를 L_B1F_Factory로 가져온다.

B1F.json은 읽기만 한다. 결과는 L_B1F_Factory.level.json에 쓴다.

1. 상층 책상(bedaa09a) 위 배터리 커넥터 · LV2 카드키: 위치 · 회전을 B1F.json과 같게 한다.
   카드키 아트는 B1F.json처럼 6 x 4.5 x 6 배율로 키운다 (원본 메시는 실제 카드 크기 8.6 x 5.4cm라 거의 안 보인다).
2. 상층 테이블 (B1F · 숨기 없음)을 지운다. 같은 자리에 B1F.json 책상이 있어 겹친다 (테이블 콜라이더도 함께 사라진다).
3. 책상 3개(B1F_MetalRocker)에 SceneryProp 상자를 붙인다. 메시 노드(Metal_Rocker)에 붙여 노드 변환 · 배율을 따른다.
   아래 받침이 바닥에 닿아 있어 바닥부터 막는다.
4. LV3 카드키: B1F.json 제어실 책상(2911c355) 위 카드 아트 자리로 옮긴다 (아트 배율도 같게).
   L_B1F 줍기 오브젝트는 책상 옆 허공(높이 80cm)에 있었다.
5. 하층 배터리: B1F.json 배치(루트 변환 + Pickup · 기능 노드 위치 오버라이드)를 그대로 가져온다.
가져오지 않는 것: 컨베이어 출입문 Rusty Metal Door (L_B1F는 같은 자리의 열리는 문 (003)을 쓴다. b1f_sync_ducks_radios_20261216.py 참고).

실행: python -I -B Tools/Migration/b1f_desk_items_from_artmap_20261216.py
한 번 실행용이다. 다시 하려면 L_B1F를 이전 상태로 되돌린 뒤 실행한다.
"""
import json, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level, gltf, node_src, r
import b1f_colliders_shelves_20261216 as C

ROOT = C.ROOT
SRC = 'Game/Content/Maps/B1F.json'
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
DESK = 'Game/Content/BabyDoll/B1F/Props/B1F_MetalRocker/B1F_MetalRocker.gltf'
DESKS = ('2911c355-', 'ac9ed0e0-', 'bedaa09a-')
CARD_NODE = '9aae6e4a-7776-40e7-896b-a07317e2f180'  # Master Card Key · 기능
report = []
def say(s): report.append(s)


def one(objs, prefix):
    hits = [o for o in objs if o['id'].startswith(prefix)]; assert len(hits) == 1, prefix; return hits[0]


def art_child(lv, inst):
    kids = [c for a in inst.get('addedObjects', []) if a['target'] == CARD_NODE for c in a['children']]
    assert len(kids) == 1, inst['name']; return lv.by[kids[0]]


def set_art(o, p, q, s):
    f = C.comp(o, 'TransformComponent'); f['position'] = r(p); f['rotationQuaternion'] = r(q, 7); f['scale'] = r(s, 6)


def main():
    os.chdir(ROOT)
    src = json.load(open(SRC, encoding='utf-8'))['objects']
    lv = Level(ROOT, MAP)

    # ---------- 1. 상층 책상 위 배터리 커넥터 · LV2 카드키 ----------
    for pre in ('de847171-', '496745c8-'):
        a, b = one(src, pre), one(lv.out, pre)
        old = b['transform']['position']
        b['transform']['position'] = list(a['transform']['position']); b['transform']['rotation'] = list(a['transform']['rotation'])
        say(f"{b['name']}: {r(old, 1)} → {r(a['transform']['position'], 1)} (B1F.json 책상 위)")
    card_art = next(o for o in src if o['id'].startswith('ab4b7145-'))  # B1F.json LV2 카드 아트
    f = C.comp(card_art, 'TransformComponent')
    set_art(art_child(lv, one(lv.out, '496745c8-')), f['position'], f['rotationQuaternion'], f['scale'])
    say(f"LV2 카드키 아트: 배율 {f['scale']} (B1F.json과 같게)")

    # ---------- 2. 상층 테이블 ----------
    t = one(lv.out, '59258931-')
    assert not any(t['id'] in json.dumps(o) for o in lv.out if o is not t and o['id'] not in (t.get('children') or []))
    lv.detach(t['id']); lv.delete(t['id'])
    say(f"{t['name']}: 지움 (자식 메시 · BoxCollider 포함)")

    # ---------- 3. 책상 콜라이더 ----------
    d = gltf(ROOT, DESK)
    i = next(i for i, n in enumerate(d['nodes']) if n.get('name') == 'Metal_Rocker')
    T = C.node_local_tris(d, DESK, i)
    lo = [min(v[k] for tri in T for v in tri) for k in range(3)]; hi = [max(v[k] for tri in T for v in tri) for k in range(3)]
    assert C.lowest_surface(T, lo, hi) < C.DUCK_PASS  # 받침이 바닥에 닿는다: 바닥부터 막는다
    key = node_src(DESK, 'Metal_Rocker')
    for pre in DESKS:
        inst = one(lv.out, pre); added = inst.setdefault('addedComponents', [])
        assert not any(x['target'] == key and x['type'] == 'BoxColliderComponent' for x in added)
        added.append({'target': key, 'targetName': 'Metal_Rocker', 'type': 'BoxColliderComponent', 'fields': C.box_fields(lo, hi)})
    say(f"책상 {len(DESKS)}개: Metal_Rocker 노드에 SceneryProp 상자 (메시 로컬 {r(lo, 1)} ~ {r(hi, 1)}, 노드 배율 1.2 적용)")

    # ---------- 4. LV3 카드키 ----------
    lv3_art = one(src, '1fcf9956-'); af = C.comp(lv3_art, 'TransformComponent')
    lv3 = one(lv.out, '656e8062-'); art = art_child(lv, lv3)
    # LV2와 같은 짜임: 줍기 루트는 회전 없음, 기능 노드(0,30,0) 아래 아트가 (-0.05,-29.4,0) → 아트 = 루트 + (-0.05, 0.6, 0)
    ca = C.comp(card_art, 'TransformComponent')['position']; off = [ca[0], 30.0 + ca[1], ca[2]]
    old = lv3['transform']['position']
    lv3['transform']['position'] = r([af['position'][k] - off[k] for k in range(3)]); lv3['transform']['rotation'] = [0.0, 0.0, 0.0, 1.0]
    set_art(art, ca, af['rotationQuaternion'], af['scale'])
    say(f"{lv3['name']}: {r(old, 1)} → {lv3['transform']['position']} (B1F.json 제어실 책상 위 카드 아트 자리, 아트 배율 {af['scale']})")

    # ---------- 5. 하층 배터리 ----------
    # B1F.json은 루트를 바닥에 두고 Pickup · 기능 노드를 옮겨 배치했다. 변환과 오버라이드를 그대로 가져온다.
    a, b = one(src, '9b2618aa-'), one(lv.out, '9b2618aa-')
    b['transform'] = json.loads(json.dumps(a['transform']))
    b['overrides'] = json.loads(json.dumps(a['overrides']))
    node = next(x['value'] for x in a['overrides'] if x['component'] == 'TransformComponent' and x['field'] == 'position')
    say(f"{b['name']}: B1F.json 배치 (기능 노드 위치 {node})")

    lv.save()
    # 저장기가 아주 작은 수를 지수 표기로 쓴다. 에디터 저장 형식(소수 표기)으로 되돌려 diff를 줄인다.
    raw = open(os.path.join(ROOT, MAP), 'rb').read().decode('utf-8')
    for a, b in [('-6.135377e-7', '-0.0000006135377'), ('1.332116e-7', '0.0000001332116'),
                 ('-2.9802322e-8', '-0.000000029802322'), ('2.9802322e-8', '0.000000029802322'),
                 ('4.2684803e-8', '0.000000042684803')]:
        raw = raw.replace(a, b)
    open(os.path.join(ROOT, MAP), 'wb').write(raw.encode('utf-8'))
    print('\n'.join(report))


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
