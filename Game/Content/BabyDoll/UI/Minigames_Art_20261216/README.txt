Baby Doll · 미니게임 아트  /  1920 × 1080
발전기   Generator/WBP_MG_Generator_A_Tracking 또는 B_Tracking
컨베이어   Conveyor/WBP_MG_CV_Main
취소   Shared/WBP_MG_Cancel
각 화면의 Close 버튼은 오른쪽 56, 하단 38에 고정했습니다. Esc와 취소 문구는 분리된 텍스트입니다.

발전기 위쪽의 Cell01~05가 초록색으로 채워집니다. ProgressCount와 LockRing은 사용하지 않습니다.
아래쪽 TimingNeedle은 파란 이동 바이며, TimingWindow_Wide와 TimingWindow_Narrow는 파란 판정 구간입니다.
WarningLamp는 상단 중앙에 있습니다. 정지 위젯은 On 또는 Off 이미지로 표시됩니다.
재생용 Generator/Siren.json은 아트 전달용 규격입니다. 시트는 6열 4행, 가로 우선 24fps이며 한 바퀴가 1초입니다.
시작 시 회전과 WAV를 동시에 반복하고 완료 및 취소 시 함께 정지합니다. 완료 화면은 소등 상태입니다.

컨베이어 Input_01~05는 어두운 무지 버튼입니다. 텍스처는 Idle, Correct, Wrong 세 종류를 공유합니다.
Wiring에 배선 5종, WarningLights에 오답 단계 4종이 있습니다. 오른쪽 키는 배경과 글자가 분리되어 있습니다.
위젯은 편집용입니다. 기존 게임 코드, 입력, 판정, 음향 재생 로직에는 연결하지 않았습니다.
