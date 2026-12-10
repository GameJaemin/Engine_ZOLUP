# L_1F_Exhibition을 RenderMap.json 복사본 위에 다시 만든다.
# RenderMap.json은 읽기만 한다. 결과는 Game/Content/Maps/L_1F_Exhibition.level.json에 쓴다.
# 입력: RenderMap 덤프 TSV (SeonEngine.exe --rendermap-dump=Game/Content/Maps/RenderMap.json 결과)
# 사용: python -I Tools/Migration/l1f_from_rendermap.py <repo root> <rendermap dump tsv> [이전 전 L_1F 원본]
import copy, csv, hashlib, json, math, os, sys, uuid

ROOT = sys.argv[1]
DUMP = sys.argv[2]
SHIFT = 86.0
P = lambda *a: os.path.join(ROOT, *a)

def load(p): return json.load(open(P(p), encoding='utf-8'))
def nid(s): return str(uuid.UUID(bytes=hashlib.sha256(s.encode()).digest()[:16]))
def newid(key): return nid('l1f-rendermap|' + key)
def esc(n): return n.replace('%', '%25').replace('|', '%7C')
def node_src(gltf, name): return nid(gltf.lower() + '|' + esc(name))

# ---------- quaternion helpers (x,y,z,w) ----------
def qmul(a, b):
    ax, ay, az, aw = a; bx, by, bz, bw = b
    return [aw*bx+ax*bw+ay*bz-az*by, aw*by-ax*bz+ay*bw+az*bx, aw*bz+ax*by-ay*bx+az*bw, aw*bw-ax*bx-ay*by-az*bz]
def qinv(q): return [-q[0], -q[1], -q[2], q[3]]
def qrot(q, v):
    p = qmul(qmul(q, [v[0], v[1], v[2], 0]), qinv(q)); return p[:3]
def yawq(deg):
    r = math.radians(deg) / 2; return [0.0, math.sin(r), 0.0, math.cos(r)]
def yaw_of(q):
    v = qrot(q, [0, 0, 1]); return math.degrees(math.atan2(v[0], v[2]))
def r(v, n=4): return [round(float(x), n) for x in v]

# ---------- inputs ----------
R = load('Game/Content/Maps/RenderMap.json')
L = json.load(open(sys.argv[3], encoding='utf-8')) if len(sys.argv) > 3 else load('Game/Content/Maps/L_1F_Exhibition.level.json')  # 원본 L_1F (재실행 시 백업본)
rows = list(csv.DictReader(open(DUMP, encoding='utf-8'), delimiter='\t'))
def F(row, *k): return [float(row[x]) for x in k]
def dump(name, root=None):
    hits = [x for x in rows if x['name'] == name and (root is None or x['instanceRoot'] == root)]
    assert len(hits) == 1, (name, root, len(hits))
    return hits[0]

out = copy.deepcopy(R['objects'])
by = {o['id']: o for o in out}
report = []

def referenced():
    s = set()
    for o in out:
        s.update(o.get('children', []))
        for a in o.get('addedObjects', []): s.update(a['children'])
    return s

def set_pos(o, p):
    if 'transform' in o: o['transform']['position'] = r(p)
    else:
        for c in o['components']:
            if c['type'] == 'TransformComponent': c['fields']['position'] = r(p)
def get_pos(o):
    if 'transform' in o: return list(o['transform']['position'])
    for c in o.get('components', []):
        if c['type'] == 'TransformComponent': return list(c['fields']['position'])
    return [0, 0, 0]

# 1. 바닥이 y=0이 되도록 최상위 오브젝트를 +86 올린다.
refs = referenced()
for o in out:
    if o['id'] not in refs:
        p = get_pos(o); p[1] += SHIFT; set_pos(o, p)

def remove_subtree(oid):
    o = by.pop(oid, None)
    if not o: return
    out.remove(o)
    for c in o.get('children', []): remove_subtree(c)
    for a in o.get('addedObjects', []):
        for c in a['children']: remove_subtree(c)
def detach(oid):
    for o in out:
        if oid in o.get('children', []): o['children'].remove(oid)
        for a in o.get('addedObjects', []):
            if oid in a['children']: a['children'].remove(oid)
        o['addedObjects'] = [a for a in o.get('addedObjects', []) if a['children']] if 'addedObjects' in o else None
        if o.get('addedObjects') is None: o.pop('addedObjects', None)
        if 'children' in o and not o['children']: o.pop('children')

inst_by_name = {o['name']: o for o in out if o.get('prefab')}
def remove_node(inst_name, node_name):
    inst = inst_by_name[inst_name]
    src = node_src(inst['prefab'], node_name)
    assert nid(inst['id'] + '|' + src) in {x['id'] for x in rows}, (inst_name, node_name)
    inst.setdefault('removedObjects', []).append({'target': src, 'targetName': node_name})
    for k in ('overrides', 'addedComponents'):
        if k in inst: inst[k] = [x for x in inst[k] if x['target'] != src]
    for a in inst.get('addedObjects', []): assert a['target'] != src, ('node has added children', node_name)

# ---------- prefab paths and fixed source IDs ----------
KDOOR = 'Game/Content/Prefabs/Kit/Door.prefab.json'
KHIDE = 'Game/Content/Prefabs/Kit/Hiding Spot.prefab.json'
KFLOOR = 'Game/Content/Prefabs/Kit/Floor.prefab.json'
KWALL = 'Game/Content/Prefabs/Kit/Wall.prefab.json'
KBLOCK = 'Game/Content/Prefabs/Kit/Block.prefab.json'
DOOR_OBJ, DOOR_ART = '48d7abac-9b02-466f-9a18-27d287d87259', '7107e57a-a622-4ebb-80ac-b3b2825eb8c1'
HIDE_OBJ = '2a3521c1-767b-48a0-bd82-b8d542ea24d6'
HIDE_ARTS = [('162723af-f147-415f-8240-d51a70265226', 'Art readable blockout (replaceable)'),
             ('5de25470-3eff-452f-ae38-71831caadc87', 'Art damaged (replaceable)'),
             ('2633e59d-d0b6-41bc-81fd-69fa56ec32ee', 'Art debris (replaceable)')]
HIDE_ENTRY, HIDE_EXIT = '6a389bd9-6428-4744-8a42-a617aac8cbff', '39551e17-8259-443f-96c9-acf0137628f6'

def ov(target, name, comp, field, value):
    return {'target': target, 'targetName': name, 'component': comp, 'field': field, 'value': value}
def tf(p, q=(0, 0, 0, 1), s=(1, 1, 1)): return {'position': r(p), 'rotation': r(q, 7), 'scale': r(s, 6)}
def comp_tf(p, q=(0, 0, 0, 1), s=(1, 1, 1)):
    return {'type': 'TransformComponent', 'fields': {'position': r(p), 'rotationQuaternion': r(q, 7), 'scale': r(s, 6)}}
def add(entry): out.append(entry); by[entry['id']] = entry; return entry

Lby = {o['id']: o for o in L['objects']}
def Lget(prefix):
    m = [o for o in L['objects'] if o['id'].startswith(prefix)]; assert len(m) == 1, prefix; return m[0]
def Lsubtree(o, acc):
    acc.append(copy.deepcopy(o))
    for c in o.get('children', []): Lsubtree(Lby[c], acc)
    for a in o.get('addedObjects', []):
        for c in a['children']: Lsubtree(Lby[c], acc)
    return acc
def carry(o, skip_fields=()):
    return [copy.deepcopy(x) for x in o.get('overrides', []) if x['field'] not in skip_fields]

# ---------- 2. RenderMap 쪽 교체 대상 정리 ----------
# 화장실 문틀·문짝·매트(WC_*_WovenMat)는 화장실 문 프리팹에 같은 자리로 들어 있어 RenderMap 쪽을 지운다.
for n in ('LV01 | Restroom Women Static', 'LV01 | Restroom Men Static', 'LV01 | Card Reader Large | Staff Door Interior'):
    remove_subtree([o for o in out if o['name'] == n][0]['id'])
for inst, node in [('LV01 Final | 03_MainHall_and_Linkage', 'Exhibition pamphlet (TRG01_04).001'),
                   ('LV01 Final | 03_MainHall_and_Linkage', 'Pamphlet red circle mark.001'),
                   ('LV01 Final | 07_GiftShop_and_Lounges', 'Staff meal and staff-card table.001'),
                   ('LV01 Final | 07_GiftShop_and_Lounges', 'Staff card.001'),
                   ('LV01 Final | 07_GiftShop_and_Lounges', 'Staff card stripe.001'),
                   ('LV01 12-10 | Display_Cases_and_Props', 'BD12 | SM_Radio')]:
    remove_node(inst, node)

# 인스턴스 안 메시는 에디터에서 복사할 수 없다. 복사해 쓸 벽은 인스턴스에서 빼고 같은 월드 자리에
# 독립 Static Mesh 오브젝트로 둔다(메시·재질은 RenderMap이 붙인 그대로, 충돌은 아래 생성이 그대로 만든다).
STANDALONE = [('LV01 Final | 06_Special_Exhibition', 'Exhibition wall | Main Hall partition | 06.001')]
for inst_name, node in STANDALONE:
    inst = inst_by_name[inst_name]
    src = node_src(inst['prefab'], node)
    mesh = [c for c in inst.get('addedComponents', []) if c['target'] == src and c['type'] == 'StaticMeshComponent']
    assert len(mesh) == 1, (inst_name, node)
    row = dump(node, inst_name)
    wp = F(row, 'px', 'py', 'pz'); wp[1] += SHIFT
    remove_node(inst_name, node)
    add({'id': newid('standalone|' + node), 'name': node, 'folder': 'Art (standalone)',
         'components': [comp_tf(wp, F(row, 'qx', 'qy', 'qz', 'qw'), F(row, 'sx', 'sy', 'sz')),
                        {'type': 'StaticMeshComponent', 'fields': {k: v for k, v in copy.deepcopy(mesh[0]['fields']).items() if v is not None}}]})
    report.append(f'독립 Static Mesh로 뺌: {node}')

# 직원통로 카드 문 바깥 소형 리더기: RenderMap 아트에 LED 컴포넌트만 붙인다.
MAT = 'Game/Content/BabyDoll/LV01_CardReader_Large/Materials/MI_CardReader_Large_LED_'
def reader_fields(linked):
    return {'linkedID': linked, 'redOffMaterial': MAT + 'Red_Off.material.json', 'redOnMaterial': MAT + 'Red_On.material.json',
            'greenOffMaterial': MAT + 'Green_Off.material.json', 'greenOnMaterial': MAT + 'Green_On.material.json',
            'redName': 'LED_Red', 'greenName': 'LED_Green', 'showSeconds': 1.5}
g07 = inst_by_name['LV01 Final | 07_GiftShop_and_Lounges']
g07.setdefault('addedComponents', []).append({'target': node_src(g07['prefab'], 'CardReader_Compact_Body.001'),
    'targetName': 'CardReader_Compact_Body.001', 'type': 'CardReaderComponent', 'fields': reader_fields('stairs.door')})

# 천장 아트에 카메라 전용 천장 표시를 붙인다(카메라 팔이 천장 위로 빠지지 않게. 이동·길찾기 영향 없음).
CEILINGS = ['Ceiling and deep cross beams.001', 'Atrium | ceiling around Museum skylight.001',
            'Atrium | Museum vaulted skylight SM_window_05.001', 'Restrooms | continuous ceiling.001',
            'Special Exhibition | continuous L ceiling.001', 'LV01_Plan_Ceilings']  # 엘리베이터 통 위 천장은 유리 통 노드 아래라 인스턴스 대상이 아님
for cname in CEILINGS:
    row = dump(cname)
    inst = by[row['rootID']]
    inst.setdefault('addedComponents', []).append({'target': node_src(inst['prefab'], cname), 'targetName': cname,
        'type': 'CameraCeilingComponent', 'fields': {'blockCamera': True}})
report.append(f'카메라 천장 표시 {len(CEILINGS)}개')

# RenderMap 조명이 시나리오 소등(lightsout/darken)에만 반응하도록 ProximityLight를 붙인다. 스티치 접근에는
# 반응하지 않는다(reactToStitch=False): 스티치 위치가 판마다 달라 조명이 매번 바뀌었다. 세기는 RenderMap 값 그대로.
lights = 0
for o in out:
    for c in list(o.get('components', [])):
        if c['type'] in ('SpotLightComponent', 'PointLightComponent'):
            base = float(c['fields'].get('intensity', 1.0))
            assert base <= 20.0, (o['name'], base)  # baseIntensity 필드 상한
            o['components'].append({'type': 'ProximityLightComponent', 'fields': {'mode': 0, 'darkRadiusCm': 1500.0,
                'flickerTime': 0.6, 'baseIntensity': base, 'switchArt': False, 'reactToStitch': False}})
            lights += 1; break
report.append(f'ProximityLight 부착 조명 {lights}개')

# ---------- 3. 은신 책상 ----------
def hiding(key, name, pos, q, half, art_children, base, old=None, hy=45.0, gap=40.0):
    iid = newid('hide|' + key)
    m = half[2] + gap  # 진입 지점: 플레이어 반경보다 넉넉히 떨어져야 테이블과 겹치지 않는다
    ovs = [ov(HIDE_OBJ, 'Hiding Spot · 기능', 'TransformComponent', 'position', [0.0, hy, 0.0]),
           ov(HIDE_OBJ, 'Hiding Spot · 기능', 'TransformComponent', 'rotationQuaternion', [0.0, 0.0, 0.0, 1.0]),
           ov(HIDE_OBJ, 'Hiding Spot · 기능', 'HidingContentComponent', 'halfExtents', r(half)),
           ov(HIDE_OBJ, 'Hiding Spot · 기능', 'HidingContentComponent', 'entryPoint', [0.0, -hy, m]),
           ov(HIDE_OBJ, 'Hiding Spot · 기능', 'HidingContentComponent', 'exitPoint', [0.0, -hy, m]),
           ov(HIDE_OBJ, 'Hiding Spot · 기능', 'HidingContentComponent', 'hidePoint', [0.0, -hy, 0.0]),
           ov(HIDE_OBJ, 'Hiding Spot · 기능', 'HidingContentComponent', 'hidingExitMask', 15),
           ov(HIDE_OBJ, 'Hiding Spot · 기능', 'HidingContentComponent', 'hidingEntrySideOnly', False),
           ov(HIDE_OBJ, 'Hiding Spot · 기능', 'BoxColliderComponent', 'localCenter', [0.0, -hy, m]),
           ov(HIDE_OBJ, 'Hiding Spot · 기능', 'BoxColliderComponent', 'localHalfExtents', [190.0, 150.0, 175.0]),
           ov(HIDE_ENTRY, '은신 진입 위치', 'TransformComponent', 'position', [0.0, -hy, m]),
           ov(HIDE_ENTRY, '은신 진입 위치', 'TransformComponent', 'rotationQuaternion', [0.0, 0.0, 0.0, 1.0]),
           ov(HIDE_EXIT, '은신 지정 탈출 위치', 'TransformComponent', 'position', [0.0, -hy, m])]
    if old:
        for x in old.get('overrides', []):
            if x['target'] == HIDE_OBJ and x['field'] in ('designID', 'identityOwner', 'interactionRadius'): ovs.append(copy.deepcopy(x))
        if not any(x['field'] == 'designID' for x in old.get('overrides', [])):  # 원본이 프리팹 기본 ID를 쓰던 경우 (스토리 ID)
            ovs.append(ov(HIDE_OBJ, 'Hiding Spot · 기능', 'HidingContentComponent', 'designID', 'L1:lv4qmw2wxfogo'))
    add({'id': iid, 'name': name, 'folder': 'Gameplay', 'prefab': KHIDE, 'transform': tf(pos, q), 'overrides': ovs,
         'removedObjects': [{'target': t, 'targetName': n} for t, n in HIDE_ARTS],
         'addedObjects': [{'target': HIDE_OBJ, 'targetName': 'Hiding Spot · 기능', 'children': art_children}]})
    return iid

STAGES = {
 'Game/Content/Prefabs/BabyDoll/LV01_Display001_Voronoi/Display001_AuthoredStages.prefab.json':
   [('45d322e5-7ef7-5566-a0fa-35804116553b', 'Authored stand Normal', None, 'Game/Content/BabyDoll/LV01_Display001_AuthoredStages/Display001_Authored_Normal.gltf'),
    ('027dfee0-8c2e-5457-a9a7-4bbd76e969ba', 'Authored stand Damaged', 0, 'Game/Content/BabyDoll/LV01_Display001_AuthoredStages/Display001_Authored_Damaged.gltf'),
    ('7ab96d7a-c3a2-5e78-a20a-a8d30731b1ac', 'Authored stand Break', 1, 'Game/Content/BabyDoll/LV01_Display001_AuthoredStages/Display001_Authored_Break.gltf')],
 'Game/Content/Prefabs/BabyDoll/LV01_Display001_Voronoi/Display001_StageArt.prefab.json':
   [('a22830f9-3c3b-5163-a624-7266fe34cb75', 'Display001 Normal', None, 'Game/Content/BabyDoll/LV01_Display001_Voronoi/Display001_Normal.gltf'),
    ('9e0fcdb7-42af-5c8d-b3f5-ffa5483de8be', 'Display001 Damaged', 0, 'Game/Content/BabyDoll/LV01_Display001_Voronoi/Display001_Damaged.gltf'),
    ('0bcf8db7-9a94-5c27-a505-7fd60b2d1507', 'Display001 Fragments', 1, 'Game/Content/BabyDoll/LV01_Display001_Voronoi/Display001_Break.gltf')]}

def stage_table(inst_name, key, label, old):
    inst = [o for o in out if o['name'] == inst_name][0]
    pos, q = list(inst['transform']['position']), inst['transform']['rotation']
    added = {a['target']: a['children'] for a in inst.get('addedObjects', [])}
    kids = []
    for src, sname, stage, gltf in STAGES[inst['prefab']]:
        sid, vid = newid(key + '|' + sname), newid(key + '|' + sname + '|visual')
        comps = [comp_tf([0, -45, 0])]
        if stage is not None: comps.append({'type': 'HideTableStageComponent', 'fields': {'stage': stage}})
        children = [vid] + added.get(src, [])
        add({'id': sid, 'name': sname, 'children': children, 'components': comps})
        add({'id': vid, 'name': sname + ' visual', 'prefab': gltf, 'transform': tf([0, 0, 0])})
        kids.append(sid)
    for a in inst.get('addedObjects', []): a['children'] = []  # plush entries move under the new stage objects
    out.remove(inst); by.pop(inst['id'])
    return hiding(key, label, pos, q, [70.0, 45.0, 42.0], kids, None, old)

T = {'tut': Lget('d45ebde1'), 'tutB': Lget('74bea691'), 'hideA': Lget('4e183f1d'), 'hideC': Lget('df8081df'),
     'break': Lget('da45c21a'), 'meal': Lget('e505463b')}
stage_table('LV01 Gallery | Original breakable 1 | Tutorial table (LV01_08)', 'tut', '튜토리얼 테이블 (LV01_08)', T['tut'])
stage_table('LV01 Gallery | Original breakable 2 | Tutorial table B (LV01_08)', 'tutB', '튜토리얼 테이블 B (LV01_08)', T['tutB'])
stage_table('LV01 Gallery | Display001 Voronoi stages', 'break', '파괴 지정 테이블 (Hide table A)', T['break'])
stage_table('LV01 Gallery | Original breakable 3 | Hide table B (LV01_11)', 'hideB', '테이블 (Hide table B)', T['hideA'])
stage_table('LV01 Gallery | Original breakable 4 | Hide table C (LV01_11)', 'hideC', '테이블 (Hide table C)', T['hideC'])
report.append('은신 테이블 lvm4l1vfz3zfk: RenderMap에 대응 책상이 없어 제외')

# 중앙홀(Atrium) 장식 전시 테이블 두 개도 숨는 곳: RenderMap 아트는 제자리에 두고 같은 자리·회전에
# 은신 기능만 얹는다(충돌도 은신 상자가 맡으므로 아래 충돌 생성에서 뺀다). 상판 아래 높이 0–93cm.
for tname, key, did in [('Atrium | restored ornate display table.001', 'hall|west', 'L1:hallhidewest'),
                        ('Atrium | restored ornate display table right.001', 'hall|east', 'L1:hallhideeast')]:
    row = dump(tname)
    sc = F(row, 'sx', 'sy', 'sz')
    half = [F(row, 'lmaxx', 'lmaxy', 'lmaxz')[0] * sc[0], F(row, 'lmaxx', 'lmaxy', 'lmaxz')[1] * sc[1] / 2, F(row, 'lmaxx', 'lmaxy', 'lmaxz')[2] * sc[2]]
    # 루트는 바닥(1층은 정확히 0), 은신 상자 반높이는 갤러리 테이블과 같은 45: 프리팹의 숨는 자리
    # 높이가 45 기준이라 다르면 숨는 자리가 바닥에서 떠서(1.5cm) 들어갈 수 없다.
    hp = F(row, 'px', 'py', 'pz'); hp[1] = 0.0
    half[1] = 45.0
    # 테이블은 앞뒤 대칭: 은신 앞면(진입 지점, +z)이 벤치·데스크 쪽을 보지 않게 180° 돌려 홀 쪽으로 낸다.
    qx, qy, qz, qw = F(row, 'qx', 'qy', 'qz', 'qw')
    q2 = [0.0, qw, 0.0, -qy]
    # 게임의 충돌 상자는 축 정렬이라 돌아간 테이블에서는 월드 AABB가 된다. 진입 지점은 그 상자 +
    # 플레이어 반경(30) 밖에 둔다.
    import math
    yaw = 2 * math.atan2(q2[1], q2[3])
    c, sn = abs(math.cos(yaw)), abs(math.sin(yaw))
    ext = [c * half[0] + sn * half[2], c * half[2] + sn * half[0]]  # 월드 x, z 반폭
    d = [math.sin(yaw), math.cos(yaw)]  # 로컬 +z의 월드 방향
    t = min((ext[i] + 38.0) / abs(d[i]) for i in range(2) if abs(d[i]) > 1e-3)
    iid = hiding(key, f'홀 전시 테이블 ({"서" if key.endswith("west") else "동"})', hp, q2, half, [], None, None, gap=round(t - half[2], 2))
    e = by[iid]
    e['overrides'] += [ov(HIDE_OBJ, 'Hiding Spot · 기능', 'HidingContentComponent', 'designID', did),
                       ov(HIDE_OBJ, 'Hiding Spot · 기능', 'HidingContentComponent', 'identityOwner', nid(iid + '|' + HIDE_OBJ))]
report.append('홀 전시 테이블 은신 2개 (L1:hallhidewest, L1:hallhideeast)')

def mesh_entry(key, name, row, local_p, local_q=(0, 0, 0, 1), scale=None):
    mats = [{'path': m} for m in row['materials'].split(';') if m]
    s = scale if scale else F(row, 'sx', 'sy', 'sz')
    return add({'id': newid(key), 'name': name, 'components': [comp_tf(local_p, local_q, s),
        {'type': 'StaticMeshComponent', 'fields': {'mesh': {'path': row['mesh']}, 'materials': mats}}]})

meal = dump('Staff meal and staff-card table.001')
mp = F(meal, 'px', 'py', 'pz'); mp[1] += SHIFT; mq = F(meal, 'qx', 'qy', 'qz', 'qw')
art = mesh_entry('meal|art', 'Art: Staff meal table', meal, [0, -34, 0], scale=[1, 1, 1])
# 직원 휴게실 식탁(직원 카드가 놓인 책상)은 숨는 곳이 아니라 그냥 책상: 충돌만 있는 Block.
# 스토리 ID(L1:lv7ns26lrwbqc)는 StoryIDs 검사가 찾으므로 Block에 그대로 옮긴다.
MBLK = ('4e5b8cc6-6b6d-4cbc-8935-ded28a5cd5f3', 'Block · 기능')
add({'id': newid('hide|meal'), 'name': '식탁 (Staff meal table)', 'folder': 'Gameplay', 'prefab': KBLOCK, 'transform': tf(mp, mq),
     # 충돌 윗면은 68cm: 상판(80) 위 직원 카드(71–81)가 상자 안에 묻히면 상호작용 시야선이 막힌다.
     'overrides': [ov(*MBLK, 'TransformComponent', 'position', [0.0, 34.0, 0.0]),
                   ov(*MBLK, 'CollisionContentComponent', 'halfExtents', [66.0, 34.0, 32.0]),
                   ov(*MBLK, 'CollisionContentComponent', 'collision', True),
                   ov(*MBLK, 'CollisionContentComponent', 'soundPassThrough', True),
                   ov(*MBLK, 'CollisionContentComponent', 'designID', 'L1:lv7ns26lrwbqc'),
                   # 설계 ID는 identityOwner가 자기 오브젝트(인스턴스|소스 해시)를 가리킬 때만 유지된다
                   ov(*MBLK, 'CollisionContentComponent', 'identityOwner', nid(newid('hide|meal') + '|' + MBLK[0]))],
     'removedObjects': [{'target': '0e2b6844-b60f-4f43-a20a-84bae76422ef', 'targetName': 'Art readable blockout (replaceable)'}],
     'addedObjects': [{'target': MBLK[0], 'targetName': MBLK[1], 'children': [art['id']]}]})

# ---------- 4. 문 ----------
def kit_door(key, name, pos, q, door_ovs, keep_art=False, art_children=(), old=None, skip=()):
    ovs = carry(old, skip) if old else []
    ovs = [x for x in ovs if not (x['target'] == DOOR_OBJ and x['field'] in [d['field'] for d in door_ovs])]
    e = {'id': newid('door|' + key), 'name': name, 'folder': 'Gameplay', 'prefab': KDOOR, 'transform': tf(pos, q),
         'overrides': ovs + door_ovs}
    if not keep_art: e['removedObjects'] = [{'target': DOOR_ART, 'targetName': 'Art readable blockout (replaceable)'}]
    if art_children: e['addedObjects'] = [{'target': DOOR_OBJ, 'targetName': 'Door · 기능', 'children': list(art_children)}]
    return add(e)
def dov(field, value): return ov(DOOR_OBJ, 'Door · 기능', 'DoorContentComponent', field, value)
def dpos(p): return ov(DOOR_OBJ, 'Door · 기능', 'TransformComponent', 'position', r(p))

# 4.1 영구 잠김 직원통로 문 (RenderMap 문짝은 그대로 둔다)
kit_door('staffpass', '직원통로 문 (잠김)', [-434.8, 0, 1398], yawq(90),
         [dpos([0, 111, 0]), dov('halfExtents', [6.75, 111.0, 58.0])], old=Lget('a356da92'))

# 4.2 화장실 문 → 프리팹
for oldp, prefab, z, nm in (('a4624798', 'Restroom Door Women', 1535.4752, '여자화장실 문'), ('5036811a', 'Restroom Door Men', 1935.5254, '남자화장실 문')):
    o = Lget(oldp)
    add({'id': newid('restroom|' + prefab), 'name': nm, 'folder': 'Gameplay', 'prefab': f'Game/Content/Prefabs/Level_1F/{prefab}.prefab.json',
         'transform': tf([-1575.3228, 0, z]), 'overrides': [x for x in carry(o, ('halfExtents', 'openOffset', 'openYaw', 'position')) if x['target'] == DOOR_OBJ]})

# 4.3 경첩 피벗 문짝 (RenderMap 문짝 이관). 문짝 메시에는 살짝 열린 각도가 구워져 있어 닫힌 각도로 되돌린다.
def fit_close(local_box, closed_box):
    # closed_box(카드 문짝, 닫힘)를 경첩(원점) 기준으로 phi 돌린 AABB가 local_box와 가장 맞는 phi
    best = None
    for i in range(-900, 901):
        phi = i / 10
        c, s = math.cos(math.radians(phi)), math.sin(math.radians(phi))
        pts = [(x * c + z * s, -x * s + z * c) for x in (closed_box[0], closed_box[3]) for z in (closed_box[2], closed_box[5])]
        xs, zs = [p[0] for p in pts], [p[1] for p in pts]
        err = abs(min(xs) - local_box[0]) + abs(max(xs) - local_box[3]) + abs(min(zs) - local_box[2]) + abs(max(zs) - local_box[5])
        if best is None or err < best[1]: best = (phi, err)
    return best
card_leaf = dump('Staff card lock (LV01_16) | Door leaf')
CLOSED = F(card_leaf, 'lminx', 'lminy', 'lminz', 'lmaxx', 'lmaxy', 'lmaxz')

def leaf_door(key, name, leaf_name, frame_name, axis, open_yaw, old, extra=()):
    leaf = dump(leaf_name); lb = F(leaf, 'lminx', 'lminy', 'lminz', 'lmaxx', 'lmaxy', 'lmaxz')
    hinge = F(leaf, 'px', 'py', 'pz'); hinge[1] += SHIFT
    phi, err = fit_close(lb, CLOSED) if axis == '-x' else fit_close(lb, [CLOSED[2], 0, -CLOSED[3], CLOSED[5], 0, -CLOSED[0]])
    w = CLOSED[3] - CLOSED[0]; h = lb[4]
    if axis == '-x': off, half = [-(w / 2), h / 2, -3.0], [w / 2, h / 2, 6.75]
    else: off, half = [3.0, h / 2, w / 2], [6.75, h / 2, w / 2]
    # 문짝 엔트리를 프레임에서 떼어 문 기능 아래로 옮기고 닫힌 각도로 회전
    detach(leaf['id'])
    le = by[leaf['id']]
    for c in le['components']:
        if c['type'] == 'TransformComponent':
            c['fields']['position'] = [0.0, 0.0, 0.0]; c['fields']['rotationQuaternion'] = r(yawq(-phi), 7)
    report.append(f'{name}: 경첩 ({hinge[0]:.0f},{hinge[2]:.0f}), 구워진 열림 {phi:.1f}° 보정 (오차 {err:.1f})')
    return kit_door(key, name, [hinge[0], 0, hinge[2]], [0, 0, 0, 1],
                    [dpos([0, 0, 0]), dov('halfExtents', r(half)), dov('collisionOffset', r(off)), dov('openYaw', float(open_yaw)),
                     dov('openOffset', [0.0, 0.0, 0.0])] + list(extra), art_children=[leaf['id']], old=old,
                    skip=('halfExtents', 'openOffset', 'openYaw', 'collisionOffset', 'position'))

leaf_door('stairs', '직원통로 문 (카드)', 'Staff card lock (LV01_16) | Door leaf', None, '-x', 90, Lget('1afe56ae'))
leaf_door('staffdoor', '판매점 쪽 문 (안에서 열림)', 'Staff Lounge return (inside release) | Door leaf', None, '-x', -90, Lget('b76bd111'))
leaf_door('basement', '계단실 문', 'Down to Basement (LV01_16) | Door leaf', None, '+z', 90, Lget('20718717'))

# 4.4 바리케이드: 무너진 가구 아트를 문 기능 아래로 옮겨, 부서지면 함께 치운다.
furn = [o for o in out if o['name'] == 'LV01 12-10 | Solid collapsed furniture'][0]
fp = list(furn['transform']['position'])
door_y = 110.0
furn['transform']['position'] = r([fp[0] + 1572, fp[1] - door_y, fp[2] - 2510.5])
kit_door('barricade', '가구 바리케이드', [-1572, 0, 2510.5], [0, 0, 0, 1],
         [dpos([0, door_y, 0]), dov('halfExtents', [30.0, 110.0, 73.0]), dov('openOffset', [0.0, 450.0, 0.0]), dov('openYaw', 0.0)],
         art_children=[furn['id']], old=Lget('6a556cb0'), skip=('halfExtents', 'openOffset', 'openYaw', 'position'))

# 4.5 엘리베이터 (탈출 불가): 유리 통 앞을 막는 문
kit_door('elevator', '엘리베이터 (탈출 불가)', [-1362, 0, 4148], [0, 0, 0, 1],
         [dpos([0, 160, 0]), dov('halfExtents', [10.0, 160.0, 82.0])], old=Lget('30aecf4e'),
         skip=('halfExtents', 'position'))

# 4.6 화장실 칸막이 문 6개: glTF 노드를 숨기고 Kit/Door 경첩 아래로 옮긴다.
for inst_name, rootname, tag in (('LV01 Final | 04_West_Restroom', 'LV01 Final | 04_West_Restroom', 'f'),
                                 ('LV01 Final | 05_East_Restroom', 'LV01 Final | 05_East_Restroom', 'm')):
    for k in (1, 2, 3):
        nn = f'Cubicle door 0{k}.003'
        row = dump(nn, rootname)
        remove_node(inst_name, nn)
        q = F(row, 'qx', 'qy', 'qz', 'qw'); s = F(row, 'sx', 'sy', 'sz'); p = F(row, 'px', 'py', 'pz'); p[1] += SHIFT
        lb = F(row, 'lminx', 'lminy', 'lminz', 'lmaxx', 'lmaxy', 'lmaxz')
        hw, ht, th = lb[5] * s[2], lb[4] * s[1], lb[3] * s[0]
        hinge = [p[i] + qrot(q, [0, 0, hw])[i] for i in range(3)]
        # 자유단(로컬 -Z)이 칸 안쪽(월드 -Z)으로 열리는 쪽을 고른다.
        yaw = 90.0 if qrot(qmul(q, yawq(90)), [0, 0, -1])[2] < 0 else -90.0
        art = mesh_entry(f'cubicle|{tag}{k}', f'Art: {nn}', row, [0, p[1], -hw], scale=s)
        e = kit_door(f'cubicle{tag}{k}', f'{"여" if tag == "f" else "남"}자화장실 칸 문 {k}', [hinge[0], 0, hinge[2]], q,
                     [dpos([0, 0, 0]), dov('halfExtents', r([max(th, 3.0), ht / 2, hw])), dov('collisionOffset', r([0, p[1] + ht / 2, -hw])),
                      dov('openYaw', yaw), dov('openOffset', [0.0, 0.0, 0.0]), dov('initiallyLocked', False), dov('requiredKeyID', 0),
                      dov('designID', f'toilet.{tag}.stall{k}'),
                      # 기본 상호작용 상자는 문짝+150cm라 좁은 화장실에서 통로 입구까지 덮는다: 문짝 앞뒤 60cm로 좁힌다.
                      dov('interactionBoxCenter', r([0, p[1] + ht / 2, -hw])),
                      dov('interactionBoxHalf', r([max(th, 3.0) + 60, ht / 2 + 40, hw + 10]))], art_children=[art['id']])

# ---------- 5. 카드·리더기·아이템 ----------
# 5.1 LED 리더기 (직원 휴게실 안, 문 옆) — Inner Door Lever 대체
lever = Lget('8fe32110')
add({'id': newid('reader|large'), 'name': '직원 휴게실 안쪽 카드 리더기 (LED)', 'folder': 'Gameplay',
     'prefab': 'Game/Content/Prefabs/Level_1F/Card Reader Large (LED).prefab.json',
     'transform': tf([-700, 0, 5407]), 'overrides': carry(lever)})
# 5.2 임시 직원 카드 → LV01 아트 프리팹
card = dump('Staff card.001', 'LV01 Final | 07_GiftShop_and_Lounges')
cp = F(card, 'px', 'py', 'pz'); cp[1] += SHIFT - 3.5
add({'id': newid('card1'), 'name': '임시 직원 카드', 'folder': 'Gameplay', 'prefab': 'Game/Content/Prefabs/Level_1F/Staff Card (LV01 art).prefab.json',
     'transform': tf(cp, F(card, 'qx', 'qy', 'qz', 'qw')), 'overrides': carry(Lget('e8abfa44'))})
# 5.3 팸플릿 / 라디오 → 프리팹 (RenderMap 아트 노드는 숨김)
pam = dump('Exhibition pamphlet (TRG01_04).001'); pp = F(pam, 'px', 'py', 'pz'); pp[1] += SHIFT
o = Lsubtree(Lget('8163e2ff'), [])[0]; o['transform'] = tf(pp, F(pam, 'qx', 'qy', 'qz', 'qw')); o['folder'] = 'Gameplay'; add(o)
rad = dump('BD12 | SM_Radio'); rp = F(rad, 'px', 'py', 'pz'); rp[1] += SHIFT - 25.0
o = Lsubtree(Lget('5f57d6f1'), [])[0]; o['transform'] = tf(rp, F(rad, 'qx', 'qy', 'qz', 'qw')); o['folder'] = 'Gameplay'; add(o)
# 5.4 아트만 RenderMap 것을 쓰는 기능 프랍 (프리팹 Box 아트 제거)
for oldp, art_src, art_name, node in (('29ca2da0', 'fcea385a-ce6c-4022-bb59-8ea4af0d396d', 'Art (replaceable)', 'Guest empty package base.001'),
                                      ('8ce48b4d', '7ca34962-e550-434e-b266-4b78da8e4794', 'Art (replaceable)', 'Guest instruction sheet.001')):
    row = dump(node); p = F(row, 'px', 'py', 'pz'); p[1] += SHIFT
    o = Lsubtree(Lget(oldp), [])[0]; o['transform'] = tf(p, yawq(yaw_of(F(row, 'qx', 'qy', 'qz', 'qw')))); o['folder'] = 'Gameplay'
    o['removedObjects'] = [{'target': art_src, 'targetName': art_name}]; add(o)
o = Lsubtree(Lget('997134c7'), [])[0]; o['transform'] = tf([130, 0, 1398], yawq(90)); o['folder'] = 'Gameplay'
o['removedObjects'] = [{'target': '96201b90-81ac-44be-b9f8-13d6bd309ad2', 'targetName': 'Art readable blockout (replaceable)'}]; add(o)
# 5.5 태엽 병아리: RenderMap 인스턴스에 L_1F 기능 설정을 옮긴다.
duck = [o for o in out if o['name'] == 'LV01 12-10 | Windup_Duck'][0]
duck['overrides'] = carry(Lget('9cf45791'))
# 5.6 일방통행 (전시실 → 메인홀): 로컬 +Z가 전시실(월드 -X)
o = Lsubtree(Lget('162d0178'), [])[0]; o['transform'] = tf([-1572, 0, 3785], yawq(-90)); o['folder'] = 'Gameplay'
o.setdefault('overrides', []).append(ov('19e3079b-3454-49e8-8d07-338090375da6', '일방통행', 'PrototypePlacementComponent', 'halfExtents', [72.0, 150.0, 6.75]))
add(o)

# 5.7 통로
PASS = 'acd17a56-3d77-4588-a9fd-1337ef9cee3a'
CORRIDORS = []  # (x0, x1, z0, z1): 기어가는 몸이 지나는 바닥 띠. 생성 충돌은 이 띠의 낮은 부분을 비운다.
def passage(oldp, pos, yaw, half_len, width):
    ax = abs(math.cos(math.radians(yaw))) > 0.7  # 로컬 X(입구→출구)가 월드 X 쪽
    lx, lz = (half_len + 5, 33.0) if ax else (33.0, half_len + 5)
    CORRIDORS.append((pos[0] - lx, pos[0] + lx, pos[2] - lz, pos[2] + lz))
    o = Lsubtree(Lget(oldp), [])[0]; o['transform'] = tf(pos, yawq(yaw)); o['folder'] = 'Gameplay'
    keep = [x for x in o.get('overrides', []) if x['field'] in ('identityOwner', 'designID')]
    o['overrides'] = keep + [ov(PASS, 'Crawl Passage · 기능', 'TransformComponent', 'position', [0.0, 100.0, 0.0]),
        ov(PASS, 'Crawl Passage · 기능', 'PassageContentComponent', 'halfExtents', [6.75, 100.0, width]),
        ov(PASS, 'Crawl Passage · 기능', 'PassageContentComponent', 'entryPoint', [-half_len, -100.0, 0.0]),
        ov(PASS, 'Crawl Passage · 기능', 'PassageContentComponent', 'exitPoint', [half_len, -100.0, 0.0]),
        ov(PASS, 'Crawl Passage · 기능', 'PassageContentComponent', 'hidePoint', [0.0, 50.0, 0.0]),
        # 상호작용 상자(프리팹 기본 ±124×±91)가 두 입구를 모두 덮도록 통로 길이에 맞춘다.
        ov(PASS, 'Crawl Passage · 기능', 'BoxColliderComponent', 'localCenter', [0.0, -100.0, 0.0]),
        ov(PASS, 'Crawl Passage · 기능', 'BoxColliderComponent', 'localHalfExtents', [half_len + 45.0, 100.0, width + 30.0])]
    add(o)
passage('7581963d', [-2160, 0, 1788], 90, 135.0, 70.0)     # 여 → 남 (청소 캐비닛). 남쪽 입구는 덕트 덮개(z 1879) 밖 1923
passage('8359bba6', [-2160, 0, 2215], -90, 165.0, 70.0)    # 남 → 전시실 (덕트 선반)
passage('6ad0e134', [-1335, 0, 5535], 0, 60.0, 45.0)       # 고객 ↔ 직원 휴게실 (통과 캐비닛)
report.append('플레이어 전용 통로(커튼 옆): 결정에 따라 제외')

# ---------- 6. 방 · 트리거 · 마커 (방 단위 비례 이동) ----------
ROOMS = [  # name, old (x0,x1,z0,z1), new (x0,x1,z0,z1)
 ('elevator', (830, 1650, 5100, 5700), (-1529, -1365, 4066, 4230)),
 ('women', (280, 1100, 1200, 2100), (-2322, -1572, 1398, 1773)),
 ('men', (280, 1100, 2100, 3000), (-2322, -1572, 1773, 2148)),
 ('staffroom', (1380, 2480, 7020, 7920), (-1322, -322, 5398, 6148)),
 ('corridor', (2060, 2480, 6420, 7020), (-697, -322, 4898, 5398)),
 ('stair', (2480, 3300, 6420, 7020), (-322, 428, 4898, 5398)),
 ('lounge', (280, 1380, 6420, 7320), (-2322, -1322, 4898, 5648)),
 ('staffA', (1100, 1930, 600, 1200), (-1572, -700, 898, 1398)),
 ('staffB', (1930, 2480, 600, 1200), (-700, -322, 898, 1398)),
 ('storage', (2480, 3300, 0, 1200), (-256, 384, 94, 1398)),
 ('photo', (2480, 3300, 1200, 3000), (-322, 428, 1398, 2148)),
 ('exhibit', (-550, 1100, 3000, 5700), (-2322, -1572, 2148, 4398)),
 ('shop', (280, 3300, 5700, 7020), (-2322, 428, 4398, 4898)),
 ('hall', (1100, 3300, 1200, 5700), (-1572, 428, 1398, 4398))]
ROOM_BY_ID = {'bedffcf8': 'lounge', 'b86a6fa3': 'women', 'd9796447': 'men', '87c4b06a': 'exhibit', '8447b43d': 'hall',
              '6bbeedbe': 'photo', 'ff837ef6': 'staffA', 'f4a8f33a': 'shop', 'b06851ae': 'stair', 'b6fe87cc': 'corridor',
              '28ada8a4': 'staffroom', '8e4e9462': 'storage', '9bf61574': 'staffB', '5529b5af': 'elevator'}
def room_of(x, z):
    for n, o, nw in ROOMS:
        if o[0] <= x <= o[1] and o[2] <= z <= o[3]: return n, o, nw
    return ROOMS[-1]
def map_xz(x, z):
    n, o, nw = room_of(x, z)
    sx, sz = (nw[1] - nw[0]) / (o[1] - o[0]), (nw[3] - nw[2]) / (o[3] - o[2])
    return nw[0] + (x - o[0]) * sx, nw[2] + (z - o[2]) * sz, sx, sz, n

ROOM_PID = 'Game/Content/Prefabs/Level_B1F/Room Area.prefab.json'
for pid, rn in ROOM_BY_ID.items():
    o = Lsubtree(Lget(pid), [])[0]
    nw = [x for x in ROOMS if x[0] == rn][0][2]
    cx, cz, hx, hz = (nw[0] + nw[1]) / 2, (nw[2] + nw[3]) / 2, (nw[1] - nw[0]) / 2, (nw[3] - nw[2]) / 2
    cy = -216.0 if rn == 'stair' else 0.0
    o['transform']['position'] = r([cx, cy, cz]); o['folder'] = '1F Navigation'
    for x in o['overrides']:
        if x['field'] == 'halfExtents': x['value'] = r([hx, 150.0 + (108 if rn == 'stair' else 0), hz])
    add(o)

SPECIAL = {  # 비례 이동 대신 직접 정한 자리 (x, y, z)
 'barricade.approach': (-1440, 0, 2510), 'break.table.approach': (-2110, 0, 3034), 'stairs.approach': (-535, 0, 4830),
 'monster.1': (-1447, 0, 4148), 'player.start': (90, 0, 480), 'f1.exit': (342, -96, 5148), 'TRG01_12': (342, -96, 5148)}
blocks = []  # 생성 충돌(x0,x1,z0,z1)으로 점 오브젝트를 밀어낸다 (아래 7에서 채움)

def map_object(o, push=True):
    t = o['transform']; p = t['position']
    des = next((x['value'] for x in o.get('overrides', []) if x['field'] == 'designID'), None)
    nx, nz, sx, sz, rn = map_xz(p[0], p[2])
    ny = p[1] + (164.0 if rn == 'stair' and p[1] < 0 else 0.0)
    if des in SPECIAL: nx, ny, nz = SPECIAL[des]
    yaw = yaw_of(t['rotation']); swap = abs(math.sin(math.radians(yaw))) > 0.7
    rx, rz = (sz, sx) if swap else (sx, sz)
    sc = t.get('scale', [1, 1, 1])
    if des not in SPECIAL:
        if any(abs(v - 1) > 1e-3 for v in sc): t['scale'] = r([sc[0] * rx, sc[1], sc[2] * rz], 4)
        else:
            for x in o.get('overrides', []):
                if x['field'] == 'halfExtents' and x['value'][0] > 30: x['value'] = r([x['value'][0] * rx, x['value'][1], x['value'][2] * rz])
    t['position'] = r([nx, ny, nz])
    return o

keep_map = []
for o in L['objects']:
    pf = o.get('prefab', '')
    if any(k in pf for k in ('Kit/Trigger', 'Kit/Marker', 'Kit/Player Start', 'Kit/Enemy Start', 'Characters/Stitch', 'Broken Glass Patch')):
        keep_map.append(o)
glass_patch = {}  # designID(또는 id) -> (x, z, 반폭 x, 반폭 z)
for o in keep_map:
    e = Lsubtree(o, [])
    glass = 'Broken Glass Patch' in o.get('prefab', '')
    orig_half = copy.deepcopy([x for x in e[0].get('overrides', []) if x['field'] == 'halfExtents'])
    root = map_object(e[0])
    if root.get('folder', '').startswith('Unreal/') or not root.get('folder'): root['folder'] = 'Gameplay'
    if glass:
        # 예전 맵에서 y=150(유리 트리거 중심 높이)에 있던 패치도 바닥에 놓는다. 방 비례로 늘인 반폭도 원래대로.
        root['transform']['position'][1] = 0.0
        root['overrides'] = [x for x in root.get('overrides', []) if x['field'] != 'halfExtents'] + orig_half
        h = orig_half[0]['value'] if orig_half else [45.0, 1.0, 45.0]
        des = next((x['value'] for x in root['overrides'] if x['field'] == 'designID'), root['id'])
        glass_patch[des] = (root['transform']['position'][0], root['transform']['position'][2], h[0], h[2])
    for x in e: add(x)
# 깨진 유리를 밟을 때 소리: 반복 트리거는 패치 크기(+30cm)만큼만, 첫 패치(TRG01_08 자리)에도 반복 트리거를 둔다.
def trig_set(o, field, value):
    for x in o['overrides']:
        if x['field'] == field: x['value'] = value; return
    raise KeyError(field)
for o in out:
    if o.get('name') in ('glass.repeat', 'glass.repeat.a'):
        tag = {'glass.repeat': 'glass.art.b', 'glass.repeat.a': 'glass.art.c'}[o['name']]
        gx, gz, hx, hz = glass_patch[tag]
        o['transform']['position'] = [round(gx, 4), 0.0, round(gz, 4)]
        trig_set(o, 'halfExtents', [round(hx + 30, 4), 50.0, round(hz + 30, 4)])
first = [k for k in glass_patch if not k.startswith('glass.art')]
src = next(o for o in out if o.get('name') == 'glass.repeat.c')
for k in first:
    gx, gz, hx, hz = glass_patch[k]
    t = copy.deepcopy(src)
    t['id'] = newid('glass.repeat.0|' + k); t['name'] = 'glass.repeat.0'
    t['transform']['position'] = [round(gx, 4), 0.0, round(gz, 4)]
    trig_set(t, 'halfExtents', [round(hx + 30, 4), 50.0, round(hz + 30, 4)])
    trig_set(t, 'designID', 'glass.repeat.0')
    trig_set(t, 'triggerActions', 'noise|glass.repeat.0|1500')
    add(t)
report.append(f'깨진 유리 패치 {len(glass_patch)}개 바닥에 놓음, 반복 소리 트리거 맞춤')
# 순찰 경로 (지점은 월드 좌표 = 경로 루트 원점 기준)
for o in L['objects']:
    if 'Kit/Patrol Route' in o.get('prefab', ''):
        for x in Lsubtree(o, []):
            if x is not None and x['id'] != o['id']:
                for c in x['components']:
                    if c['type'] == 'TransformComponent':
                        p = c['fields']['position']; nx, nz, *_ = map_xz(p[0], p[2]); c['fields']['position'] = r([nx, p[1], nz])
            add(x)
# 레벨 이동: 아래층 착지 위
o = Lsubtree(Lget('fb840186'), [])[0]; o['transform']['position'] = [342.0, -216.0, 5148.0]; add(o)
# 시스템 오브젝트 (프리팹 아님, 최상위): 카메라·맵 설정·조명·청각 등은 그대로
Lrefs = set()
for o in L['objects']:
    Lrefs.update(o.get('children', []))
    for a in o.get('addedObjects', []): Lrefs.update(a['children'])
for o in L['objects']:
    if not o.get('prefab') and o['id'] not in Lrefs and o['id'] not in by:
        for x in Lsubtree(o, []): add(x)
# 옛 1F의 'Map ambient lighting'(단색 SkyLight 0.18)은 끈다. 렌더러는 켜진 SkyLight 하나만 쓰는데, RenderMap의
# HDR SkyLight(0.1)가 로드되기 전·후로 어느 쪽이 먼저 잡히느냐에 따라 환경광이 판마다 달라졌다. 오브젝트(역할 ambient)는 남긴다.
for o in out:
    if o.get('name') == 'Map ambient lighting':
        for c in o.get('components', []):
            if c['type'] == 'SkyLightComponent': c['fields']['enabled'] = False

# ---------- 7. 충돌 생성 ----------
moved_rows = set()
EX_NAME = ('Frame', 'Door leaf', 'closed door', 'Cubicle door', 'LockerDoor', 'Curtain strips', 'curtain rail', 'CastleArch',
           'ceiling', 'Ceiling', 'header', 'lintel', 'infill', 'mask', 'Crawl lining', 'Elevator', 'dado', 'walnut rail',
           'StoragePlaster', 'Staff chair', 'Guest package', 'WC 0', 'Basin', 'CollapsedFurniture', 'plinth', 'threshold',
           'sill', 'inset', 'rug', 'Dado', 'Desk_Countertop', 'Staff meal', 'Staff card', 'pamphlet', 'Pamphlet', 'SM_Radio', 'CardReader', 'Restroom Women',
           'Restroom Men', 'Display001', 'restored ornate display table', 'display plush', 'Pass-through cabinet', 'flange', 'Lighting', 'lantern', 'sconce', 'duct head')
EX_ROOT = ('Windup', 'Original breakable', 'Voronoi', 'Card Reader', 'Authored stand', 'Display001')
gen = {'floor': 0, 'wall': 0, 'block': 0}
CRAWL_TOP = 90.0  # 통로 프리팹 몸체의 passHeight: 이 높이 아래만 비운다
def kit(kind, key, lo, hi, extra=None):
    if kind != 'floor' and lo[1] < CRAWL_TOP:
        for (x0, x1, z0, z1) in CORRIDORS:
            if lo[0] < x1 and hi[0] > x0 and lo[2] < z1 and hi[2] > z0:
                pieces = []
                if hi[1] > CRAWL_TOP + 5: pieces.append(('top', [lo[0], CRAWL_TOP, lo[2]], hi))
                if lo[0] < x0 - 3: pieces.append(('w', lo, [x0, min(hi[1], CRAWL_TOP), hi[2]]))
                if hi[0] > x1 + 3: pieces.append(('e', [x1, lo[1], lo[2]], [hi[0], min(hi[1], CRAWL_TOP), hi[2]]))
                if lo[2] < z0 - 3: pieces.append(('s', [max(lo[0], x0), lo[1], lo[2]], [min(hi[0], x1), min(hi[1], CRAWL_TOP), z0]))
                if hi[2] > z1 + 3: pieces.append(('n', [max(lo[0], x0), lo[1], z1], [min(hi[0], x1), min(hi[1], CRAWL_TOP), hi[2]]))
                report.append(f'통로 띠에서 충돌 잘라냄: {key} → {[p[0] for p in pieces]}')
                last = None
                for tag, a, b in pieces: last = kit(kind, f'{key}#{tag}', a, b, extra)
                return last
    cx, cz = (lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2
    hx, hz = max(3.0, (hi[0] - lo[0]) / 2), max(3.0, (hi[2] - lo[2]) / 2)
    iid = newid('col|' + key)
    if kind == 'floor':
        # 1층 바닥은 정확히 0: 몇 mm 다른 바닥 하나가 있으면 길찾기 격자가 '평평'하지 않게 되어
        # 모든 연결을 전체 장애물과 검사한다(격자 생성 5초, 첫 경로 수백 ms).
        top = 0.0 if abs(hi[1]) <= 5 else hi[1]
        e = {'prefab': KFLOOR, 'transform': tf([cx, top, cz]), 'overrides': [
            ov('9c0c1f95-6e6b-40f2-abdc-a20bf9a2b715', 'Floor', 'GroundContentComponent', 'halfExtents', r([hx, 10.0, hz])),
            ov('9c0c1f95-6e6b-40f2-abdc-a20bf9a2b715', 'Floor', 'GroundContentComponent', 'identityOwner', iid)],
             'removedObjects': [{'target': 'bae09acf-85cd-4f49-9504-da3ec4f95c65', 'targetName': 'Art (replaceable)'}]}
    else:
        hy = max(5.0, (hi[1] - lo[1]) / 2)
        fid, nm, art = (('0c80d5ba-d6d1-4e4f-93af-1df80a40e8f0', 'Wall · 기능', 'a5a62467-7691-4a96-ab13-095e6485275d') if kind == 'wall'
                        else ('4e5b8cc6-6b6d-4cbc-8935-ded28a5cd5f3', 'Block · 기능', '0e2b6844-b60f-4f43-a20a-84bae76422ef'))
        e = {'prefab': KWALL if kind == 'wall' else KBLOCK, 'transform': tf([cx, lo[1], cz]), 'overrides': [
            ov(fid, nm, 'TransformComponent', 'position', [0.0, round(hy, 3), 0.0]),
            ov(fid, nm, 'CollisionContentComponent', 'halfExtents', r([hx, hy, hz])),
            ov(fid, nm, 'CollisionContentComponent', 'collision', True),
            ov(fid, nm, 'CollisionContentComponent', 'soundPassThrough', kind == 'block'),
            ov(fid, nm, 'CollisionContentComponent', 'identityOwner', iid)],
             'removedObjects': [{'target': art, 'targetName': 'Art readable blockout (replaceable)'}]}
        blocks.append((lo[0], hi[0], lo[2], hi[2]))
    if extra: e['overrides'] += extra
    e.update({'id': iid, 'name': f'{kind.capitalize()} | {key}'[:120], 'folder': 'Collision (generated)'})
    add(e); gen[kind] += 1
    return e

for row in rows:
    if 'mesh' not in row['kind'] or any(k in row['name'] for k in EX_NAME) or any(k in row['instanceRoot'] for k in EX_ROOT):
        continue
    lo = F(row, 'minx', 'miny', 'minz'); hi = F(row, 'maxx', 'maxy', 'maxz'); lo[1] += SHIFT; hi[1] += SHIFT
    s = [hi[i] - lo[i] for i in range(3)]
    key = row['id']
    if (s[1] <= 16 and min(s[0], s[2]) >= 100 and -5 <= hi[1] <= 5) or 'landing' in row['name']:
        kit('floor', key, lo, hi)
    elif s[1] >= 150 and lo[1] <= 10 and min(s[0], s[2]) <= 40:
        kit('wall', key, lo, hi)
    elif lo[1] <= 20 and s[1] >= 40 and max(s[0], s[2]) >= 40:
        kit('block', key, lo, hi)
# 원형 안내 데스크: 경계 상자 하나로 막으면 안쪽(TRG01_03)에 못 들어가므로, 메시 꼭짓점이 있는 구간마다
# 링 조각 블록(10°)을 놓는다(북서쪽 출입구는 비어 있음).
def gltf_points(path, mesh_name):
    import struct
    d = json.load(open(P(path), encoding='utf-8'))
    mi = [i for i, m in enumerate(d['meshes']) if m.get('name') == mesh_name][0]
    bufs = [open(os.path.join(os.path.dirname(P(path)), b['uri']), 'rb').read() for b in d['buffers']]
    pts = []
    for prim in d['meshes'][mi]['primitives']:
        a = d['accessors'][prim['attributes']['POSITION']]; bv = d['bufferViews'][a['bufferView']]
        off = bv.get('byteOffset', 0) + a.get('byteOffset', 0); st = bv.get('byteStride', 12)
        pts += [struct.unpack_from('<fff', bufs[bv['buffer']], off + k * st) for k in range(a['count'])]
    return pts
desk = dump('Desk_Countertop.001')
dpath, dmesh = desk['mesh'].split('|')
dq, ds, dp = F(desk, 'qx', 'qy', 'qz', 'qw'), F(desk, 'sx', 'sy', 'sz'), F(desk, 'px', 'py', 'pz')
ring = []
for v in gltf_points(dpath, dmesh):
    w = qrot(dq, [v[0] * 100 * ds[0], v[1] * 100 * ds[1], v[2] * 100 * ds[2]])
    if 20 < w[1] + dp[1] + SHIFT < 95: ring.append((w[0], w[2]))
r_out = max(math.hypot(x, z) for x, z in ring); r_in = r_out - 75
dlo, dhi = F(desk, 'miny')[0] + SHIFT, F(desk, 'maxy')[0] + SHIFT
SEG = 10.0
for k in range(int(360 / SEG)):
    a0 = math.radians(k * SEG)
    hits = sum(1 for x, z in ring if math.hypot(x, z) > r_in - 15 and
               abs((math.atan2(x, z) - a0 + math.pi) % (2 * math.pi) - math.pi) < math.radians(SEG / 2))
    if hits < 20: continue
    rm = (r_in + r_out) / 2; c = [dp[0] + rm * math.sin(a0), 0, dp[2] + rm * math.cos(a0)]
    half_t = rm * math.tan(math.radians(SEG / 2)) + 3
    e = kit('block', f'reception desk {k}', [c[0] - half_t, max(0.0, dlo), c[2] - 37.5], [c[0] + half_t, dhi, c[2] + 37.5])
    e['transform']['rotation'] = r(yawq(k * SEG), 7)  # 로컬 Z = 반지름 방향
    blocks.pop()
report.append(f'안내 데스크 링 블록 (반지름 {r_out:.0f})')

# 계단: 착지(0) → 아래 착지(-216), +X로 내려간다. Floor는 로컬 +Z로 groundRise만큼 올라가므로 -90° 회전.
iid = newid('col|stairs')
add({'id': iid, 'name': 'Floor | Basement stair ramp', 'folder': 'Collision (generated)', 'prefab': KFLOOR,
     'transform': tf([51.5, -216.0, 5148.0], yawq(-90)), 'overrides': [
        ov('9c0c1f95-6e6b-40f2-abdc-a20bf9a2b715', 'Floor', 'GroundContentComponent', 'halfExtents', [250.0, 10.0, 203.5]),
        ov('9c0c1f95-6e6b-40f2-abdc-a20bf9a2b715', 'Floor', 'GroundContentComponent', 'groundRise', 216.0),
        ov('9c0c1f95-6e6b-40f2-abdc-a20bf9a2b715', 'Floor', 'GroundContentComponent', 'identityOwner', iid)],
     'removedObjects': [{'target': 'bae09acf-85cd-4f49-9504-da3ec4f95c65', 'targetName': 'Art (replaceable)'}]})
# 엘리베이터 유리 통 3면 + 통과 캐비닛 틈 막기
kit('block', 'elevator north', [-1529, 0, 4066], [-1365, 300, 4080])
kit('block', 'elevator south', [-1529, 0, 4216], [-1365, 300, 4230])
kit('block', 'elevator west', [-1529, 0, 4066], [-1515, 300, 4230])
report.append(f"생성 충돌: 바닥 {gen['floor'] + 1}(계단 경사 포함), 벽 {gen['wall']}, 블록 {gen['block']}")

# 점 오브젝트가 충돌 안에 있으면 가장 가까운 면 밖으로 민다.
pushed = 0
for o in out:
    pf = o.get('prefab', '')
    if not any(k in pf for k in ('Kit/Marker', 'Kit/Player Start', 'Kit/Enemy Start')) and not o['name'].startswith('1f.'):
        continue
    p = get_pos(o)
    for b in blocks:
        if b[0] < p[0] < b[1] and b[2] < p[2] < b[3]:
            d = [(p[0] - b[0], 0, b[0] - 30), (b[1] - p[0], 0, b[1] + 30), (p[2] - b[2], 2, b[2] - 30), (b[3] - p[2], 2, b[3] + 30)]
            _, axis, v = min(d); p[axis] = v; set_pos(o, p); pushed += 1
report.append(f'충돌 안에서 밀어낸 마커·시작점 {pushed}개')

# Kit 프리팹에는 고정 designID가 들어 있다(Floor ../floor0, Wall ../wall0, Door, Hiding Spot).
# 새로 만든 인스턴스가 덮어쓰지 않으면 같은 ID가 겹쳐 맵이 뜨지 않으므로 빈 값으로 덮는다.
KIT_FN = {KFLOOR: ('9c0c1f95-6e6b-40f2-abdc-a20bf9a2b715', 'Floor', 'GroundContentComponent'),
          KWALL: ('0c80d5ba-d6d1-4e4f-93af-1df80a40e8f0', 'Wall · 기능', 'CollisionContentComponent'),
          KDOOR: (DOOR_OBJ, 'Door · 기능', 'DoorContentComponent'),
          KHIDE: (HIDE_OBJ, 'Hiding Spot · 기능', 'HidingContentComponent')}
blanked = 0
for o in out:
    fn = KIT_FN.get(o.get('prefab'))
    if fn and not any(x['field'] == 'designID' and x['target'] == fn[0] for x in o.get('overrides', [])):
        o.setdefault('overrides', []).append(ov(fn[0], fn[1], fn[2], 'designID', '')); blanked += 1
report.append(f'Kit 기본 designID를 비운 인스턴스 {blanked}개')

# designID는 identityOwner가 자기 오브젝트 ID일 때만 유지된다(PrototypeMapComponent). 옮기거나 새로 만든
# 인스턴스는 ID가 바뀌므로 소유자를 실제 오브젝트 ID(인스턴스 안이면 nid(인스턴스|원본))로 다시 적는다.
# 원본 ID 그대로 옮긴 오브젝트(RenderMap·L_1F)는 소유자가 이미 맞다(중첩 프리팹은 공식이 달라 건드리면 깨진다).
# 이 스크립트가 새로 만든 인스턴스와, L_1F 설정을 넘겨받은 태엽 병아리만 다시 적는다.
kept_ids = {o['id'] for o in R['objects']} | {o['id'] for o in L['objects']}
owners = 0
for o in out:
    if o['id'] in kept_ids and o is not duck: continue
    for x in o.get('overrides', []):
        if x['field'] == 'identityOwner':
            want = nid(o['id'] + '|' + x['target'])
            if x['value'] != want: x['value'] = want; owners += 1
    for c in o.get('components', []):
        if 'identityOwner' in c.get('fields', {}) and c['fields']['identityOwner'] != o['id']:
            c['fields']['identityOwner'] = o['id']; owners += 1
report.append(f'identityOwner 재지정 {owners}개')

# ---------- 7b. 좁은 방 카메라 가림 ----------
# 화장실 아트(벽·덕트 인방·로커·칸막이 레일 등)와 통로 둘레 마스크는 이동 충돌이 없거나 충돌 상자보다 커서
# 카메라가 그 뒤로 들어가 플레이어를 가린다. 메시 삼각형으로 카메라 팔만 막는다(이동·길찾기·소리는 그대로).
CAM_ROOMS = ('LV01 Final | 04_West_Restroom', 'LV01 Final | 05_East_Restroom')
CAM_NODES = ('Gallery restroom wall | crawl header mask.001', 'Gallery restroom facing | duct head.001',
             'Gallery | infill from Hall partition to ceiling.001')
CAM_SKIP = ('Cubicle door', 'LockerDoor', 'Light', 'lamp', 'Vent | louver')  # 움직이는 문짝·작은 장식은 제외
row_by_id = {x['id']: x for x in rows}
cam_n = 0
def near_passage(row):
    # 통로 입구 둘레(통과 캐비닛·문틀·인방): 기어 나올 때 카메라가 그 뒤로 지나가지 않게 한다.
    if not row['minx']: return False
    x0, y0, z0 = float(row['minx']), float(row['miny']) + SHIFT, float(row['minz'])
    x1, y1, z1 = float(row['maxx']), float(row['maxy']) + SHIFT, float(row['maxz'])
    if y0 > 260 or y1 < 5 or max(x1 - x0, z1 - z0) > 600: return False
    return any(x1 > a - 120 and x0 < b + 120 and z1 > c - 120 and z0 < d + 120 for a, b, c, d in CORRIDORS)
cam_seen = set()
for row in rows:
    if 'mesh' not in row['kind'] or row['name'] == '': continue
    if not (row['instanceRoot'] in CAM_ROOMS or row['name'] in CAM_NODES or near_passage(row)): continue
    if any(k in row['name'] for k in CAM_SKIP): continue
    inst = by.get(row['rootID'])
    if inst is None: continue
    removed = {x['target'] for x in inst.get('removedObjects', [])}
    chain, cur, ok = [], row, True
    while cur is not None:  # 조상 노드가 제거(프리팹으로 교체)됐으면 대상이 없다
        if cur['id'] == row['rootID']: break
        if node_src(inst['prefab'], cur['name']) in removed: ok = False; break
        cur = row_by_id.get(cur['parentID'])
    if not ok: continue
    tgt = node_src(inst['prefab'], row['name'])
    if (inst['id'], tgt) in cam_seen or any(c['target'] == tgt and c['type'] == 'CameraCeilingComponent' for c in inst.get('addedComponents', [])): continue
    cam_seen.add((inst['id'], tgt))
    inst.setdefault('addedComponents', []).append({'target': tgt, 'targetName': row['name'],
        'type': 'CameraCeilingComponent', 'fields': {'blockCamera': True}})
    cam_n += 1
report.append(f'좁은 방 카메라 가림 메시 {cam_n}개')

# ---------- 8. 저장 ----------
folders = [f for f in L['folders'] if not f.startswith('Unreal/')] + ['Gameplay', 'Collision (generated)']
ids = [o['id'] for o in out]; assert len(ids) == len(set(ids)), 'duplicate ids'
allref = referenced()
missing = [x for x in allref if x not in by]; assert not missing, missing[:5]
doc = {'activeCamera': L['activeCamera'], 'objects': out, 'folders': sorted(set(folders))}
dst = P('Game/Content/Maps/L_1F_Exhibition.level.json')
tmp = dst + '.tmp'
with open(tmp, 'w', encoding='utf-8', newline='\n') as f: json.dump(doc, f, ensure_ascii=False, indent=2)
os.replace(tmp, dst)
print(f'objects {len(out)} (RenderMap {len(R["objects"])})')
for x in report: print('-', x)
