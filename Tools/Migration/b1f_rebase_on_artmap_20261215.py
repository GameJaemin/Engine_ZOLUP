# -*- coding: utf-8 -*-
"""L_B1F_Factory를 아트 맵 B1F.json 위에 다시 만든다 (B1F.json 기준).

B1F.json은 읽기만 한다. 결과는 L_B1F_Factory.level.json에 쓴다.

1. 바탕은 B1F.json 전체다 (벽 · 바닥 · 천장 · 문틀 · 조명 · 안개 · 장식 프랍 · 오리 · 컨베이어 · 파쇄기 …).
   B1F.json 쪽 오브젝트는 B1F.json과 같은 ID를 쓴다.
2. L_B1F에서는 게임플레이 오브젝트만 가져온다.
   버리는 것: 예전 셸(B1F Shell/*), 예전에 옮겨 둔 B1F 프랍(B1F Props/Art · Lamps · Ducks · Animated),
   기능 없는 그레이박스 장식(작업등 · 철망 전구 · 굵은 전선 · 망가진 진열대 · CCTV · 급식엘베 · 경사 컨베이어 ·
   화물엘베 표시등 · 예전 파쇄기 충돌 · 벨트 아트 조각), B1F 아트로 바뀌는 카드 리더기 · 문 · 화물엘베 아트.
3. 게임플레이가 맡는 B1F.json 아트는 B1F.json 쪽을 버리고 L_B1F 오브젝트를 그 자리로 옮긴다.
   - 숨는 테이블 13 · 라디오 3: L_B1F에 같은 자리 오브젝트가 있다 (b1f_hiding_tables_20261215.py).
   - 발전기 2 · 배터리 커넥터 2: L_B1F 오브젝트를 아트가 B1F.json 아트와 겹치도록 통째로 옮긴다.
   - 컨베이어 제어판: L_B1F 제어판 아트 중심이 B1F.json 제어판 중심에 오도록 옮긴다.
   - 카드키 3 (제어실 책상 위 전시): L_B1F 카드키 줍기 오브젝트가 있어 버린다.
   - 카드 리더기: B1F.json 묶음 노드에 CardReaderComponent를 붙이고, 상호작용 오브젝트를 그 자리로 옮긴다.
   - 부서지는 문 1 → 인형창고 강화문의 부서짐 아트, 화물 엘리베이터 문 → 직원용 화물엘베 문의 아트.
     (조건은 L_B1F 그대로: broken:doll.shutter, cargo.started.) 부서지는 문 2 · 3은 버린다.
4. 새 벽 기준으로 맞춘다.
   - 문 위 인방이 바뀐 개구부의 문 · 셔터 · 셔터 아트 · 문틀을 새 개구부로 옮기고, 개구부를 채우던 셔터는 폭을 맞춘다.
   - 벨트 위 오브젝트(경로 마커 · 신호탑 · 트리거 · 인형 조각)를 B1F 컨베이어 높이와 길이에 맞춰 옮긴다.
   - 두꺼워진 벽 속에 들어간 오브젝트를 가까운 벽면 밖으로 민다.
5. B1F.json 조명에 ProximityLight를 붙여 시나리오 소등에 반응하게 한다 (L_1F와 같은 방식, 스티치 접근에는 반응 안 함).

다시 실행하면 처음부터 다시 만들지 않는다: 입력 L_B1F는 git HEAD 기준 결과물이 아니라 현재 파일이므로,
이 스크립트는 한 번 실행용이다. 다시 하려면 L_B1F를 이전 커밋으로 되돌린 뒤 실행한다.

실행: python -I Tools/Migration/b1f_rebase_on_artmap_20261215.py
"""
import copy, math, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import l1f_patch_common
from l1f_patch_common import (Level, yawq, compose, gltf, gltf_node_world, load, mesh_box, box_world,
                              node_src, qinv, qmul, qrot, r, yaw_of)

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
SRC = 'Game/Content/Maps/B1F.json'
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
READERS = 'Game/Content/BabyDoll/B1F/Props/B1F_CardReaders/B1F_CardReaders.gltf'
report = []


def say(s): report.append(s)


# ---------- 변환 ----------
IDENT = ([0.0, 0.0, 0.0], [0.0, 0.0, 0.0, 1.0], [1.0, 1.0, 1.0])


def get_tf(o):
    if 'transform' in o:
        t = o['transform']; return (list(t['position']), list(t['rotation']), list(t['scale']))
    for c in o.get('components', []):
        if c['type'] == 'TransformComponent':
            f = c['fields']; return (list(f['position']), list(f['rotationQuaternion']), list(f['scale']))
    return IDENT


def set_tf(o, p=None, q=None, s=None):
    if 'transform' in o:
        t = o['transform']
        if p is not None: t['position'] = r(p)
        if q is not None: t['rotation'] = r(q, 7)
        if s is not None: t['scale'] = r(s, 6)
        return
    for c in o.get('components', []):
        if c['type'] == 'TransformComponent':
            f = c['fields']
            if p is not None: f['position'] = r(p)
            if q is not None: f['rotationQuaternion'] = r(q, 7)
            if s is not None: f['scale'] = r(s, 6)
            return
    raise KeyError(o['name'])


def rigid_inv(t):
    p, q = t[0], t[1]; qi = qinv(q); v = qrot(qi, p)
    return ([-v[0], -v[1], -v[2]], qi, [1.0, 1.0, 1.0])


def rigid(t): return (t[0], t[1], [1.0, 1.0, 1.0])


def norm_q(q):
    n = math.sqrt(sum(x * x for x in q)); return [x / n for x in q]


# ---------- 씬 ----------
class Scene:
    def __init__(self, objs):
        self.out = objs; self.by = {o['id']: o for o in objs}
        self.reparent()

    def reparent(self):
        self.par = {}  # child -> (parent id, prefab node target or None)
        for o in self.out:
            for c in o.get('children') or []: self.par[c] = (o['id'], None)
            for a in o.get('addedObjects') or []:
                for c in a['children']: self.par[c] = (o['id'], a['target'])

    def subtree(self, oid, acc=None):
        acc = [] if acc is None else acc
        o = self.by[oid]; acc.append(o)
        for c in o.get('children') or []: self.subtree(c, acc)
        for a in o.get('addedObjects') or []:
            for c in a['children']: self.subtree(c, acc)
        return acc

    def delete(self, oid):
        if oid not in self.by: return
        for o in self.subtree(oid):
            self.out.remove(o); del self.by[o['id']]
        for o in self.out:
            if oid in (o.get('children') or []): o['children'].remove(oid)
            if o.get('addedObjects'):
                for a in o['addedObjects']:
                    if oid in a['children']: a['children'].remove(oid)
                o['addedObjects'] = [a for a in o['addedObjects'] if a['children']]
                if not o['addedObjects']: del o['addedObjects']
        self.reparent()

    def node_local(self, inst, target):
        """프리팹 인스턴스 안 노드(target)의 인스턴스 기준 변환 (오버라이드 반영)."""
        pf = load(os.path.join(ROOT, inst['prefab']))
        pby = {o['id']: o for o in pf['objects']}
        ppar = {c: o['id'] for o in pf['objects'] for c in o.get('children', [])}
        chain, n = [], target
        while n != pf['rootObject']:
            chain.append(n); n = ppar[n]
        t = IDENT
        for nid_ in reversed(chain):
            p, q, s = get_tf(pby[nid_])
            for x in inst.get('overrides', []):
                if x['target'] == nid_ and x['component'] == 'TransformComponent':
                    if x['field'] == 'position': p = x['value']
                    if x['field'] == 'rotationQuaternion': q = x['value']
                    if x['field'] == 'scale': s = x['value']
            t = compose(t, (p, q, s))
        return t

    def world(self, oid):
        o = self.by[oid]
        if oid not in self.par: return get_tf(o)
        pid, target = self.par[oid]
        base = self.world(pid)
        if target is not None: base = compose(base, self.node_local(self.by[pid], target))
        return compose(base, get_tf(o))

    def mesh_world_box(self, oid):
        o = self.by[oid]
        mesh = next(c['fields']['mesh']['path'] for c in o['components'] if c['type'] == 'StaticMeshComponent')
        lo, hi = mesh_box(ROOT, mesh)
        return box_world(lo, hi, *self.world(oid))

    def named(self, name, pred=None):
        hits = [o for o in self.out if o['name'] == name and (pred is None or pred(o))]
        assert len(hits) == 1, (name, len(hits)); return hits[0]


def gltf_inst_node_world(inst, node_name, inst_world):
    """gltf 인스턴스 노드의 월드 변환과 경계 (노드 TransformComponent 오버라이드 반영, 최상위 노드만)."""
    path = inst['prefab']; key = node_src(path, node_name)
    name, w, mesh = gltf_node_world(ROOT, path)[key]
    p, q, s = w
    for x in inst.get('overrides', []):
        if x['target'] == key and x['component'] == 'TransformComponent':
            if x['field'] == 'position': p = x['value']
            if x['field'] == 'rotationQuaternion': q = x['value']
            if x['field'] == 'scale': s = x['value']
    t = compose(inst_world, (p, q, s))
    box = box_world(*mesh_box(ROOT, path, mesh), *t) if mesh else None
    return t, box


def gltf_group_box(inst, group_name, inst_world):
    """gltf 그룹 노드 아래 메시 전체의 월드 경계."""
    path = inst['prefab']; d = gltf(ROOT, path)
    idx = next(i for i, n in enumerate(d['nodes']) if n.get('name') == group_name)
    want = set(); stack = [idx]
    while stack:
        i = stack.pop(); want.add(d['nodes'][i].get('name', '')); stack += d['nodes'][i].get('children', [])
    lo, hi = [1e9] * 3, [-1e9] * 3
    for k, (name, w, mesh) in gltf_node_world(ROOT, path).items():
        if name not in want or mesh is None: continue
        a, b = box_world(*mesh_box(ROOT, path, mesh), *compose(inst_world, w))
        lo = [min(lo[i], a[i]) for i in range(3)]; hi = [max(hi[i], b[i]) for i in range(3)]
    return lo, hi


def center(box): return [(box[0][i] + box[1][i]) / 2 for i in range(3)]


# ---------- 분류 ----------
_prefab = {}
def prefab(path):
    if path not in _prefab: _prefab[path] = load(os.path.join(ROOT, path))
    return _prefab[path]


def prefab_node(path, name):
    return next(n for n in prefab(path)['objects'] if n['name'] == name)


def ov_value(o, field):
    """오버라이드 → 자기 컴포넌트 → 프리팹 기본값 순서로 읽는다 (프리팹 기본 designID도 잡는다)."""
    v = None
    for x in o.get('overrides', []):
        if x['field'] == field: v = x['value']
    for c in o.get('components', []):
        if field in c.get('fields', {}): v = c['fields'][field]
    if v is None and o.get('prefab', '').endswith('.prefab.json'):
        for n in prefab(o['prefab'])['objects']:
            for c in n.get('components', []):
                if field in c.get('fields', {}) and c['fields'][field] not in ('', None): return c['fields'][field]
    return v


GRAYBOX_DECOR = re.compile(r'^(L2:work_\d+|L2:bulb_\d+|L2:cable_\w+|L2:shelf_\d+|L2:crt_sec|L2:kitchen_lift|'
                           r'L2:belt_A|L2:elev_lamp|L2:shredder|belt\.art\.\d+)$')
OPENING = re.compile(r'Kit/Door|Kit/Shutter|Crawl Passage|Fire Shutter|Shutter Door Frame')
# 기능 없는 L_B1F 표시물 (그레이박스 메시는 이미 지워져 빈 오브젝트). 방 이름 표지 · 셔터 문틀 · 경보탑 아트.
DROP_L_PREFABS = re.compile(r'Level_B1F/(Room Name Sign|Shutter Door Frame|Alarm Tower Art)\.prefab\.json$')
# 배터리 · 연결부 메시는 ObjectUVSet(둘 다)에서 재질에 텍스처가 없다. 같은 메시(꼭짓점 수 · 경계 동일)가
# 텍스처와 함께 BatteryConnector.gltf에 있어 그쪽을 쓴다. 제어판은 텍스처를 구운 B1F ObjectUVSet.
BATTERY_GLTF = 'Game/Content/BabyDoll/B1F/Props/BatteryConnector/BatteryConnector.gltf'
OBJECT_UV_SWAP = {'ObjectUVSet_LB1F.gltf|ControlPanel_Part0': 'ObjectUVSet.gltf|ControlPanel_Cellar_Mesh_Part0'}
for _m in ('Battery_Part0', 'Battery_Part1', 'tripo_mesh_f4629af0_Part0'):
    OBJECT_UV_SWAP[f'ObjectUVSet/ObjectUVSet_LB1F.gltf|{_m}'] = f'BatteryConnector/BatteryConnector.gltf|{_m}'
TOWER_GLTF = 'Game/Content/BabyDoll/B1F/Props/SignalTowerLight/SignalTowerLight.gltf'
DUCK_GLTF = 'Game/Content/BabyDoll/B1F/Props/B1F_WindupDuck/B1F_WindupDuck.gltf'
GLASS_GLTF = 'Game/Content/BabyDoll/B1F/Props/B1F_GlassShards/B1F_GlassShards.gltf'
DROP_L_FOLDERS = ('B1F Shell/', 'B1F Props/Art', 'B1F Props/Lamps', 'B1F Props/Ducks', 'B1F Props/Animated')


def main():
    B = load(os.path.join(ROOT, SRC))
    lv = Level(ROOT, MAP)
    L = Scene(lv.doc['objects'])
    Bs = Scene(copy.deepcopy(B['objects']))
    start_pos = {o['id']: get_tf(o)[0] for o in L.out}  # 옮기기 전 위치

    # ===== 0. 예전 ObjectUVSet 사본(_LB1F) → B1F 원본 ObjectUVSet =====
    nuv = 0
    for o in L.out:
        for c in o.get('components', []):
            m = c.get('fields', {}).get('mesh') if c['type'] == 'StaticMeshComponent' else None
            if not m or 'ObjectUVSet_LB1F.gltf|' not in m['path']: continue
            for k, v in OBJECT_UV_SWAP.items():
                if k in m['path']: m['path'] = m['path'].replace(k, v); nuv += 1; break
    # 배터리 픽업은 몸통(Part0)만 있었다: B1F 배터리처럼 Part1도 같은 자리에 붙인다.
    for o in list(L.out):
        sm = next((c for c in o.get('components', []) if c['type'] == 'StaticMeshComponent'), None)
        if not sm or not sm['fields']['mesh']['path'].endswith('BatteryConnector.gltf|Battery_Part0'): continue
        pid, tgt = L.par[o['id']]
        twin_id = l1f_patch_common.nid('L_B1F|battery part1|' + o['id'])
        if twin_id in L.by: continue
        twin = copy.deepcopy(o); twin['id'] = twin_id; twin['name'] = 'Art: Battery_Part1'
        next(c for c in twin['components'] if c['type'] == 'StaticMeshComponent')['fields']['mesh'] = {'path': f'{BATTERY_GLTF}|Battery_Part1'}
        par = L.by[pid]
        lst = par['children'] if tgt is None else next(a for a in par['addedObjects'] if a['target'] == tgt)['children']
        lst.insert(lst.index(o['id']) + 1, twin_id)
        L.out.insert(L.out.index(o) + 1, twin); L.by[twin_id] = twin; nuv += 1
    L.reparent()
    say(f'배터리 · 연결부 · 제어판 아트 {nuv}개: 텍스처 있는 B1F 메시로 (배터리 · 연결부 = BatteryConnector, 제어판 = ObjectUVSet), 배터리 Part1 추가')

    # ===== B1F.json 쪽: 게임플레이가 맡는 아트 =====
    def b_roots(pred): return [o for o in Bs.out if o['id'] not in Bs.par and pred(o)]
    dropB = {
        '숨는 테이블': b_roots(lambda o: o['name'] == 'Hiding Table (Break)'),
        '라디오': b_roots(lambda o: o.get('folder') == 'Gameplay'),
        '카드키 전시': b_roots(lambda o: o['name'].startswith('CardKey ')),
    }
    for k, v in dropB.items():
        for o in v: Bs.delete(o['id'])
        say(f'B1F.json에서 버림: {k} {len(v)}개')
    b_gen_upper = Bs.by['ae00a0c5-f412-4073-9f49-038ddac0ebea']
    b_gen_lower = Bs.by['5eeb70c2-a8fa-442e-9dc0-e654b2ee1cb4']
    b_conn_upper = Bs.by['176adc44-c6a4-4cce-ab10-a7213f95065c']
    b_conn_lower = Bs.by['294f0180-5904-43fe-83af-e296f67f6e33']
    b_uvset = Bs.named('Object UV Set (ControlPanel, Connector, Battery)')
    b_door1 = Bs.named('부서지는 문')
    b_door2 = Bs.named('부서지는 문 2')
    b_door3 = Bs.named('부서지는 문 3')
    b_cargo = Bs.named('화물 엘리베이터 (문 열림)')
    b_readers = Bs.named('카드 리더기 (블렌더)')

    # 맞출 기준 (B 쪽 아트 월드 변환)
    tgt_gen_upper = get_tf(b_gen_upper)
    tgt_gen_lower = get_tf(b_gen_lower)
    tgt_conn_upper = Bs.world(b_conn_upper['children'][0])
    tgt_conn_lower = Bs.world(b_conn_lower['children'][0])
    _, panel_box = gltf_inst_node_world(b_uvset, 'ControlPanel', get_tf(b_uvset))
    reader_groups = {'belt.panel': '04 Card reader | move group', 'conveyor.reader': '04 Card reader | move group.001',
                     'cargo.reader': '04 Card reader | move group.002'}
    reader_box = {k: gltf_group_box(b_readers, g, get_tf(b_readers)) for k, g in reader_groups.items()}
    for o in (b_gen_upper, b_gen_lower, b_conn_upper, b_conn_lower, b_uvset): Bs.delete(o['id'])
    say('B1F.json에서 버림: 발전기 2 · 배터리 커넥터 2 · 제어판(ObjectUVSet) 1 (L_B1F 오브젝트를 그 자리로 옮김)')

    # ===== L_B1F 쪽: 버릴 것 =====
    dropped = {}
    def dropL(o, why):
        dropped[why] = dropped.get(why, 0) + 1; L.delete(o['id'])
    for o in [o for o in L.out if o['id'] not in L.par]:
        f = o.get('folder') or ''
        if f.startswith(DROP_L_FOLDERS): dropL(o, '예전 셸 · 옮겨 둔 B1F 프랍'); continue
        did = ov_value(o, 'designID') or ''
        if GRAYBOX_DECOR.match(did): dropL(o, '그레이박스 장식'); continue
        if DROP_L_PREFABS.search(o.get('prefab', '')): dropL(o, '방 이름 표지 · 셔터 문틀 · 경보탑 아트 (빈 표시물)'); continue
        if did in ('presentation.b1.doll.shutter.frame', 'presentation.b1.cargo.door.frame'): dropL(o, 'B1F 아트에 들어 있는 문틀'); continue
    for k, v in dropped.items(): say(f'L_B1F에서 버림: {k} {v}개')

    # ===== 4a. 개구부 (문 위 인방) =====
    def wall_boxes(objs, folders):
        out = {}
        for o in objs:
            if not (o.get('folder') or '').startswith(folders) or 'components' not in o: continue
            b = next((c['fields'] for c in o['components'] if c['type'] == 'BoxColliderComponent'), None)
            if not b: continue
            p, q, s = get_tf(o)
            h = [abs(b['localHalfExtents'][i] * s[i]) for i in range(3)]
            c = qrot(q, [b['localCenter'][i] * s[i] for i in range(3)])
            corners = [qrot(q, [x * h[0], y * h[1], z * h[2]]) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
            e = [max(abs(v[i]) for v in corners) for i in range(3)]
            out[o['name']] = ([p[i] + c[i] - e[i] for i in range(3)], [p[i] + c[i] + e[i] for i in range(3)])
        return out
    old_walls = wall_boxes(load(os.path.join(ROOT, MAP))['objects'], ('B1F Shell/Wall',))  # 지우기 전 파일
    new_walls = wall_boxes(Bs.out, ('B1F_Wall',))
    lintels = []
    for n, (lo, hi) in old_walls.items():
        if lo[1] < 150 or n not in new_walls: continue
        nlo, nhi = new_walls[n]
        if all(abs(lo[i] - nlo[i]) < 2 and abs(hi[i] - nhi[i]) < 2 for i in range(3)): continue
        ax = 0 if hi[0] - lo[0] > hi[2] - lo[2] else 2  # 벽을 따라가는 축
        lintels.append((n, ax, lo, hi, nlo, nhi))

    moved_open = []
    for o in [o for o in L.out if o['id'] not in L.par]:
        if not OPENING.search(o.get('prefab', '')): continue  # 개구부에 서는 것만
        p, q, s = get_tf(o)
        for n, ax, lo, hi, nlo, nhi in lintels:
            cx = 2 - ax
            if not (lo[ax] - 20 <= p[ax] <= hi[ax] + 20): continue
            if abs(p[cx] - (lo[cx] + hi[cx]) / 2) > 60 or p[1] > lo[1]: continue
            oc, nc = (lo[ax] + hi[ax]) / 2, (nlo[ax] + nhi[ax]) / 2
            np_ = list(p); np_[ax] = nc + (p[ax] - oc); np_[cx] = (nlo[cx] + nhi[cx]) / 2
            set_tf(o, p=np_)
            # 개구부를 채우던 셔터 · 문은 폭을 새 개구부에 맞춘다
            he = next((x for x in o.get('overrides', []) if x['field'] == 'halfExtents' and x['component'] in ('ShutterContentComponent', 'DoorContentComponent')), None)
            if he:
                local_ax = 0 if abs(qrot(q, [1, 0, 0])[ax]) > 0.7 else 2
                oldh, newh = (hi[ax] - lo[ax]) / 2, (nhi[ax] - nlo[ax]) / 2
                if abs(he['value'][local_ax] - oldh) < 10:
                    v = list(he['value']); v[local_ax] = round(newh + (v[local_ax] - oldh), 1); he['value'] = v
            moved_open.append(f"{o['name']} ({n}: {round(np_[ax] - p[ax])} cm 이동)")
            break
    say('새 개구부로 옮김: ' + ', '.join(moved_open))

    # ===== 3. 발전기 · 커넥터 · 제어판: L_B1F 오브젝트를 B 아트 자리로 =====
    def align(root_name, art_name, target, pred=None):
        root = L.named(root_name, pred)
        art = next(x for x in L.subtree(root['id']) if x['name'] == art_name)
        delta = compose(rigid(target), rigid_inv(rigid(L.world(art['id']))))
        rp, rq, rs = get_tf(root)
        np_, nq, _ = compose(delta, (rp, rq, [1, 1, 1]))
        set_tf(root, p=np_, q=norm_q(nq))
        say(f"{root_name}: {round(math.dist(rp, np_))} cm 이동, {round((yaw_of(nq) - yaw_of(rq) + 540) % 360 - 180)}° 회전")
        return root
    align('동력 발전기', 'Generator (지하홀)', tgt_gen_lower)
    align('상층 동력 발전기', 'Generator', tgt_gen_upper)
    align('상층 연결부 (끊어진 전선 사이)', '연결부 배터리 | Model', tgt_conn_upper)
    align('연결부 (끊어진 전선 사이)', '연결부 배터리 | Model', tgt_conn_lower)

    panel = L.named('컨베이어 제어판')
    art = next(x for x in L.subtree(panel['id']) if x['name'] == 'Art: ControlPanel')
    ob = L.mesh_world_box(art['id'])
    d = [center(panel_box)[0] - center(ob)[0], panel_box[0][1] - ob[0][1], center(panel_box)[2] - center(ob)[2]]
    pp = get_tf(panel)[0]; set_tf(panel, p=[pp[i] + d[i] for i in range(3)])
    say(f'컨베이어 제어판: {round(math.hypot(d[0], d[2]))} cm 이동 (회전은 그대로)')

    # ===== 카드 리더기 =====
    led = {o['name'].split('· ')[-1]: o for o in L.out if o['name'].startswith('카드 리더기 (LED) · ')}
    assert set(led) == set(reader_groups), set(led)
    old_body = {}
    for k, o in led.items():
        body = next(x for x in L.subtree(o['id']) if x['name'] == 'CardReader_Large_Body')
        old_body[k] = center(L.mesh_world_box(body['id']))
    for k, root_name in (('cargo.reader', '카드 리더기'), ('conveyor.reader', '컨베이어 출입문 카드 리더기')):
        root = L.named(root_name)
        d = [center(reader_box[k])[i] - old_body[k][i] for i in range(3)]
        rp = get_tf(root)[0]; set_tf(root, p=[rp[i] + d[i] for i in range(3)])
        for a in root.get('addedObjects', []):
            for c in list(a['children']):
                if L.by[c]['name'].startswith('Art: CardReader_Large'): L.delete(c)
        say(f'{root_name}: B1F 리더기 자리로 {round(math.dist([0, 0, 0], d))} cm 이동')
    for a in panel.get('addedObjects', []):
        for c in list(a['children']):
            if L.by[c]['name'].startswith('Art: CardReader_Large'): L.delete(c)
    added = b_readers.setdefault('addedComponents', [])
    for k, o in led.items():
        f = copy.deepcopy(next(c['fields'] for c in o['components'] if c['type'] == 'CardReaderComponent'))
        g = reader_groups[k]
        added.append({'target': node_src(b_readers['prefab'], g), 'targetName': g, 'type': 'CardReaderComponent', 'fields': f})
        L.delete(o['id'])
    say('카드 리더기 3개: B1F 리더기 묶음 노드에 CardReaderComponent를 붙이고 예전 LV01 리더기 아트를 지움')

    # ===== 문 · 화물엘베 아트 교체 =====
    def adopt(l_root_name, l_art_name, b_obj, condition, target=None):
        root = L.named(l_root_name)
        if l_art_name:
            old = next(a for a in root['addedObjects'] if any(L.by[c]['name'] == l_art_name for c in a['children']))
            target, target_name = old['target'], old['targetName']
            for c in [c for c in old['children'] if L.by[c]['name'] == l_art_name]: L.delete(c)
        else:
            target_name = next(n['name'] for n in prefab(root['prefab'])['objects'] if n['id'] == target)
        entry = next((a for a in root.get('addedObjects', []) if a['target'] == target), None)
        if entry is None:
            entry = {'target': target, 'targetName': target_name, 'children': []}
            root.setdefault('addedObjects', []).append(entry)
        bw = Bs.world(b_obj['id'])
        node = compose(get_tf(root), L.node_local(root, target))
        local = compose(rigid_inv(rigid(node)), bw)
        sub = Bs.subtree(b_obj['id'])
        for x in sub: Bs.out.remove(x); del Bs.by[x['id']]
        obj = sub[0]; obj.pop('folder', None)
        set_tf(obj, p=local[0], q=norm_q(local[1]), s=local[2])
        pa = next(c['fields'] for c in obj['components'] if c['type'] == 'PropAnimationComponent')
        pa['trigger'] = 2; pa['condition'] = condition; pa['hiddenUntil'] = False
        for x in sub: L.out.append(x); L.by[x['id']] = x
        entry['children'].append(obj['id']); L.reparent()
        return root
    adopt('인형창고 강화문', '인형창고 강화문 (Rusty Metal Door)', b_door1, 'broken:doll.shutter')
    say('인형창고 강화문: 아트를 B1F 부서지는 문으로 교체 (broken:doll.shutter일 때 Door_Break 재생)')
    # 부서지는 문 2 · 3: 스티치가 부수는 셔터(진열대 창고 문 · 경비실 문)의 아트로. 셔터는 문 아트 개구부 가운데 · 방향에 맞춘다
    # (셔터 방향 = 문 방향 - 90°, 인형창고 강화문 · 경비실 문과 같은 관계).
    def b_art_box(b_obj):
        lo, hi = [1e9] * 3, [-1e9] * 3
        for x in Bs.subtree(b_obj['id']):
            if not x.get('prefab', '').endswith('.gltf'): continue
            for k, (n, w, m) in gltf_node_world(ROOT, x['prefab']).items():
                if not m: continue
                a, b = box_world(*mesh_box(ROOT, x['prefab'], m), *compose(Bs.world(x['id']), w))
                lo = [min(lo[i], a[i]) for i in range(3)]; hi = [max(hi[i], b[i]) for i in range(3)]
        return lo, hi
    SHUTTER_FN = prefab_node('Game/Content/Prefabs/Kit/Shutter.prefab.json', 'Shutter · 기능')['id']
    for door, name in ((b_door2, '진열대 창고 문'), (b_door3, '경비실 문')):
        sh = L.named(name)
        lo, hi = b_art_box(door)
        sp = get_tf(sh)[0]; c = center((lo, hi))
        yaw = yaw_of(get_tf(door)[1]) - 90.0
        moved = math.dist(sp[::2], c[::2])
        set_tf(sh, p=[c[0], sp[1], c[2]], q=yawq(yaw))
        adopt(name, None, door, 'broken:' + ov_value(sh, 'designID'), target=SHUTTER_FN)
        say(f'{name}: 아트를 B1F {door["name"]}로 (broken:{ov_value(sh, "designID")}일 때 Door_Break), 셔터를 문 개구부로 {round(moved)} cm 옮김')
    cargo = L.named('직원용 화물엘베 문')
    cp = get_tf(cargo)[0]; bp = get_tf(b_cargo)[0]
    set_tf(cargo, p=[cp[0], cp[1], bp[2]])
    adopt('직원용 화물엘베 문', '직원용 화물엘베 (Cargo Elevator)', b_cargo, 'cargo.started')
    say(f'직원용 화물엘베 문: 아트를 B1F 화물 엘리베이터(B1F_Cargo_Doors_Open)로 교체, 문 면을 {round(bp[2] - cp[2])} cm 옮김')

    # ===== 4b. 벨트 =====
    def s_old(z): return 700.0 if z >= 300 else (77.0 if z <= -2700 else 700.0 - (300 - z) * 623.0 / 3000.0)
    def s_new(z): return 700.0 if z >= 190 else (76.0 if z <= -3150 else 700.0 - (190 - z) * 624.0 / 3340.0)
    def z_map(z):
        if z >= 300: return z
        if z >= -2700: return 190 + (z - 300) * 3340.0 / 3000.0
        if z >= -3700: return -3150 + (z + 2700) * 550.0 / 1000.0
        return z
    BELT = re.compile(r'^(ue\.belt\.\d|belt\.start|belt\.finish|belt\.seg\.\d|L2:beltpart_\d|L2:tower_\d|'
                      r'belt\.alarm\.\d|belt\.alarm\.art\.\d|light\.2\.belt\.\d)$')
    belt_moved = 0
    for o in [o for o in L.out if o['id'] not in L.par]:
        if not BELT.match(ov_value(o, 'designID') or ''): continue
        p = get_tf(o)[0]; z2 = z_map(p[2])
        set_tf(o, p=[p[0], p[1] - s_old(p[2]) + s_new(z2), z2]); belt_moved += 1
    say(f'벨트 위 오브젝트 {belt_moved}개를 B1F 컨베이어 높이 · 길이에 맞춤 (경로 마커 · 신호탑 · 트리거 · 인형 조각)')

    # ===== 합치기 =====
    out = Bs.out + L.out
    ids = [o['id'] for o in out]
    dup = {i for i in ids if ids.count(i) > 1}
    assert not dup, [o['name'] for o in out if o['id'] in dup][:6]
    S = Scene(out)

    # ===== 4c. 두꺼워진 벽 속 오브젝트를 밖으로 =====
    walls = [(n, lo, hi) for n, (lo, hi) in new_walls.items()]
    def inside(p, lo, hi): return lo[0] < p[0] < hi[0] and lo[2] < p[2] < hi[2] and lo[1] - 1 <= p[1] <= hi[1]
    pushed = []
    SKIP = re.compile(r'Room Area|Patrol Route|Kit/Door|Kit/Shutter|Crawl Passage|Fire Shutter|Shutter Door Frame')
    for o in [o for o in S.out if o['id'] not in S.par and o['id'] in L.by]:
        if SKIP.search(o.get('prefab', '')) or (o.get('folder') or '') in ('Actors', 'Game Settings'): continue
        p = get_tf(o)[0]
        if any(inside(start_pos[o['id']], lo, hi) for lo, hi in old_walls.values()): continue  # 원래부터 벽 속(창 · 문 자리)
        for n, lo, hi in walls:
            if not inside(p, lo, hi): continue
            ax = 0 if hi[0] - lo[0] < hi[2] - lo[2] else 2  # 얇은 축
            old = old_walls.get(n)
            ref = (old[0][ax] + old[1][ax]) / 2 if old else (lo[ax] + hi[ax]) / 2
            np_ = list(p)
            np_[ax] = (lo[ax] - 5) if p[ax] < ref or (p[ax] == ref and p[ax] - lo[ax] < hi[ax] - p[ax]) else (hi[ax] + 5)
            set_tf(o, p=np_); pushed.append(f"{o['name']} ({n}, {round(abs(np_[ax] - p[ax]))} cm)")
            break
    say('벽 밖으로 민 것: ' + (', '.join(pushed) or '없음'))

    # ===== 5. ProximityLight =====
    nl = 0
    for o in S.out:
        if o['id'] not in Bs.by: continue
        comps = o.get('components', [])
        if any(c['type'] == 'ProximityLightComponent' for c in comps): continue
        light = next((c for c in comps if c['type'] in ('SpotLightComponent', 'PointLightComponent')), None)
        if not light: continue
        base = float(light['fields'].get('intensity', 1.0)); assert base <= 20.0, (o['name'], base)
        comps.append({'type': 'ProximityLightComponent', 'fields': {'mode': 0, 'darkRadiusCm': 1500.0, 'flickerTime': 0.6,
                      'baseIntensity': base, 'switchArt': False, 'reactToStitch': False}})
        nl += 1
    say(f'ProximityLight 붙인 B1F 조명 {nl}개')

    # ===== 6. 셸 충돌을 게임 충돌로 =====
    # 게임(SceneryCollision)은 SceneryFloor/Wall/Prop 프리셋만 바닥 · 벽으로 읽는다. 아트 맵은 BlockAll이라
    # 그대로면 바닥이 하나도 없어 Play가 시작되지 않는다. 예전 L_B1F 셸과 같게 바닥 · 벽 · 문틀을 바꾼다.
    # 천장은 예전 셸처럼 게임 충돌에 넣지 않는다 (BlockAll 그대로).
    SHELL_PRESET = (('B1F_Floor_', 'SceneryFloor'), ('B1F_Wall_', 'SceneryWall'), ('B1F_DoorFrames', 'SceneryWall'))
    # 아트 맵의 계단실은 바닥판 대신 데칼 모델(B1F_Decals)의 계단참 타일(윗면 700, z 910~1384.5)과
    # 1층으로 오르는 디딤판이다. 보이는 것은 그 아트에 맡기고, 걸을 바닥은 충돌만 둔다: 계단참과
    # 윗면이 700인 첫 디딤판(z 1418.5까지). 메시를 같이 두면 계단참 타일과 같은 높이라 z-fighting이 난다.
    stair_id = l1f_patch_common.nid('L_B1F|Floor_U_계단')
    if not any(o['name'].startswith('Floor_U_계단') for o in S.out):
        stair = {'id': stair_id, 'name': 'Floor_U_계단 (충돌만 · 계단참)', 'folder': 'B1F_Floor_Upper', 'components': [
            {'type': 'TransformComponent', 'fields': {'position': [175.0, 690, 1164.25], 'rotationQuaternion': [0, 0, 0, 1], 'scale': [1, 1, 1]}},
            {'type': 'BoxColliderComponent', 'fields': {'collisionPreset': 'BlockAll', 'customCollision': [], 'localCenter': [0, 0, 0], 'localHalfExtents': [250, 10, 254.25]}}]}
        at = max(i for i, o in enumerate(S.out) if (o.get('folder') or '') == 'B1F_Floor_Upper') + 1
        S.out.insert(at, stair); S.by[stair_id] = stair; Bs.by[stair_id] = stair  # 셸로 취급
        say('계단실 바닥 충돌(계단참 + 첫 디딤판)을 추가, 메시는 B1F 계단참 아트')
    np = {}
    for o in S.out:
        if o['id'] not in Bs.by: continue
        preset = next((v for k, v in SHELL_PRESET if (o.get('folder') or '').startswith(k)), None)
        box = next((c for c in o.get('components', []) if c['type'] == 'BoxColliderComponent'), None)
        if preset and box:
            box['fields']['collisionPreset'] = preset; np[preset] = np.get(preset, 0) + 1
    say('셸 충돌 프리셋: ' + ', '.join(f'{k} {v}개' for k, v in np.items()))

    # ===== 7. 남은 L_B1F 아트를 B1F 에셋으로 =====
    # 7a. 임시 큐브 슬롯 (조명 기구 · 상태등 · 통로 입구): 조명과 기능은 남기고 큐브만 지운다.
    slots = [o for o in S.out if o['name'] in ('[slot] Art fixture (replaceable)', '[slot] Art entrance A (replaceable)',
                                              '[slot] Art entrance B (replaceable)')]
    for o in slots: S.delete(o['id'])
    say(f'임시 큐브 슬롯 {len(slots)}개 삭제 (조명 기구 · 상태등 · 통로 입구)')

    # 7b. 신호탑: 큐브 기둥 → B1F SignalTowerLight 전체(불 꺼진 렌즈), 켜지는 칸은 같은 렌즈 메시에 발광 재질을 살짝 크게 겹친다.
    def mesh_center_y(mesh): lo, hi = mesh_box(ROOT, TOWER_GLTF, mesh); return (lo[1] + hi[1]) / 2
    cell_mesh = {'green': 'SM_SignalTowerLight_03_Green', 'orange': 'SM_SignalTowerLight_02_Yellow', 'red': 'SM_SignalTowerLight_01_Red'}
    pitch = mesh_center_y(cell_mesh['red']) - mesh_center_y(cell_mesh['orange'])
    ts = 22.0 / pitch                      # L 신호탑 칸 간격 22 cm에 맞춘 배율
    base = 0.0 - mesh_center_y(cell_mesh['orange']) * ts  # 주황 칸 중심이 신호탑 묶음 원점(0)에 온다
    OVER = 1.04
    ntower = 0
    for o in list(S.out):
        if o['name'] != '[slot] Art tower (replaceable)': continue
        grp = S.by[S.par[o['id']][0]]
        tower = {'id': o['id'], 'name': '신호탑 (B1F SignalTowerLight)', 'prefab': TOWER_GLTF,
                 'transform': {'position': [0.0, r([base])[0], 0.0], 'rotation': [0.0, 0.0, 0.0, 1.0], 'scale': r([ts] * 3, 6)}}
        S.out[S.out.index(o)] = tower; S.by[o['id']] = tower
        def cells(x):
            for c in x.get('children') or []:
                yield S.by[c]; yield from cells(S.by[c])
        for c in cells(grp):
            mm = re.match(r'\[slot\] Art cell (green|orange|red) \(replaceable\)$', c['name'])
            if not mm: continue
            mesh = cell_mesh[mm.group(1)]
            py = 0.0; x = S.by[S.par[c['id']][0]]
            while x['id'] != grp['id']: py += get_tf(x)[0][1]; x = S.by[S.par[x['id']][0]]
            cy = mesh_center_y(mesh)
            set_tf(c, p=[0.0, base + cy * ts - py - cy * ts * OVER, 0.0], s=[ts * OVER] * 3)
            sm = next(k for k in c['components'] if k['type'] == 'StaticMeshComponent')
            sm['fields']['mesh'] = {'path': f'{TOWER_GLTF}|{mesh}'}
            c['name'] = f'신호탑 칸 {mm.group(1)} (B1F 렌즈 + 발광)'
        ntower += 1
    say(f'신호탑 {ntower}개: 큐브 → B1F SignalTowerLight (배율 {ts:.3f}, 켜지는 칸은 같은 렌즈에 발광 재질)')

    # 7c. 오리 인형 미끼: LV01 프록시 메시를 숨기고 B1F 태엽 오리(B1F.json과 같은 0.21배 · 태엽 회전)를 아트 자리에 붙인다.
    DUCK = 'Game/Content/Prefabs/Common/Items/Windup Duck.prefab.json'
    art = prefab_node(DUCK, 'Art (replaceable)')
    b_duck = next(o for o in B['objects'] if o['name'] == '태엽 오리 | Duck_048')
    anim = copy.deepcopy(next(c for c in b_duck['components'] if c['type'] == 'PropAnimationComponent'))
    nduck = 0
    for o in list(S.out):
        if o.get('prefab') != DUCK or any(a['target'] == art['id'] for a in o.get('addedObjects', [])): continue
        did, mid = l1f_patch_common.nid('L_B1F|duck|' + o['id']), l1f_patch_common.nid('L_B1F|duck model|' + o['id'])
        o.setdefault('overrides', []).append({'target': art['id'], 'targetName': art['name'], 'component': 'StaticMeshComponent',
                                              'field': 'mesh', 'value': None})
        o.setdefault('addedObjects', []).append({'target': art['id'], 'targetName': art['name'], 'children': [did]})
        duck = {'id': did, 'name': '태엽 오리 (B1F)', 'children': [mid], 'components': [
            {'type': 'TransformComponent', 'fields': {'position': [0, 0, 0], 'rotationQuaternion': [0, 0, 0, 1], 'scale': [0.21, 0.21, 0.21]}},
            copy.deepcopy(anim)]}
        model = {'id': mid, 'name': '태엽 오리 (B1F) | Model', 'prefab': DUCK_GLTF,
                 'transform': {'position': [0, 0, 0], 'rotation': [0, 0, 0, 1], 'scale': [1, 1, 1]}}
        at = S.out.index(o) + 1
        S.out[at:at] = [duck, model]; S.by[did] = duck; S.by[mid] = model
        nduck += 1
    say(f'오리 인형 미끼 {nduck}개: LV01 프록시 → B1F 태엽 오리')

    # 7d. 유리 파편: 밟는 트리거를 B1F 유리 파편 자리로 옮기고 LV01 유리 메시는 숨긴다 (보이는 유리 = B1F 아트).
    GLASS = 'Game/Content/Prefabs/Level_1F/Broken Glass Patch.prefab.json'
    gart = prefab_node(GLASS, 'Art glass shards (replaceable)')
    b_glass = next(o for o in Bs.out if o.get('prefab') == GLASS_GLTF)
    spots = [compose(get_tf(b_glass), w)[0] for (n, w, m) in gltf_node_world(ROOT, GLASS_GLTF).values() if m]
    patches = [o for o in S.out if o.get('prefab') == GLASS]
    pairs = sorted(((math.dist(get_tf(o)[0][::2], sp[::2]), i, j) for i, o in enumerate(patches) for j, sp in enumerate(spots)))
    used_o, used_s, moves = set(), set(), []
    for dist, i, j in pairs:
        if i in used_o or j in used_s: continue
        used_o.add(i); used_s.add(j); o = patches[i]
        set_tf(o, p=[spots[j][0], get_tf(o)[0][1], spots[j][2]]); moves.append(round(dist))
        if not any(x['target'] == gart['id'] and x['field'] == 'mesh' for x in o.get('overrides', [])):
            o.setdefault('overrides', []).append({'target': gart['id'], 'targetName': gart['name'], 'component': 'StaticMeshComponent',
                                                  'field': 'mesh', 'value': None})
    # 7f. 상층 숨는 테이블(b1f_table_03): 숨기 상호작용을 빼고 B1F 테이블 아트 + 소품 충돌만 둔다. 상층 배터리와
    #     LV2 카드키를 그 상판 위에 나란히 올린다.
    tbl = next(o for o in S.out if o['id'] not in S.par and ov_value(o, 'designID') == 'L2:b1f_table_03')
    model = next(x for x in S.subtree(tbl['id']) if x.get('prefab', '').endswith('_Initial.gltf'))
    mp, mq, ms = S.world(model['id'])
    lo, hi = [1e9] * 3, [-1e9] * 3
    for k, (n, w, m) in gltf_node_world(ROOT, model['prefab']).items():
        if not m: continue
        a, b = box_world(*mesh_box(ROOT, model['prefab'], m), *w)
        lo = [min(lo[i], a[i]) for i in range(3)]; hi = [max(hi[i], b[i]) for i in range(3)]
    # 충돌 상자 윗면은 바닥 위 100 cm: 상판 위 물건을 보는 시선(발 + 105 cm)을 테이블 충돌이 가리지 않게.
    TABLE_BLOCK_TOP = 100.0
    cb = ([(lo[0] + hi[0]) / 2 * ms[0], (lo[1] * ms[1] + TABLE_BLOCK_TOP) / 2, (lo[2] + hi[2]) / 2 * ms[2]],
          [(hi[0] - lo[0]) / 2 * ms[0], (TABLE_BLOCK_TOP - lo[1] * ms[1]) / 2, (hi[2] - lo[2]) / 2 * ms[2]])
    tid, tmid = l1f_patch_common.nid('L_B1F|upper table'), l1f_patch_common.nid('L_B1F|upper table model')
    table = {'id': tid, 'name': '상층 테이블 (B1F · 숨기 없음)', 'folder': tbl.get('folder'), 'children': [tmid], 'components': [
        {'type': 'TransformComponent', 'fields': {'position': r(mp), 'rotationQuaternion': r(mq, 7), 'scale': [1.0, 1.0, 1.0]}},
        {'type': 'BoxColliderComponent', 'fields': {'collisionPreset': 'SceneryProp', 'customCollision': [],
            'localCenter': r(cb[0]), 'localHalfExtents': r(cb[1])}}]}
    tmodel = {'id': tmid, 'name': '상층 테이블 (B1F · 숨기 없음) | Model', 'prefab': model['prefab'],
              'transform': {'position': [0.0, 0.0, 0.0], 'rotation': [0.0, 0.0, 0.0, 1.0], 'scale': r(ms, 6)}}
    at = S.out.index(tbl); S.delete(tbl['id'])
    S.out[at:at] = [table, tmodel]; S.by[tid] = table; S.by[tmid] = tmodel; S.reparent()
    top = mp[1] + hi[1] * ms[1]
    placed = []
    for did, along in (('upper.battery', -30.0), ('card.lv2', 30.0)):
        item = next(o for o in S.out if o['id'] not in S.par and ov_value(o, 'designID') == did)
        ip = S.world(item['id'])[0]
        art_min = min(S.mesh_world_box(x['id'])[0][1] for x in S.subtree(item['id'])
                      if any(c['type'] == 'StaticMeshComponent' and c['fields'].get('mesh') for c in x.get('components', [])))
        off = qrot(mq, [along, 0.0, 0.0])
        set_tf(item, p=[mp[0] + off[0], top + (ip[1] - art_min) + 0.5, mp[2] + off[2]])
        placed.append(f"{item['name']} ({round(math.dist(ip, get_tf(item)[0]))} cm)")
    say(f'상층 숨는 테이블 → 숨기 없는 B1F 테이블 (상판 {round(top)} cm), 위에 올림: ' + ', '.join(placed))

    # 7g. 높이 올린 상호작용물: 기본 상호작용 박스는 물건 기준(위아래 ±180)이라, 바닥보다 높이 올린 물건은 박스가
    #     플레이어 발(바닥) 위로 떠서 닿지 않는다. 바닥부터 물건 위까지 덮는 박스를 명시한다 (물건 둘레 150 cm).
    def floor_box(did, floor_y):
        o = next(o for o in S.out if o['id'] not in S.par and ov_value(o, 'designID') == did)
        wp, wq, ws = S.world(o['id'])
        assert abs(wq[0]) < 1e-3 and abs(wq[2]) < 1e-3, did  # y축 회전만: 로컬 y = 월드 y
        entry = ov_value(o, 'entryPoint')[1] * ws[1]
        low, high = floor_y - 20.0, wp[1] + entry + 80.0
        ref = next(x for x in o['overrides'] if x['field'] == 'designID')
        for f, v in (('interactionBoxCenter', [0.0, ((low + high) / 2 - wp[1]) / ws[1], 0.0]),
                     ('interactionBoxHalf', [150.0 / ws[0], (high - low) / 2 / ws[1], 150.0 / ws[2]])):
            o['overrides'] = [x for x in o['overrides'] if x['field'] != f]
            o['overrides'].append({'target': ref['target'], 'targetName': ref['targetName'], 'component': ref['component'], 'field': f, 'value': r(v)})
        return f"{o['name']} (바닥 위 {round(wp[1] - floor_y)} cm)"
    boxed = [floor_box(did, 700.0) for did in ('upper.battery', 'card.lv2', 'upper.slot')]
    say('바닥까지 닿는 상호작용 박스: ' + ', '.join(boxed))

    # 7h. 읽는 표시물(지도 · 벽보 · 사용법 안내문) 삭제. 진행 조건에 쓰이지 않는다 (poster.read는 아무도 읽지 않음).
    readables = [o for o in S.out if o['id'] not in S.par and ov_value(o, 'role') in ('map', 'sign', 'pamphlet')]
    for o in readables: S.delete(o['id'])
    say(f'지도 · 벽보 · 안내문 {len(readables)}개 삭제: ' + ', '.join(sorted({o["name"] for o in readables})))

    # 7e. 아트 맵에서 같은 평면에 겹친 면 (z-fighting)
    # 천장 두 장이 z -2245~-2225에서 20 cm 겹친다: 뒤쪽 천장을 1 cm 올린다 (겹친 곳은 앞 천장이 보인다).
    ce = next(o for o in S.out if o['name'] == 'Ceil_Hall_10.001')
    p = get_tf(ce)[0]; set_tf(ce, p=[p[0], p[1] + 1.0, p[2]])
    say('z-fighting: 천장 겹침 1 cm 올림')
    say(f'유리 파편 트리거 {len(moves)}개를 B1F 유리 파편 자리로 ({", ".join(map(str, moves))} cm), LV01 유리 메시 숨김')

    # ===== 저장 =====
    folders = []
    for f in [o.get('folder') for o in S.out if o.get('folder')] + list(lv.doc.get('folders', [])):
        if f and f not in folders and not f.startswith(DROP_L_FOLDERS) and any((o.get('folder') or '').startswith(f) for o in S.out):
            folders.append(f)
    lv.doc['objects'] = S.out; lv.doc['folders'] = folders
    lv.out = S.out; lv.by = S.by
    lv.save()
    print(f'오브젝트 {len(S.out)}개 (B1F.json {len(Bs.out)} + L_B1F {len(L.out)})')
    for line in report: print('-', line)


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
