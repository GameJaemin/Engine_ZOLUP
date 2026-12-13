# -*- coding: utf-8 -*-
"""RenderMap 변경을 현재 L_1F_Exhibition에 덧입히는 패치 스크립트들의 공용 함수.

- 좌표: L_1F = RenderMap + (0, 86, 0). glTF → 엔진은 x 반전, ×100.
- 저장: 엔진 저장 형식(탭 · CRLF · JS 숫자 표기) 그대로 써서 바뀐 줄만 diff에 나온다.
"""
import hashlib, json, math, os, re, uuid

SHIFT = 86.0
L1F_PATH = 'Game/Content/Maps/L_1F_Exhibition.level.json'
KBLOCK = 'Game/Content/Prefabs/Kit/Block.prefab.json'
KWALL = 'Game/Content/Prefabs/Kit/Wall.prefab.json'
BLK = ('4e5b8cc6-6b6d-4cbc-8935-ded28a5cd5f3', 'Block · 기능')
WAL = ('0c80d5ba-d6d1-4e4f-93af-1df80a40e8f0', 'Wall · 기능')
BLK_ART = {'target': '0e2b6844-b60f-4f43-a20a-84bae76422ef', 'targetName': 'Art readable blockout (replaceable)'}
WAL_ART = {'target': 'a5a62467-7691-4a96-ab13-095e6485275d', 'targetName': 'Art readable blockout (replaceable)'}
DOOR_OBJ = '48d7abac-9b02-466f-9a18-27d287d87259'

def load(p): return json.load(open(p, encoding='utf-8'))
def nid(s): return str(uuid.UUID(bytes=hashlib.sha256(s.encode()).digest()[:16]))
def esc(n): return n.replace('%', '%25').replace('|', '%7C')
def node_src(gltf, name): return nid(gltf.lower() + '|' + esc(name))
def r(v, n=4): return [round(float(x), n) for x in v]

# ---------- 회전 ----------
def qmul(a, b):
    ax, ay, az, aw = a; bx, by, bz, bw = b
    return [aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz]
def qinv(q): return [-q[0], -q[1], -q[2], q[3]]
def qrot(q, v): return qmul(qmul(q, [v[0], v[1], v[2], 0.0]), qinv(q))[:3]
def yawq(deg): h = math.radians(deg) / 2; return [0.0, math.sin(h), 0.0, math.cos(h)]
def yaw_of(q): return math.degrees(2 * math.atan2(q[1], q[3]))
def compose(parent, child):
    pp, pq, ps = parent; p, q, s = child
    v = qrot(pq, [p[0] * ps[0], p[1] * ps[1], p[2] * ps[2]])
    return [pp[i] + v[i] for i in range(3)], qmul(pq, q), [s[i] * ps[i] for i in range(3)]

# ---------- glTF ----------
_gltf = {}
def gltf(root, path):
    if path not in _gltf: _gltf[path] = load(os.path.join(root, path))
    return _gltf[path]
def mesh_box(root, path, mesh_name=None):
    """메시 로컬 경계 (엔진 단위). path는 'file.gltf|메시' 또는 file + mesh_name."""
    if mesh_name is None: path, mesh_name = path.split('|')
    d = gltf(root, path)
    m = next(m for m in d['meshes'] if m.get('name') == mesh_name)
    lo, hi = [1e9] * 3, [-1e9] * 3
    for prim in m['primitives']:
        a = d['accessors'][prim['attributes']['POSITION']]
        for i in range(3): lo[i] = min(lo[i], a['min'][i]); hi[i] = max(hi[i], a['max'][i])
    return [-hi[0] * 100, lo[1] * 100, lo[2] * 100], [-lo[0] * 100, hi[1] * 100, hi[2] * 100]
def box_world(lo, hi, p, q, s):
    pts = [qrot(q, [x * s[0], y * s[1], z * s[2]]) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]
    return [min(v[i] for v in pts) + p[i] for i in range(3)], [max(v[i] for v in pts) + p[i] for i in range(3)]
def gltf_node_world(root, path):
    """노드 원본 ID → (이름, 인스턴스 기준 변환, 메시 이름)"""
    d = gltf(root, path); par = {}
    for i, n in enumerate(d['nodes']):
        for c in n.get('children', []): par[c] = i
    def loc(i):
        n = d['nodes'][i]; t = n.get('translation', [0, 0, 0]); q = n.get('rotation', [0, 0, 0, 1])
        return [-t[0] * 100, t[1] * 100, t[2] * 100], [q[0], -q[1], -q[2], q[3]], n.get('scale', [1, 1, 1])
    def w(i): return compose(w(par[i]), loc(i)) if i in par else loc(i)
    return {node_src(path, n.get('name', '')): (n.get('name'), w(i), d['meshes'][n['mesh']]['name'] if 'mesh' in n else None)
            for i, n in enumerate(d['nodes'])}
def instance_node_boxes(root, inst):
    """glTF 인스턴스(L_1F 오브젝트)의 메시 노드별 월드 경계"""
    t = inst['transform']; it = (t['position'], t['rotation'], t['scale'])
    out = {}
    for k, (name, w, mesh) in gltf_node_world(root, inst['prefab']).items():
        if mesh is None: continue
        p, q, s = compose(it, w); lo, hi = mesh_box(root, inst['prefab'], mesh)
        out[name] = (k,) + tuple(box_world(lo, hi, p, q, s))
    return out

# ---------- 레벨 편집 ----------
class Level:
    def __init__(self, root, path=L1F_PATH):
        self.root = root; self.path = os.path.join(root, path)
        with open(self.path, 'rb') as f: raw = f.read()
        self.doc = json.loads(raw.decode('utf-8')); self.out = self.doc['objects']; self.by = {o['id']: o for o in self.out}
        # 맵마다 저장 형식이 다르다: L_1F는 엔진 형식, L_B1F는 값마다 한 줄. 원본 형식 그대로 쓴다.
        self.indented = raw == self.indent_text().encode('utf-8')
    def indent_text(self):
        return (json.dumps(self.doc, indent='\t', ensure_ascii=False, separators=(',', ': ')) + '\n').replace('\n', '\r\n')
    def named(self, name): return next(o for o in self.out if o['name'] == name)
    def add(self, o): self.out.append(o); self.by[o['id']] = o; return o
    def delete(self, oid):
        o = self.by.pop(oid, None)
        if not o: return
        self.out.remove(o)
        for c in o.get('children', []) or []: self.delete(c)
        for a in o.get('addedObjects', []) or []:
            for c in a.get('children', []): self.delete(c)
    def detach(self, oid):
        for o in self.out:
            if oid in (o.get('children') or []): o['children'].remove(oid)
            for a in o.get('addedObjects', []) or []:
                if oid in a['children']: a['children'].remove(oid)
            if o.get('addedObjects'): o['addedObjects'] = [a for a in o['addedObjects'] if a['children']]
    def hide_nodes(self, inst, removed):
        """인스턴스에 removedObjects를 더하고, 그 노드에 붙어 있던 자식·컴포넌트·오버라이드를 지운다. 지운 자식 이름 목록을 돌려준다."""
        have = {x['target'] for x in inst.get('removedObjects', [])}
        inst.setdefault('removedObjects', []).extend(dict(x) for x in removed if x['target'] not in have)
        gone = {x['target'] for x in inst['removedObjects']}
        dropped = []
        for a in list(inst.get('addedObjects', []) or []):
            if a['target'] in gone:
                for c in a['children']: dropped.append(self.by[c]['name'] if c in self.by else c); self.delete(c)
                inst['addedObjects'].remove(a)
        if 'addedComponents' in inst: inst['addedComponents'] = [e for e in inst['addedComponents'] if e['target'] not in gone]
        if 'overrides' in inst: inst['overrides'] = [e for e in inst['overrides'] if e['target'] not in gone]
        return dropped
    def save(self):
        ids = [o['id'] for o in self.out]; assert len(ids) == len(set(ids)), 'duplicate ids'
        refs = [c for o in self.out for c in (o.get('children') or [])] + \
               [c for o in self.out for a in (o.get('addedObjects') or []) for c in a['children']]
        missing = [c for c in refs if c not in self.by]; assert not missing, missing[:5]
        assert len(refs) == len(set(refs)), 'object listed under two parents'
        text = self.indent_text() if self.indented else ser(self.doc, 0) + '\r\n'
        with open(self.path, 'wb') as f: f.write(text.encode('utf-8'))

def ov(target, name, component, field, value):
    return {'target': target, 'targetName': name, 'component': component, 'field': field, 'value': value}
def set_ov(o, target, name, component, field, value):
    ovs = o.setdefault('overrides', [])
    ovs[:] = [x for x in ovs if not (x['target'] == target and x['component'] == component and x['field'] == field)]
    ovs.append(ov(target, name, component, field, value))
def tf(p, q=(0, 0, 0, 1), s=(1, 1, 1)): return {'position': r(p), 'rotation': r(q, 7), 'scale': r(s, 6)}

def collision(kind, iid, name, lo, hi):
    """Kit/Block · Kit/Wall 생성 충돌 (l1f_from_rendermap.kit과 같은 모양)"""
    fn, art, pf, sound = (BLK, BLK_ART, KBLOCK, True) if kind == 'block' else (WAL, WAL_ART, KWALL, False)
    hx, hy, hz = max(3.0, (hi[0] - lo[0]) / 2), max(5.0, (hi[1] - lo[1]) / 2), max(3.0, (hi[2] - lo[2]) / 2)
    return {'id': iid, 'name': name, 'folder': 'Collision (generated)', 'prefab': pf,
            'transform': tf([(lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2]),
            'overrides': [ov(*fn, 'TransformComponent', 'position', [0.0, round(hy, 3), 0.0]),
                          ov(*fn, 'CollisionContentComponent', 'halfExtents', r([hx, hy, hz])),
                          ov(*fn, 'CollisionContentComponent', 'collision', True),
                          ov(*fn, 'CollisionContentComponent', 'soundPassThrough', sound),
                          ov(*fn, 'CollisionContentComponent', 'designID', ''),
                          ov(*fn, 'CollisionContentComponent', 'identityOwner', nid(iid + '|' + fn[0]))],
            'removedObjects': [dict(art)]}

# ---------- 엔진 저장 형식 ----------
def fnum(v):
    if v == 0: return '-0.0' if math.copysign(1, v) < 0 else '0.0'
    t = repr(v)
    m = re.match(r'^(-?)(\d)(?:\.(\d+))?e([+-]\d+)$', t)
    if not m: return t
    sign, d0, frac, ex = m.group(1), m.group(2), m.group(3) or '', int(m.group(4))
    if -7 < ex < 21:  # JS 규칙: 1e-7 미만 · 1e21 이상만 지수 표기
        digits = d0 + frac
        if ex < 0: return sign + '0.' + '0' * (-ex - 1) + digits
        digits = digits.ljust(ex + 1, '0'); i = ex + 1
        return sign + digits[:i] + ('.' + digits[i:] if digits[i:] else '.0')
    return f"{sign}{d0}{'.' + frac if frac else ''}e{'-' if ex < 0 else '+'}{abs(ex)}"
def compact(v):
    if isinstance(v, float): return fnum(v)
    if isinstance(v, dict): return '{' + ', '.join(f'{json.dumps(k, ensure_ascii=False)}: {compact(x)}' for k, x in v.items()) + '}'
    if isinstance(v, list): return '[' + ', '.join(compact(x) for x in v) + ']'
    return json.dumps(v, ensure_ascii=False)
def ser(v, lvl):
    if isinstance(v, dict):
        if not v: return '{}'
        return '{\r\n' + ',\r\n'.join(f'{chr(9) * (lvl + 1)}{json.dumps(k, ensure_ascii=False)}: {ser(x, lvl + 1)}' for k, x in v.items()) + '\r\n' + chr(9) * lvl + '}'
    if isinstance(v, list) and v and all(isinstance(x, dict) for x in v): return '[' + ', '.join(ser(x, lvl + 1) for x in v) + ']'
    return compact(v)
