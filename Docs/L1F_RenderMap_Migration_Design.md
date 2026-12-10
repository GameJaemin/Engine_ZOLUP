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
