# BabyDoll 온라인 협동 (LAN 프로토타입)

두 PC가 같은 Wi-Fi나 휴대폰 핫스팟에 접속해 한 몸을 나눠 조종한다. 인터넷이 없어도 된다. 기존 1인·로컬 2인 모드는 그대로 두고, 메뉴의 Play mode에서 **Online co-op (2 PCs, LAN / hotspot)** 을 골랐을 때만 켜진다. 엔진과 렌더러 코드는 수정하지 않았다.

## 사용법

1. 두 PC에 **같은 빌드 폴더**를 복사한다. 실행 파일이나 `Game/Content/BabyDoll`의 JSON이 다르면 참가가 거절된다.
2. 두 PC를 같은 핫스팟(또는 공유기)에 연결한다.
3. 호스트 PC: Play mode → Online co-op → **Host game on this PC**. 패널에 이 PC의 주소가 나온다.
4. 참가 PC: Play mode → Online co-op → **Join a host**. 찾은 호스트 버튼을 누르거나 주소를 입력하고 Join을 누른다.
5. 참가자가 준비되면 호스트가 **Begin escape (both PCs)** 를 누른다. 두 PC가 입구에서 함께 시작한다.

| 역할 | 조작 |
| --- | --- |
| 호스트 (P1) | S 왼발, T 상호작용(누르고 있기: 숨기·매달리기), Space 큰 소리, Esc 일시정지 |
| 참가자 (P2) | S 또는 마침표 오른발, 마우스 시야, Esc 일시정지 요청 |

명령줄로도 시작할 수 있다: `SeonEngine.exe --net-host`, `SeonEngine.exe --net-join=192.168.0.10`.

## 시연 전 확인 (핫스팟)

- 휴대폰 핫스팟을 켜고 두 노트북을 연결한다. 신호가 없는 장소에서도 핫스팟이 켜지는지 미리 확인한다. Windows의 "모바일 핫스팟" 기능은 공유할 인터넷이 없으면 켜지지 않을 수 있다.
- 첫 실행 때 Windows 방화벽 창이 뜨면 **공용 네트워크도 허용**한다. 핫스팟은 보통 공용 네트워크로 잡힌다. UDP 포트는 47770이다.
- 호스트 목록에 안 보이면 호스트 패널의 주소를 직접 입력한다. 일부 휴대폰은 접속 기기끼리의 통신을 막으니 미리 시험한다.
- 예비로 여행용 공유기나 랜선 직결을 준비하면 Wi-Fi 지연 걱정이 없다.

## 동작 방식

- **호스트가 판의 주인이다.** 고정 틱(1/120초)마다 두 사람의 입력을 합쳐 시뮬레이션하고, 그 틱에 쓴 입력을 참가자에게 보낸다.
- **참가자는 같은 틱을 같은 순서로 다시 실행한다.** 게임 규칙은 랜덤 없이 고정 틱으로 진행되고 Jolt 물리도 같은 빌드에서 결정적이므로, HUD·소리·애니메이션·후방 CCTV가 각 PC에서 그대로 계산된다. 따로 화면 상태를 보내지 않는다.
- 시야는 참가자가 자기 감도로 계산한 각도를 보내고, 두 PC가 틱 안에서 똑같이 적용한다.
- 0.5초마다 상태 해시(플레이어·스티치 위치, 심박, 카메라, 진행도, 물리 소품)를 비교한다. 어긋나면 두 화면에 `OUT OF SYNC`가 뜬다. 호스트가 **Restart from entrance**를 누르면 다시 맞춰진다.
- 전송은 Winsock UDP 위의 순서 보장 채널(재전송, 누적 확인)이다. 같은 네트워크에서는 브로드캐스트로 호스트를 찾는다.
- 온라인 판의 체크포인트는 두 PC의 메모리에만 두고, 각자의 로컬 저장 파일은 덮어쓰지 않는다.

## 현재 한계

- 참가자의 입력은 호스트에 도착한 순간에 반영되므로 핑만큼 늦다. 두 사람이 거의 동시에 발을 누르면 순서가 바뀌어 삐끗할 수 있다. 판정 여유가 필요하면 기획과 정한다.
- 연결이 끊기면 판이 멈춘다. 다시 접속하면 호스트가 처음부터 시작해야 한다(중간 합류 없음).
- 개발자 도구, 씬 편집, 모델 미리보기는 온라인 중에 숨긴다(두 PC 상태가 달라지기 때문).
- 인터넷 너머(다른 네트워크) 연결은 지원하지 않는다.

## 시험

같은 PC에서 두 창으로 자동 시험한다. 봇이 발과 시야를 입력하고, 끝나면 결과를 출력하고 종료한다.

```powershell
Start-Process .\Binaries\v143\x64\Debug\SeonEngine.exe -ArgumentList "--net-host","--net-autotest=40"
Start-Process .\Binaries\v143\x64\Debug\SeonEngine.exe -ArgumentList "--net-join=127.0.0.1","--net-autotest=40"
```

출력 예: `NetTest guest: ... ticks=4794 hashChecks=79 desync=no ... moved 851.6 cm`. `desync=YES`이거나 `hashChecks=0`이면 실패(종료 코드 1)다.

## 코드 위치

- [BabyDollNet.h](../Game/Source/BabyDoll/BabyDollNet.h) / [.cpp](../Game/Source/BabyDoll/BabyDollNet.cpp): UDP 전송, 호스트 찾기, 순서 보장 채널
- [BabyDollOnline.h](../Game/Source/BabyDoll/BabyDollOnline.h) / [.cpp](../Game/Source/BabyDoll/BabyDollOnline.cpp): 세션, 틱 전달·재실행, 해시 검사, 온라인 패널
- `BabyDollApplication::OnUpdate`: 온라인이면 `UpdateOnline`, 아니면 기존 로컬 경로
