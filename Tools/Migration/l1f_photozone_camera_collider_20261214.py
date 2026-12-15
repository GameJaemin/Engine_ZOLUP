# -*- coding: utf-8 -*-
"""L_1F 포토존 벨로즈 카메라 콜라이더를 카메라 노드 자식으로 옮긴다 (2026-12-14).

복제본 작업에서 카메라(PZ | Bellows camera and tripod.001)만 x +241 옮겨져,
따로 놓인 'Collider | PZ | Bellows camera and tripod'가 빈 바닥에 남아 보이지 않는 벽이 됐다.
콜라이더를 카메라 메시 위로 옮기고 카메라 노드의 자식으로 묶어 이후 카메라를 옮겨도 따라가게 한다.
여러 번 실행해도 결과가 같다.
"""
import os, sys
sys.path.insert(0, os.path.dirname(__file__))
from l1f_patch_common import *

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
COLLIDER = '0c139097-ecbd-03be-988d-5fe4b9efc5f8'
BOOTH = '463d370b-1c84-57b9-91e8-d663d6b0a3bb'
CAMERA_NODE = '251bbe49-139e-ace3-b05d-6047bb3fb418'
CAMERA_NAME = 'PZ | Bellows camera and tripod.001'


def node_world(inst, target):
    """오버라이드를 반영한 인스턴스 노드의 월드 변환과 메시 이름"""
    path = inst['prefab']; g = gltf(ROOT, path)
    par = {c: i for i, n in enumerate(g['nodes']) for c in n.get('children', [])}
    ids = [node_src(path, n.get('name', '')) for n in g['nodes']]
    ovs = {(v['target'], v['field']): v['value'] for v in inst.get('overrides', []) if v['component'] == 'TransformComponent'}
    def loc(i):
        n = g['nodes'][i]; t = n.get('translation', [0, 0, 0]); q = n.get('rotation', [0, 0, 0, 1])
        return (ovs.get((ids[i], 'position'), [-t[0] * 100, t[1] * 100, t[2] * 100]),
                ovs.get((ids[i], 'rotationQuaternion'), [q[0], -q[1], -q[2], q[3]]),
                ovs.get((ids[i], 'scale'), n.get('scale', [1, 1, 1])))
    t = inst['transform']; base = (t['position'], t['rotation'], t['scale'])
    def w(i): return compose(w(par[i]) if i in par else base, loc(i))
    i = ids.index(target)
    return w(i), g['meshes'][g['nodes'][i]['mesh']]['name']


def main():
    lv = Level(ROOT)
    booth = lv.by[BOOTH]; col = lv.by[COLLIDER]
    (p, q, s), mesh = node_world(booth, CAMERA_NODE)
    lo, hi = mesh_box(ROOT, booth['prefab'], mesh)
    wlo, whi = box_world(lo, hi, p, q, s)
    box = next(c for c in col['components'] if c['type'] == 'BoxColliderComponent')['fields']
    ctr = box['localCenter']
    # 콜라이더 바닥 중심을 카메라 메시 바닥 중심에 맞춘다(콜라이더 회전은 그대로 항등).
    want = [(wlo[0] + whi[0]) / 2 - ctr[0], wlo[1], (wlo[2] + whi[2]) / 2 - ctr[2]]
    qi = qinv(q)
    local = qrot(qi, [want[i] - p[i] for i in range(3)])
    local = [local[i] / s[i] for i in range(3)]
    tfc = next(c for c in col['components'] if c['type'] == 'TransformComponent')['fields']
    tfc['position'] = r(local); tfc['rotationQuaternion'] = r(qi, 7); tfc['scale'] = r([1 / x for x in s], 6)
    col.pop('folder', None)
    lv.detach(COLLIDER)
    added = booth.setdefault('addedObjects', [])
    slot = next((a for a in added if a['target'] == CAMERA_NODE), None)
    if not slot: slot = {'target': CAMERA_NODE, 'targetName': CAMERA_NAME, 'children': []}; added.append(slot)
    if COLLIDER not in slot['children']: slot['children'].append(COLLIDER)
    lv.save()
    print('collider world', r(want), 'local', r(local), 'camera mesh', r(wlo), r(whi))


if __name__ == '__main__':
    main()
