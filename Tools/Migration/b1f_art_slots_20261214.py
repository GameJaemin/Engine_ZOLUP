# -*- coding: utf-8 -*-
"""L_B1F: 아트가 아직 없는 자리를 이름 붙인 임시 큐브로 만든다 (설계 문서 9.3 P1~P5, D1).

- 1F와 함께 쓰는 프리팹(Room Light, Status Light, Crawl Passage …)은 고치지 않는다.
  L_B1F 인스턴스에 자식(addedObjects)을 붙이거나 맵에 일반 오브젝트로 둔다.
- P5(전선 전류·스파크)는 넣지 않는다. 전선 아트가 오지 않는다.
- 조건으로 켜지고 꺼지는 자리는 PropAnimation(trigger 2, hiddenUntil)으로 감싼다.
  조건이 거짓이면 자식이 숨고, 체크포인트로 돌아가면 다시 숨는다. 아트 클립이 오면 clip만 채운다.
- 아트를 넣을 곳은 모두 이름이 "Art … (replaceable)"인 StaticMesh 오브젝트다.
- 다시 실행해도 같은 ID로 덮어쓴다 (이미 있는 슬롯은 지우고 다시 만든다).

실행: python Tools/Migration/b1f_art_slots_20261214.py
"""
import json, math, os, struct, sys, zlib

sys.path.insert(0, os.path.dirname(__file__))
from l1f_patch_common import Level, nid, ov, tf

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
SLOT_DIR = 'Game/Content/BabyDoll/LevelDesign/B1Slots'
BOX = 'Game/Content/BabyDoll/Geometry/Box.gltf|#0'  # 1 × 1 × 1 m 큐브
FOLDER = 'B1 LV02 V04/Art Slots (임시 큐브)'
TAG = 'b1f-art-slot-20261214'  # ID 씨앗. 이 스크립트가 만든 오브젝트를 찾는 데도 쓴다

# ---------- D1: 단색 PNG와 재질 ----------
COLORS = {  # 이름: (선형 RGB, 발광 여부)
    'TempSlot': ((0.85, 0.1, 0.75), False),        # 아트 없음 표시 (자홍)
    'Emissive_Blue': ((0.15, 0.55, 1.0), True),    # 전선 전류 · 스파크
    'Emissive_Red': ((1.0, 0.06, 0.03), True),     # 리더기 빨강 · 경고
    'Emissive_Green': ((0.05, 1.0, 0.25), True),   # 리더기 초록 · 신호탑 초록
    'Emissive_Orange': ((1.0, 0.45, 0.05), True),  # 신호탑 주황 · 지나온 길
    'Emissive_Yellow': ((1.0, 0.85, 0.1), True),
}

def png(path, rgb):
    """4×4 단색 sRGB PNG."""
    srgb = [round(255 * (c * 12.92 if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055)) for c in rgb]
    raw = b''.join(b'\x00' + bytes(srgb) * 4 for _ in range(4))
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    data = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 4, 4, 8, 2, 0, 0, 0)) + \
        chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b'')
    with open(path, 'wb') as f: f.write(data)

def write_materials():
    os.makedirs(os.path.join(ROOT, SLOT_DIR, 'Textures'), exist_ok=True)
    for name, (rgb, emissive) in COLORS.items():
        mat = {'baseColor': list(rgb), 'roughness': 0.6, 'metallic': 0.0}
        if emissive:
            tex = f'{SLOT_DIR}/Textures/T_{name}.png'
            png(os.path.join(ROOT, tex), rgb)
            mat['emissiveTexture'] = tex
        with open(os.path.join(ROOT, SLOT_DIR, f'{name}.material.json'), 'w', encoding='utf-8', newline='\n') as f:
            f.write(json.dumps(mat, indent=2, ensure_ascii=False) + '\n')

def mat(name): return f'{SLOT_DIR}/{name}.material.json'

# ---------- 오브젝트 ----------
def transform(p=(0, 0, 0), q=(0, 0, 0, 1), s=(1, 1, 1)):
    return {'type': 'TransformComponent', 'fields': {'position': [float(x) for x in p],
            'rotationQuaternion': [float(x) for x in q], 'scale': [float(x) for x in s]}}

def cube(seed, name, p, size_cm, material, q=(0, 0, 0, 1)):
    """아트 자리 = 이름이 'Art … (replaceable)'인 큐브. size_cm은 가로·높이·깊이."""
    return {'id': nid(f'{TAG}|{seed}'), 'name': name,
            'components': [transform(p, q, [c / 100.0 for c in size_cm]),
                           {'type': 'StaticMeshComponent', 'fields': {'mesh': {'path': BOX}, 'materials': [{'path': mat(material)}]}}]}

def conditional(seed, name, p, condition, children, loop=False):
    """condition이 참일 때만 자식이 보이는 묶음. 아트 클립이 오면 clip만 채운다."""
    return {'id': nid(f'{TAG}|{seed}'), 'name': name, 'children': [c['id'] for c in children],
            'components': [transform(p),
                           {'type': 'PropAnimationComponent', 'fields': {
                               'clip': '', 'trigger': 2, 'loop': loop, 'replay': False, 'radiusCm': 400.0,
                               'verticalCm': 300.0, 'condition': condition, 'hiddenUntil': True}}]}

def group(seed, name, p, children, folder=None, extra=()):
    o = {'id': nid(f'{TAG}|{seed}'), 'name': name, 'children': [c['id'] for c in children],
         'components': [transform(p), *extra]}
    if folder: o['folder'] = folder
    return o

# ---------- 적용 ----------
def main():
    write_materials()
    lv = Level(ROOT, MAP)

    # 다시 실행할 때: 이 스크립트가 만든 오브젝트와 붙임을 지운다.
    # 이름이 '[slot] '로 시작하는 것이 이 스크립트의 결과다.
    for oid in [o['id'] for o in lv.out if o.get('name', '').startswith('[slot] ')]:
        if oid in lv.by:
            lv.detach(oid); lv.delete(oid)
    for o in lv.out:
        if 'addedObjects' in o and not o['addedObjects']: del o['addedObjects']

    report = []
    def attach(inst, target, target_name, objs, top):
        """인스턴스의 target 오브젝트 밑에 top을 붙이고 objs를 맵에 더한다."""
        for o in objs: lv.add(o)
        added = inst.setdefault('addedObjects', [])
        entry = next((a for a in added if a['target'] == target), None)
        if not entry:
            entry = {'target': target, 'targetName': target_name, 'children': []}
            added.append(entry)
        entry['children'].append(top['id'])

    def designID(o):
        return next((x['value'] for x in o.get('overrides', []) if x['field'] == 'designID'), '')

    # P1: 조명 기구 자리 (Room Light, Status Light). 빛은 그대로, 위에 얇은 큐브.
    roots = {'Room Light.prefab.json': ('f8afab78-8444-438a-8d1e-ebb28613ed86', 'Room Light'),
             'Status Light.prefab.json': ('92a80ce5-e641-4ecd-ab90-58a6139d3b9f', 'Status Light')}
    for o in list(lv.out):
        key = (o.get('prefab') or '').split('/')[-1]
        if key not in roots: continue
        target, tname = roots[key]
        c = cube(f'fixture|{o["id"]}', '[slot] Art fixture (replaceable)', (0, 14, 0), (30, 8, 30), 'TempSlot')
        attach(o, target, tname, [c], c)
        report.append(f'P1 조명 기구: {o["name"]} ({designID(o) or "-"})')

    # P2: 플레이어 전용 통로 입구 (양쪽 끝 위 가로대). 기능 오브젝트는 바닥 위 150.
    for o in list(lv.out):
        if not (o.get('prefab') or '').endswith('Crawl Passage.prefab.json'): continue
        for side, x in (('A', -115), ('B', 115)):
            c = cube(f'passage|{o["id"]}|{side}', f'[slot] Art entrance {side} (replaceable)', (x, 60, 0), (20, 20, 180), 'TempSlot')
            attach(o, 'acd17a56-3d77-4588-a9fd-1337ef9cee3a', 'Crawl Passage · 기능', [c], c)
        report.append(f'P2 통로 입구 ×2: {o["name"]} ({designID(o)})')

    # P4: 신호탑 ×5 = 기존 상행 경고등(Belt Warning Light, beltAlarm) 자리. 몸통 + 색 칸 3.
    towers = []
    for o in list(lv.out):
        if not (o.get('prefab') or '').endswith('Belt Warning Light.prefab.json'): continue
        n = int(o['name'].rsplit(' ', 1)[-1])
        towers.append((n, o))
        body = cube(f'tower|{n}|body', '[slot] Art tower (replaceable)', (0, -45, 0), (16, 90, 16), 'TempSlot')
        green_art = cube(f'tower|{n}|green', '[slot] Art cell green (replaceable)', (0, 0, 0), (20, 14, 20), 'Emissive_Green')
        orange_art = cube(f'tower|{n}|orange', '[slot] Art cell orange (replaceable)', (0, 0, 0), (20, 14, 20), 'Emissive_Orange')
        red_art = cube(f'tower|{n}|red', '[slot] Art cell red (replaceable)', (0, 22, 0), (20, 14, 20), 'Emissive_Red')
        green = conditional(f'tower|{n}|green.on', f'[slot] 신호탑 {n} 초록 (!belt.tower.{n})', (0, -22, 0), f'!belt.tower.{n}', [green_art])
        orange = conditional(f'tower|{n}|orange.on', f'[slot] 신호탑 {n} 주황 (belt.tower.{n})', (0, 0, 0), f'belt.tower.{n}', [orange_art])
        tower = group(f'tower|{n}', f'[slot] 신호탑 {n} (하행 초록→주황, 상행 빨강은 기존 beltAlarm 빛)', (0, 0, 0),
                      [body, green, orange, red_art])
        attach(o, 'e29bddf7-e980-413f-9671-3dfa3d57acdf', 'Belt Warning Light',
               [body, green_art, orange_art, red_art, green, orange, tower], tower)
        report.append(f'P4 신호탑 {n}: {o["name"]} {o["transform"]["position"]}')

    # P4 트리거: 하행 중 신호탑 옆을 지나면 belt.tower.N
    marks = {}
    for o in lv.out:
        d = designID(o)
        if d.startswith('ue.belt.'): marks[int(d.split('.')[-1])] = o['transform']['position']
    path = [marks[i] for i in sorted(marks)]
    def belt_y(z):
        for a, b in zip(path, path[1:]):
            lo, hi = sorted((a[2], b[2]))
            if lo <= z <= hi and hi > lo:
                t = (z - a[2]) / (b[2] - a[2]); return a[1] + t * (b[1] - a[1])
        return path[0][1] if z > path[0][2] else path[-1][1]
    TRIG = 'Game/Content/Prefabs/Kit/Trigger.prefab.json'
    TFN = ('d21359c0-ad3f-4a3e-87c6-f68cac4a5eb6', 'Trigger')
    for n, o in sorted(towers):
        z = o['transform']['position'][2]
        iid = nid(f'{TAG}|seg|{n}')
        lv.add({'id': iid, 'name': f'[slot] belt.seg.{n}', 'prefab': TRIG,
                'transform': tf([path[0][0], belt_y(z) + 100, z], (0, 0, 0, 1), (2.6, 3.0, 1.2)),
                'overrides': [ov(*TFN, 'TriggerContentComponent', 'identityOwner', iid),
                              ov(*TFN, 'TriggerContentComponent', 'designID', f'belt.seg.{n}'),
                              ov(*TFN, 'TriggerContentComponent', 'halfExtents', [50.0, 50.0, 50.0]),
                              ov(*TFN, 'TriggerContentComponent', 'triggerEvent', 'enter'),
                              ov(*TFN, 'TriggerContentComponent', 'triggerTarget', ''),
                              ov(*TFN, 'TriggerContentComponent', 'triggerCondition', '!belt.up'),
                              ov(*TFN, 'TriggerContentComponent', 'triggerOnce', True),
                              ov(*TFN, 'TriggerContentComponent', 'triggerActions', f'flag|belt.tower.{n}|1'),
                              ov(*TFN, 'TriggerContentComponent', 'useStructuredSteps', False)],
                'removedObjects': [{'target': 'bd624ac8-927e-4d2e-9693-901d2fc89bea', 'targetName': '트리거 실행 단계'}],
                'folder': FOLDER})
        report.append(f'P4 트리거 belt.seg.{n}: z {round(z)} 벨트 높이 {round(belt_y(z))}')

    # P3: 벨트 구간 아트 자리 (경로 마커 사이, 폭 240, 표면 바로 아래)
    segs = []
    for i, (a, b) in enumerate(zip(path, path[1:])):
        dy, dz = b[1] - a[1], b[2] - a[2]
        length = math.hypot(dy, dz)
        ang = math.atan2(-dy, dz) if dz else 0.0  # 로컬 +Z를 (0, dy, dz) 방향으로: RotationX
        q = (math.sin(ang / 2), 0.0, 0.0, math.cos(ang / 2))
        mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2 - 6, (a[2] + b[2]) / 2)
        segs.append(cube(f'belt|{i}', f'[slot] Art belt segment {i} (replaceable) ue.belt.{i}→{i + 1}', mid, (240, 10, length), 'TempSlot', q))
    belt = group('belt', '[slot] 하행 벨트 아트 자리 (P3)', (0, 0, 0), segs, FOLDER)
    for s in segs: lv.add(s)
    lv.add(belt)
    report.append(f'P3 벨트 구간 {len(segs)}개')

    # P5 (전선 전류 · 스파크)는 넣지 않는다: 전선 아트가 오지 않는다 (2026-12-14 결정).

    # 파쇄기 아트 자리: 하행 벨트 끝(경로 마지막 마커 바로 뒤). 항상 도는 클립(trigger 0, loop).
    # 닿으면 죽는 판정은 코드(StepBeltRide)가 벨트 끝에서 한다.
    end, before = path[-1], path[-2]
    dz = 1 if end[2] >= before[2] else -1
    sp = [end[0], end[1] - 85, end[2] + dz * 110]
    sart = cube('shredder|art', '[slot] Art shredder (replaceable) Shredder_Anim', (0, 150, 0), (240, 300, 200), 'TempSlot')
    sroot = group('shredder', '[slot] 파쇄기 아트 자리 (Shredder_Blades_Loop)', sp, [sart], FOLDER,
                  extra=[{'type': 'PropAnimationComponent', 'fields': {
                      'clip': 'Shredder_Blades_Loop', 'trigger': 0, 'loop': True, 'replay': False,
                      'radiusCm': 400.0, 'verticalCm': 300.0, 'condition': '', 'hiddenUntil': False}}])
    lv.add(sart); lv.add(sroot)
    report.append('파쇄기 아트 자리')

    if FOLDER not in lv.doc['folders']: lv.doc['folders'].append(FOLDER)
    lv.save()
    print('\n'.join(report))

if __name__ == '__main__':
    main()
