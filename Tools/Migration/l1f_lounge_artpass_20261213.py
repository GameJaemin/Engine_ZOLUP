# -*- coding: utf-8 -*-
"""지민 RenderMap 변경(c4f008e, 1층 휴게실 아트 패스·반투명 파티션·문 교체)을 L_1F_Exhibition에 옮긴다.

l1f_from_rendermap.py로 L_1F를 다시 만들면 그 뒤 손으로 고친 내용이 사라지므로, 이 스크립트는
현재 L_1F에 RenderMap 차이(c4f008e^ → c4f008e)만 덧입힌다. 좌표는 RenderMap +86(Y)이다.

    python -I Tools/Migration/l1f_lounge_artpass_20261213.py . <old RenderMap> <new RenderMap>

old/new RenderMap은 `git show c4f008e^:Game/Content/Maps/RenderMap.json` 등으로 꺼낸 파일이다.
결과는 Game/Content/Maps/L_1F_Exhibition.level.json에 덮어쓴다. 이미 적용된 맵에는 다시 돌리지 않는다.
"""
import copy, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import l1f_patch_common as C
from l1f_patch_common import SHIFT, load, nid, r, qmul, qinv, qrot, yawq, yaw_of

ROOT, OLD_RM, NEW_RM = sys.argv[1], sys.argv[2], sys.argv[3]
L1F = os.path.join(ROOT, C.L1F_PATH)
def newid(key): return nid('l1f-lounge-20261213|' + key)

O, N, L = load(OLD_RM), load(NEW_RM), load(L1F)
Oid = {o['id']: o for o in O['objects']}
Nid = {o['id']: o for o in N['objects']}
Lid = {o['id']: o for o in L['objects']}
report = []

if any(i in Lid for i in Nid if i not in Oid):
    sys.exit('이미 적용된 L_1F입니다 (새 휴게실 오브젝트가 있음).')

def by_name(objs, name): return next(o for o in objs if o['name'] == name)
def tfc(o): return next(c for c in o['components'] if c['type'] == 'TransformComponent')['fields']
def comp(o, t): return next((c for c in o.get('components', []) if c['type'] == t), None)

# ---------- RenderMap(new) 월드 변환 ----------
parent_of = {}
for o in N['objects']:
    for c in o.get('children', []) or []: parent_of[c] = o['id']
def local_of(o):
    if 'transform' in o:
        t = o['transform']; return t['position'], t['rotation'], t['scale']
    f = tfc(o); return f['position'], f.get('rotationQuaternion', [0, 0, 0, 1]), f.get('scale', [1, 1, 1])
def world(oid, objs=Nid, parents=parent_of, rot_override=None):
    p, q, s = local_of(objs[oid])
    if rot_override is not None: q = rot_override
    p, q, s = list(p), list(q), list(s)
    if oid in parents:
        pp, pq, ps = world(parents[oid], objs, parents)
        p = [pp[i] + v for i, v in enumerate(qrot(pq, [p[0] * ps[0], p[1] * ps[1], p[2] * ps[2]]))]
        q = qmul(pq, q); s = [s[i] * ps[i] for i in range(3)]
    return p, q, s

# ---------- glTF 메시 경계 (엔진 단위: x 반전, ×100) ----------
def mesh_box(path): return C.mesh_box(ROOT, path)
def world_box(path, p, q, s): return C.box_world(*mesh_box(path), p, q, s)
def mesh_of(o):
    c = comp(o, 'StaticMeshComponent'); return c['fields']['mesh']['path'] if c else None

out = L['objects']
def add(o): out.append(o); Lid[o['id']] = o; return o
def delete(oid):
    o = Lid.pop(oid, None)
    if not o: return
    out.remove(o)
    for c in o.get('children', []) or []: delete(c)
    for a in o.get('addedObjects', []) or []:
        for c in a.get('children', []): delete(c)
def ov(target, name, component, field, value):
    return {'target': target, 'targetName': name, 'component': component, 'field': field, 'value': value}
def set_ov(o, target, name, component, field, value):
    ovs = o.setdefault('overrides', [])
    ovs[:] = [x for x in ovs if not (x['target'] == target and x['component'] == component and x['field'] == field)]
    ovs.append(ov(target, name, component, field, value))
def tf(p, q=(0, 0, 0, 1), s=(1, 1, 1)): return {'position': r(p), 'rotation': r(q, 7), 'scale': r(s, 6)}

# ---------- 1. 특별전시실 반투명 파티션 ----------
spec_old, spec_new = by_name(O['objects'], 'LV01 Final | 06_Special_Exhibition'), by_name(N['objects'], 'LV01 Final | 06_Special_Exhibition')
spec = Lid[spec_new['id']]
key = lambda e: (e['target'], e['type'])
new_ac = {key(e): e for e in spec_new['addedComponents']}
changed = {k for k, e in new_ac.items() if e not in spec_old['addedComponents']}
n = 0
for i, e in enumerate(spec['addedComponents']):
    if key(e) in changed: spec['addedComponents'][i] = copy.deepcopy(new_ac[key(e)]); n += 1
# L_1F는 06.001 파티션을 인스턴스에서 빼 독립 메시로 두었다(Art (standalone)).
for e in spec_new['addedComponents']:
    if key(e) in changed and e['target'] in [x['target'] for x in spec.get('removedObjects', [])]:
        sa = next(o for o in out if o['name'] == e['targetName'] and o.get('folder') == 'Art (standalone)')
        comp(sa, 'StaticMeshComponent')['fields'].update(copy.deepcopy(e['fields'])); n += 1
for nm in ('Exhibition wall | Main Hall partition | Gap fill',):
    src = by_name(N['objects'], nm); dst = Lid[src['id']]
    comp(dst, 'StaticMeshComponent')['fields'] = copy.deepcopy(comp(src, 'StaticMeshComponent')['fields']); n += 1
report.append(f'파티션 메시·유리 재질 교체 {n}개')

# ---------- 2. 07_GiftShop_and_Lounges 인스턴스 ----------
gs_old, gs_new = by_name(O['objects'], 'LV01 Final | 07_GiftShop_and_Lounges'), by_name(N['objects'], 'LV01 Final | 07_GiftShop_and_Lounges')
gs = Lid[gs_new['id']]
old_rm = {x['target'] for x in gs_old['removedObjects']}
added_rm = [x for x in gs_new['removedObjects'] if x['target'] not in old_rm]
have = {x['target'] for x in gs['removedObjects']}
gs['removedObjects'] += [copy.deepcopy(x) for x in added_rm if x['target'] not in have]
gone = {x['target'] for x in gs['removedObjects']}
# 오버라이드: RenderMap에서 바뀐 것만 반영
okey = lambda x: (x['target'], x['component'], x['field'])
o_old, o_new = {okey(x): x for x in gs_old.get('overrides', [])}, {okey(x): x for x in gs_new.get('overrides', [])}
gs['overrides'] = [x for x in gs.get('overrides', []) if not (okey(x) in o_old and okey(x) not in o_new)]
cur = {okey(x): i for i, x in enumerate(gs['overrides'])}
for k, x in o_new.items():
    if o_old.get(k) == x: continue
    if k in cur: gs['overrides'][cur[k]] = copy.deepcopy(x)
    else: gs['overrides'].append(copy.deepcopy(x))
# 숨긴 노드에 붙어 있던 생성 충돌·카메라 차단·자식 정리
dropped = []
for a in list(gs.get('addedObjects', [])):
    if a['target'] in gone:
        for c in a['children']: dropped.append(Lid[c]['name'] if c in Lid else c); delete(c)
        gs['addedObjects'].remove(a)
gs['addedComponents'] = [e for e in gs.get('addedComponents', []) if e['target'] not in gone]
old_ids = {o['id'] for o in O['objects']}
removed_objs = [i for i in old_ids if i not in Nid]          # Staff board.001 등 RenderMap에서 지운 오브젝트
for i in removed_objs:
    for a in gs.get('addedObjects', []):
        if i in a['children']: a['children'].remove(i)
    if i in Lid: dropped.append(Lid[i]['name']); delete(i)
gs['addedObjects'] = [a for a in gs['addedObjects'] if a['children']]
report.append(f'숨긴 glTF 노드 +{len(added_rm)}, 같이 지운 자식 {len(dropped)}: {", ".join(sorted(set(dropped)))}')

# 직원 휴게실 문틀(인스턴스 자식): 새 메시·위치
for nm in ('Staff Lounge return (inside release) | Frame',):
    src = by_name(N['objects'], nm); dst = Lid[src['id']]
    dst['components'] = copy.deepcopy(src['components'])

# ---------- 3. 조명 ----------
def light_fields(src_light):
    f = copy.deepcopy(src_light['fields']); return f
prox_tpl = comp(by_name(out, 'LV01 Art | Guest pendant'), 'ProximityLightComponent')['fields']
for o in O['objects']:
    if o['id'] in Nid and comp(o, 'PointLightComponent') and Nid[o['id']] != o:
        src, dst = Nid[o['id']], Lid[o['id']]
        tfc(dst).update(copy.deepcopy(tfc(src))); tfc(dst)['position'][1] += SHIFT
        comp(dst, 'PointLightComponent')['fields'] = light_fields(comp(src, 'PointLightComponent'))
        comp(dst, 'ProximityLightComponent')['fields']['baseIntensity'] = comp(src, 'PointLightComponent')['fields']['intensity']
new_objs = [o for o in N['objects'] if o['id'] not in old_ids]
nl = 0
for o in new_objs:
    if comp(o, 'PointLightComponent'):
        e = copy.deepcopy(o); tfc(e)['position'][1] += SHIFT; e['folder'] = 'Lighting (LV01 Lounge)'
        pf = copy.deepcopy(prox_tpl); pf['baseIntensity'] = comp(o, 'PointLightComponent')['fields']['intensity']
        e['components'].append({'type': 'ProximityLightComponent', 'fields': pf}); add(e); nl += 1
report.append(f'휴게실 조명 4개 갱신, {nl}개 추가 (ProximityLight · reactToStitch false)')

# ---------- 4. 새 아트 메시 ----------
FUNC_ART = {'LV01 Lounge | Staff_KeyCard'}  # 기능 프리팹 아래로 옮기는 아트
for o in new_objs:
    if comp(o, 'PointLightComponent') or o['name'] in FUNC_ART: continue
    if o['id'] in parent_of and Nid[parent_of[o['id']]]['name'] in FUNC_ART: continue
    e = copy.deepcopy(o)
    if o['id'] not in parent_of:
        tfc(e)['position'][1] += SHIFT; e['folder'] = 'Art (LV01 Lounge)'
    if e.get('children'):
        e['children'] = [c for c in e['children'] if Nid[c]['name'] not in FUNC_ART]
    add(e)

# L_1F 좌표(+86)의 월드 변환
def wl(oid, rot_override=None):
    p, q, s = world(oid, rot_override=rot_override); return [p[0], p[1] + SHIFT, p[2]], q, s
def wid(name): return by_name(N['objects'], name)['id']

# ---------- 5. 기능 오브젝트 ----------
# 5.1 임시 직원 카드: 프리팹 아트를 지민 카드키 메시로 바꾸고 그 자리에 둔다.
card = by_name(out, '임시 직원 카드')
kc = by_name(N['objects'], 'LV01 Lounge | Staff_KeyCard')
kp, kq, _ = wl(kc['id'])
# 프리팹: 기능 +5, 아트 -1.5 → 아트 = 루트 +3.5. 진입점(로컬 +Z 57)이 식탁 남쪽 빈 바닥을 보게 루트는 180°,
# 카드키 메시는 지민 배치 각도를 유지하도록 반대로 돌린다.
CARD_YAW = 180.0
card['transform'] = tf([kp[0], kp[1] - 3.5, kp[2]], yawq(CARD_YAW))
art = copy.deepcopy(kc); tfc(art).update({'position': [0.0, -1.5, 0.0], 'rotationQuaternion': r(qmul(qinv(yawq(CARD_YAW)), kq), 7), 'scale': [1.0, 1.0, 1.0]})
for c in art.get('children', []) or []: add(copy.deepcopy(Nid[c]))
add(art)
card['removedObjects'] = [{'target': '0fcb0518-f47e-45c1-94fa-605cb8ed32d2', 'targetName': 'Art LV01 card key (replaceable)'}]
card['addedObjects'] = [{'target': '518a1812-c7d9-42cb-9515-ef2a49dea389', 'targetName': '임시 직원 카드', 'children': [art['id']]}]
report.append(f'임시 직원 카드 → ({kp[0]:.0f}, {kp[1]:.1f}, {kp[2]:.0f}), 아트 = Staff_KeyCard')

# 5.2 식탁 Block: 새 식탁 자리·크기. 아트는 지민 식탁(독립 메시), 옛 아트 자식은 지운다.
meal = by_name(out, '식탁 (Staff meal table)')
for a in meal.get('addedObjects', []):
    for c in a['children']: delete(c)
meal.pop('addedObjects', None)
tid = wid('LV01 Lounge | Staff_Table'); tp, tq, ts = wl(tid)
lo, hi = mesh_box(mesh_of(Nid[tid]))
yaw = yaw_of(tq)
meal['transform'] = tf([tp[0], 0.0, tp[2]], yawq(yaw))
cx, cz = (lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2
top = min(hi[1] + tp[1] - 12.0, kp[1] - 8.0)  # 카드 상호작용 점이 충돌 안에 묻히지 않게 상판보다 낮게
BLK = ('4e5b8cc6-6b6d-4cbc-8935-ded28a5cd5f3', 'Block · 기능')
set_ov(meal, *BLK, 'TransformComponent', 'position', r([cx, top / 2, cz]))
set_ov(meal, *BLK, 'CollisionContentComponent', 'halfExtents', r([(hi[0] - lo[0]) / 2, top / 2, (hi[2] - lo[2]) / 2]))
report.append(f'식탁 Block → ({tp[0]:.0f}, {tp[2]:.0f}) 상자 {hi[0]-lo[0]:.0f}×{hi[2]-lo[2]:.0f}, 윗면 {top:.0f}')

# 5.3 빈 박스 · 사용설명서: 기능만 새 아트 위치로 (아트는 지민 메시)
# 기능 방향(진입점 = 로컬 +Z)은 벽·소파를 피해 방 안쪽을 보게 정한다: 박스 +X(90°), 설명서 -Z(180°).
for fname, aname, yaw in (('기믹용 인형 빈 박스', 'LV01 Lounge | Guest_DuckPackage', 90.0), ('사용설명서', 'LV01 Lounge | Guest_Instructions', 180.0)):
    f = by_name(out, fname); p, q, _ = wl(wid(aname))
    lo, hi = world_box(mesh_of(by_name(N['objects'], aname)), p, q, [1, 1, 1])
    f['transform'] = tf([p[0], lo[1], p[2]], yawq(yaw))
    report.append(f'{fname} → ({p[0]:.0f}, {lo[1]:.1f}, {p[2]:.0f})')

# 5.4 문: 지민 문짝 메시를 닫힌 각도(문틀 기준 0°)로 문 기능 아래에 둔다.
DOOR_OBJ = '48d7abac-9b02-466f-9a18-27d287d87259'
def leaf_door(door_name, leaf_name):
    door = by_name(out, door_name)
    src = by_name(N['objects'], leaf_name)
    leaf = Lid[src['id']]
    p, q, s = wl(src['id'], rot_override=[0.0, 0.0, 0.0, 1.0])     # 닫힘 = 문틀 회전 그대로
    old_hinge = door['transform']['position']
    door['transform']['position'] = r([p[0], 0.0, p[2]])
    leaf['components'] = copy.deepcopy(src['components'])
    tfc(leaf).update({'position': [0.0, round(p[1], 4), 0.0], 'rotationQuaternion': r(q, 7), 'scale': [1.0, 1.0, 1.0]})
    lo, hi = world_box(mesh_of(src), [0, p[1], 0], q, [1, 1, 1])
    c = [(lo[i] + hi[i]) / 2 for i in range(3)]; h = [max((hi[i] - lo[i]) / 2, 6.75) for i in range(3)]
    set_ov(door, DOOR_OBJ, 'Door · 기능', 'DoorContentComponent', 'collisionOffset', r(c))
    set_ov(door, DOOR_OBJ, 'Door · 기능', 'DoorContentComponent', 'halfExtents', r(h))
    report.append(f'{door_name}: 경첩 ({old_hinge[0]:.1f},{old_hinge[2]:.1f}) → ({p[0]:.1f},{p[2]:.1f}), 문짝 {leaf_name.split("|")[-1].strip()} 닫힘, 충돌 중심 {r(c,1)} 반크기 {r(h,1)}')
leaf_door('판매점 쪽 문 (안에서 열림)', 'Staff Lounge return (inside release) | Door leaf')
leaf_door('계단실 문', 'Down to Basement (LV01_16) | Door leaf')

# ---------- 6. 충돌 (새 가구) ----------
KBLOCK = 'Game/Content/Prefabs/Kit/Block.prefab.json'
passage = by_name(out, '캐비닛 통로'); pp = passage['transform']['position']
CORRIDOR = (pp[0] - 65.0, pp[0] + 65.0, pp[2] - 33.0, pp[2] + 33.0)   # l1f_from_rendermap.passage(half_len 60)와 같은 띠
CRAWL_TOP = 90.0
def block(key, lo, hi):
    if lo[1] < CRAWL_TOP:
        x0, x1, z0, z1 = CORRIDOR
        if lo[0] < x1 and hi[0] > x0 and lo[2] < z1 and hi[2] > z0:
            parts = []
            if hi[1] > CRAWL_TOP + 5: parts.append(('top', [lo[0], CRAWL_TOP, lo[2]], hi))
            if lo[0] < x0 - 3: parts.append(('w', lo, [x0, min(hi[1], CRAWL_TOP), hi[2]]))
            if hi[0] > x1 + 3: parts.append(('e', [x1, lo[1], lo[2]], [hi[0], min(hi[1], CRAWL_TOP), hi[2]]))
            if lo[2] < z0 - 3: parts.append(('s', [max(lo[0], x0), lo[1], lo[2]], [min(hi[0], x1), min(hi[1], CRAWL_TOP), z0]))
            if hi[2] > z1 + 3: parts.append(('n', [max(lo[0], x0), lo[1], z1], [min(hi[0], x1), min(hi[1], CRAWL_TOP), hi[2]]))
            report.append(f'  통로 띠에서 잘라냄: {key} → {[t for t, _, _ in parts]}')
            for t, a, b in parts: block(f'{key}#{t}', a, b)
            return
    iid = newid('col|' + key)
    hx, hy, hz = max(3.0, (hi[0] - lo[0]) / 2), max(5.0, (hi[1] - lo[1]) / 2), max(3.0, (hi[2] - lo[2]) / 2)
    add({'id': iid, 'name': f'Block | {key}', 'folder': 'Collision (generated)', 'prefab': KBLOCK,
         'transform': tf([(lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2]),
         'overrides': [ov(*BLK, 'TransformComponent', 'position', [0.0, round(hy, 3), 0.0]),
                       ov(*BLK, 'CollisionContentComponent', 'halfExtents', r([hx, hy, hz])),
                       ov(*BLK, 'CollisionContentComponent', 'collision', True),
                       ov(*BLK, 'CollisionContentComponent', 'soundPassThrough', True),
                       ov(*BLK, 'CollisionContentComponent', 'designID', ''),
                       ov(*BLK, 'CollisionContentComponent', 'identityOwner', nid(iid + '|' + BLK[0]))],
         'removedObjects': [{'target': '0e2b6844-b60f-4f43-a20a-84bae76422ef', 'targetName': 'Art readable blockout (replaceable)'}]})
    report.append(f'  Block {key}: x {lo[0]:.0f}~{hi[0]:.0f} y {lo[1]:.0f}~{hi[1]:.0f} z {lo[2]:.0f}~{hi[2]:.0f}')
COLLIDE = ('Guest_Settee', 'Guest_SideTable', 'Guest_SideTable_Sofa', 'Staff_Locker', 'PassThrough_Bookcase')
for nm in COLLIDE:
    o = by_name(N['objects'], 'LV01 Lounge | ' + nm); p, q, s = wl(o['id'])
    lo, hi = world_box(mesh_of(o), p, q, s); lo[1] = max(lo[1], 0.0)
    block(nm, lo, hi)
# 통과 책장: 옛 통과 캐비닛처럼 카메라가 책장 뒤로 넘어가지 않게
bk = Lid[wid('LV01 Lounge | PassThrough_Bookcase')]
bk['components'].append({'type': 'CameraCeilingComponent', 'fields': {'blockCamera': True}})

# ---------- 7. 검증 · 저장 (엔진 저장 형식: 탭·CRLF·JS 숫자 표기) ----------
ids = [o['id'] for o in out]; assert len(ids) == len(set(ids)), 'duplicate ids'
refs = [c for o in out for c in (o.get('children') or [])] + \
       [c for o in out for a in (o.get('addedObjects') or []) for c in a['children']]
missing = [c for c in refs if c not in Lid]; assert not missing, missing[:5]
assert len(refs) == len(set(refs)), 'object listed under two parents'

with open(L1F, "wb") as f: f.write((C.ser(L, 0) + '\r\n').encode('utf-8'))
print(f'objects {len(out)}')
print('\n'.join(report))
