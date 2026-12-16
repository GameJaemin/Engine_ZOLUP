# -*- coding: utf-8 -*-
"""B1F.json의 라디오 · 오리를 L_B1F_Factory에서 상호작용 오브젝트로 만들고, 지난 병합(5ba3728) 뒤 B1F.json 아트 변경을 가져온다.

B1F.json은 읽기만 한다. 결과는 L_B1F_Factory.level.json에 쓴다.

1. 오리 (B1F_Ducks): 장식(PropAnimation)이던 오리 13개를 Windup Duck 프리팹 인스턴스로 감싼다.
   장식 그대로 두고 B1F 변환만 가져오는 오리 21개: 전시 오리 12개(Duck_Display_*)와
   랙 선반 위에 놓인 Duck_048~056 9개.
   L_B1F 기존 상호작용 오리와 같은 방식: 프리팹 Art 메시를 비우고, B1F 오리 오브젝트를 Art 아래 자식으로 붙인다.
   보이는 위치 · 회전 · 크기는 B1F.json 값 그대로 (프리팹 Art: 회전 Y 90°, 크기 1.7을 자식 변환에서 상쇄).
   기존 상호작용 오리 10개도 같은 크기(월드 0.7344)로 맞춘다.
2. 라디오: B1F.json의 Reception radio 3개 자리에 있는 L_B1F 라디오 루어 3개를 B1F 아트 위치 · 회전에 맞추고,
   아트 크기 1.8, 빠져 있던 다이얼 베젤 메시를 더한다. 시작 지점 라디오(루어, 크기 1.8)는 그대로 복사한다.
3. 아트 변경: 조명 10개 SpotLight 값, 모니터 영상 3개(B1F_Screens).
   가져오지 않는 것: 컨베이어 출입문 Rusty Metal Door (L_B1F는 같은 자리의 열리는 문 (003)을 씀),
   B1F.json 게임플레이 오브젝트 (L_B1F에 이미 있음), 콜리전 프리셋 (이미 같음).

실행: python -I Tools/Migration/b1f_sync_ducks_radios_20261216.py
한 번 실행용이다. 다시 하려면 L_B1F를 이전 커밋으로 되돌린 뒤 실행한다.
"""
import json, os, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level, compose, load, nid, qinv, qmul, r, set_ov

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
SRC = 'Game/Content/Maps/B1F.json'
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
BASE = '5ba3728'  # 지난 B1F → L_B1F 병합 커밋

DUCK_PREFAB = 'Game/Content/Prefabs/Common/Items/Windup Duck.prefab.json'
DUCK_ART = ('660b6ac2-9ba1-5292-a8f4-b74750fa7244', 'Art (replaceable)')
DUCK_ART_ROT = [0.0, 0.7071067811865476, 0.0, 0.7071067811865476]
DUCK_ART_SCALE = 1.7

RADIO_PREFAB = 'Game/Content/Prefabs/Level_1F/Radio.prefab.json'
RADIO_CHILD = '094fcdf8-817b-4885-8295-9142ae3c1eb7'      # Reception radio (루트 아래)
RADIO_ART_LOCAL = [0.0, 5.0, 0.0]
LURE_FN = ('e1940d77-367a-546a-902e-d0d493f82ae9', 'Radio · 기능')
LURE_ARTS = [('d72314ed-381b-5d11-8bb7-06596796eb20', 'Art: SM_Radio_Part0 (body)'),
             ('5a56ef62-2f80-5dce-b852-63d2fe41af75', 'Art: SM_Radio_Part2 (dial emissive)')]
RADIO_SCALE = 1.8
GLTF = 'Game/Content/BabyDoll/LV01_ExhibitProps_20261210/Display_Cases_and_Props_R2.gltf'

report = []
def say(s): report.append(s)


def get_tf(o):
    if 'transform' in o:
        t = o['transform']; return list(t['position']), list(t['rotation']), list(t['scale'])
    f = next(c['fields'] for c in o['components'] if c['type'] == 'TransformComponent')
    return list(f['position']), list(f['rotationQuaternion']), list(f['scale'])


def tf_fields(o):
    return next(c['fields'] for c in o['components'] if c['type'] == 'TransformComponent')


def comp(o, t):
    return next((c['fields'] for c in o.get('components', []) if c['type'] == t), None)


def main():
    os.chdir(ROOT)
    src = load(SRC); S = {o['id']: o for o in src['objects']}
    old = json.loads(subprocess.check_output(['git', 'show', f'{BASE}:{SRC}']).decode('utf-8'))
    O = {o['id']: o for o in old['objects']}
    lv = Level(ROOT, MAP); L = lv.by

    # ---------- 1. 오리 ----------
    undo_art = qinv(DUCK_ART_ROT)
    all_ducks = [o for o in src['objects'] if o.get('folder') == 'B1F_Ducks']
    for d in all_ducks:
        assert get_tf(L[d['id']]) == get_tf(O[d['id']]), f"L_B1F에서 따로 고친 오리: {d['name']}"
    # 전시 오리(Duck_Display_*)와 랙 선반 위 오리(Duck_048~056)는 장식으로 두고 B1F 변환만 가져온다.
    on_shelf = {f'Duck_0{n}' for n in range(48, 57)}
    shelf = [d for d in all_ducks if 'Duck_Display_' in d['name'] or d['name'].split(' | ')[-1] in on_shelf]
    assert len(shelf) == 21, len(shelf)
    for d in shelf:
        f = tf_fields(L[d['id']]); p, q, s = get_tf(d)
        f['position'], f['rotationQuaternion'], f['scale'] = p, q, s
    say(f'전시 · 선반 위 오리 {len(shelf)}개는 장식 그대로, B1F 위치 · 회전 · 크기만 갱신')
    ducks = [d for d in all_ducks if d not in shelf]
    for d in ducks:
        o = L[d['id']]
        p, q, s = get_tf(d)
        f = tf_fields(o)
        f['position'] = [0.0, 0.0, 0.0]
        f['rotationQuaternion'] = r(undo_art, 7)
        f['scale'] = r([x / DUCK_ART_SCALE for x in s], 6)
        o.pop('folder', None)
        base_name = o['name']
        o['name'] = base_name + ' · 아트'
        inst = {'id': nid('b1f-duck-instance|' + d['id']), 'name': base_name, 'folder': 'B1F_Ducks',
                'prefab': DUCK_PREFAB, 'transform': {'position': r(p), 'rotation': r(q, 7), 'scale': [1.0, 1.0, 1.0]},
                'overrides': [{'target': DUCK_ART[0], 'targetName': DUCK_ART[1], 'component': 'StaticMeshComponent',
                               'field': 'mesh', 'value': None}],
                'addedObjects': [{'target': DUCK_ART[0], 'targetName': DUCK_ART[1], 'children': [d['id']]}]}
        lv.out.insert(lv.out.index(o), inst); L[inst['id']] = inst
    say(f'오리 {len(ducks)}개를 Windup Duck 상호작용 인스턴스로 감쌈 (B1F 위치 · 회전 · 크기 0.7344)')

    fixed = 0
    for o in list(lv.out):
        if o.get('prefab') == DUCK_PREFAB and o['id'] not in {nid('b1f-duck-instance|' + d['id']) for d in ducks}:
            for a in o.get('addedObjects', []):
                for c in a['children']:
                    f = tf_fields(L[c])
                    if f['scale'] == [0.21, 0.21, 0.21]:
                        f['scale'] = r([0.7344 / DUCK_ART_SCALE] * 3, 6); fixed += 1
    say(f'기존 상호작용 오리 {fixed}개 크기를 B1F 오리와 같게 (0.21 → 월드 0.7344)')

    # ---------- 2. 라디오 ----------
    bezel_src = load(RADIO_PREFAB)
    bezel = next(o for o in bezel_src['objects'] if o['id'] == 'f14d02f0-e007-48cf-b44b-4cb1033c6627')
    bezel_mesh = comp(bezel, 'StaticMeshComponent')
    lures = [o for o in lv.out if o.get('prefab', '').endswith('Radio Lure.prefab.json')]
    for rr in [o for o in src['objects'] if o.get('prefab') == RADIO_PREFAB]:
        ip, iq, _ = get_tf(rr)
        cp, cq = [0.0, 20.0, 0.0], [0.0, 0.0, 0.0, 1.0]
        for x in rr.get('overrides', []):
            if x['target'] == RADIO_CHILD and x['component'] == 'TransformComponent':
                if x['field'] == 'position': cp = x['value']
                if x['field'] == 'rotationQuaternion': cq = x['value']
        wp, wq, _ = compose(compose((ip, iq, [1, 1, 1]), (cp, cq, [1, 1, 1])), (RADIO_ART_LOCAL, [0, 0, 0, 1], [1, 1, 1]))
        lure = min(lures, key=lambda o: (o['transform']['position'][0] - ip[0]) ** 2 + (o['transform']['position'][2] - ip[2]) ** 2)
        d2 = (lure['transform']['position'][0] - ip[0]) ** 2 + (lure['transform']['position'][2] - ip[2]) ** 2
        assert d2 < 1.0, f'B1F 라디오 자리에 L_B1F 라디오가 없음: {ip}'
        moved = ((lure['transform']['position'][0] - wp[0]) ** 2 + (lure['transform']['position'][2] - wp[2]) ** 2) ** 0.5
        lure['transform']['position'] = r(wp); lure['transform']['rotation'] = r(wq, 7)
        for tid, tname in LURE_ARTS:
            set_ov(lure, tid, tname, 'TransformComponent', 'scale', [RADIO_SCALE] * 3)
        bid = nid('b1f-radio-bezel|' + lure['id'])
        lv.add({'id': bid, 'name': 'Art: SM_Radio_Part1 (dial bezel)', 'components': [
            {'type': 'TransformComponent', 'fields': {'position': [0.0, -11.0, 0.0], 'rotationQuaternion': [0.0, 0.0, 0.0, 1.0],
                                                      'scale': [RADIO_SCALE] * 3}},
            {'type': 'StaticMeshComponent', 'fields': json.loads(json.dumps(bezel_mesh))}]})
        lv.out.remove(L[bid]); lv.out.insert(lv.out.index(lure) + 1, L[bid])
        lure.setdefault('addedObjects', []).append({'target': LURE_FN[0], 'targetName': LURE_FN[1], 'children': [bid]})
        say(f"라디오 {lure['name']}: B1F 아트 위치로 {moved:.0f}cm 이동, 아트 1.8배, 다이얼 베젤 추가")

    start = json.loads(json.dumps(S['b919599e-04cc-4d6a-9117-81c600e7a36b']))
    assert start['id'] not in L
    start['folder'] = 'B1F Props/Gameplay'
    lv.add(start)
    say('시작 지점 라디오(루어, 크기 1.8) 추가')

    # ---------- 3. 아트 변경 ----------
    lights = 0
    for i, n in S.items():
        if i in O and i in L and O[i] != n:
            a, b, c = comp(O[i], 'SpotLightComponent'), comp(n, 'SpotLightComponent'), comp(L[i], 'SpotLightComponent')
            if a and b and c and a != b:
                assert c == a, f"L_B1F에서 따로 고친 조명: {n['name']}"
                for k in b:
                    if a.get(k) != b[k]: c[k] = b[k]
                lights += 1
    say(f'조명 {lights}개 SpotLight 값(색 · 세기 · 범위 · 각도) 갱신')

    screens = [o for o in src['objects'] if o.get('folder') == 'B1F_Screens']
    for o in screens:
        assert o['id'] not in L; lv.add(json.loads(json.dumps(o)))
    if 'B1F_Screens' not in lv.doc['folders']: lv.doc['folders'].append('B1F_Screens')
    say(f'모니터 영상 {len(screens)}개 추가 (B1F_Screens)')

    raw = open(os.path.join(ROOT, MAP), 'rb').read().decode('utf-8')
    lv.save()
    # 엔진이 지수 없이 쓴 작은 수를 원래 표기로 되돌린다 (값은 같다).
    text = open(os.path.join(ROOT, MAP), 'rb').read().decode('utf-8')
    for a, b in [('-6.135377e-7', '-0.0000006135377'), ('1.332116e-7', '0.0000001332116'),
                 ('-2.9802322e-8', '-0.000000029802322'), ('2.9802322e-8', '0.000000029802322'),
                 ('4.2684803e-8', '0.000000042684803')]:
        if b in raw: text = text.replace(a, b)
    open(os.path.join(ROOT, MAP), 'wb').write(text.encode('utf-8'))
    print('\n'.join(report))


if __name__ == '__main__':
    main()
