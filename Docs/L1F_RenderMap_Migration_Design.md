# L_1F_Exhibition ← RenderMap 이전 설계

기준: 2026-12-10, `Game/Content/Maps/RenderMap.json`(124 오브젝트)과 `Game/Content/Maps/L_1F_Exhibition.level.json`(327 오브젝트).
목표: RenderMap의 배경·프랍·조명 배치를 1층 최종 레벨로 확정하고, L_1F_Exhibition의 게임 기능(시나리오·트리거·은신·문·통로·카드)을 그 배치 위에 다시 얹는다.

---

## 1. 조사 결과 (설계 전제)

### 1.1 두 맵은 좌표계와 배치가 다르다
| | L_1F_Exhibition (현재 게임 맵) | RenderMap (확정 아트) |
| --- | --- | --- |
| 범위 | X −540…3310, Z 0…7940 | X −2330…430, Z 400…6150 |
| 바닥 높이 | y = 0 | y = −86 |
| 화장실 문 | (1110, 1530) / (1110, 2490), 간격 960 | (−1575, 1535) / (−1575, 1936), 간격 400 |
| 구성 | Unreal 블록아웃(Block 120·Wall 50·Floor 24) + 기능 프리팹 | 방 단위 glTF 11개 + 조명 63개 + 일부 프리팹 |

방 크기와 간격이 방마다 다르게 압축돼 있어서 **하나의 이동/회전으로 맞출 수 없다.** 따라서 "아트를 게임 맵에 맞춘다"가 아니라 **"게임 기능을 RenderMap 배치에 다시 배치한다"**가 이전의 기본 방향이다. 시나리오 로직(트리거 액션, designID, flag, role, keyID)은 그대로 재사용하고 **위치만 바꾼다.**

### 1.2 RenderMap에는 충돌이 없다
glTF 프리팹 인스턴스는 메시만 만든다. 엔진에 메시 충돌 생성이 없고, 걷기·막기는 `Kit/Floor`(GroundContent)·`Kit/Wall`·`Kit/Block`(CollisionContent)만 담당한다. 기존 L_1F의 블록아웃 194개는 옛 배치용이라 쓸 수 없으므로 **충돌을 RenderMap 기준으로 새로 만들어야 한다.**

### 1.3 RenderMap 조명은 시나리오 소등에 반응하지 않는다
`lightsout`/`darken`(TRG01_04·08·14)은 `ProximityLightComponent`가 붙은 조명만 끈다(`BabyDollApplication.cpp:1548`). RenderMap의 Spot/Point 63개에는 이 컴포넌트가 없다.

### 1.4 문 기능은 "자기 오브젝트를 회전"한다
`DoorContentComponent`가 붙은 오브젝트 자체가 `openYaw`로 회전하고 `openOffset`만큼 이동하며, 자식(아트)이 따라간다(`ContentSceneRuntime.cpp:1925`). 따라서 문 기능을 붙일 대상은 **경첩 기준으로 회전해도 자연스러운 피벗**을 가져야 한다.
프리팹 인스턴스는 `removedObjects`·`addedComponents`·`addedObjects`를 지원한다(`Prefab.h:116`).

---

## 2. 이전 방식 (권장안)

1. **RenderMap 전체를 L_1F에 복사**: glTF 인스턴스 11개, 조명·안개·스카이, 기존 프리팹 인스턴스.
   - **Y +86 이동**(권장): 바닥을 y=0으로 맞춘다. 엔진의 `floorHeights {0, 640}`, 트리거 높이 150 같은 1층 관례와 일치하고, 기존 기능 오브젝트의 y값을 그대로 쓸 수 있다. X/Z는 RenderMap 그대로 둔다.
2. **L_1F의 옛 배치 전용 오브젝트 삭제**: Block 120 · Wall 50 · Floor 24 · Industrial Ceiling 1 · Room Light 6 · 옛 Display001 아트 조각.
3. **게임 기능 오브젝트 유지 + 재배치**: 아래 3장 매핑표대로 위치·회전·크기만 새 값으로 바꾼다. designID·triggerActions·role·keyID는 그대로 둔다.
4. **RenderMap의 해당 glTF 노드는 `removedObjects`로 숨기고 프리팹으로 교체**한다(문·책상·카드·바리케이드 등). 원본 glTF 파일은 수정하지 않는다.
5. **충돌 생성**: 3.6 참고.

작업은 **1회용 이전 스크립트 + 매핑 테이블(JSON)**로 한다. 손으로 300개를 옮기면 재현·검토가 어렵고, 매핑 테이블만 고쳐 다시 돌릴 수 있게 한다. 결과 맵은 에디터에서 F7(트리거)·F8(은신) 표시로 검수한다.

---

## 3. 매핑표

좌표는 **RenderMap 월드 기준(X, Z)**, Y +86 이동 전 값이다. glTF 노드 좌표는 엔진 변환(x 반전·×100)과 인스턴스 변환(32,−86,108 / Y 180°)을 적용해 경계 상자 중심으로 계산했다.

### 3.1 책상 → 숨을 수 있는 책상 (`Common/Hiding/Table Hiding Spot`)
| L_1F 기능 (designID) | RenderMap 대상 | 위치 (X, Z) | 방향 |
| --- | --- | --- | --- |
| 튜토리얼 테이블 | Tutorial table (LV01_08) | (−2169, 2711) | 긴 변 X |
| 튜토리얼 테이블 (nkdmkvfuzi481) | Tutorial table B (LV01_08) | (−1722, 2711) | 긴 변 X |
| 테이블 (lv4mvn4a4wfhy) | Hide table A (LV01_09) | (−2222, 3035) | 긴 변 Z |
| 테이블 (lvm4l1vfz3zfk) | Hide table B (LV01_11) | (−1647, 3373) | 긴 변 Z |
| 테이블 (lvkibj3j4wj99) | Hide table C (LV01_11) | (−2182, 4013) | 긴 변 Z |
| 파괴 지정 테이블 (break.table) | Destruction target table (LV01_10) | (−1935, 2711) | 긴 변 Z |
| 식탁 (lv7ns26lrwbqc) | Staff meal and staff-card table | (−622, 5748) | 긴 변 Z |

- 숨길 원본: 06_Special_Exhibition의 각 table 노드, Display_Cases_and_Props의 `BD12 | … Display001 joined`, RenderMap의 `Original breakable 1~4`(Display001_AuthoredStages) 인스턴스와 `Display001 Voronoi stages`(StageArt).
- 아트: Table Hiding Spot의 Art 자식을 **Display001_AuthoredStages(정상·파손·파괴 3단계)**로 교체한다. 전시 인형(`n | Normal | display plush …`, 현재 AuthoredStages의 addedObjects)은 새 인스턴스 아래로 옮긴다.
- 진입·은신·탈출 마커는 책상 방향에 맞춰 회전하고 F8에서 출입 여유를 확인한다. 식탁은 의자 3개(Staff chair 1~3)가 출입을 막지 않는지 확인한다.

### 3.2 화장실 문 → 남/여 화장실 문 프리팹
| L_1F 기능 | 교체 프리팹 | 루트 위치 (X, Y, Z) | 숨길 원본 |
| --- | --- | --- | --- |
| 여자화장실 문 (toilet.f) | `Level_1F/Restroom Door Women` | (−1575.32, −86, 1535.48), 회전 없음 | `LV01 | Restroom Women Static`, `… Leaf` |
| 남자화장실 문 (toilet.m) | `Level_1F/Restroom Door Men` | (−1575.32, −86, 1935.53), 회전 없음 | `LV01 | Restroom Men Static`, `… Leaf` |

프리팹 내부의 문짝 오프셋(z −52.25, 180° 회전)이 RenderMap의 Static/Leaf 배치와 **정확히 일치**한다. 기존 Kit/Door 인스턴스의 오버라이드(잠금 해제·requiredKeyID 0·designID)를 새 인스턴스로 옮긴다.

### 3.3 프리팹이 없는 문 → 문 기능 부착
| L_1F 기능 (designID / role) | RenderMap 노드 (glTF) | 문짝 중심 (X, Z) · 크기 | 상태 |
| --- | --- | --- | --- |
| 직원통로 (잠김) | Staff corridor \| closed door (03) | (−435, 1398) · 116×222 | 영구 잠김 |
| 직원통로 문 (카드) (stairs.door / stairsDoor) | Staff card lock (LV01_16) \| leaf (07) | (−535, 4898) · 201×208 | 잠김, requiredKeyID 101 |
| 판매점 쪽 문 (안에서 열림) (staff.door / staffDoor) | Staff Lounge return (inside release) \| leaf (07) | (−857, 5374) · 197×208 | 안쪽 손잡이로 열림 |
| 우측계단실 문 | Down to Basement (LV01_16) \| leaf (07) | (−291, 5281) · 193×208 | 열림 |
| 엘리베이터 (탈출 불가) | Elevator glass tube (03) | (−1447, 4148) | 열리지 않음(막기 전용) |
| (신규) 화장실 칸막이 문 ×6 | Cubicle door 01~03 (04, 05) | 여 (−1744/−1898/−2079, ~1540), 남 (−1718/−1821/−1966, ~1905) | 열림 |

부착 방식 (권장 A):
- **A. Kit/Door 인스턴스 + 아트 이관**: 원본 노드를 `removedObjects`로 숨기고, 그 자리에 `Kit/Door` 인스턴스를 **경첩 위치**에 둔다. Art 자식은 같은 glTF를 가리키되 해당 노드만 남기는 인스턴스로 바꾼다(나머지 노드는 removedObjects). 회전 피벗이 경첩이 되므로 `openOffset` 없이 `openYaw`만으로 열린다. 충돌(halfExtents)은 문짝 경계 상자로 정한다.
- B. glTF 노드에 `addedComponents`로 DoorContentComponent 직접 부착: 파일이 가볍지만 노드 피벗이 경첩이 아니면 `openOffset`으로 보정해야 하고 검증이 어렵다.
- C. 아트팀이 문짝을 경첩 피벗의 개별 glTF로 다시 내보내고 Restroom Door처럼 프리팹화: 가장 깔끔하지만 아트 작업이 필요하다.

### 3.4 카드키·카드 리더기
| 기능 | 배치 | 위치 (X, Z) | 비고 |
| --- | --- | --- | --- |
| 임시 직원 카드 (card1, keyID 101) | `Level_1F/Staff Card (LV01 art)` | (−650, 5738), 식탁 위 y≈−6 | 원본 `Staff card`, `Staff card stripe` 노드 숨김 |
| 카드 리더기 (직원통로 문 바깥) | 원본 `CardReader_Compact_*` 노드 유지 + 문 상호작용 | (−392, 4883), 판매점 쪽 | 카드 판정은 문(requiredKeyID 101)이 한다. `stairs.approach` 마커를 리더기 앞으로 옮긴다 |
| 판매점 쪽 문 안쪽 손잡이 (staffLever) | `Level_1F/Card Reader Large (LV01 art)` | 직원 휴게실 안, 문 옆 (≈ −760, 5420) | 기존 Inner Door Lever 인스턴스 대체 |

RenderMap에 있는 `LV01 | Card Reader Large | Staff Door Interior`(−536, 1388)는 X가 카드 문(−535)과 같고 Z만 3500 어긋나 서쪽 직원통로 안에 떠 있다. **잘못 놓인 것으로 보고 위 손잡이 배치로 대체**한다(확인 필요, 5장).

### 3.5 통로 (플레이어 통과)
| L_1F 기능 | RenderMap 대상 | 입구 → 출구 (X, Z) |
| --- | --- | --- |
| 청소 캐비닛 통로 (여→남) | 여자화장실 청소 캐비닛 + Crawl lining (04) | (−2160, 1700) → (−2160, 1900) |
| 청소 캐비닛 통로 (남→전시실) | 남자화장실 청소 캐비닛 + Crawl lining + SM_ExhibitionShelf_Duct | (−2160, 2075) → (−2160, 2360) |
| 캐비닛 통로 (고객↔직원 휴게실) | Pass-through cabinet (07) | (−1400, 5535) → (−1285, 5535) |
| 플레이어 전용 통로 | 대응 아트 없음 | 5장 결정 필요 |
| 일방통행 (전시실→메인홀) | 갤러리→아트리움 출구 (Gallery exit silhouette 조명 부근 ≈ −1572, 3790) | 정확한 개구부는 충돌 생성 후 확정 |

`Kit/Crawl Passage`의 entryPoint/exitPoint를 위 좌표에 두고, 통로 주변의 Wall 충돌을 비운다. 캐비닛 문짝(Fab SM_LockerDoor)은 아트로 유지한다.

### 3.6 그 밖의 기능 프랍
| L_1F 기능 | RenderMap 대상 | 위치 (X, Z) |
| --- | --- | --- |
| 가구 바리케이드 (barricade, Kit/Door 파괴형) + Furniture Barricade 아트 | Solid collapsed furniture | (−1599, 2511) |
| 포토존 커튼 (Curtain) | 커튼 벽 사이 개구부 | (129, 1398) |
| 라디오 (Radio + Radio Set Art, radio.target) | BD12 SM_Radio | (−311, 3376) |
| 전시관 팸플릿 | 안내 데스크 상판 | Desk_Countertop (−568, 2891) 위 |
| 유리 타일 3 + glass 트리거 | Glass shard tile | (−2139, 3082) 주변 |
| 기믹용 인형 (태엽 병아리, Lure) | Windup_Duck (이미 프리팹) | (−481, 4680) |
| 기믹용 인형 빈 박스 | Guest empty package | (−1827, 5379) |
| 사용설명서 | Guest instruction sheet | (−1779, 5385) |
| Player Start (player.start) | 수장고 | (≈ 100, 700) |
| Stitch spawn / Enemy Start (monster.1) | 유리 엘리베이터 | (−1447, 4148) 앞 |
| 1층 계단 → B1F (Level Transition, f1.exit) | Basement stair 아래 착지 | (342, 5148), y −316 |

### 3.7 방·트리거·마커·순찰
- **Room Area 14개**: RenderMap 방 경계(바닥 노드 경계 상자)로 크기·위치를 다시 잡는다. 수장고 · 포토존 · 메인홀(아트리움) · 여/남 화장실 · 특별 전시실(갤러리) · 기념품 전시관 · 고객/직원 휴게실 · 직원통로(카드 복도) · 우측계단실 · 서쪽 직원통로 · 엘리베이터. "좌측계단실"은 대응 공간이 없으면 삭제한다.
- **트리거 20개 · 마커 10개**: 각 트리거를 소속 방 기준으로 대응 위치에 옮긴다. 예: TRG01_02(포토존 진입) → 커튼 통과 직후, TRG01_04(엘리베이터 연출) → 아트리움 중앙, TRG01_05/toilet.* → 화장실 입구, glass.* → 유리 타일 위치.
- **순찰 3개** (1f.hall / 1f.exhibit / 1f.loop): 새 마커를 지나도록 지점을 다시 찍는다.
- 표지(Door Frame Sign 8, Landmark Sign 6)는 새 문틀 위치로 옮기고, 맞는 자리가 없으면 뺀다.

### 3.8 충돌 생성
이전 스크립트가 glTF 노드 이름과 경계 상자로 충돌을 만든다.
- **Kit/Floor**: `stone floor`, `floor`, `stage`, `landing` 노드 → 방 바닥. 계단은 Kit/Stairs 또는 경사 Floor.
- **Kit/Wall**: `wall`, `envelope`, `partition`, `return`, `jamb`, `curtain wall` 등 높이 200 이상 얇은 노드.
- **Kit/Block**: 선반·캐비닛·진열장·데스크 링·받침대처럼 플레이어를 막는 큰 프랍.
- **제외**: 문짝(문 기능이 충돌을 가짐), 통로 개구부, 천장·조명·소품(높이 30 미만).
- 생성 결과는 "Collision (generated)" 폴더에 두고, 충돌 표시로 검수한 뒤 손으로 보정한다.

### 3.9 조명
- RenderMap 조명 63개를 그대로 쓰고 L_1F Room Light 6개는 지운다.
- 시나리오 소등이 동작하도록 **각 조명에 ProximityLightComponent를 붙인다**(Base Intensity = 현재 intensity). 방 단위 반응이 필요한 조명은 Room 모드로 해당 Room Area에 연결한다.

---

## 4. 작업 순서

1. 매핑 테이블 `Tools/L1F_RenderMap/mapping.json` 작성 (3장 내용).
2. 이전 스크립트 `Tools/L1F_RenderMap/migrate.py`:
   RenderMap 복사(+86) → 옛 블록아웃 삭제 → 기능 오브젝트 재배치 → 원본 노드 removedObjects → 프리팹 교체/문 기능 부착 → 충돌 생성 → 조명 컴포넌트 부착 → JSON 검증(ID 중복·참조 대상 존재).
3. 에디터에서 열기 → F7/F8 · 충돌 표시 검수 → 손 보정 → 저장.
4. Play로 시나리오 1회 통과: 수장고 → 커튼 → 팸플릿 → 엘리베이터 연출 → 화장실 추격/문 닫기 → 캐비닛 통로 2개 → 테이블 은신 → 유리 → 바리케이드/파괴 테이블 → 휴게실 통로 → 카드 → 병아리 유인/문 닫기 → 카드 문 → 계단 → B1F.
5. `RenderMap.json`은 아트 원본으로 남기고 수정하지 않는다.

---

## 5. 결정이 필요한 항목

1. **Y +86 이동**: 바닥을 y=0으로 맞출지(권장), RenderMap 값 그대로(−86) 둘지.
2. **문 기능 부착 방식**: A(Kit/Door + 아트 이관, 권장) / B(addedComponents) / C(경첩 피벗 glTF 재출력).
3. **화장실 칸막이 문 6개**를 열리는 문으로 만들지, 아트로 둘지.
4. **플레이어 전용 통로**: RenderMap에 대응 아트가 없다. 커튼 옆에 Narrow Gap을 새로 둘지, 삭제할지.
5. **`Card Reader Large | Staff Door Interior`** (−536, 1388): 잘못 놓인 것으로 보고 직원 휴게실 안쪽 손잡이로 옮겨도 되는지.
6. **카드 리더기**: 현재처럼 문이 카드를 판정하고 리더기는 아트로 둘지, LED 상태가 바뀌는 `Card Reader Compact` 프리팹을 새로 만들지.
7. **좌측계단실 Room Area**: 대응 공간이 없으면 삭제해도 되는지.

---

## 6. 확정 결정과 구현 결과 (2026-12-10)

### 6.1 결정
1. 전체 Y +86 (바닥 y=0). 2. 문 = Kit/Door + 원본 문짝 아트 이관. 3. 칸막이 문 6개도 열림. 4. 커튼 옆 플레이어 전용 통로 없음. 5. `Card Reader Large | Staff Door Interior`는 직원 휴게실 안쪽 문 옆으로 옮김. 6. LED 리더기 신규(카드 없음 빨강 · 카드 있음 초록 · 평상시 꺼짐). 7. **RenderMap.json은 수정하지 않는다.** 내용 전부를 L_1F로 복사해 그 위에서만 작업한다.

### 6.2 만드는 법 (재실행 가능)
```
Binaries/v143/x64/Release/SeonEngine.exe --rendermap-dump=Game/Content/Maps/RenderMap.json --windowed
python -I Tools/Migration/l1f_from_rendermap.py . Saved/RenderMapDump.tsv Saved/L_1F_Exhibition.before_rendermap.level.json
```
- 덤프(`RenderMap1F`)는 오브젝트마다 월드 위치·회전·크기, 월드/로컬 경계 상자, 메시·재질 경로, 부모/인스턴스 ID를 쓴다.
- 스크립트 세 번째 인자는 **이전 전 L_1F 원본**이다(기능 오브젝트를 여기서 가져온다). 결과는 `L_1F_Exhibition.level.json`에 쓴다.
- glTF 노드 원본 ID = SHA-256(`소문자 glTF 경로|노드 이름(%·| 이스케이프)`) 앞 16바이트. 인스턴스 안 ID = 같은 해시(`인스턴스 ID|원본 ID`). RenderMap 686개 노드 전부로 검증했다. 이 공식으로 복사본의 `removedObjects`를 정확히 적는다.

### 6.3 결과 (708 오브젝트, 엔진 로드 경고 없음)
- RenderMap 367개 중 빠진 것은 프리팹으로 교체된 것뿐: 화장실 문틀·문짝·매트(→ 화장실 문 프리팹), 오배치 대형 리더기(→ LED 리더기 프리팹), 책상 스테이지 아트 인스턴스 5개(→ 은신 책상 안으로 이관). glTF 노드 숨김: 팸플릿 2, 식탁, 직원 카드 2, 라디오, 칸막이 문 6.
- **은신 책상**: Kit/Hiding Spot + RenderMap 스테이지 아트(정상/파손/파괴)와 전시 인형을 은신 기능 아래 단계 칸으로 이관.
  RenderMap 갱신으로 책상이 바뀌어 매핑을 다시 잡았다: 튜토리얼 ×2 → Tutorial table / B, break.table → Hide table A(Voronoi 파편), 테이블 lv4mvn4a4wfhy → Hide B, lvkibj3j4wj99 → Hide C, 식탁 → Staff meal table. **lvm4l1vfz3zfk는 대응 책상이 없어 제외.**
- **문**: 경첩 피벗 문 3개(카드 문 stairsDoor, 휴게실 문 staffDoor, 계단실 문)는 문짝 메시에 구워진 열림 각도(13.3°, 18°)를 닫힘으로 되돌리고 collisionOffset으로 충돌을 문짝에 맞췄다. 칸막이 문 6개는 노드를 숨기고 같은 메시를 Kit/Door 경첩 아래로 옮겼다(칸 안쪽으로 열림, designID `toilet.f/m.stallN`). 직원통로 잠긴 문·엘리베이터는 아트 없이 막는 문, 바리케이드는 무너진 가구 아트를 문 아래로 옮겨 부서지면 위로 치운다.
- **카드·리더기**: 임시 직원 카드 → `Staff Card (LV01 art)` 식탁 위. 휴게실 안쪽 → 신규 `Level_1F/Card Reader Large (LED)`(staffLever + CardReaderComponent). 카드 문 바깥 소형 리더기는 RenderMap 아트에 CardReaderComponent만 붙임(linkedID `stairs.door`). LED 재질은 `LV01_CardReader_Large/Materials`의 Red/Green On/Off.
- **통로**: 여→남, 남→전시실(캐비닛·덕트), 고객↔직원 휴게실(통과 캐비닛, 틈은 블록으로 막음). 일방통행은 전시실 출구(−1572, 3785), 로컬 +Z가 전시실이 되도록 −90°.
- **충돌**: 메시 경계 상자로 바닥 15 · 벽 114 · 블록 87 생성("Collision (generated)" 폴더, 아트 없음) + 지하 계단 경사(groundRise 216) + 엘리베이터 통 3면.
- **조명**: RenderMap 조명 63개 전부에 ProximityLightComponent(반경 1500, baseIntensity = 원래 세기). L_1F Room Light·천장·그레이박스 벽/바닥은 삭제.
- **방·트리거·마커·순찰**: 방 14개는 RenderMap 방 경계로 다시 잡고, 트리거·마커·순찰점은 소속 방 기준 비례 이동(크기도 비례). 바리케이드/파괴 책상 접근점, 카드 문 접근점, 스티치 시작점(유리 엘리베이터), 계단 출구·레벨 이동은 직접 지정. 충돌 안에 들어간 마커 2개는 밖으로 밀었다.
- 삭제한 L_1F 연출물: Door Frame Sign 8, Landmark Sign 6, Furniture Barricade·Radio Set Art(Box 아트, RenderMap 아트로 대체).

### 6.4 남은 확인 (Play 검수 필요)
- 시나리오 1회 통과로 트리거 위치(특히 TRG01_03/04 안내 데스크 주변, glass.* 전시실)와 순찰 경로를 확인한다. 비례 이동이라 손 보정이 필요할 수 있다.
- 전시실 남동쪽(X −2311 ~ −1986, Z 4398)은 RenderMap에 낮은 징두리만 있어 기념품 전시관과 바로 이어진다. 일방통행을 거치지 않는 길이 생기므로 막을지 결정이 필요하다.
- 소형 리더기 LED가 대형 리더기 재질(같은 아틀라스 가정)로 올바른 색이 나는지 눈으로 확인한다.

### 6.5 플레이 가능화 (타이틀 → 1F → B1F)
- 타이틀의 Start는 원래 `L_1F_Exhibition`으로 들어간다(GameStartApplication). 새 맵에서 막혔던 것과 수정:
  - **designID 중복**: Kit/Floor·Wall·Door·Hiding Spot 프리팹에 고정 designID가 들어 있어, 새 인스턴스는 빈 designID로 덮는다(원본이 프리팹 기본 ID를 쓰던 튜토리얼 테이블은 `L1:lv4qmw2wxfogo` 유지).
  - **designID 소실**: designID는 `identityOwner`가 자기 오브젝트 ID일 때만 유지된다. 새로 만든 인스턴스(와 태엽 병아리)의 소유자를 `nid(인스턴스|원본)`으로 다시 적는다. 원본 ID 그대로 옮긴 오브젝트는 건드리지 않는다(중첩 프리팹).
  - **플레이어 시작**: 수레를 정면으로 보던 자리 → 수장고 가운데 통로 (90, 0, 480), 분홍 커튼 쪽(+Z)을 본다.
  - **통로**: 남→전시실 통로 입·출구가 양쪽 캐비닛·덕트 선반에 붙어 있어 길이를 330으로 늘림.
  - **안내 데스크**: 원형 카운터라 경계 상자 하나로 막으면 TRG01_03에 못 들어간다. glTF 꼭짓점으로 10° 링 조각 블록을 만들고 북서쪽 출입구(320–340°)는 비운다.
  - 시작 테스트(`--game-start-test`)의 계단 시작점을 새 계단 위 (−210, 0, 5148)로 옮김.
- 검증: `--game-start-test` 17/17 (타이틀, 설정, Start 카메라 전환, 1F 걷기, 통로 3개, 계단 → Level Transition → B1F 도착·걷기). 정적 동선 검사로 플레이어 시작점에서 모든 트리거·마커·상호작용 지점에 도달 가능.
- 주의: 게임 창이 포커스를 잃으면 자동 일시정지되어 이 테스트의 계단 단계가 실패한다(맵 문제 아님).
- `--level-scenario-1f-test` / `--level-scenario-floor-test`는 Map_Prototype을 쓰므로 새 L_1F의 스토리 전 구간 자동 검증은 아직 없다.

## 6.6 플레이 중 발견 수정 (카메라·스티치·통로)

- **카메라 천장**: `CameraCeilingComponent`(blockCamera)를 천장 메시 노드 6개에 붙이고, 런타임이 그 삼각형으로 카메라 팔을 자른다. 천장이 낮으면 피치도 제한된다(OrbitCamera `ceilingPitch`).
- **스티치 정지**: 스크립트 이동 목표 높이를 같은 층이면 현재 높이로 맞춘다(엘리베이터에서 내린 뒤 멈춤 해결).
- **통로가 되돌아 나옴**: 생성 충돌(청소 캐비닛·로커·덕트 선반·통과 캐비닛 틈 막기)이 입구를 전체 높이로 막아, 자동 기어가기가 중간에 막혀 되돌아갔다. 생성기는 이제 통로 띠(길이+5, 폭 ±33)와 겹치는 벽·블록에서 높이 90 아래를 잘라낸다. 서서 지나가는 것은 통로 프리팹의 기어가기 전용 몸체(passHeight 90)가 막는다. 'pass-through gap' 블록은 삭제했다.
- **통로 상호작용**: 화장실 칸 문 기본 상자(문짝+150cm)가 통로 입구까지 덮어 칸 문이 선택됐다. 칸 문 상자를 문짝 앞뒤 60cm로 좁히고, 통로 BoxCollider를 두 입구를 덮는 크기(길이+45, 폭+30)로 맞췄다.
- **좁은 방 카메라 가림**: 화장실 두 방의 아트 메시(문짝·로커 문·조명·환기구 제외)와 통로 둘레 마스크 3개(카메라 가림 메시 246개)에 `CameraCeilingComponent`를 붙여, 카메라가 그 뒤로 들어가지 않는다. 화장실 표본 688개 중 가려진 시야: 135 → 41.
- **검사(`--game-start-test`)**: 통로마다 실제로 입구에서 T로 들어가 반대편까지 기어가는지(양방향), 화장실 카메라 가림 비율이 10% 이하인지 확인. 계단 전환 대기 중에도 시뮬레이션을 진행해 창이 뒤에 있어도 통과한다. 23/23 통과.

## 6.7 깨진 유리 · 전시실→휴게실 길

- **떠 있던 유리**: 예전 맵에서 깨진 유리 패치 2개(glass.art.b/c)가 y=150(유리 트리거 중심 높이)에 있었고, 생성기가 높이를 그대로 옮겼다. 이제 패치는 바닥(y=0)에 놓고, 방 비례로 늘였던 반폭도 원래 값으로 둔다.
- **밟는 소리**: `glass_step` 큐가 임시 음원(ladder_contact)이었다. Kenney Impact Sounds의 `impactGlass_light_000..004`(CC0)를 `Horror/glass_step_1..5.wav`(모노 48kHz PCM24)로 넣었다. 반복 트리거(glass.repeat/.a)는 패치 크기+30cm로 줄이고 바닥 높이로 내렸으며, 첫 패치(TRG01_08 자리)에도 `glass.repeat.0`을 추가했다(돌파 후 다시 밟아도 소리).
- **보이지 않는 벽**: RenderMap의 `LV01_Plan_GreenDado`(전시실 북쪽 출입구, 높이 102)는 그 자리에 그려지지 않는데 생성기가 충돌 블록을 만들었다. 제외 이름 목록의 'dado'가 대소문자 때문에 걸리지 않았던 것으로, 'Dado'를 추가해 블록을 없앴다.
- **검사**: `--game-start-test`에 전시실→휴게실 경로(353cm), 유리 패치 3개 바닥·소리 트리거 확인 추가. 25/25.

## 6.8 통로 카메라 · 휴게실 진입 끊김 · 직원 카드 책상

- **통로 진입/탈출 카메라**: 통로 카메라로 블렌드하는 동안 위치를 직선 보간(Lerp)해서 벽을 가로질렀다. `OrbitCameraComponent::BlendFixed`가 블렌드 중의 위치도 플레이어 쪽에서 쏜 스프링암(공간 + 천장 메시)으로 잘라, 벽 뒤로 넘어가지 않는다. 통로 주변 미술 메시(캐비닛·덕트 뚜껑 등, 통로 상자 ±120cm 안의 낮은 메시 17개)를 카메라 차단 메시에 추가했다. 남자화장실 쪽 통로 입구는 덕트 뚜껑(z 1783–1879) 밖(z 1923)으로 옮겼다. 결과: 3개 통로 왕복 1,882프레임 중 일부 가림 2프레임.
- **휴게실 진입 끊김**: 휴게실 입구 트리거(TRG01_09)가 스티치 순찰(1f.loop)과 목표 안내를 바꾸면서 그 프레임에 1층 전체 경로를 처음 탐색했다. 탐색이 격자 연결을 처음 닿을 때 만들고(수십만 번 충돌 검사), 바닥 하나가 몇 mm 달라 격자가 '층 여러 개'로 취급되어 모든 장애물과 검사했다. 그 결과 프레임 하나가 120–260ms로 튀었다.
  - `LayerNavigation::Get`: 격자를 만들 때 모든 연결을 함께 만들고, 1m 칸별 장애물 목록을 층 여러 개 격자에도 쓴다. 1층 격자는 5초가 아니라 약 170ms로, 레벨 로드 때 만든다(플레이어 안내용 격자도 로드 때 만든다).
  - 문 같은 움직이는 장애물은 그 근처 연결에서만 다시 검사한다.
  - 잠긴 문 너머처럼 갈 수 없는 목표는, 한 번 다 뒤진 영역을 기억해 다음부터 즉시 실패한다(70ms → 0.5ms).
  - 생성기: 높이가 ±5cm 이내인 1층 바닥은 정확히 0으로 둔다.
  - 휴게실 입구 주변 경로는 첫 탐색 뒤 5ms 이하다.
- **직원 카드 책상**: 직원 휴게실 식탁(임시 직원 카드가 놓인 책상, `L1:lv7ns26lrwbqc`)을 Hiding Spot에서 충돌만 있는 Block으로 바꿨다. 스토리 ID는 Block에 그대로 두고, identityOwner를 Block 기능 오브젝트의 실제 ID(`인스턴스|소스` 해시)로 맞춰 ID 누락 경고가 나지 않는다.
  - 책상 충돌 윗면은 68cm(상판 80cm보다 낮게)다. 직원 카드의 상호작용 점(카드 프리팹의 interaction point, 높이 76cm)이 충돌 상자 안에 들어가면 가슴 높이에서 그 점까지의 시야선이 늘 막혀 카드를 집을 수 없다(처음 Block으로 바꿨을 때 이 문제가 있었다).
- **검사**: `--game-start-test`에 통로 카메라 가림(≤5%), 휴게실 주변 경로 시간(<25ms), 직원 카드 책상이 숨는 곳이 아닌지, 책상 둘레에서 카드를 집을 수 있는지를 추가했다. 29/29.

## 6.9 통로 출입이 보이는 카메라

- 문제: 통로를 다 빠져나올 무렵 카메라가 플레이어가 지나온 벽의 반대편(뒤쪽)에 남아 있었다. 스프링 암이 그 벽에 눌려 머리 위로 붙었고, 일어선 뒤에는 플레이어가 화면 밖에 있었다(종전 측정: 나온 뒤 프레임의 92~100%에서 안 보임, 통로 0·1 기어가는 중 36~65%).
- **나오는 샷**(`BabyDollApplication::ChooseCrawlExitShot`): 통로마다 한 번 고른다. 나가는 쪽 방에서 출구를 비스듬히 보는 자리 후보(각도 15~75°, 좌우, 150~270 cm, 높이 120~185) 중 암이 비어 있고 출구 안쪽·출구·일어설 자리가 보이는 곳을 고른다(GameplaySpace + 카메라 천장). 그 샷에서 인형이 보이거나 남은 거리가 70 cm 이하가 되면 그 샷으로 바로 컷한다. 섞어 가는 중간 화면은 없다.
- **일어선 뒤**: 오빗 yaw를 나가는 방향으로 한 번 맞추고, 같은 샷을 0.6 s 유지한다. 그다음 인형 뒤에 오빗 카메라가 설 자리가 생기면 0.5 s에 걸쳐 오빗으로 돌아간다. 걷거나(40 cm) 시점을 돌리거나 2.5 s가 지나면 바로 돌려준다. 상호작용 조준은 카메라 기준이기 때문이다. 순간이동(체크포인트)이면 유지하지 않는다.
- **덕트 뚜껑 컷어웨이**: 기어가는 동안 통로 위를 덮는 작은 아트 메시(바닥에서 30~260 cm 높이, 통로 80 cm 이상을 덮는 것)를 숨기고, 그 메시가 카메라를 막지도 않게 한다. 통로 0·1에서 하나씩 해당된다. 끝나면 되돌린다.
- **OrbitCamera**: 고정 샷 사이의 컷(요청 위치가 100 cm 넘게 바뀜)은 암 길이와 블렌드를 바로 새 샷으로 맞춘다. 오빗↔고정 블렌드 중에는 각도를 따로 섞지 않고 두 샷이 보는 점 쪽을 바라보게 한다(당겨진 카메라가 엉뚱한 곳을 보던 문제). 통로 샷의 `framingHeight` 110이 당겨졌을 때 화각을 넓혀 준다.
- **도구**: `--play-map-test=<map> --crawl-capture=<link>,<0|1>`로 통로 하나를 실제로 지나가며 8프레임마다 `Intermediate/Crawl_<n>.rgba`(1280×720)를 저장한다.
- **테스트**(`--game-start-test`, 29/29): 각 통로를 양방향으로 지나가며, 사용을 누른 순간부터 나온 뒤 2 s까지 확인한다. 인형의 7개 점 중 4개 이상이 화면 안(시야각 16:9)에 있고 아트에 가려지지 않아야 한다. 이 조건을 못 지킨 프레임이 통로·방향마다 5% 이하여야 한다. 결과는 0, 2.8, 0.6, 0, 0, 0%다(종전 68~85%).
- **남은 점**: 화장실 쪽 통로 0 입구는 캐비닛 앞 공간이 1 m 남짓이다. 그래서 사용을 누르기 전 서 있는 동안에는 오빗 카메라가 머리 위로 붙어 인형이 잘 안 보일 수 있다. 사용을 누르면 통로 샷으로 바뀐다.

## 6.10 홀 전시 테이블 은신 · 사운드링 4 m

- **홀 테이블 은신**: 중앙홀(Atrium)의 장식 전시 테이블 두 개(`restored ornate display table`, 서/동)에 `Hiding Spot`을 얹었다. RenderMap 아트는 제자리에 두고, 같은 자리에 은신 기능만 더한다. designID는 `L1:hallhidewest`, `L1:hallhideeast`이다. 충돌은 은신 상자가 맡으므로 자동 충돌 생성에서는 이 테이블을 뺀다(`EX_NAME`).
  - 은신 상자 반높이는 갤러리 테이블과 같은 45이고, 루트는 바닥(y=0)에 둔다. 프리팹의 숨는 자리가 45 기준이라 값이 다르면 숨는 자리가 1.5 cm 떠서 들어갈 수 없다.
  - 앞면(진입 지점)은 벤치·데스크 쪽이 아니라 홀 쪽을 보도록 180° 돌렸다. 테이블은 앞뒤 대칭이다.
  - 게임 충돌 상자는 축 정렬이라 돌아간 테이블에서는 월드 AABB가 된다. 진입 지점은 그 상자에서 플레이어 반경보다 더 떨어뜨린다.
- **사운드링**: `SoundRingAppearanceComponent.maxRadius`(화면에 그리는 링의 최대 반경)를 600에서 400 cm로 바꿨다. 기본값과 1F·B1F·Prototype 맵, 1F 생성 입력(Saved) 모두에 적용했다. 스티치가 실제로 듣는 반경은 바뀌지 않는다.
- **테스트**(`--game-start-test`, 31/31): 두 테이블 각각에서 사용을 눌러 숨고, 다시 눌러 나오는지 확인한다. 링 상한이 4 m인지도 확인한다.

## 6.11 복사할 수 있는 독립 메시

- 1층 아트는 모두 glTF 인스턴스 안에 있어서, 에디터에서 메시 하나만 복사(Ctrl+C/D)할 수 없다. 인스턴스 안쪽 오브젝트는 복사가 거절된다.
- `Exhibition wall | Main Hall partition | 06.001`(06_Special_Exhibition 인스턴스의 노드에 RenderMap이 붙인 `Assembly_095` 메시)은 인스턴스에서 뺐다. 같은 월드 위치·회전·크기의 독립 Static Mesh 오브젝트로 생성한다(폴더 `Art (standalone)`).
- 충돌은 그대로 RenderMap 덤프 행에서 생성된다. 더 빼고 싶은 메시는 생성 스크립트의 `STANDALONE` 목록에 (인스턴스 이름, 노드 이름)을 추가한다.

## 6.12 실행마다 달라지던 조명

- 원인 1: RenderMap 조명 63개 모두에 `ProximityLightComponent`(반경 15 m)가 붙어 있었다. 스티치가 같은 층에서 가까이 오면 조명이 깜빡이다 꺼졌다. 스티치 위치가 판마다 달라서 조명도 판마다 달라졌다.
  - 이 컴포넌트에 `reactToStitch`(React To Stitch) 필드를 새로 만들고, 1F RenderMap 조명은 false로 둔다.
  - 시나리오 소등(TRG01_04 `lightsout` 1200, TRG01_08 `lightsout` 1000)은 그대로 받는다. 이 소등은 매 판 같은 때에 같은 자리에서 일어난다.
  - `baseIntensity`는 RenderMap 세기 그대로다(상한 20을 넘는 조명은 없다).
- 원인 2: 옛 1F의 `Map ambient lighting`(단색 SkyLight 0.18)이 RenderMap의 HDR SkyLight(0.1)와 함께 있었다. 렌더러는 켜진 SkyLight 하나만 쓰는데, HDR이 로드되기 전과 후에 잡히는 쪽이 달라질 수 있었다. 앞의 것은 끄고(오브젝트와 역할 ambient는 남긴다), Play 중 켜진 SkyLight는 RenderMap 것 하나뿐이다.
- 테스트(`--game-start-test`, 32/32): 조명 63개는 스티치가 바로 옆에 있어도 RenderMap 세기를 유지해야 한다. 켜진 SkyLight는 하나(0.1)여야 한다.

## 6.13 1층 휴게실 아트 패스 반영 (2026-12-13, RenderMap c4f008e)

- `l1f_from_rendermap.py`를 다시 돌리면 12-11 이후 L_1F를 손으로 고친 내용이 사라진다. 그래서 RenderMap 차이(c4f008e^ → c4f008e)만 현재 L_1F에 덧입히는 `Tools/Migration/l1f_lounge_artpass_20261213.py`를 따로 두었다. 저장 형식은 엔진 형식(탭·CRLF·JS 숫자 표기) 그대로라 바뀐 줄만 diff에 나온다.
  `python -I Tools/Migration/l1f_lounge_artpass_20261213.py . <c4f008e^ RenderMap> <c4f008e RenderMap>` (이미 적용된 맵에는 멈춘다)
  공용 함수(좌표·glTF 경계·충돌 생성·저장 형식)는 `Tools/Migration/l1f_patch_common.py`에 있다.
- **특별전시실 파티션**: 9개 메시를 `SM_LV01_Etched_Partition_Narrow/Wide` + `MI_LV01_PrivacyGlass`로 바꿨다. 독립 메시 06.001과 Gap fill도 포함한다. 메시 경계가 같아 충돌은 그대로다.
- **휴게실 아트**: 07 인스턴스에서 숨긴 노드 28개에 붙어 있던 생성 충돌(부스·협탁·사물함 Block 6개)과 통과 캐비닛 조각, 직원 게시판을 지웠다. 그 대신 지민 메시 24개를 `Art (LV01 Lounge)`에, 조명 7개를 `Lighting (LV01 Lounge)`(ProximityLight, reactToStitch false)에 넣었다. 지민 앵커 4개도 그대로 둔다.
- **기능 이동**
  - 임시 직원 카드: 프리팹 아트를 `Staff_KeyCard` 메시로 바꿨다. 루트는 180°(진입점이 식탁 남쪽)이고, 메시는 지민 각도를 유지한다.
  - 식탁 Block: 새 식탁 자리(−667, 5831)로 옮겼다. 140×70, 윗면 67이다.
  - 빈 박스·사용설명서: 각각 협탁 위 지민 메시 자리로 옮겼다. 진입점이 벽·소파를 피하도록 박스는 90°, 설명서는 180°다.
- **문**: 휴게실 문짝 `SM_Staff_DoorLeaf`와 계단실 문짝 `SM_B1_StairDoorLeaf`는 지민 맵에서 14°·18° 열려 있다. 문틀 기준 0°(닫힘)로 문 기능 아래에 두었다. 휴게실 문 경첩은 새 문틀에 맞춰 x −758.6 → −764.5다. 충돌 상자는 새 문짝 경계로 맞췄다.
- **새 충돌**: 소파·협탁 2·사물함은 Block이다. 통과 책장은 통로 띠(x ±65, z ±33) 아래 90cm를 비운 Block 3개이고, 책장에는 CameraCeiling을 붙였다. 통로 입·출구(±125)는 책장 면에서 70cm 이상 떨어져 있다.
- 검증: 정적 검사(ID 중복, 자식 참조, glTF 노드 대상 0 누락, 마커·트리거가 새 충돌 안에 없음)를 통과했다. `--third-person`으로 L_1F를 로드했을 때 Prefab 경고가 없다(로드 오브젝트 173 → 204). Play로 카드 줍기·통로·두 문 동작은 아직 확인하지 않았다.

## 6.14 포토존 · 메인홀 입구 · 1층 엘리베이터 반영 (2026-12-13, RenderMap ea738e9)

- 지민 12-12 커밋(ea738e9)은 12-11 이전 뒤에 들어와 L_1F에 빠져 있었다. `Tools/Migration/l1f_photozone_lift_20261212.py`로 덧입혔다(6.13 패치와 영역이 겹치지 않아 순서는 상관없다).
  `python -I Tools/Migration/l1f_photozone_lift_20261212.py . <ea738e9^ RenderMap> <ea738e9 RenderMap>`
- **새 인스턴스**: `LV01 | Vintage photo booth`(간판·주름상자 카메라·곰·우산 조명 등), `LV01 | Main hall grand entrance`(천장 맞춤), `LV01 | Exhibition elevator`.
- **옛 것 제거**: 02_PhotoZone 노드 13개(무대·성 배경·곰·차단봉·파티 소품)를 숨기고, 성 배경에 붙어 있던 `SM_PhotoZone_Sign`과 생성 충돌을 지웠다. 03 인스턴스의 엘리베이터 바닥 2개를 숨겨 그 아래 옛 엘리베이터 오브젝트 16개(유리 통·황동 띠·프레임·케이블·샤프트·바닥 링)를 지웠다.
- **엘리베이터 기능**: 유리 통 3면 막기 Block을 새 고정 유리(x −1574~−1365, z 4021~4275, 높이 322)에 맞췄다. 탈출 불가 문은 두 유리문 전체(z 4054~4242)를 막는다. 스티치 시작점·방·TRG01_04는 그대로 새 통 안이다.
- **새 충돌**
  - 메인홀 입구: 홀 동쪽 외벽 사이 열려 있던 개구부(z 3149~3648)를 Wall로 막았다.
  - 포토존: 뒤가 메인홀이라 뒷벽을 Wall로 막았다. 카메라·간판, 무대 세트(무대 위 소품, 높이 150)는 Block이다.
- 검증: glTF 노드 대상 누락 0, 마커·트리거·시작점이 새 충돌 안에 없음, `--third-person` 로드 Prefab 경고 없음(로드 오브젝트 204 → 212). 엘리베이터 연출·포토존 동선은 Play로 확인하지 않았다.

## 6.14 벽·바닥·소품 충돌을 엔진 BoxCollider로 (2026-12-13)

- 게임은 이제 맵 아트에 붙인 엔진 `BoxColliderComponent`를 이동·길찾기·소리·카메라 충돌(GameplaySpace)로 읽는다(`Game/Source/BabyDoll/SceneryCollision.*`). 콜라이더의 충돌 프리셋이 역할을 정한다.
  - `SceneryWall`: 막고 소리도 막는다(채널 Sound에 Block).
  - `SceneryProp`: 막지만 소리는 통과한다(선반·진열장·가구).
  - `SceneryFloor`: 박스 윗면이 걷는 바닥이다(채널 Ground). 막지 않는다.
  - 게임 채널 Ground·Sound의 기본 응답은 Ignore다. 그래서 기존 트리거나 물리 소품의 동작은 바뀌지 않는다. 이 세 프리셋의 콜라이더는 물리 바디 예산(64)에도, 상호작용 트리거를 켤 때 보는 바디 수(InteractionOverlaps, 56 미만일 때만 켬)에도 세지 않는다. 처음에는 후자를 빠뜨려, 바디가 254개로 늘면서 통로(crawl)와 은신 같은 트리거가 켜지지 않았다.
  - 이 콜라이더들은 모든 배치 장애물 뒤에 붙는다. 그래서 문·은신·소품의 장애물 번호는 그대로다. 에디터의 은신 검사(HidingAuthoring)도 같은 충돌을 본다.
- L_1F 변환: `python -I Tools/Migration/l1f_kit_to_boxcollider_20261213.py .`
  - Kit 253개 중 186개는 메시 노드에 BoxCollider를 바로 붙였고(인스턴스 addedComponents), 6개는 같은 자리의 독립 메시(라운지 가구, 파티션 Gap fill)에 붙였다.
  - 61개는 콜라이더 전용 오브젝트("Collider | …")로 바꿨다. 한 메시에 박스가 여러 개이거나(#top/#w/#e), 메시와 축이 어긋나거나, 대응하는 메시가 없는 경우다(엘리베이터 막기, 포토존, 정문). 자리는 예전 Kit와 같다(메시 아래 자식 또는 최상위).
  - Kit로 남긴 것: 스토리 ID가 있는 직원 식탁(`L1:lv7ns26lrwbqc`), 경사 바닥(지하 계단 groundRise 216).
  - 충돌이 빠져 있던 `Exhibition wall | Main Hall partition | 06.001`에 메시 경계로 SceneryWall을 붙였다(x −1585~−1560, z 3525~3713, 높이 260).
- 검증
  - 예전 Kit 253개의 월드 상자를 행렬 곱으로 계산해 새 콜라이더와 비교했다. 253개가 모두 0.6cm 안에서 같고, 06.001 하나만 새로 생겼다.
  - Play 로그는 "Map art colliders: 240 obstacles, 14 floors"이고 Prefab 경고가 없다.
  - 예전 Kit는 게임에서 월드 Transform을 분해한 값으로 계산됐다. 그래서 부모 배율이 축마다 다르고 자식이 회전한 곳(화장실 칸막이 문틀 등)에서는 메시와 어긋났다. 이제는 행렬 그대로라 메시 경계와 맞는다.
- L_B1F도 같은 프리셋으로 옮겼다(Tools/Migration/b1f_kit_to_boxcollider_20261213.py). L_B1F의 Kit는 모두 최상위에 있고 자기 Art 자식이 B1F_Blender.gltf 메시를 그려서, Kit 하나를 같은 ID·이름·폴더의 일반 오브젝트 하나(Transform + StaticMesh + BoxCollider)로 바꿨다. 오브젝트 Transform은 예전 Art의 월드 Transform 그대로다. 벽 45개(SceneryWall)·바닥 4개(SceneryFloor)를 옮겼고, 스토리 ID가 있는 Kit 11개(파쇄기, 엔딩 창고 바닥, 리더기·전선·암막 연출)는 Kit로 둔다. 예전 상자·메시 Transform과 차이 0으로 확인했다.
- Map_Prototype은 아직 Kit 충돌을 쓴다(Kit 프리팹은 계속 동작한다).
- 패치 공용 모듈(l1f_patch_common.Level)은 맵 경로를 받고 원본 저장 형식을 지킨다(L_1F 엔진 형식, L_B1F 값마다 한 줄 들여쓰기).
