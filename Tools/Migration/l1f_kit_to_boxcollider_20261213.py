# -*- coding: utf-8 -*-
"""L_1F의 Kit/Wall · Kit/Floor · Kit/Block 충돌을 엔진 BoxColliderComponent로 옮긴다 (2026-12-13).

게임은 Scenery* 프리셋의 BoxCollider를 이동·길찾기·소리 충돌로 읽는다(SceneryCollision).
- SceneryWall: Kit/Wall, 소리를 막는 Kit/Block (soundPassThrough false)
- SceneryProp: 소리가 통과하는 Kit/Block
- SceneryFloor: Kit/Floor (박스 윗면 = 예전 바닥 높이)

옮기는 곳
- A. Kit가 메시 노드(또는 독립 메시)의 유일한 충돌이고 그 노드와 축이 맞으면 → 그 노드에 BoxCollider를 바로 붙인다.
- B. 한 메시에 여러 개(#top/#w/#e처럼 나눈 것)이거나 축이 비스듬하면 → 같은 자리에 콜라이더 전용 자식("Collider | …")으로 바꾼다.
- C. 맵 최상위 Kit 중 같은 자리 독립 메시(겹침 비율 ≥ 0.6)가 하나면 그 메시에 붙이고, 없으면 B처럼 최상위 콜라이더 오브젝트로 바꾼다.
그대로 두는 것: 스토리 ID가 있는 Kit(직원 식탁), 경사 바닥(groundRise ≠ 0, 지하 계단).
추가: 충돌이 빠져 있던 'Exhibition wall | Main Hall partition | 06.001'에 메시 경계로 SceneryWall을 붙인다.

python -I Tools/Migration/l1f_kit_to_boxcollider_20261213.py .            (적용)
python -I Tools/Migration/l1f_kit_to_boxcollider_20261213.py . --dry-run  (집계만)
"""
import math, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level, WAL, BLK, mesh_box, box_world, qrot, qinv, qmul, r

KITS = {'Wall.prefab.json': (WAL[0], 160.0), 'Block.prefab.json': (BLK[0], 50.0), 'Floor.prefab.json': (None, 0.0)}
WALL06 = 'Exhibition wall | Main Hall partition | 06.001'


def field(k, name, target=None):
    for o in k.get('overrides', []):
        if o.get('field') == name and (target is None or o['target'] == target): return o['value']
    return None


def kit_box(k):
    """Kit 루트 로컬 기준 (중심, 반크기, 프리셋)."""
    pf = k['prefab'].split('/')[-1]; fn, fy = KITS[pf]
    he = field(k, 'halfExtents')
    if pf == 'Floor.prefab.json':
        # GroundContent는 루트 높이가 바닥면이다. 박스 윗면을 그 높이에 맞춘다.
        return [0.0, -10.0, 0.0], [he[0], 10.0, he[2]], 'SceneryFloor'
    pos = field(k, 'position', fn) or [0.0, fy, 0.0]
    off = field(k, 'collisionOffset') or [0.0, 0.0, 0.0]
    # Kit 기본값은 소리를 막는다(soundPassThrough false). 통과하는 것만 소품이다.
    preset = 'SceneryProp' if field(k, 'soundPassThrough') is True else 'SceneryWall'
    return [pos[i] + off[i] for i in range(3)], he, preset


def axis_aligned(q, tol=1e-4):
    """회전이 축을 축으로만 보내는지(90° 단위) 본다."""
    for a in ([1, 0, 0], [0, 1, 0], [0, 0, 1]):
        v = qrot(q, a)
        if sum(1 for x in v if abs(x) > tol) != 1: return False
    return True


def to_parent(c, h, t):
    """루트 로컬 박스를 부모 로컬 AABB로 (축이 맞을 때 정확)."""
    lo, hi = box_world([c[i] - h[i] for i in range(3)], [c[i] + h[i] for i in range(3)], t['position'], t['rotation'], t['scale'])
    return [(lo[i] + hi[i]) / 2 for i in range(3)], [(hi[i] - lo[i]) / 2 for i in range(3)]


def inverse_into(c, h, parent):
    """월드 축 박스(c, h)를 부모 Transform(parent) 로컬로. 부모 회전이 축에 맞을 때 정확."""
    p, q, s = parent
    pts = []
    for dx in (-1, 1):
        for dy in (-1, 1):
            for dz in (-1, 1):
                w = [c[0] + dx * h[0] - p[0], c[1] + dy * h[1] - p[1], c[2] + dz * h[2] - p[2]]
                l = qrot(qinv(q), w); pts.append([l[i] / s[i] for i in range(3)])
    lo = [min(v[i] for v in pts) for i in range(3)]; hi = [max(v[i] for v in pts) for i in range(3)]
    return [(lo[i] + hi[i]) / 2 for i in range(3)], [(hi[i] - lo[i]) / 2 for i in range(3)]


def collider(c, h, preset):
    return {'type': 'BoxColliderComponent', 'fields': {
        'localCenter': r(c), 'localHalfExtents': r([max(0.5, x) for x in h]), 'collisionPreset': preset, 'customCollision': []}}


def tcomp(t):
    return {'type': 'TransformComponent', 'fields': {'position': t['position'], 'rotationQuaternion': t['rotation'], 'scale': t['scale']}}


def main(root, dry):
    L = Level(root)
    kits = [o for o in L.out if o.get('prefab', '').split('/')[-1] in KITS]
    # 부모 찾기: 인스턴스 노드(addedObjects) · 일반 오브젝트(children) · 최상위
    host = {}
    for o in L.out:
        for a in o.get('addedObjects', []) or []:
            for c in a['children']: host[c] = ('node', o, a)
        for c in o.get('children', []) or []: host[c] = ('obj', o, None)
    stats = {'A': 0, 'B': 0, 'C': 0, 'keep': 0}
    keep = []
    groups = {}
    for k in kits:
        if field(k, 'designID') or (field(k, 'groundRise') or 0) != 0:
            keep.append(k['name']); stats['keep'] += 1; continue
        h = host.get(k['id'])
        key = (h[1]['id'], h[2]['target'] if h[2] else None) if h else ('top', k['id'])
        groups.setdefault(key, []).append(k)
    # 독립 메시(최상위 일반 오브젝트) 경계
    child_ids = set(host)
    standalone = []
    for o in L.out:
        if 'components' not in o or o['id'] in child_ids: continue
        comps = {c['type']: c['fields'] for c in o['components']}
        m = (comps.get('StaticMeshComponent') or {}).get('mesh') or {}
        if not m.get('path') or 'BoxColliderComponent' in comps: continue
        try: lo, hi = mesh_box(root, m['path'])
        except Exception: continue
        t = comps['TransformComponent']
        standalone.append((o, box_world(lo, hi, t['position'], t['rotationQuaternion'], t['scale']), (t['position'], t['rotationQuaternion'], t['scale'])))

    def iou(a, b):
        inter = va = vb = 1.0
        for i in range(3):
            inter *= max(0.0, min(a[1][i], b[1][i]) - max(a[0][i], b[0][i])); va *= a[1][i] - a[0][i]; vb *= b[1][i] - b[0][i]
        return inter / (va + vb - inter + 1e-9)

    def to_plain(k, c, he, preset):
        """Kit를 같은 자리·같은 ID의 콜라이더 전용 오브젝트로 바꾼다(부모 목록은 그대로)."""
        name = k['name'].split(' | ', 1)[-1] if ' | ' in k['name'] else k['name']
        new = {'id': k['id'], 'name': 'Collider | ' + name}
        if k.get('folder'): new['folder'] = k['folder']
        new['components'] = [tcomp(k['transform']), collider(c, he, preset)]
        L.out[L.out.index(k)] = new; L.by[k['id']] = new

    claimed = set()
    for key, group in groups.items():
        parent = host.get(group[0]['id'])
        for k in group:
            c, he, preset = kit_box(k)
            t = k['transform']
            if parent and len(group) == 1 and axis_aligned(t['rotation']):
                pc, ph = to_parent(c, he, t)
                kind, o, a = parent
                if kind == 'node':
                    o.setdefault('addedComponents', []).append(dict(target=a['target'], targetName=a['targetName'], **collider(pc, ph, preset)))
                    a['children'].remove(k['id'])
                    if not a['children']: o['addedObjects'].remove(a)
                else:
                    if any(cm['type'] in ('BoxColliderComponent', 'CapsuleColliderComponent') for cm in o['components']):
                        to_plain(k, c, he, preset); stats['B'] += 1; continue
                    o['components'].append(collider(pc, ph, preset)); o['children'].remove(k['id'])
                    if not o['children']: del o['children']
                L.out.remove(k); del L.by[k['id']]; stats['A'] += 1
            elif not parent and len(group) == 1:
                wb = box_world([c[i] - he[i] for i in range(3)], [c[i] + he[i] for i in range(3)], t['position'], t['rotation'], t['scale'])
                hits = [s for s in standalone if iou(wb, s[1]) >= 0.6 and s[0]['id'] not in claimed]
                if len(hits) == 1 and axis_aligned(hits[0][2][1]) and axis_aligned(t['rotation']):
                    o, _, pt = hits[0]; claimed.add(o['id'])
                    wc = [(wb[0][i] + wb[1][i]) / 2 for i in range(3)]; wh = [(wb[1][i] - wb[0][i]) / 2 for i in range(3)]
                    lc, lh = inverse_into(wc, wh, pt)
                    o['components'].append(collider(lc, lh, preset))
                    L.out.remove(k); del L.by[k['id']]; stats['C'] += 1
                else:
                    to_plain(k, c, he, preset); stats['B'] += 1
            else:
                to_plain(k, c, he, preset); stats['B'] += 1

    # 06.001: 충돌이 없던 특별전시실 파티션. 메시 경계 그대로 SceneryWall.
    w = L.named(WALL06)
    if not any(cm['type'] == 'BoxColliderComponent' for cm in w['components']):
        m = next(cm for cm in w['components'] if cm['type'] == 'StaticMeshComponent')['fields']['mesh']['path']
        lo, hi = mesh_box(root, m)
        w['components'].append(collider([(lo[i] + hi[i]) / 2 for i in range(3)], [(hi[i] - lo[i]) / 2 for i in range(3)], 'SceneryWall'))
        stats['06.001'] = 1
    print(stats, 'kept:', keep)
    if not dry: L.save()


if __name__ == '__main__':
    main(sys.argv[1], '--dry-run' in sys.argv)
