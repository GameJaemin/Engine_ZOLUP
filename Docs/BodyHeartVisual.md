# 캐릭터 심장 박동 효과

사용자 추가 요청으로 구현한 선택 효과다. 기획서 v5의 기존 심박 HUD와 별개다.

- 플레이어의 `spine_03` 뼈를 따라 붉은 심장과 옅은 빛을 표시한다. 캐릭터의 몸을 통해 보이는 화면 투영 효과이며 캐릭터 모델이나 재질은 수정하지 않는다.
- 실제 `HeartComponent`의 BPM으로 박동 주기를 누적한다. 72 BPM은 약 0.833초, 150 BPM은 0.4초마다 한 번의 박동(두 번의 수축 표현)이 반복된다. BPM이 바뀌어도 위상이 갑자기 건너뛰지 않는다.
- 게임 시뮬레이션 시간이 멈추면 박동도 멈춘다. 타이틀·지도 읽기·잡힘·재시작 대기 중에는 숨긴다. 벽·닫힌 문 등 게임 충돌체 뒤에서도 숨긴다.
- 이 효과는 심박 수치·적의 청각·추격 판정에 영향을 주지 않는다.

## 끄기와 조정

`Game/Content/BabyDoll/Config/BodyHeartVisual.json`의 `enabled`를 `false`로 바꾸고 Play를 다시 시작한다. 설정 파일을 삭제해도 비활성화된다. 효과가 꺼져 있으면 심장 위젯도 만들지 않는다. 재빌드는 필요 없다.

| 설정 | 의미 |
|---|---|
| enabled | 효과 켜기/끄기 |
| anchor | 캐릭터의 가슴 뼈 이름 |
| widthCm | 기본 심장 폭, cm |
| offsetY | 가슴 위치에서 위아래 보정, cm |
| opacity | 불투명도, 0~1 |
| pulseScale | 수축·팽창 크기 |

설정은 Play 시작 때 읽는다. 기본 숫자·심전도 HUD는 별도로 유지된다.

## 검증

`SeonEngine.exe --body-heart-visual-test --windowed`는 현재 `L_1F_Exhibition`에서 가슴 뼈 연결과 실제 렌더 캡처를 확인하고, BPM 주기·위상 연속성·일시정지·벽 가림·비활성화를 검사한다. 캡처는 `Intermediate/BodyHeart_0.rgba`(이완), `_1.rgba`(수축), `_2.rgba`(기어가기)이며 1280×720 RGBA8이다.

2026-12-11 검증: Release 빌드 및 위 검증 명령 통과(종료 코드 0). 세 캡처를 PNG로 변환해 서 있는 자세의 이완·수축과 기어가는 자세의 가슴 추적을 시각 확인했다. 결과 로그는 `Intermediate/body-heart-test.log`, 기본 실행 파일 빌드 로그는 `Intermediate/body-heart-default-build.log`다. 전체 1층 완주 검증은 이번 효과 검증에 포함하지 않았다.
