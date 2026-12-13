# -*- coding: utf-8 -*-
"""L_B1F의 Kit/Wall · Kit/Floor 충돌을 엔진 BoxColliderComponent로 옮긴다 (2026-12-13).

L_1F(l1f_kit_to_boxcollider_20261213.py)와 같은 프리셋을 쓴다.
- SceneryWall: Kit/Wall (soundPassThrough false)  · SceneryProp: 소리가 통과하는 Kit  · SceneryFloor: Kit/Floor

L_B1F의 Kit는 모두 맵 최상위에 있고, 자기 안의 Art 자식이 B1F_Blender.gltf 메시를 그린다.
그래서 Kit 하나를 같은 ID·이름·폴더의 일반 오브젝트 하나(Transform + StaticMesh + BoxCollider)로 바꾼다.
오브젝트 Transform은 예전 Art의 월드 위치 그대로라 메시는 움직이지 않고, 콜라이더는 예전 Kit 상자 그대로다.
그대로 두는 것: 스토리 ID가 있는 Kit(파쇄기, 엔딩 창고 바닥, 리더기·전선·암막 연출), 경사 바닥(groundRise ≠ 0).

python -I Tools/Migration/b1f_kit_to_boxcollider_20261213.py .            (적용)
python -I Tools/Migration/b1f_kit_to_boxcollider_20261213.py . --dry-run  (집계만)
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level, load, qrot, r
from l1f_kit_to_boxcollider_20261213 import KITS, field, kit_box, collider

B1F_PATH = 'Game/Content/Maps/L_B1F_Factory.level.json'


def prefab_parts(root, prefab):
    """Kit 프리팹의 (기능 오브젝트, Art 오브젝트) 기본 Transform과 Art StaticMesh 필드."""
    d = load(os.path.join(root, prefab))
    objs = {o['id']: o for o in d['objects']}
    art = next(o for o in d['objects'] if any(c['type'] == 'StaticMeshComponent' for c in o['components']))
    func = next(o for o in d['objects'] if art['id'] in (o.get('children') or []))
    comp = lambda o, t: next(c['fields'] for c in o['components'] if c['type'] == t)
    return {'root': d['rootObject'], 'func': (func['id'], dict(comp(func, 'TransformComponent'))),
            'art': (art['id'], dict(comp(art, 'TransformComponent'))), 'mesh': dict(comp(art, 'StaticMeshComponent'))}


def overridden(k, target, component, name, default):
    for o in k.get('overrides', []):
        if o['target'] == target and o['component'] == component and o['field'] == name: return o['value']
    return default


def main(root, dry):
    L = Level(root, B1F_PATH)
    parts = {}
    stats = {'converted': 0, 'keep': 0}
    keep = []
    for k in [o for o in L.out if o.get('prefab', '').split('/')[-1] in KITS]:
        if field(k, 'designID') or (field(k, 'groundRise') or 0) != 0:
            keep.append(k['name']); stats['keep'] += 1; continue
        assert not k.get('removedObjects') and not k.get('addedObjects') and not k.get('addedComponents'), k['name']
        P = parts.setdefault(k['prefab'], prefab_parts(root, k['prefab']))
        # Art가 프리팹 루트 기준으로 놓인 자리(기능 오브젝트 → Art). 둘 다 회전 없이 놓여 있어야 한다.
        chain = [P['art']] if P['func'][0] == P['root'] else [P['func'], P['art']]
        pos = [0.0, 0.0, 0.0]; scale = [1.0, 1.0, 1.0]
        for oid, t in chain:
            q = overridden(k, oid, 'TransformComponent', 'rotationQuaternion', t['rotationQuaternion'])
            assert all(abs(a - b) < 1e-6 for a, b in zip(q, [0, 0, 0, 1])), (k['name'], 'rotated art')
            p = overridden(k, oid, 'TransformComponent', 'position', t['position'])
            s = overridden(k, oid, 'TransformComponent', 'scale', t['scale'])
            pos = [pos[i] + scale[i] * p[i] for i in range(3)]; scale = [scale[i] * s[i] for i in range(3)]
        kt = k['transform']
        world = qrot(kt['rotation'], [kt['scale'][i] * pos[i] for i in range(3)])
        transform = {'position': r([kt['position'][i] + world[i] for i in range(3)]),
                     'rotationQuaternion': kt['rotation'], 'scale': r([kt['scale'][i] * scale[i] for i in range(3)], 6)}
        mesh = {f: overridden(k, P['art'][0], 'StaticMeshComponent', f, v) for f, v in P['mesh'].items()}
        c, he, preset = kit_box(k)
        box = collider([(c[i] - pos[i]) / scale[i] for i in range(3)], [he[i] / abs(scale[i]) for i in range(3)], preset)
        new = {'id': k['id'], 'name': k['name']}
        if k.get('folder'): new['folder'] = k['folder']
        new['components'] = [{'type': 'TransformComponent', 'fields': transform},
                             {'type': 'StaticMeshComponent', 'fields': mesh}]
        # 충돌을 끈 Kit(collision false)는 메시만 남긴다.
        if field(k, 'collision') is not False and field(k, 'enabled') is not False: new['components'].append(box)
        else: stats['meshOnly'] = stats.get('meshOnly', 0) + 1
        L.out[L.out.index(k)] = new; L.by[k['id']] = new
        stats['converted'] += 1
    print(stats, 'kept:', keep)
    if not dry: L.save()


if __name__ == '__main__':
    main(sys.argv[1], '--dry-run' in sys.argv)
