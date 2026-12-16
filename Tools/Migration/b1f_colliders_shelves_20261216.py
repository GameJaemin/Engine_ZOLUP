# -*- coding: utf-8 -*-
"""L_B1F_Factory 콜라이더를 보이는 메시에 맞추고, 선반에 콜라이더를 붙인다.

1. 메시와 어긋난 콜라이더를 메시에 맞춘다.
   - 발전기 아트 2개 (Generator · Generator (지하홀)): BlockAll 상자가 메시보다 x로 15cm, z로 16cm 어긋나 있고
     z 폭이 34cm 넓다. 메시 경계로 바꾼다.
   - 발전기 퍼즐 2개 (동력 발전기 · 상층 동력 발전기): 충돌 상자 크기는 맞고 중심만 15cm 어긋났다. collisionOffset으로 맞춘다.
   - 진열대 창고 문 (셔터): 충돌 상자가 벽 개구부와 90° 돌아가 있어 통로를 막지 못했다.
     같은 부서지는 문을 쓰는 인형창고 강화문 · 경비실 문처럼 로컬 z로 펼치고, 폭은 벽 틈(483cm)에 맞춘다.
2. 선반: 선반 A · B (블렌더) 랙마다 SceneryProp 상자 하나 (랙 메시 경계, 랙과 같은 회전).
   선반 위 물건(인형 · 상자 · 전시 오리)에는 콜라이더를 두지 않는다 (지금도 없다).
3. 밑이 뚫린 가구는 오리 루어(높이 25cm)가 밑으로 지나가게 상자 아랫면을 바닥 위 30cm로 올린다.
   플레이어(서기 120cm · 기기 75cm)는 그대로 막힌다.
   - 선반 A (맨 아래 칸 54cm), 전시용 선반 A (맨 아래 칸 103cm), 상층 테이블 (숨기 없음).
   - 선반 B는 맨 아래 칸이 바닥에 붙어 있어 바닥부터 막는다.
   - 숨는 테이블은 이미 통과 높이 45cm가 있어 오리가 밑으로 지나간다 (그대로).

실행: python -I -B Tools/Migration/b1f_colliders_shelves_20261216.py
한 번 실행용이다. 다시 하려면 L_B1F를 이전 커밋으로 되돌린 뒤 실행한다.
"""
import json, os, re, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level, compose, gltf, mesh_box, box_world, node_src, qinv, qrot, r, set_ov as _append_ov
import b1f_rebase_on_artmap_20261215 as R

ROOT = R.ROOT
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
DUCK_PASS = 30.0          # 오리 루어 높이 25cm + 여유
RACKS = {'9b4bf7cd-': 'Game/Content/BabyDoll/B1F/Props/B1F_StorageRackA/B1F_StorageRackA.gltf',
         'b9da0073-': 'Game/Content/BabyDoll/B1F/Props/B1F_StorageRackB/B1F_StorageRackB.gltf'}
report = []
def say(s): report.append(s)


def set_ov(o, target, name, component, field, value):
    """있던 오버라이드는 그 자리에서 값만 바꾼다 (diff를 줄인다). 없으면 끝에 더한다."""
    for x in o.get('overrides', []):
        if x['target'] == target and x['component'] == component and x['field'] == field:
            x['value'] = value; return
    _append_ov(o, target, name, component, field, value)


def by_prefix(lv, prefix):
    hits = [o for o in lv.out if o['id'].startswith(prefix)]; assert len(hits) == 1, prefix; return hits[0]


def comp(o, t): return next(c['fields'] for c in o['components'] if c['type'] == t)


# ---------- glTF 삼각형 ----------
def _read(d, p, acc):
    a = d['accessors'][acc]; bv = d['bufferViews'][a['bufferView']]
    buf = open(os.path.join(ROOT, os.path.dirname(p), d['buffers'][bv['buffer']]['uri']), 'rb').read()
    return a, bv, buf


def mesh_tris(d, p, mi):
    out = []
    for pr in d['meshes'][mi]['primitives']:
        a, bv, buf = _read(d, p, pr['attributes']['POSITION'])
        off = bv.get('byteOffset', 0) + a.get('byteOffset', 0); st = bv.get('byteStride', 12)
        V = [struct.unpack_from('<3f', buf, off + i * st) for i in range(a['count'])]
        V = [(-x * 100, y * 100, z * 100) for x, y, z in V]  # 엔진 좌표 (x 반전, cm)
        ia, ibv, ib = _read(d, p, pr['indices'])
        f = {5121: 'B', 5123: 'H', 5125: 'I'}[ia['componentType']]; sz = struct.calcsize(f)
        io = ibv.get('byteOffset', 0) + ia.get('byteOffset', 0)
        I = [struct.unpack_from('<' + f, ib, io + i * sz)[0] for i in range(ia['count'])]
        out += [(V[I[k]], V[I[k + 1]], V[I[k + 2]]) for k in range(0, len(I), 3)]
    return out


def node_local_tris(d, p, i):
    """노드 i 아래 모든 메시 삼각형 (노드 i 로컬, 엔진 좌표)"""
    def loc(j):
        n = d['nodes'][j]; t = n.get('translation', [0, 0, 0]); q = n.get('rotation', [0, 0, 0, 1])
        return [-t[0] * 100, t[1] * 100, t[2] * 100], [q[0], -q[1], -q[2], q[3]], n.get('scale', [1, 1, 1])
    out = []
    def walk(j, tf):
        n = d['nodes'][j]
        if 'mesh' in n:
            for tri in mesh_tris(d, p, n['mesh']):
                out.append(tuple(tuple(qrot(tf[1], [v[0] * tf[2][0], v[1] * tf[2][1], v[2] * tf[2][2]])[k] + tf[0][k] for k in range(3)) for v in tri))
        for c in n.get('children', []): walk(c, compose(tf, loc(c)))
    walk(i, ([0, 0, 0], [0, 0, 0, 1], [1, 1, 1]))
    return out


def lowest_surface(T, lo, hi):
    """상자 안쪽(가장자리 기둥 제외) 격자에서 아래로 쏜 첫 면의 가장 낮은 높이. 면이 없으면 None."""
    best = None
    for i in range(-8, 9):
        for j in range(-4, 5):
            x = (lo[0] + hi[0]) / 2 + i / 9 * (hi[0] - lo[0]) / 2 * 0.9
            z = (lo[2] + hi[2]) / 2 + j / 5 * (hi[2] - lo[2]) / 2 * 0.9
            for a, b, c in T:
                d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2])
                if abs(d) < 1e-9: continue
                l1 = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / d
                l2 = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / d
                if l1 < 0 or l2 < 0 or l1 + l2 > 1: continue
                y = l1 * a[1] + l2 * b[1] + (1 - l1 - l2) * c[1]
                best = y if best is None else min(best, y)
    return best


def box_fields(lo, hi):
    return {'collisionPreset': 'SceneryProp', 'customCollision': [],
            'localCenter': r([(lo[i] + hi[i]) / 2 for i in range(3)]), 'localHalfExtents': r([(hi[i] - lo[i]) / 2 for i in range(3)])}


def main():
    os.chdir(ROOT)
    lv = Level(ROOT, MAP); S = R.Scene(lv.out)

    # ---------- 1. 발전기 아트 ----------
    for pre in ('ae00a0c5-', 'b8e7380e-'):
        o = by_prefix(lv, pre); f = comp(o, 'BoxColliderComponent')
        lo, hi = mesh_box(ROOT, comp(o, 'StaticMeshComponent')['mesh']['path'])
        old = (f['localCenter'], f['localHalfExtents'])
        f['localCenter'] = r([(lo[i] + hi[i]) / 2 for i in range(3)]); f['localHalfExtents'] = r([(hi[i] - lo[i]) / 2 for i in range(3)])
        say(f"{o['name']}: BlockAll 상자 {old[0]}/{old[1]} → {f['localCenter']}/{f['localHalfExtents']} (메시 로컬 경계)")

    # ---------- 1. 발전기 퍼즐 ----------
    for pre in ('8f73152a-', '5fb63317-'):
        inst = by_prefix(lv, pre)
        node = next(n for n in R.prefab(inst['prefab'])['objects']
                    if any(c['type'] == 'GeneratorPuzzleComponent' for c in n.get('components', [])))
        fn = compose(S.world(inst['id']), S.node_local(inst, node['id']))
        meshes = [o for o in S.subtree(inst['id']) if any(c['type'] == 'StaticMeshComponent' for c in o.get('components', []))]
        boxes = [S.mesh_world_box(o['id']) for o in meshes]
        c = [(min(b[0][i] for b in boxes) + max(b[1][i] for b in boxes)) / 2 for i in range(3)]
        local = qrot(qinv(fn[1]), [c[i] - fn[0][i] for i in range(3)])
        local = [local[i] / fn[2][i] for i in range(3)]
        off = r(local)  # 기능 노드 축은 월드 축과 다르다(눕힌 노드): 세 축 모두 로컬로 옮긴다
        set_ov(inst, node['id'], node['name'], 'GeneratorPuzzleComponent', 'collisionOffset', off)
        say(f"{inst['name']}: 충돌 상자 중심을 메시 중심으로 (collisionOffset {off})")

    # ---------- 1. 진열대 창고 문 ----------
    sh = by_prefix(lv, '8aa8a261-')
    fnode = '27ea9d37-a04e-4229-b57c-e474b7ffe113'
    assert sh['transform']['rotation'] == [0.0, 0.0, 0.0, 1.0]
    walls = [o for o in lv.out if o['name'] in ('Wall_ControlRoom_East.001', 'Wall_omcg1r_0_0.002')]
    zs = []
    for w in walls:
        wf = comp(w, 'BoxColliderComponent'); lo, hi = box_world([wf['localCenter'][i] - wf['localHalfExtents'][i] for i in range(3)],
                                                               [wf['localCenter'][i] + wf['localHalfExtents'][i] for i in range(3)], *S.world(w['id']))
        zs.append((lo[2], hi[2]))
    zs.sort(); gap = (zs[0][1], zs[1][0])  # 남쪽 벽 끝 ~ 북쪽 벽 시작
    width = gap[1] - gap[0]; mid = (gap[0] + gap[1]) / 2
    set_ov(sh, fnode, 'Shutter · 기능', 'ShutterContentComponent', 'halfExtents', r([12.0, 150.0, width / 2]))
    set_ov(sh, fnode, 'Shutter · 기능', 'ShutterContentComponent', 'collisionOffset', r([0.0, 0.0, mid - sh['transform']['position'][2]]))
    say(f"진열대 창고 문: 충돌 상자를 벽 틈(z {gap[0]:.0f}~{gap[1]:.0f}, 폭 {width:.0f}cm)을 막는 방향으로 90° 돌림")

    # ---------- 3. 상층 테이블 ----------
    t = by_prefix(lv, '59258931-'); f = comp(t, 'BoxColliderComponent')
    model = S.by[t['children'][0]]
    assert model['transform']['position'] == [0.0, 0.0, 0.0] and model['transform']['rotation'] == [0.0, 0.0, 0.0, 1.0]
    # 테이블 메시 (노드 둘, 노드 변환 없음) 경계, 테이블 로컬
    ts = model['transform']['scale'][0]
    blo, bhi = [1e9] * 3, [-1e9] * 3
    gd = gltf(ROOT, model['prefab'])
    for m in gd['meshes']:
        a, b = mesh_box(ROOT, model['prefab'], m['name'])
        blo = [min(blo[i], a[i] * ts) for i in range(3)]; bhi = [max(bhi[i], b[i] * ts) for i in range(3)]
    blo[1] = DUCK_PASS
    f['localCenter'] = r([(blo[i] + bhi[i]) / 2 for i in range(3)]); f['localHalfExtents'] = r([(bhi[i] - blo[i]) / 2 for i in range(3)])
    say(f"상층 테이블 (숨기 없음): 상자를 바닥 위 {DUCK_PASS:.0f}cm ~ 상판 {bhi[1]:.0f}cm로 (오리가 밑으로 통과)")

    # ---------- 2. 선반 ----------
    for pre, path in RACKS.items():
        inst = by_prefix(lv, pre)
        d = gltf(ROOT, path)
        added = inst.setdefault('addedComponents', [])
        opened = closed = 0
        for i, n in enumerate(d['nodes']):
            name = n.get('name', '')
            if not re.search(r'\| review(\.\d+)?$', name): continue
            T = node_local_tris(d, path, i)
            lo = [min(v[k] for tri in T for v in tri) for k in range(3)]; hi = [max(v[k] for tri in T for v in tri) for k in range(3)]
            low = lowest_surface(T, lo, hi)
            if low is None or low >= DUCK_PASS + 5: lo[1] = DUCK_PASS; opened += 1
            else: closed += 1
            key = node_src(path, name)
            assert not any(a['target'] == key and a['type'] == 'BoxColliderComponent' for a in added)
            added.append({'target': key, 'targetName': name, 'type': 'BoxColliderComponent', 'fields': box_fields(lo, hi)})
        say(f"{inst['name']}: 랙 {opened + closed}개에 SceneryProp 상자 (밑 뚫림 {opened}개는 바닥 위 {DUCK_PASS:.0f}cm부터, 막힘 {closed}개는 바닥부터)")

    lv.save()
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
