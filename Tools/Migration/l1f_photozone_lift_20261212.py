# -*- coding: utf-8 -*-
"""지민 RenderMap 변경 ea738e9(12-12, 포토존 · 메인홀 입구 · 1층 엘리베이터)를 현재 L_1F_Exhibition에 덧입힌다.

    python -I Tools/Migration/l1f_photozone_lift_20261212.py . <ea738e9^ RenderMap> <ea738e9 RenderMap>

- 새 glTF 인스턴스 3개(Vintage photo booth · Main hall grand entrance · Exhibition elevator)를 넣고,
  RenderMap이 숨긴 옛 포토존 노드 13개 · 엘리베이터 바닥 2개와 그 아래 옛 엘리베이터 오브젝트 17개를 뺀다.
- 엘리베이터 기능(탈출 불가 문 · 유리 통 3면 막기)은 새 엘리베이터 메시 경계에 맞춘다.
- 새 포토존 뒷벽 · 카메라 · 간판 · 무대, 메인홀 입구에 충돌을 만든다.
"""
import copy, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import *

ROOT, OLD_RM, NEW_RM = sys.argv[1], sys.argv[2], sys.argv[3]
O, N = load(OLD_RM), load(NEW_RM)
Oid = {o['id']: o for o in O['objects']}
Nid = {o['id']: o for o in N['objects']}
L = Level(ROOT)
report = []
def newid(key): return nid('l1f-photozone-lift-20261212|' + key)

new_objs = [o for o in N['objects'] if o['id'] not in Oid]
if any(o['id'] in L.by for o in new_objs): sys.exit('이미 적용된 L_1F입니다.')

# ---------- 1. 새 인스턴스 (+86) ----------
for o in new_objs:
    e = copy.deepcopy(o); e['transform']['position'][1] += SHIFT
    L.add(e)
report.append('인스턴스 추가: ' + ', '.join(o['name'] for o in new_objs))

# ---------- 2. RenderMap이 숨긴 노드 · 지운 오브젝트 ----------
for nm in ('LV01 Final | 02_PhotoZone', 'LV01 Final | 03_MainHall_and_Linkage'):
    a, b = next(o for o in O['objects'] if o['name'] == nm), next(o for o in N['objects'] if o['name'] == nm)
    old = {x['target'] for x in a.get('removedObjects', [])}
    added = [x for x in b['removedObjects'] if x['target'] not in old]
    dropped = L.hide_nodes(L.by[b['id']], added)
    report.append(f'{nm}: 노드 {len(added)}개 숨김, 같이 지운 자식 {", ".join(dropped)}')
left = [Oid[i]['name'] for i in Oid if i not in Nid and i in L.by]
for i in [i for i in Oid if i not in Nid and i in L.by]: L.detach(i); L.delete(i)
report.append(f'남아 있던 옛 오브젝트 정리: {len(left)}개 {left}')

boxes = {}
for o in new_objs:
    for name, (k, lo, hi) in instance_node_boxes(ROOT, L.by[o['id']]).items(): boxes[name] = (lo, hi)

# ---------- 3. 엘리베이터 ----------
glo, ghi = boxes['SM_LV01_ExhibitionElevator_Fixed_Glass']
T = 14.0  # 막는 면 두께 (예전과 같다)
top = ghi[1]
for nm, lo, hi in (('Block | elevator north', [glo[0], 0, glo[2]], [ghi[0], top, glo[2] + T]),
                   ('Block | elevator south', [glo[0], 0, ghi[2] - T], [ghi[0], top, ghi[2]]),
                   ('Block | elevator west', [glo[0], 0, glo[2]], [glo[0] + T, top, ghi[2]])):
    o = L.named(nm)
    o['transform']['position'] = r([(lo[0] + hi[0]) / 2, 0.0, (lo[2] + hi[2]) / 2])
    hy = (hi[1] - lo[1]) / 2
    set_ov(o, *BLK, 'TransformComponent', 'position', [0.0, round(hy, 3), 0.0])
    set_ov(o, *BLK, 'CollisionContentComponent', 'halfExtents', r([(hi[0] - lo[0]) / 2, hy, (hi[2] - lo[2]) / 2]))
    report.append(f'{nm}: x {lo[0]:.0f}~{hi[0]:.0f} z {lo[2]:.0f}~{hi[2]:.0f} 높이 {top:.0f}')
# 탈출 불가 문: 새 유리문 두 짝(문틀 포함) 전체를 막는다
dl, _ = boxes['SM_LV01_ExhibitionElevator_Door_L_Frame']; _, dh = boxes['SM_LV01_ExhibitionElevator_Door_R_Frame']
door = L.named('엘리베이터 (탈출 불가)'); dp = door['transform']['position']
half = r([10.0, dh[1] / 2, (dh[2] - dl[2]) / 2])
door['transform']['position'] = r([dp[0], 0.0, (dl[2] + dh[2]) / 2])
set_ov(door, DOOR_OBJ, 'Door · 기능', 'TransformComponent', 'position', [0.0, half[1], 0.0])
set_ov(door, DOOR_OBJ, 'Door · 기능', 'DoorContentComponent', 'halfExtents', half)
report.append(f'엘리베이터 (탈출 불가): z {dl[2]:.0f}~{dh[2]:.0f}, 반크기 {half}')

# ---------- 4. 충돌 ----------
def col(kind, key, lo, hi):
    lo = [lo[0], max(lo[1], 0.0), lo[2]]
    L.add(collision(kind, newid('col|' + key), f'{kind.capitalize()} | {key}', lo, hi))
    report.append(f'  {kind} {key}: x {lo[0]:.0f}~{hi[0]:.0f} y {lo[1]:.0f}~{hi[1]:.0f} z {lo[2]:.0f}~{hi[2]:.0f}')
# 메인홀 입구: 홀 동쪽 외벽 사이(z 3149~3648) 개구부를 막는다
col('wall', 'Main hall grand entrance', *boxes['SM_LV01_MainHall_GrandEntrance'])
# 포토존: 뒷벽(뒤가 메인홀이라 막아야 한다) · 카메라 · 간판 · 무대 세트(인형·의자·우산 위로 올라가지 않게)
col('wall', 'PZ | Rear_Wall', *boxes['PZ | Rear_Wall_Part0'])
col('block', 'PZ | Bellows camera and tripod', *boxes['PZ | Bellows camera and tripod.001'])
col('block', 'PZ | Signboard', *boxes['PZ | Signboard'])
slo, shi = boxes['PZ | Stage']
col('block', 'PZ | Stage set', [slo[0], 0.0, slo[2]], [shi[0], 150.0, shi[2]])

L.save()
print(f'objects {len(L.out)}')
print('\n'.join(report))
