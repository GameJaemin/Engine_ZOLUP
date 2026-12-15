# -*- coding: utf-8 -*-
"""L_B1F: 아트 맵 B1F.json의 숨는 테이블 자리로 L_B1F의 숨는 책상을 다시 놓는다.

- B1F.json은 읽기만 한다. 그 맵의 "Hiding Table (Break)" 13개 자리를 쓴다.
- 제어실 책상(1400, -3000)은 이미 같은 자리에 있어 그대로 둔다.
- 예전 LV01 진열대 아트를 쓰던 숨는 책상 7개(B1F.json에 없는 자리)는 지운다.
- 나머지 12자리에 Kit/Hiding Spot 인스턴스를 새로 만든다.
  아트: 멀쩡함 = SM_B1F_HidingTable_Voronoi_Initial, 망가짐(stage 0) = _Damaged,
  파편(stage 1) = _Break(부서지는 애니메이션 첫 클립 1회 재생). 크기는 B1F.json과 같은 1.2배.
- 진입 · 탈출 지점은 테이블 네 면 중 L_B1F 벽 충돌에서 가장 먼 쪽에 둔다.
- 다시 실행해도 같은 ID로 덮어쓴다.

실행: python -I Tools/Migration/b1f_hiding_tables_20261215.py
"""
import math, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level, load, nid, ov, qmul, qrot, r, tf, yawq

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
SRC = 'Game/Content/Maps/B1F.json'
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
TAG = 'b1f-hiding-table-20261215'
HIDE = 'Game/Content/Prefabs/Kit/Hiding Spot.prefab.json'
ART = 'Game/Content/BabyDoll/B1F/HidingTable/SM_B1F_HidingTable_Voronoi_{}.gltf'
FOLDER = 'B1F Props/Hiding Tables'

FN = ('2a3521c1-767b-48a0-bd82-b8d542ea24d6', 'Hiding Spot · 기능')
ENTRY = ('6a389bd9-6428-4744-8a42-a617aac8cbff', '은신 진입 위치')
HIDEPT = ('8e1bec35-810f-4640-abc7-52a1acf87891', '은신 숨는 위치')
EXIT = ('39551e17-8259-443f-96c9-acf0137628f6', '은신 지정 탈출 위치')
REMOVED = [{'target': '162723af-f147-415f-8240-d51a70265226', 'targetName': 'Art readable blockout (replaceable)'},
           {'target': '5de25470-3eff-452f-ae38-71831caadc87', 'targetName': 'Art damaged (replaceable)'},
           {'target': '2633e59d-d0b6-41bc-81fd-69fa56ec32ee', 'targetName': 'Art debris (replaceable)'}]

KEEP_EXISTING = (1400.0, -3000.0)  # 제어실 책상: 이미 B1F 아트로 같은 자리에 있다
OLD_DESKS = ['a8d39612-fcb2-4506-a4bc-f15a5f34d643', '439d4e39-5076-42c6-b2f7-bd20febacabb',
             '61801bab-3100-4b0d-a19d-fae8b6329819', 'd67d0952-616e-40d4-8096-5928b32ad978',
             'aee71c34-d564-41db-affd-7257bc66a553', 'ee2a0831-7e04-4fb6-a1f0-e1ee9bc9e721',
             '2e89fdfd-7635-430d-bff4-6e5d6a6a9199']

SCALE = 1.2
HALF = (74.0 * SCALE, 45.0, 46.0 * SCALE)  # 아트 경계 148 × 92 cm × 1.2
GAP = 40.0       # 진입 지점을 테이블 면에서 띄우는 거리 (플레이어 반경 28보다 넉넉히)
RADIUS = 28.0    # 플레이어 반경
KIT_SOLID = ('Game/Content/Prefabs/Kit/Wall.prefab.json', 'Game/Content/Prefabs/Kit/Block.prefab.json')


def transform_of(o):
    if 'transform' in o:
        t = o['transform']; return t['position'], t['rotation'], t['scale']
    f = next(c for c in o['components'] if c['type'] == 'TransformComponent')['fields']
    return f['position'], f['rotationQuaternion'], f['scale']


def wall_boxes(lv):
    """최상위 BoxCollider(벽 · 바닥 · 천장)의 월드 AABB."""
    parented = {c for o in lv.out for c in (o.get('children') or [])} | \
               {c for o in lv.out for a in (o.get('addedObjects') or []) for c in a['children']}
    out = []
    for o in lv.out:
        if o['id'] in parented: continue
        if o.get('prefab') in KIT_SOLID:  # 스토리 ID가 남은 Kit/Wall · Kit/Block
            v = {x['field']: x['value'] for x in o.get('overrides', []) if x['component'] in ('TransformComponent', 'CollisionContentComponent')}
            if 'halfExtents' not in v or v.get('collision') is False: continue
            box = {'localCenter': v.get('position', [0, 0, 0]), 'localHalfExtents': v['halfExtents']}
        elif 'components' in o:
            box = next((c['fields'] for c in o['components'] if c['type'] == 'BoxColliderComponent'), None)
            if not box or box.get('collisionPreset') not in ('SceneryWall', 'BlockAll'): continue
        else:
            continue
        p, q, s = transform_of(o)
        c = qrot(q, [box['localCenter'][i] * s[i] for i in range(3)])
        h = [abs(box['localHalfExtents'][i] * s[i]) for i in range(3)]
        corners = [qrot(q, [x * h[0], y * h[1], z * h[2]]) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
        e = [max(abs(v[i]) for v in corners) for i in range(3)]
        cw = [p[i] + c[i] for i in range(3)]
        out.append(([cw[i] - e[i] for i in range(3)], [cw[i] + e[i] for i in range(3)], o['name']))
    return out


def clearance(pt, boxes):
    """pt(발 위치)에서 사람 높이 안에 걸치는 벽까지의 수평 거리. 안에 있으면 음수."""
    best = 1e9
    for lo, hi, _ in boxes:
        if hi[1] <= pt[1] + 5 or lo[1] >= pt[1] + 170: continue  # 바닥 · 천장 제외
        dx = max(lo[0] - pt[0], 0, pt[0] - hi[0]); dz = max(lo[2] - pt[2], 0, pt[2] - hi[2])
        d = math.hypot(dx, dz) if dx or dz else -min(pt[0] - lo[0], hi[0] - pt[0], pt[2] - lo[2], hi[2] - pt[2])
        best = min(best, d)
    return best


def desk(key, pos, q_art, side, n):
    """side: 아트 기준 진입 면 (0 = +Z, 90 = +X, 180 = -Z, 270 = -X)."""
    iid = nid(TAG + '|' + key)
    q = qmul(q_art, yawq(side))           # 책상 로컬 +Z가 진입 면을 향한다
    hx, hy, hz = (HALF[2], HALF[1], HALF[0]) if side in (90, 270) else HALF
    m = round(hz + GAP, 1)
    pt = [0.0, -hy, m]
    fn = FN
    ovs = [ov(*fn, 'TransformComponent', 'rotationQuaternion', [0.0, 0.0, 0.0, 1.0]),
           ov(*fn, 'HidingContentComponent', 'entryPoint', pt),
           ov(*fn, 'HidingContentComponent', 'exitPoint', pt),
           ov(*fn, 'HidingContentComponent', 'hidePoint', [0.0, -hy, 0.0]),
           ov(*fn, 'HidingContentComponent', 'interactionRadius', 150.0),
           ov(*fn, 'HidingContentComponent', 'halfExtents', r([hx, hy, hz], 1)),
           ov(*fn, 'HidingContentComponent', 'hidingExitMask', 15),
           ov(*fn, 'HidingContentComponent', 'hidingEntrySideOnly', False),
           ov(*fn, 'HidingContentComponent', 'designID', f'L2:b1f_table_{n:02d}'),
           ov(*fn, 'HidingContentComponent', 'identityOwner', nid(iid + '|' + fn[0])),
           ov(*fn, 'BoxColliderComponent', 'localCenter', pt),
           ov(*ENTRY, 'TransformComponent', 'position', pt),
           ov(*ENTRY, 'TransformComponent', 'rotationQuaternion', [0.0, 0.0, 0.0, 1.0]),
           ov(*ENTRY, 'PrototypeHidingAnchorComponent', 'mesh', None),
           ov(*HIDEPT, 'PrototypeHidingAnchorComponent', 'mesh', None),
           ov(*EXIT, 'TransformComponent', 'position', pt),
           ov(*EXIT, 'PrototypeHidingAnchorComponent', 'mesh', None)]
    art_q = yawq(-side)  # 아트는 B1F.json과 같은 월드 방향
    objs = []

    def art(tag, name, variant, stage):
        oid = nid(iid + '|' + tag)
        mid = nid(iid + '|' + tag + '|model')
        comps = [{'type': 'TransformComponent', 'fields': {'position': [0.0, -hy, 0.0],
                  'rotationQuaternion': r(art_q, 7), 'scale': [SCALE, SCALE, SCALE]}}]
        if stage is not None: comps.append({'type': 'HideTableStageComponent', 'fields': {'stage': stage}})
        o = {'id': oid, 'name': name, 'children': [mid], 'components': comps}
        if stage is not None: o['active'] = False
        objs.append(o)
        objs.append({'id': mid, 'name': name + ' | Model', 'prefab': ART.format(variant), 'transform': tf([0, 0, 0])})
        return oid

    kids = [art('normal', 'B1F table Normal', 'Initial', None),
            art('damaged', 'B1F table Damaged', 'Damaged', 0),
            art('break', 'B1F table Break', 'Break', 1)]
    inst = {'id': iid, 'name': '숨는 테이블 (B1F)', 'folder': FOLDER, 'prefab': HIDE,
            'transform': tf(pos, q), 'overrides': ovs, 'removedObjects': [dict(x) for x in REMOVED],
            'addedObjects': [{'target': FN[0], 'targetName': FN[1], 'children': kids}]}
    return [inst] + objs


def main():
    src = load(os.path.join(ROOT, SRC))
    tables = [o for o in src['objects'] if o['name'] == 'Hiding Table (Break)']
    assert len(tables) == 13, len(tables)

    lv = Level(ROOT, MAP)
    for o in [o for o in lv.out if o.get('folder') == FOLDER]: lv.delete(o['id'])  # 다시 실행
    for oid in OLD_DESKS:
        if oid in lv.by: lv.delete(oid)
    boxes = wall_boxes(lv)

    n = 0
    for t in sorted(tables, key=lambda o: o['id']):
        p, q, _ = transform_of(t)
        if abs(p[0] - KEEP_EXISTING[0]) < 1 and abs(p[2] - KEEP_EXISTING[1]) < 1: continue
        n += 1
        best = None
        for side in (180, 0, 90, 270):  # 아트 앞면(-Z)을 먼저 본다
            half_depth = HALF[0] if side in (90, 270) else HALF[2]
            e = qrot(qmul(q, yawq(side)), [0.0, 0.0, half_depth + GAP])
            c = clearance([p[0] + e[0], p[1], p[2] + e[2]], boxes)
            if best is None or c > best[1] + 1e-6: best = (side, c)
        side, c = best
        for o in desk(t['id'], p, q, side, n): lv.add(o)
        print(f'{n:02d} {[round(x) for x in p]} 진입 면 {side:3d}° 벽까지 {c:6.0f} cm' + ('  ← 좁음' if c < RADIUS + 10 else ''))

    folders = lv.doc.setdefault('folders', [])
    if FOLDER not in folders: folders.append(FOLDER)
    lv.save()
    print(f'숨는 테이블 {n}개 배치, 예전 책상 {len(OLD_DESKS)}개 제거, 제어실 책상 유지')


if __name__ == '__main__':
    main()
