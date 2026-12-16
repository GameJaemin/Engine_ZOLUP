# BabyDoll 사운드 연출과 소스

2026-11-28. 연출 방향은 **조용한 낡은 전시관 / 나무판 위를 걷는 인형 / 무거운 발소리의 괴물**이다. 파일의 개별 자극보다 같은 장소에서 발생한 행동으로 들리게 하는 데 초점을 둔다. 현재 67개 WAV와 18개 큐를 사용한다.

## 소리의 역할

| 대상 | 표현과 편집 |
| --- | --- |
| 인형 | 나무 바닥 위 실제 접지 녹음 8종을 단독 사용한다. 기어가기는 같은 재질의 짧고 작은 접촉음 6종. 천 마찰 레이어와 숨기/행동 시 천 효과는 제거했다. |
| 괴물 | 실내 콘크리트 접지 8종의 저역 몸통을 보강하고 피치를 0.94–0.98로 낮춰 무게를 만든다. 숨·힘주는 소리·수색 종료 포효·잡힘은 Gamemaster Troll 발성 계열을 사용한다. 플레이어 발견 포효는 SoundMorph Monster Within의 Large Beast 녹음을 별도로 사용한다. 아스팔트 부츠, 다른 괴물의 공격, 영화식 잡힘 스팅어는 제외했다. |
| 공간 | 실제 빈 학교 식당의 공기음을 저역/고역 정리해 16초 스테레오 루프로 사용한다. 교통음과 환기음이 전면으로 나오지 않게 낮췄다. 물리 효과음에는 같은 짧은 초기 반사음을 약하게 구웠다. |
| 문 | 같은 금속문 녹음으로 통일한다. 플레이어 0.5초, 괴물 빠른 열기 0.2초, 순찰 중 열기 1.5초에 맞춘다. 닫힘 충격은 0.32초 지연한다. |
| 사물 | 목재 상자/테이블과 몸의 접촉을 중심으로 편집한다. 테이블 파괴와 넘어짐은 잠깐 다른 소리를 눌러 사건을 읽게 한다. |
| 심박 | 한 쌍의 박동 0.37초. 실제 게임 BPM으로 반복하며 85 BPM 이하에서는 매우 작고 140 BPM까지 부드럽게 커진다. |

## 조명 위치의 입체 잡음 확인

전시관 등기구 10곳에 모노 전기 잡음 루프를 추가했다. 발광 면 중심에서 재생하며 청취 위치는 인형의 귀, 방향은 카메라를 따른다. 2–14m 구간에서 끝점 기울기가 0인 부드러운 곡선으로 음량을 줄이며 다른 층은 음소거한다. 엔진 거리 감쇠의 바깥 한계는 20m로 두어 가청 경계와 겹치지 않게 했다. 조명 밝기와 거리에 따라 0–0.22 음량을 400ms 페이드로 바꾸므로 깜빡임과 소등이 소리에도 반영된다. 거리 밖에서도 같은 루프를 무음으로 진행해 재접근할 때 처음부터 켜지는 현상을 없앤다. 일시정지·메뉴·포커스 해제·체크포인트 복원·종료 시 정리한다. AI 청각 자극은 발생시키지 않는다. 기존 게임 효과음 최대 12개와 별도로 등기구당 최대 한 루프(최대 10개)를 관리한다.

JoelMcDaniel의 실제 형광등 녹음 “Fluorescent Light Buzzing”을 사용한다. 출처: https://freesound.org/people/JoelMcDaniel/sounds/830440/ · CC0-1.0. 제작자는 ZOOM H6와 Sennheiser MKE 600으로 녹음했다고 명시했다. 공개된 고음질 MP3 파일을 받아 모노 48kHz로 변환하고 5초 루프로 연결했다. DC 제거·게인·루프 크로스페이드만 적용했으며 합성 노이즈나 발진기 레이어는 사용하지 않는다. 기존 합성 잡음과 생성 스크립트는 제거했다.

LampNoiseSource.json은 출처·라이선스·다운로드 URL·원본 해시를, LampNoise.json은 실제 편집과 출력 해시를 기록한다. 출력은 PCM24이지만 압축 원본에서 손실된 정보가 복구되는 것은 아니다. Tools/AssetPipeline/PrepareLampNoise.mjs가 다운로드 검증과 편집을 담당하며 전체 Import 명령에도 포함된다. SONNISS 뱅크 67개 파일과 별도 출처다.

## 상태별 믹스

- 탐색: 낮은 방 공기음 위에 나무 바닥의 접지음. 발걸음은 실제 이동 거리 기반, 직전 테이크 제외 무작위 선택과 인형은 ±2%, 괴물 발걸음은 0.94–0.98 피치 변화를 유지한다.
- 추격: 인형·사물·공기음을 낮추고 괴물의 위치와 발걸음을 우선한다. 장식용 숨소리는 중지한다.
- 숨기: 추가 천 마찰음 없이 심박과 근처 위협에 집중한다. 긴장도가 내려가면 심박도 작아진다.
- 발견: 순찰/의심에서 추격으로 진입하는 순간 monster_alert 큐를 한 번 재생한다. 같은 추격 상태에서는 반복하지 않으며 상태가 흔들려도 4초 재생 간격과 단일 인스턴스 제한을 적용한다. 포효는 적의 발성 위치를 따라 움직이고 벽 너머에서는 같은 녹음의 먹먹한 버전을 사용한다. 수색 종료 포효와 중복하지 않으며 다른 소리를 잠깐 낮춘다.
- 괴물의 평상 발성: 같은 층, 12m 이내, 차폐되지 않은 상태에서만 11–18초 간격. 포효와 파괴 동작에는 겹치지 않는다. 파괴 직전 힘주는 소리는 별도 행동에 연결한다.
- 잡힘: 진행 중인 소리를 정리하고 동일 괴물 발성·몸 접촉으로 끝낸다.
- 우선순위: 동시 재생 최대 12개, 큐별 중첩/재생 간격 제한, 중요한 충격 뒤 약 0.35초간 마스킹하는 층을 낮춘다. 음량은 엔진 페이드로 전환한다.

괴물은 발 20cm/발성 200cm에서 현재 위치를 따라 움직이는 모노 3D 음원이다. 청취 위치는 인형의 머리, 방향은 카메라다. 일반 괴물음은 1.5–20m, 포효는 1.5–28m까지 선형 감쇠한다. 벽 차폐는 0.1초마다 기존 게임 공간의 광선 검사를 사용한다. 차폐 시 음량을 0.3배, 다른 층은 0.12배로 부드럽게 낮춘다. 새로 시작하는 괴물음에는 같은 테이크의 650Hz 저역통과 버전을 선택한다. 이미 재생 중인 소리는 음량만 전환한다. HRTF·실시간 저역통과·회절·구역별 실시간 잔향은 제공하지 않는다. 초기 반사는 파일에 구운 공통 공간감이다.

사다리는 42cm 이동당 한 접지로 시각 보폭과 맞춘다. AI가 소리를 듣는 반경, 심박 판정, 추격/숨기 규칙과 체크포인트 동작은 음향 연출과 독립적이다.

## 출처와 재생성

SONNISS GameAudioGDC의 전문 제작용 녹음을 사용한다. 특정 출시 게임에 이 파일들이 쓰였다는 의미는 아니다. [공식 배포](https://sonniss.com/gameaudiogdc/) / [GameAudioGDC 라이선스 v2.0](https://sonniss.com/gdc-bundle-license/). CC0가 아니며 사용 조건은 `License-Sonniss-GDC.txt`에 정리했다. 생성형 오디오나 학습에는 사용하지 않는다.

인형·사다리는 Joshua Reinhardt, 괴물 발걸음은 Joshua Reinhardt의 실내 부츠 녹음, 몸 접촉은 The Chris Alan, 문은 The Sound Keeper, 목재는 Gibson and Ansell/Double Trouble Audio, 괴물은 Gamemaster Audio/SoundMorph, 심박은 Airborne Sound, 공기음은 Borg Sound 녹음이다. `Sources.json`에 파일별 원본·구간·해시·게인을 기록한다. 원본 24개는 `Horror/SourcePlan.json`으로 재취득하며 원본 전체는 버전 관리에서 제외되는 `Intermediate/HorrorAudioSources/Originals`에 둔다.

```powershell
./Tools/AssetPipeline/ImportBabyDollAudio.ps1 -DownloadSources
```

로컬 원본이 있으면 `-DownloadSources`를 생략한다. Import → Prepare → Review 순서로 해시 검증·편집·큐 설정·출력 검사를 수행한다. 사건음은 모노, 공기음은 스테레오 48kHz PCM24다. 원본보다 비트 정보를 늘리는 것은 아니다. 모든 출력의 중복/클리핑/단발 끝점과 루프 경계를 검사한다.

`SeonEngine.exe --babydoll-test`는 큐 디코딩, 상태별 믹스 정책, 실제 오프라인 오디오 그래프의 공간화·루프·음량 페이드와 기존 게임/체크포인트 검사를 실행한다. `--babydoll-audio-test`는 기본 출력 장치로 각 큐와 움직이는 공간음·피치를 검사한다.

`Intermediate/HorrorAudioSources/SoundscapeReview.wav`는 탐색→접근→추격→숨기→진정을 잇는 38초 연출 참고 믹스다. 실제 게임 캡처가 아니며 최종 음질 평가는 게임에서 청취해야 한다. 검사 결과와 편집 타임라인은 같은 위치의 `quality-report.json`에 있다.

`Horror/glass_step_1..5.wav`(깨진 유리 밟기, 큐 `glass_step`)는 Kenney Impact Sounds 1.0의 `impactGlass_light_000..004.ogg`(CC0, 원본과 라이선스는 `Intermediate/AudioSources/Impact/`)를 `ConvertSound.exe`로 모노 48kHz 변환한 뒤 PCM24로 담은 것이다.


`Horror/radio_break_1..3.wav`(큐 `radio_break`, 스티치가 라디오를 부술 때)와 `Horror/lure_break_1..3.wav`(큐 `lure_break`, 유인 인형을 부술 때)는 `Tools/AssetPipeline/MakeBreakSounds.py`로 만든다. Kenney Impact Sounds 1.0(CC0, 원본은 `Intermediate/AudioSources/Impact/`)의 `impactPlate_heavy`·`impactGlass_light`와 프로젝트의 `Prototype/RadioStatic.wav` 앞부분(라디오), `impactPlate_light`·`impactGeneric_light`(인형)를 겹쳐 모노 48kHz PCM24로 담았다. 겹친 원본·지연·음량은 `Horror/BreakSounds.json`에 있다. 조합을 바꾸려면 스크립트의 `LAYERS`를 고쳐 다시 실행하고, 파일만 바꾸려면 `Config/AudioCues.json`의 두 큐 경로를 고친다. 어떤 물건이 어느 큐를 쓰는지는 `Config/ObjectSounds.json`의 `radio`/`lure` "Break" 행이 정한다.

`Final/UI/Generator_Siren_Loop.wav`(큐 `generator_siren`, 발전기 화면의 원형 비상등이 도는 동안 2D 1초 루프)는 UI 아트 커밋 3720fc9의 `UI/Generator_RoundSiren_20261216/Audio/Generator_Siren_Loop.wav`를 그대로 복사한 것이다(모노 48kHz PCM16). 원본 출처·라이선스는 아트 쪽에 확인이 필요하다. 재생 규칙은 `UI/WidgetLogic/Minigame/Generator/SOURCE.md`에 있다.
