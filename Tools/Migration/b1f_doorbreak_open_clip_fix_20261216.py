# -*- coding: utf-8 -*-
"""B1F_DoorBreak.gltf의 Door_Open 클립에서 문짝 뿌리(L_Root · R_Root) 이동 키를 다시 계산한다.

내보낸 클립의 이동 키가 망가져 있어(마지막 키가 L_Root z -43m, R_Root x -46m) 문을 열면 문짝이 수십 미터 날아갔다.
회전 키(각 문짝 ±90° 요)는 그대로 두고, 이동 키를 '바깥쪽 경첩을 축으로 그 회전만큼 돈 자리'로 바꾼다.
  pivot_L = (Hinge_0.x, -, 문짝 z), pivot_R = (Hinge_1.x, -, 문짝 z),  T(t) = pivot + R(t) · (rest - pivot)
B1F_DoorBreak.bin 안의 같은 accessor 자리에 덮어쓴다(크기 · 레이아웃 그대로). 여러 번 실행해도 결과가 같다.

실행: python -I -B Tools/Migration/b1f_doorbreak_open_clip_fix_20261216.py
"""
import json, os, struct, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
DIR = os.path.join(ROOT, 'Game/Content/BabyDoll/B1F/Props/B1F_DoorBreak')


def main():
    g = json.load(open(os.path.join(DIR, 'B1F_DoorBreak.gltf'), encoding='utf-8'))
    path = os.path.join(DIR, g['buffers'][0]['uri'])
    buf = bytearray(open(path, 'rb').read())
    nodes = {n['name']: n for n in g['nodes']}

    def view(i):
        a = g['accessors'][i]; v = g['bufferViews'][a['bufferView']]
        n = {'SCALAR': 1, 'VEC3': 3, 'VEC4': 4}[a['type']]
        return v.get('byteOffset', 0) + a.get('byteOffset', 0), v.get('byteStride', 4 * n), n, a['count']

    def read(i):
        off, st, n, count = view(i)
        return [list(struct.unpack_from('<%df' % n, buf, off + k * st)) for k in range(count)]

    def rotate(q, v):  # quaternion (x,y,z,w) * v
        x, y, z, w = q
        tx, ty, tz = 2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])
        return [v[0] + w * tx + y * tz - z * ty, v[1] + w * ty + z * tx - x * tz, v[2] + w * tz + x * ty - y * tx]

    clip = next(a for a in g['animations'] if a['name'] == 'Door_Open')
    hinge = {'L_Root': nodes['Hinge_0']['translation'][0], 'R_Root': nodes['Hinge_1']['translation'][0]}
    for leaf, hx in hinge.items():
        target = g['nodes'].index(nodes[leaf])
        ch = {c['target']['path']: clip['samplers'][c['sampler']] for c in clip['channels'] if c['target']['node'] == target}
        rest = nodes[leaf]['translation']
        pivot = [hx, rest[1], rest[2]]
        arm = [rest[k] - pivot[k] for k in range(3)]
        rots = read(ch['rotation']['output'])
        off, st, n, count = view(ch['translation']['output'])
        assert count == len(rots)
        for k, q in enumerate(rots):
            r = rotate(q, arm)
            struct.pack_into('<3f', buf, off + k * st, *[pivot[j] + r[j] for j in range(3)])
        print(leaf, '끝 위치', [round(x, 3) for x in read(ch['translation']['output'])[-1]])
    open(path, 'wb').write(bytes(buf))


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
