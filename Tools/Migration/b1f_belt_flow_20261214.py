# -*- coding: utf-8 -*-
"""L_B1F 최소 흐름 데이터 (설계 문서 2.3·2.4, 코드 C1·C3와 짝).

- 하행 벨트 옆 하차 구역 `belt.side.exit`: 벨트 위에서 이 상자 안으로 옆걸음하면 b1.landing에 내린다.
- 인형창고 강화문 `doll.shutter`: 인스펙터 두드림 파괴 횟수 10. 열림 회전·이동 0 (부서질 때 돌아가지 않게).
  빈 자리 표시 `presentation.b1.shutter.doll.shutter`(Fire shutter / 인형창고 문)를 지운다: 있으면 닫힌 강화문이 숨는다.
- TRG02_16: attack + wait 대신 knock|doll.shutter (횟수는 문 인스펙터 값).
- C4: 하행 벨트 belt.top은 걸어 들어가면 탄다 (boardOnEnter true, 2026-12-14 변경). [타기]도 된다.
- 하차: 벨트 하차장 문 폭만큼의 belt.side.exit에서 옆걸음하면 belt.side.exit.land까지 걸어 내린다(순간이동 없음).
- C5: LV2 카드는 리더기에 쓰면 카드 칸에서 사라진다 (consumeOnUse). LV3는 남는다.
  카드 칸 그림은 카드 앞면 (UI/keycard_LV2.png, keycard_LV3.png). TRG02_15의 flag|card1|0은 뺀다.

다시 실행해도 같은 결과다. 실행: python Tools/Migration/b1f_belt_flow_20261214.py
"""
import os, sys

sys.path.insert(0, os.path.dirname(__file__))
from l1f_patch_common import Level, nid, ov, set_ov, tf

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
TRIG = 'Game/Content/Prefabs/Kit/Trigger.prefab.json'
TFN = ('d21359c0-ad3f-4a3e-87c6-f68cac4a5eb6', 'Trigger')
SHUTTER_FN = ('27ea9d37-a04e-4229-b57c-e474b7ffe113', 'Shutter · 기능')
CONVEYOR_FN = ('44e02bf8-bc35-4d7d-9954-3cff8c585592', 'Conveyor · 기능')
CARD = 'Game/Content/Prefabs/Level_B1F/Master Card Key.prefab.json'
CARD_FN = ('9aae6e4a-7776-40e7-896b-a07317e2f180', 'Master Card Key · 기능')

TRG02_16 = '\n'.join([
    'spawn|doll.door.front',
    'say|컨베이어 입구 비상등이 빨갛게 돌며 경보가 울린다! 무언가가 강화문을 쾅쾅 두드린다',
    'objective|강화문이 버티는 동안 플레이어 전용 통로로 제어실에 피하자',
    'knock|doll.shutter',
    'shutter|doll.shutter|open',
    'break|doll.shutter',
    'say|강화문이 부서졌다!',
    'flag|chase|1',
])


def designID(o):
    return next((x['value'] for x in o.get('overrides', []) if x['field'] == 'designID'), '')


def main():
    lv = Level(ROOT, MAP)

    # 하차 구역: 벨트(x 2830, 폭 240)의 인형창고 쪽(-x), 벨트 하차장 문(z -3540, 폭 150) 앞.
    iid = nid('b1f-belt-flow-20261214|belt.side.exit')
    if iid in lv.by:
        lv.delete(iid)
    lv.add({'id': iid, 'name': '벨트 옆 하차 구역 (belt.side.exit)', 'prefab': TRIG,
            'transform': tf([2670.0, 85.0, -3540.0], (0, 0, 0, 1), (1.5, 3.0, 1.5)),
            'overrides': [ov(*TFN, 'TriggerContentComponent', 'identityOwner', iid),
                          ov(*TFN, 'TriggerContentComponent', 'designID', 'belt.side.exit'),
                          ov(*TFN, 'TriggerContentComponent', 'halfExtents', [50.0, 50.0, 50.0]),
                          ov(*TFN, 'TriggerContentComponent', 'triggerEvent', ''),
                          ov(*TFN, 'TriggerContentComponent', 'triggerTarget', ''),
                          ov(*TFN, 'TriggerContentComponent', 'triggerCondition', ''),
                          ov(*TFN, 'TriggerContentComponent', 'triggerActions', ''),
                          ov(*TFN, 'TriggerContentComponent', 'useStructuredSteps', False)],
            'removedObjects': [{'target': 'bd624ac8-927e-4d2e-9693-901d2fc89bea', 'targetName': '트리거 실행 단계'}],
            'folder': 'B1 LV02 V04/Triggers'})

    # 내려서는 자리: 하차장 문 안쪽 인형창고 바닥 (TRG02_16 범위 안).
    mid = nid('b1f-belt-flow-20261214|belt.side.exit.land')
    if mid in lv.by:
        lv.delete(mid)
    MFN = ('86e36bb4-e263-4d37-9356-f574fd8c0abc', 'Marker')
    lv.add({'id': mid, 'name': '벨트에서 내려서는 자리 (belt.side.exit.land)',
            'prefab': 'Game/Content/Prefabs/Kit/Marker.prefab.json',
            'transform': tf([2560.0, 0.0, -3540.0], (0, -1, 0, 0)),
            'overrides': [ov(*MFN, 'MarkerContentComponent', 'halfExtents', [15.0, 15.0, 15.0]),
                          ov(*MFN, 'MarkerContentComponent', 'designID', 'belt.side.exit.land'),
                          ov(*MFN, 'MarkerContentComponent', 'identityOwner', mid)],
            'folder': 'B1 LV02 V04/Triggers'})

    shutter = next(o for o in lv.out if designID(o) == 'doll.shutter')
    set_ov(shutter, *SHUTTER_FN, 'ShutterContentComponent', 'breakKnockCount', 10)
    # 강화문은 열리지 않고 부서지기만 한다. 셔터 기본값(열 때 90° 돌고 옆으로 밀림)이면
    # 부서질 때 문 모델이 벽과 직각으로 돌아가 버린다. 부서지는 모습은 Door_Break 클립이 맡는다.
    set_ov(shutter, *SHUTTER_FN, 'ShutterContentComponent', 'openYaw', 0.0)
    set_ov(shutter, *SHUTTER_FN, 'ShutterContentComponent', 'openOffset', [0.0, 0.0, 0.0])
    # 플레이어도 열 수 없다 (설계 2.4). 부서지기 전까지 잠김.
    set_ov(shutter, *SHUTTER_FN, 'ShutterContentComponent', 'unlockCondition', 'broken:doll.shutter')

    # 셔터가 닫히면(TRG02_00 shutter|doll.shutter|close) presentation.b1.shutter.doll.shutter가
    # 있는 동안 셔터 본체(강화문 아트 포함)가 숨는다. 이 자리 표시는 메시도 비어 있으니 지운다.
    old = next((o for o in lv.out if designID(o) == 'presentation.b1.shutter.doll.shutter'), None)
    if old:
        lv.detach(old['id'])
        lv.delete(old['id'])

    trg = next(o for o in lv.out if designID(o) == 'TRG02_16')
    set_ov(trg, *TFN, 'TriggerContentComponent', 'triggerActions', TRG02_16)

    belt = next(o for o in lv.out if designID(o) == 'belt.top')
    # 2026-12-14 변경: 하행 벨트도 걸어 들어가면 탄다 (상호작용 없이).
    set_ov(belt, *CONVEYOR_FN, 'ConveyorContentComponent', 'boardOnEnter', True)
    belt['name'] = '급식엘베 · 하행 벨트 시작 (걸어 들어가면 탑승)'

    def role(o):
        return next((x['value'] for x in o.get('overrides', []) if x['field'] == 'role'), 'card2')
    cards = [o for o in lv.out if o.get('prefab') == CARD]
    for o in cards:
        lv2 = role(o) == 'card1'
        set_ov(o, *CARD_FN, 'PrototypePlacementComponent', 'consumeOnUse', lv2)
        set_ov(o, *CARD_FN, 'PrototypePlacementComponent', 'inventoryIcon',
               f'Game/Content/BabyDoll/UI/keycard_{"LV2" if lv2 else "LV3"}.png')

    t15 = next(o for o in lv.out if designID(o) == 'TRG02_15')
    actions = next(x['value'] for x in t15['overrides'] if x['field'] == 'triggerActions')
    actions = '\n'.join(line for line in actions.split('\n') if line != 'flag|card1|0')
    set_ov(t15, *TFN, 'TriggerContentComponent', 'triggerActions', actions)

    lv.save()
    print('belt.side.exit, doll.shutter breakKnockCount 10, TRG02_16 knock, belt.top walk-in, belt.side.exit.land,',
          'cards', [(designID(o) or '(prefab)', role(o)) for o in cards])


if __name__ == '__main__':
    main()
