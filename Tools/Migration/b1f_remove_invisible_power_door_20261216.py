# -*- coding: utf-8 -*-
"""L_B1F_Factory: 보이지 않는 '동력제어실 문'(Floor_L_메인 홀_7_T15 북쪽 끝, -866, -2246)을 지운다.

Shutter 프리팹 인스턴스(L2:xgwlhss2mqvga)는 아트 노드를 removedObjects로 지웠고, 짝인 Fire Shutter Art는 mesh가 null이라
아무것도 보이지 않는데 문 충돌과 '문 열기' 상호작용만 남아 있었다. B1F 아트 맵에는 이 자리에 문이 없다.
동력제어실 방(Room Area L2:t3sukbjam4jvb)은 LevelScenarioGuide가 쓰므로 남긴다. 문 designID는 코드 · 룰에서 쓰지 않는다.

실행: python -I -B Tools/Migration/b1f_remove_invisible_power_door_20261216.py   (여러 번 실행해도 결과가 같다)
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from l1f_patch_common import Level
import b1f_colliders_shelves_20261216 as C

ROOT = C.ROOT
MAP = 'Game/Content/Maps/L_B1F_Factory.level.json'
GONE = ('d9a0b736-0830-4cf0-bb17-62b356dfd322',  # 동력제어실 문 (Shutter)
        'd973e296-2372-4c42-97c4-898e158ac126')  # Fire shutter / 동력제어실 문 (mesh 없음)


def main():
    lv = Level(ROOT, MAP)
    for oid in GONE:
        if oid in lv.by:
            print('지움:', lv.by[oid]['name'])
            lv.detach(oid); lv.delete(oid)
    lv.save()


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main()
